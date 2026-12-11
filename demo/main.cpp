// Strawberry Web demo — runs the real web UI and API against a simulated player,
// so the front-end and the HTTP contract can be validated before the host
// bridge (SDK v2) exists.
#include <QCoreApplication>
#include <QDateTime>
#include <QProcess>
#include <QString>
#include <QTextStream>

#ifdef Q_OS_WIN32
#  include <windows.h>
#endif

#include "mockplayer.h"
#include "webserver.h"

namespace {

void AttachConsoleUtf8() {
#ifdef Q_OS_WIN32
  SetConsoleOutputCP(CP_UTF8);
  SetConsoleCP(CP_UTF8);
#endif
}

void OpenBrowser(const QString &url) {
#ifdef Q_OS_WIN32
  QProcess::startDetached(QStringLiteral("rundll32.exe"),
                          {QStringLiteral("url.dll,FileProtocolHandler"), url});
#else
  QProcess::startDetached(QStringLiteral("xdg-open"), {url});
#endif
}

}  // namespace

int main(int argc, char **argv) {

  AttachConsoleUtf8();

  QCoreApplication app(argc, argv);
  app.setApplicationName(QStringLiteral("strawberry-web-demo"));
  app.setApplicationVersion(QStringLiteral("0.1.0"));

  quint16 port = 721;
  bool open_browser = false;
  QString web_dir;

  const QStringList args = QCoreApplication::arguments();
  for (int i = 1; i < args.size(); ++i) {
    const QString &arg = args.at(i);
    if ((arg == QStringLiteral("--port") || arg == QStringLiteral("-p")) && i + 1 < args.size()) {
      bool ok = false;
      const int value = args.at(++i).toInt(&ok);
      if (ok && value > 0 && value < 65536) {
        port = static_cast<quint16>(value);
      }
    }
    else if (arg == QStringLiteral("--web") && i + 1 < args.size()) {
      web_dir = args.at(++i);
    }
    else if (arg == QStringLiteral("--open") || arg == QStringLiteral("-o")) {
      open_browser = true;
    }
    else if (arg == QStringLiteral("--help") || arg == QStringLiteral("-h")) {
      QTextStream(stdout)
          << "Strawberry Web demo 0.1.0\n\n"
          << "用法: strawberry-web-demo.exe [--port <端口>] [--open] [--web <目录>]\n\n"
          << "  -p, --port <端口>  监听端口，默认 721（仅 127.0.0.1）\n"
          << "  -o, --open         启动后自动打开浏览器\n"
          << "  -w, --web <目录>   从磁盘目录加载界面（改 CSS/JS 不用重编）\n";
      return 0;
    }
  }

  MockPlayer player;
  WebServer server(&player);
  server.version = app.applicationVersion();
  if (!web_dir.isEmpty()) {
    server.SetStaticRoot(web_dir);
  }

  QString error;
  if (!server.Start(port, &error)) {
    QTextStream(stderr) << "启动失败：端口 " << port << " —— " << error << "\n";
    return 2;
  }

  const QString url = QStringLiteral("http://127.0.0.1:") + QString::number(server.port());

  QTextStream out(stdout);
  out << "\n"
      << "  Strawberry Web · DEMO\n"
      << "  ────────────────────────────────\n"
      << "  地址 : " << url << "\n"
      << "  端口 : " << server.port() << "（仅本机）\n"
      << "  数据 : 模拟播放器（SDK v2 未接入）\n"
      << "  Ctrl+C 退出\n\n";
  out.flush();

  if (open_browser) {
    OpenBrowser(url);
  }

  return app.exec();

}
