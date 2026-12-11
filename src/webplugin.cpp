#include "webplugin.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QSettings>
#include <QSignalBlocker>
#include <QUrl>

#include "hostplayer.h"
#include "webserver.h"
#include "websettingsdialog.h"

namespace {

constexpr int kDefaultPort = 721;
const QString kSettingsGroup = QStringLiteral("web");

}  // namespace

WebPlugin::WebPlugin(QObject *parent) : QObject(parent) {}

WebPlugin::~WebPlugin() = default;

QString WebPlugin::Name() const {
  return QStringLiteral("Web 控制");
}

QString WebPlugin::Description() const {
  return QStringLiteral("在本地端口提供 Web 界面，用浏览器查看和控制播放器。");
}

QString WebPlugin::Version() const {
  return QStringLiteral("1.0.0");
}

bool WebPlugin::Initialize(Application *app, StrawberryPluginHost *host) {

  Q_UNUSED(app)

  if (!host) {
    return false;
  }

  // The host bridge is versioned; everything below relies on v2 (playback
  // control + playlist access). Refuse to load instead of silently doing half
  // the job on a v1 host.
  if (host->api_version() != 2) {
    qWarning("Strawberry Web: host API v2 required, got %d", host->api_version());
    return false;
  }

  host_ = host;
  player_ = new HostPlayer(host, this);
  server_ = new WebServer(player_, this);
  server_->name = QStringLiteral("strawberry-web");
  server_->version = Version();
  server_->demo = false;
  server_->host_api = 2;

  enabled_ = LoadEnabled();
  port_ = LoadPort();

  BuildMenu();
  initialized_ = true;

  if (enabled_) {
    QString error;
    if (!StartServer(&error)) {
      last_error_ = error;
    }
  }

  UpdateMenuState();
  return true;

}

void WebPlugin::BuildMenu() {

  menu_ = host_ ? host_->AddMenu(QStringLiteral("Web 控制")) : nullptr;
  if (!menu_) {
    return;
  }

  action_enable_ = menu_->addAction(QStringLiteral("启用本地 Web 控制"));
  action_enable_->setCheckable(true);
  action_enable_->setChecked(enabled_);

  action_open_ = menu_->addAction(QStringLiteral("在浏览器中打开"));
  action_copy_ = menu_->addAction(QStringLiteral("复制访问地址"));

  menu_->addSeparator();
  QAction *settings = menu_->addAction(QStringLiteral("设置…"));
  menu_->addSeparator();

  action_status_ = menu_->addAction(QString());
  action_status_->setEnabled(false);

  connect(action_enable_, &QAction::toggled, this, &WebPlugin::OnToggleEnabled);
  connect(action_open_, &QAction::triggered, this, &WebPlugin::OnOpenBrowser);
  connect(action_copy_, &QAction::triggered, this, &WebPlugin::OnCopyAddress);
  connect(settings, &QAction::triggered, this, &WebPlugin::OnSettings);

}

void WebPlugin::ApplyState() {

  const bool running = server_ && server_->is_running();
  if (running) {
    enabled_ = true;
    port_ = server_->port();
  }

  if (action_enable_) {
    const QSignalBlocker blocker(action_enable_);
    action_enable_->setChecked(enabled_);
  }
  UpdateMenuState();

}

void WebPlugin::UpdateMenuState() {

  const bool running = server_ && server_->is_running();

  if (action_open_) {
    action_open_->setEnabled(running);
  }
  if (action_copy_) {
    action_copy_->setEnabled(running);
  }
  if (action_status_) {
    action_status_->setText(QStringLiteral("状态：") + StatusText());
  }
  if (menu_) {
    menu_->setToolTipsVisible(true);
  }

}

QString WebPlugin::Url() const {
  const quint16 port = (server_ && server_->is_running()) ? server_->port() : static_cast<quint16>(port_);
  return QStringLiteral("http://127.0.0.1:") + QString::number(port);
}

QString WebPlugin::StatusText() const {

  if (!server_ || !server_->is_running()) {
    if (!last_error_.isEmpty()) {
      return QStringLiteral("启动失败：") + last_error_;
    }
    return QStringLiteral("已停止");
  }

  return QStringLiteral("运行中  ") + Url();

}

bool WebPlugin::StartServer(QString *error) {

  if (!server_) {
    if (error) {
      *error = QStringLiteral("服务未初始化");
    }
    return false;
  }

  if (server_->is_running()) {
    if (server_->port() == static_cast<quint16>(port_)) {
      return true;
    }
    server_->Stop();
  }

  QString start_error;
  if (!server_->Start(static_cast<quint16>(port_), &start_error)) {
    if (error) {
      *error = start_error;
    }
    return false;
  }

  enabled_ = true;
  port_ = server_->port();
  last_error_.clear();
  SaveEnabled(true);
  SavePort(port_);
  return true;

}

void WebPlugin::StopServer(const bool persist) {

  if (server_) {
    server_->Stop();
  }
  enabled_ = false;
  last_error_.clear();
  if (persist) {
    SaveEnabled(false);
  }
  UpdateMenuState();

}

void WebPlugin::OnToggleEnabled(const bool enabled) {

  if (!initialized_) {
    return;
  }

  if (enabled) {
    QString error;
    if (!StartServer(&error)) {
      last_error_ = error;
      {
        const QSignalBlocker blocker(action_enable_);
        action_enable_->setChecked(false);
      }
      enabled_ = false;
      SaveEnabled(false);
      QMessageBox::warning(host_ ? host_->main_window() : nullptr, QStringLiteral("Web 控制"),
                           QStringLiteral("无法在端口 %1 启动：\n%2\n\n"
                                          "可以在「设置…」里换一个端口。")
                               .arg(port_)
                               .arg(error));
    }
  }
  else {
    StopServer(true);
  }

  UpdateMenuState();

}

void WebPlugin::OnOpenBrowser() {

  if (!server_ || !server_->is_running()) {
    return;
  }
  QDesktopServices::openUrl(QUrl(Url()));

}

void WebPlugin::OnCopyAddress() {

  if (!server_ || !server_->is_running()) {
    return;
  }
  QApplication::clipboard()->setText(Url());

}

void WebPlugin::OnSettings() {

  WebSettingsDialog dialog(enabled_, port_, StatusText(), host_ ? host_->main_window() : nullptr);
  if (dialog.exec() != QDialog::Accepted) {
    return;
  }

  const bool enabled = dialog.Enabled();
  const int port = dialog.Port();

  SavePort(port);
  port_ = port;

  if (enabled) {
    QString error;
    if (!StartServer(&error)) {
      last_error_ = error;
      QMessageBox::warning(host_ ? host_->main_window() : nullptr, QStringLiteral("Web 控制"),
                           QStringLiteral("无法在端口 %1 启动：\n%2\n\n端口可能被占用，"
                                          "或用「检测占用」换一个。")
                               .arg(port)
                               .arg(error));
    }
  }
  else {
    StopServer(true);
  }

  SaveEnabled(enabled && server_ && server_->is_running());
  enabled_ = enabled && server_ && server_->is_running();
  ApplyState();

}

bool WebPlugin::LoadEnabled() {
  return QSettings().value(kSettingsGroup + QStringLiteral("/enabled"), false).toBool();
}

int WebPlugin::LoadPort() {
  const int port = QSettings().value(kSettingsGroup + QStringLiteral("/port"), kDefaultPort).toInt();
  return port > 0 && port < 65536 ? port : kDefaultPort;
}

void WebPlugin::SaveEnabled(const bool enabled) {
  QSettings().setValue(kSettingsGroup + QStringLiteral("/enabled"), enabled);
}

void WebPlugin::SavePort(const int port) {
  if (port > 0 && port < 65536) {
    QSettings().setValue(kSettingsGroup + QStringLiteral("/port"), port);
  }
}

void WebPlugin::Shutdown() {

  initialized_ = false;
  // Do not persist anything here: quitting the player must not disable the plugin.
  StopServer(false);

  // The menu and its actions live in the application menu bar; drop the menu
  // we added so a reload does not stack duplicates.
  if (menu_) {
    menu_->deleteLater();
    menu_ = nullptr;
  }
  action_enable_ = nullptr;
  action_open_ = nullptr;
  action_copy_ = nullptr;
  action_status_ = nullptr;

  if (server_) {
    server_->deleteLater();
    server_ = nullptr;
  }
  if (player_) {
    player_->deleteLater();
    player_ = nullptr;
  }
  host_ = nullptr;

}
