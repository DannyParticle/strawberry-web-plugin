// Strawberry Web — local web UI / remote control plugin.
#pragma once

#include <QObject>
#include <QString>

#include "strawberryplugin.h"

class QAction;
class QMenu;
class HostPlayer;
class WebServer;

class WebPlugin : public QObject, public StrawberryPlugin {
  Q_OBJECT
  Q_PLUGIN_METADATA(IID "org.strawberrymusicplayer.StrawberryPlugin/1.0" FILE "webplugin.json")
  Q_INTERFACES(StrawberryPlugin)

 public:
  explicit WebPlugin(QObject *parent = nullptr);
  ~WebPlugin() override;

  QString Name() const override;
  QString Description() const override;
  QString Version() const override;

  bool Initialize(Application *app, StrawberryPluginHost *host) override;
  void Shutdown() override;

 private Q_SLOTS:
  void OnToggleEnabled(bool enabled);
  void OnOpenBrowser();
  void OnCopyAddress();
  void OnSettings();

 private:
  void BuildMenu();
  void UpdateMenuState();
  bool StartServer(QString *error);
  void StopServer(const bool persist);
  void ApplyState();

  QString Url() const;
  QString StatusText() const;

  static bool LoadEnabled();
  static int LoadPort();
  static void SaveEnabled(bool enabled);
  static void SavePort(int port);

  StrawberryPluginHost *host_ = nullptr;
  HostPlayer *player_ = nullptr;
  WebServer *server_ = nullptr;
  QMenu *menu_ = nullptr;
  QAction *action_enable_ = nullptr;
  QAction *action_open_ = nullptr;
  QAction *action_copy_ = nullptr;
  QAction *action_status_ = nullptr;

  bool initialized_ = false;
  bool enabled_ = false;
  int port_ = 721;
  QString last_error_;
};
