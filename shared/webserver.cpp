#include "webserver.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>

#include "playerbackend.h"

namespace {

constexpr int kBroadcastIntervalMs = 200;
constexpr int kHeartbeatTicks = 75;  // 15 s
constexpr int kMaxClients = 32;
constexpr int kMaxBody = 64 * 1024;

QByteArray StatusLine(const int status) {
  switch (status) {
    case 200: return "200 OK";
    case 204: return "204 No Content";
    case 304: return "304 Not Modified";
    case 400: return "400 Bad Request";
    case 404: return "404 Not Found";
    case 405: return "405 Method Not Allowed";
    case 413: return "413 Payload Too Large";
    case 503: return "503 Service Unavailable";
    default: return "500 Internal Server Error";
  }
}

QString QueryValue(const QByteArray &query, const QString &key, const QString &fallback = QString()) {
  const QList<QByteArray> pairs = query.split('&');
  for (const QByteArray &pair : pairs) {
    const int eq = pair.indexOf('=');
    const QByteArray raw_key = eq < 0 ? pair : pair.left(eq);
    if (QUrl::fromPercentEncoding(raw_key) != key) {
      continue;
    }
    const QByteArray raw_value = eq < 0 ? QByteArray() : pair.mid(eq + 1);
    return QUrl::fromPercentEncoding(raw_value);
  }
  return fallback;
}

QByteArray Json(const QJsonObject &object) {
  return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

}  // namespace

WebServer::WebServer(PlayerBackend *backend, QObject *parent)
    : QObject(parent), backend_(backend) {}

WebServer::~WebServer() {
  Stop();
}

bool WebServer::Start(const quint16 port, QString *error) {

  if (running_) {
    Stop();
  }

  server_ = new QTcpServer(this);
  if (!server_->listen(QHostAddress::LocalHost, port)) {
    if (error) {
      *error = server_->errorString();
    }
    delete server_;
    server_ = nullptr;
    return false;
  }

  port_ = server_->serverPort();
  running_ = true;
  last_state_.clear();
  heartbeat_ticks_ = 0;

  connect(server_, &QTcpServer::newConnection, this, &WebServer::OnNewConnection);

  broadcast_timer_ = new QTimer(this);
  broadcast_timer_->setInterval(kBroadcastIntervalMs);
  connect(broadcast_timer_, &QTimer::timeout, this, &WebServer::OnBroadcastTick);
  broadcast_timer_->start();

  return true;

}

void WebServer::Stop() {

  running_ = false;

  if (broadcast_timer_) {
    broadcast_timer_->stop();
    broadcast_timer_->deleteLater();
    broadcast_timer_ = nullptr;
  }

  const QSet<Connection *> clients = clients_;
  for (Connection *conn : clients) {
    if (conn->socket) {
      conn->sse = false;
      conn->socket->disconnectFromHost();
    }
    clients_.remove(conn);
    delete conn;
  }
  clients_.clear();

  if (server_) {
    server_->close();
    server_->deleteLater();
    server_ = nullptr;
  }

  port_ = 0;
  last_state_.clear();

}

void WebServer::OnNewConnection() {

  while (server_ && server_->hasPendingConnections()) {
    QTcpSocket *socket = server_->nextPendingConnection();
    if (!socket) {
      break;
    }
    if (clients_.size() >= kMaxClients) {
      socket->disconnectFromHost();
      socket->deleteLater();
      continue;
    }

    Connection *conn = new Connection;
    conn->socket = socket;
    clients_.insert(conn);

    connect(socket, &QTcpSocket::readyRead, this, [this, conn]() { HandleBuffer(conn); });
    connect(socket, &QTcpSocket::disconnected, this, [this, conn]() {
      clients_.remove(conn);
      if (conn->socket) {
        conn->socket->deleteLater();
        conn->socket = nullptr;
      }
      delete conn;
    });
  }

}

void WebServer::HandleBuffer(Connection *conn) {

  if (!conn || conn->sse || conn->dispatched || !conn->socket) {
    return;
  }

  conn->in += conn->socket->readAll();

  if (!conn->headers_done) {

    const int header_end = conn->in.indexOf("\r\n\r\n");
    if (header_end < 0) {
      if (conn->in.size() > 32 * 1024) {
        ReplyStatus(conn, 400, "headers too large");
      }
      return;
    }

    const QByteArray head = conn->in.left(header_end);
    conn->in.remove(0, header_end + 4);

    const QList<QByteArray> lines = head.split('\n');
    if (lines.isEmpty()) {
      ReplyStatus(conn, 400, "bad request");
      return;
    }

    const QList<QByteArray> request_line = lines.first().trimmed().split(' ');
    if (request_line.size() < 2) {
      ReplyStatus(conn, 400, "bad request");
      return;
    }

    conn->method = request_line.at(0).trimmed().toUpper();
    QByteArray target = request_line.at(1).trimmed();

    int content_length = 0;
    for (int i = 1; i < lines.size(); ++i) {
      const QByteArray line = lines.at(i).trimmed();
      const int colon = line.indexOf(':');
      if (colon <= 0) {
        continue;
      }
      const QByteArray key = line.left(colon).trimmed().toLower();
      const QByteArray value = line.mid(colon + 1).trimmed();
      if (key == "content-length") {
        content_length = value.toInt();
      }
    }
    if (content_length < 0 || content_length > kMaxBody) {
      ReplyStatus(conn, 413, "body too large");
      return;
    }

    const int q = target.indexOf('?');
    if (q >= 0) {
      conn->query = target.mid(q + 1);
      target = target.left(q);
    }
    conn->path = target;
    conn->content_length = content_length;
    conn->headers_done = true;

  }

  // Body may arrive in a later TCP segment: keep waiting, do not re-parse headers.
  if (conn->in.size() < conn->content_length) {
    return;
  }

  if (conn->content_length > 0) {
    conn->body = conn->in.left(static_cast<int>(conn->content_length));
    conn->in.remove(0, static_cast<int>(conn->content_length));
  }

  conn->dispatched = true;
  Dispatch(conn);

}

void WebServer::Dispatch(Connection *conn) {

  const QByteArray &method = conn->method;
  const QByteArray &path = conn->path;

  // ---- static ----
  if (method == "GET" || method == "HEAD") {
    if (path == "/" || path == "/index.html") {
      ReplyStatic(conn, QStringLiteral(":/web/index.html"), "text/html; charset=utf-8", false);
      return;
    }
    if (path == "/app.css") {
      ReplyStatic(conn, QStringLiteral(":/web/app.css"), "text/css; charset=utf-8", true);
      return;
    }
    if (path == "/app.js") {
      ReplyStatic(conn, QStringLiteral(":/web/app.js"), "application/javascript; charset=utf-8", true);
      return;
    }
    if (path == "/favicon.svg") {
      ReplyStatic(conn, QStringLiteral(":/web/favicon.svg"), "image/svg+xml", true);
      return;
    }
  }

  // ---- read API ----
  if (method == "GET" && path == "/api/capabilities") {
    QJsonObject features;
    features["queue"] = true;
    features["seek"] = true;
    features["volume"] = true;
    features["cover"] = true;
    features["playlists"] = false;
    features["library"] = false;
    features["lyrics"] = false;

    QJsonObject object;
    object["name"] = name;
    object["version"] = version;
    object["demo"] = demo;
    object["host_api"] = host_api;
    object["port"] = static_cast<int>(port_);
    object["features"] = features;
    ReplyJson(conn, 200, Json(object));
    return;
  }

  if (method == "GET" && path == "/api/state") {
    ReplyJson(conn, 200, BuildState());
    return;
  }

  if (method == "GET" && path == "/api/queue") {
    const int offset = qMax(0, QueryValue(conn->query, QStringLiteral("offset"), QStringLiteral("0")).toInt());
    const int limit = qBound(1, QueryValue(conn->query, QStringLiteral("limit"), QStringLiteral("200")).toInt(), 500);
    const int total = backend_->QueueCount();
    const int end = qMin(total, offset + limit);

    QJsonArray items;
    for (int i = offset; i < end; ++i) {
      const TrackView track = backend_->TrackAt(i);
      QJsonObject item;
      item["index"] = i;
      item["title"] = track.title;
      item["artist"] = track.artist;
      item["album"] = track.album;
      item["length_ms"] = static_cast<double>(track.length_ms);
      item["id"] = track.id;
      items.append(item);
    }

    QJsonObject object;
    object["total"] = total;
    object["current"] = backend_->CurrentIndex();
    object["offset"] = offset;
    object["items"] = items;
    ReplyJson(conn, 200, Json(object));
    return;
  }

  if (method == "GET" && path == "/api/cover") {
    const int index = QueryValue(conn->query, QStringLiteral("index"), QStringLiteral("-1")).toInt();
    const int size = qBound(96, QueryValue(conn->query, QStringLiteral("size"), QStringLiteral("480")).toInt(), 1024);
    const ArtworkView art = backend_->Artwork(index < 0 ? backend_->CurrentIndex() : index, size);
    if (!art.ok()) {
      ReplyStatus(conn, 404, "no artwork");
      return;
    }
    QByteArray headers;
    headers += "HTTP/1.1 " + StatusLine(200) + "\r\n";
    headers += "Content-Type: " + art.mime + "\r\n";
    headers += "Content-Length: " + QByteArray::number(art.data.size()) + "\r\n";
    headers += "Cache-Control: public, max-age=86400\r\n";
    headers += "X-Content-Type-Options: nosniff\r\n";
    headers += "Connection: close\r\n\r\n";
    if (conn->socket) {
      conn->socket->write(headers);
      conn->socket->write(art.data);
      conn->socket->flush();
      conn->socket->disconnectFromHost();
    }
    return;
  }

  if (method == "GET" && path == "/api/events") {
    OpenEventStream(conn);
    return;
  }

  // ---- write API ----
  if (method == "POST") {

    QJsonObject payload;
    if (!conn->body.isEmpty()) {
      QJsonParseError parse_error;
      const QJsonDocument document = QJsonDocument::fromJson(conn->body, &parse_error);
      if (parse_error.error != QJsonParseError::NoError || !document.isObject()) {
        ReplyJson(conn, 400, "{\"error\":{\"code\":\"bad_json\",\"message\":\"body must be a JSON object\"}}");
        return;
      }
      payload = document.object();
    }

    const auto number = [&](const QString &key, const double fallback) -> double {
      if (payload.contains(key) && payload.value(key).isDouble()) {
        return payload.value(key).toDouble();
      }
      const QString raw = QueryValue(conn->query, key);
      return raw.isEmpty() ? fallback : raw.toDouble();
    };
    const auto boolean = [&](const QString &key, const bool fallback) -> bool {
      if (payload.contains(key) && payload.value(key).isBool()) {
        return payload.value(key).toBool();
      }
      const QString raw = QueryValue(conn->query, key);
      if (raw.isEmpty()) {
        return fallback;
      }
      return raw == QStringLiteral("1") || raw.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0;
    };

    bool known = true;
    if (path == "/api/player/playpause") {
      backend_->PlayPause();
    }
    else if (path == "/api/player/play") {
      backend_->Play();
    }
    else if (path == "/api/player/pause") {
      backend_->Pause();
    }
    else if (path == "/api/player/stop") {
      backend_->Stop();
    }
    else if (path == "/api/player/next") {
      backend_->Next();
    }
    else if (path == "/api/player/previous") {
      backend_->Previous();
    }
    else if (path == "/api/player/seek") {
      backend_->SeekTo(static_cast<qint64>(number(QStringLiteral("position_ms"), backend_->PositionMs())));
    }
    else if (path == "/api/player/volume") {
      backend_->SetVolume(qRound(number(QStringLiteral("volume"), backend_->Volume())));
    }
    else if (path == "/api/player/mute") {
      backend_->SetMuted(boolean(QStringLiteral("muted"), !backend_->IsMuted()));
    }
    else if (path == "/api/queue/play") {
      const int index = qRound(number(QStringLiteral("index"), -1));
      if (index < 0 || index >= backend_->QueueCount()) {
        ReplyJson(conn, 400, "{\"error\":{\"code\":\"bad_index\",\"message\":\"index out of range\"}}");
        return;
      }
      backend_->PlayIndex(index);
    }
    else {
      known = false;
    }

    if (!known) {
      ReplyStatus(conn, 404, "unknown endpoint");
      return;
    }

    ReplyJson(conn, 200, BuildState());
    return;
  }

  ReplyStatus(conn, 404, "not found");

}

void WebServer::OpenEventStream(Connection *conn) {

  if (!conn->socket) {
    return;
  }

  const QByteArray head =
      "HTTP/1.1 200 OK\r\n"
      "Content-Type: text/event-stream; charset=utf-8\r\n"
      "Cache-Control: no-store\r\n"
      "Connection: keep-alive\r\n"
      "X-Accel-Buffering: no\r\n"
      "X-Content-Type-Options: nosniff\r\n\r\n"
      "retry: 2000\n\n";

  conn->socket->write(head);
  conn->socket->write("event: state\ndata: " + BuildState() + "\n\n");
  conn->socket->flush();
  conn->sse = true;

}

void WebServer::OnBroadcastTick() {

  if (!running_) {
    return;
  }

  ++heartbeat_ticks_;
  // Compare without the timestamp so an idle player does not push 5x/second.
  const QByteArray state = BuildState();
  const QByteArray signature = Json(BuildStateObject(false));
  const bool changed = signature != last_state_;
  const bool heartbeat = heartbeat_ticks_ >= kHeartbeatTicks;

  if (!changed && !heartbeat) {
    return;
  }
  if (changed) {
    last_state_ = signature;
  }
  if (heartbeat) {
    heartbeat_ticks_ = 0;
  }

  const QByteArray message = "event: state\ndata: " + state + "\n\n";
  const QSet<Connection *> clients = clients_;
  for (Connection *conn : clients) {
    if (!conn->sse || !conn->socket) {
      continue;
    }
    if (conn->socket->state() != QAbstractSocket::ConnectedState) {
      continue;
    }
    if (changed) {
      conn->socket->write(message);
    }
    else {
      conn->socket->write(": ping\n\n");
    }
    conn->socket->flush();
  }

}

QByteArray WebServer::BuildState() const {
  return Json(BuildStateObject(true));
}

QJsonObject WebServer::BuildStateObject(const bool with_timestamp) const {

  const int count = backend_->QueueCount();
  const int index = backend_->CurrentIndex();
  const TrackView track_view = (index >= 0 && index < count) ? backend_->TrackAt(index) : TrackView();

  QJsonObject playback;
  playback["playing"] = backend_->IsPlaying();
  playback["position_ms"] = static_cast<double>(backend_->PositionMs());
  playback["volume"] = backend_->Volume();
  playback["muted"] = backend_->IsMuted();
  playback["current_index"] = index;
  playback["length_ms"] = static_cast<double>(track_view.length_ms);

  QJsonObject track;
  if (index >= 0 && index < count) {
    track["index"] = index;
    track["id"] = track_view.id;
    track["title"] = track_view.title;
    track["artist"] = track_view.artist;
    track["album"] = track_view.album;
    track["file_path"] = track_view.file_path;
  }

  QJsonObject queue_info;
  queue_info["count"] = count;
  queue_info["current"] = index;

  QJsonObject server_info;
  server_info["name"] = name;
  server_info["version"] = version;
  server_info["demo"] = demo;
  server_info["port"] = static_cast<int>(port_);
  server_info["clients"] = clients_.size();

  QJsonObject object;
  object["server"] = server_info;
  object["playback"] = playback;
  object["track"] = track;
  object["queue"] = queue_info;
  if (with_timestamp) {
    object["ts_ms"] = static_cast<double>(QDateTime::currentMSecsSinceEpoch());
  }

  return object;

}

void WebServer::ReplyJson(Connection *conn, const int status, const QByteArray &json) {

  QByteArray response;
  response += "HTTP/1.1 " + StatusLine(status) + "\r\n";
  response += "Content-Type: application/json; charset=utf-8\r\n";
  response += "Content-Length: " + QByteArray::number(json.size()) + "\r\n";
  response += "Cache-Control: no-store\r\n";
  response += "X-Content-Type-Options: nosniff\r\n";
  response += "Referrer-Policy: no-referrer\r\n";
  response += "Connection: close\r\n\r\n";
  response += json;

  if (conn->socket) {
    conn->socket->write(response);
    conn->socket->flush();
    conn->socket->disconnectFromHost();
  }

}

void WebServer::ReplyText(Connection *conn, const int status, const QByteArray &type, const QByteArray &body) {

  QByteArray response;
  response += "HTTP/1.1 " + StatusLine(status) + "\r\n";
  response += "Content-Type: " + type + "\r\n";
  response += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
  response += "Cache-Control: no-store\r\n";
  response += "X-Content-Type-Options: nosniff\r\n";
  response += "Connection: close\r\n\r\n";
  response += body;

  if (conn->socket) {
    conn->socket->write(response);
    conn->socket->flush();
    conn->socket->disconnectFromHost();
  }

}

void WebServer::ReplyStatus(Connection *conn, const int status, const QByteArray &message) {
  const QByteArray body = "{\"error\":{\"code\":\"" + QByteArray::number(status) + "\",\"message\":\"" + message + "\"}}";
  ReplyText(conn, status, "application/json; charset=utf-8", body);
}

void WebServer::ReplyStatic(Connection *conn, const QString &resource, const QByteArray &type, const bool cache) {

  QByteArray body;

  if (!static_root_.isEmpty()) {
    QFile on_disk(static_root_ + QStringLiteral("/") + QFileInfo(resource).fileName());
    if (on_disk.open(QIODevice::ReadOnly)) {
      body = on_disk.readAll();
      on_disk.close();
    }
  }

  if (body.isEmpty()) {
    QFile file(resource);
    if (!file.open(QIODevice::ReadOnly)) {
      ReplyStatus(conn, 404, "resource missing");
      return;
    }
    body = file.readAll();
    file.close();
  }

  QByteArray response;
  response += "HTTP/1.1 " + StatusLine(200) + "\r\n";
  response += "Content-Type: " + type + "\r\n";
  response += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
  response += cache ? "Cache-Control: no-cache\r\n" : "Cache-Control: no-store\r\n";
  response += "X-Content-Type-Options: nosniff\r\n";
  response += "Referrer-Policy: no-referrer\r\n";
  response += "Content-Security-Policy: default-src 'self'; img-src 'self' data:; style-src 'self'; script-src 'self'\r\n";
  response += "Connection: close\r\n\r\n";
  response += body;

  if (conn->socket) {
    conn->socket->write(response);
    conn->socket->flush();
    conn->socket->disconnectFromHost();
  }

}

void WebServer::CloseConnection(Connection *conn) {
  if (!conn) {
    return;
  }
  clients_.remove(conn);
  if (conn->socket) {
    conn->socket->disconnectFromHost();
    conn->socket->deleteLater();
    conn->socket = nullptr;
  }
  delete conn;
}
