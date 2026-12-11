// Minimal feasibility probe: QTcpServer-based HTTP + SSE server on Qt 6.12 (MSYS2 UCRT64).
// Validates: Qt6::Network dev package, QTcpServer, keep-alive HTTP/1.1, SSE push, JSON POST.
#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTimer>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>

#include <cstdio>

static int g_counter = 0;
static bool g_playing = false;

static QByteArray jsonState() {
  QJsonObject o;
  o["counter"] = g_counter;
  o["playing"] = g_playing;
  o["time"] = QDateTime::currentDateTime().toString(Qt::ISODate);
  return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

class Conn : public QObject {
 public:
  Conn(QTcpSocket *s) : sock_(s) {
    sock_->setParent(this);
    connect(sock_, &QTcpSocket::readyRead, this, &Conn::OnRead);
    connect(sock_, &QTcpSocket::disconnected, this, &QObject::deleteLater);
  }

 private:
  void OnRead() {
    buf_ += sock_->readAll();
    int idx;
    while ((idx = buf_.indexOf("\r\n\r\n")) >= 0) {
      const QByteArray head = buf_.left(idx);
      buf_.remove(0, idx + 4);
      Handle(head);
    }
  }

  void Send(const QByteArray &status, const QByteArray &ctype, const QByteArray &body,
            const QByteArray &extra = QByteArray()) {
    QByteArray resp = "HTTP/1.1 " + status + "\r\n";
    resp += "Content-Type: " + ctype + "\r\n";
    resp += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    resp += "Cache-Control: no-store\r\n";
    resp += "Connection: close\r\n";
    resp += extra;
    resp += "\r\n";
    resp += body;
    sock_->write(resp);
    sock_->flush();
    sock_->disconnectFromHost();
  }

  void Handle(const QByteArray &head) {
    const QList<QByteArray> lines = head.split('\n');
    if (lines.isEmpty()) return;
    const QList<QByteArray> req = lines.first().trimmed().split(' ');
    if (req.size() < 2) return;
    const QByteArray method = req[0];
    const QByteArray path = req[1];

    if (method == "GET" && path == "/") {
      Send("200 OK", "text/html; charset=utf-8",
           "<!doctype html><meta charset=utf-8><title>probe</title>"
           "<h1>QTcpServer probe OK</h1><pre id=o>waiting...</pre>"
           "<script>const e=new EventSource('/events');e.onmessage=m=>{document.getElementById('o').textContent=m.data};</script>");
      return;
    }
    if (method == "GET" && path == "/api/state") {
      Send("200 OK", "application/json", jsonState());
      return;
    }
    if (method == "GET" && path == "/events") {
      QByteArray resp = "HTTP/1.1 200 OK\r\n"
                        "Content-Type: text/event-stream\r\n"
                        "Cache-Control: no-store\r\n"
                        "Connection: keep-alive\r\n\r\n";
      sock_->write(resp);
      sock_->flush();
      auto *t = new QTimer(this);
      connect(t, &QTimer::timeout, this, [this]() {
        if (sock_->state() != QAbstractSocket::ConnectedState) return;
        ++g_counter;
        sock_->write("data: " + jsonState() + "\n\n");
        sock_->flush();
      });
      t->start(1000);
      return;
    }
    if (method == "POST" && path == "/api/toggle") {
      g_playing = !g_playing;
      Send("200 OK", "application/json", jsonState());
      return;
    }
    Send("404 Not Found", "text/plain", "not found");
  }

  QTcpSocket *sock_;
  QByteArray buf_;
};

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  const quint16 port = argc > 1 ? static_cast<quint16>(QByteArray(argv[1]).toUInt()) : 17865;
  QTcpServer server;
  if (!server.listen(QHostAddress::LocalHost, port)) {
    std::printf("LISTEN FAILED port=%u err=%s\n", port, qPrintable(server.errorString()));
    return 2;
  }
  std::printf("LISTENING http://127.0.0.1:%u\n", port);
  std::fflush(stdout);
  QObject::connect(&server, &QTcpServer::newConnection, [&server]() {
    while (QTcpSocket *s = server.nextPendingConnection()) new Conn(s);
  });
  return app.exec();
}
