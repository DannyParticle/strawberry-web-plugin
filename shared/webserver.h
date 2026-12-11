// Minimal HTTP/1.1 server for the Strawberry web UI: static assets from qrc,
// JSON API, Server-Sent Events push. No external dependencies (Qt6::Network only).
#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>

class QTcpServer;
class QTcpSocket;
class QTimer;
class PlayerBackend;

class WebServer : public QObject {
  Q_OBJECT

 public:
  explicit WebServer(PlayerBackend *backend, QObject *parent = nullptr);
  ~WebServer() override;

  bool Start(const quint16 port, QString *error);
  void Stop();

  bool is_running() const { return running_; }
  quint16 port() const { return port_; }
  int client_count() const { return clients_.size(); }

  // Development convenience: serve web/ from disk instead of the compiled qrc.
  void SetStaticRoot(const QString &directory) { static_root_ = directory; }

  // Server identity, shown in /api/capabilities.
  QString name = QStringLiteral("strawberry-web");
  QString version = QStringLiteral("0.1.0");
  bool demo = true;
  int host_api = 0;

 private Q_SLOTS:
  void OnNewConnection();
  void OnBroadcastTick();

 private:
  struct Connection {
    QPointer<QTcpSocket> socket;
    QByteArray in;
    QByteArray method;
    QByteArray path;
    QByteArray query;
    QByteArray body;
    qint64 content_length = 0;
    bool headers_done = false;
    bool dispatched = false;
    bool sse = false;
  };

  void CloseConnection(Connection *conn);
  void HandleBuffer(Connection *conn);
  void Dispatch(Connection *conn);

  void ReplyJson(Connection *conn, const int status, const QByteArray &json);
  void ReplyText(Connection *conn, const int status, const QByteArray &type, const QByteArray &body);
  void ReplyStatus(Connection *conn, const int status, const QByteArray &message);
  void ReplyStatic(Connection *conn, const QString &resource, const QByteArray &type, const bool cache);
  void OpenEventStream(Connection *conn);

  QByteArray BuildState() const;
  QJsonObject BuildStateObject(const bool with_timestamp) const;

  PlayerBackend *backend_ = nullptr;
  QTcpServer *server_ = nullptr;
  QTimer *broadcast_timer_ = nullptr;
  QSet<Connection *> clients_;
  QByteArray last_state_;
  QString static_root_;
  quint16 port_ = 0;
  bool running_ = false;
  int heartbeat_ticks_ = 0;
};
