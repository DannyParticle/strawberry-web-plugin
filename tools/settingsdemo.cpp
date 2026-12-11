// Dev tool: preview the settings dialog standalone (screenshot / layout check).
#include <QApplication>
#include <QTimer>

#include "websettingsdialog.h"

int main(int argc, char **argv) {

  QApplication app(argc, argv);
  QApplication::setApplicationName(QStringLiteral("strawberry-web"));

  WebSettingsDialog dialog(true, 721, QStringLiteral("运行中  http://127.0.0.1:721"), nullptr);
  dialog.show();

  // Auto-close so the tool can run unattended.
  QTimer::singleShot(6000, &app, &QCoreApplication::quit);

  return app.exec();

}
