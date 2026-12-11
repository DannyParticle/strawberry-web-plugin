// Settings dialog: enable switch, port, live status.
#pragma once

#include <QDialog>
#include <QString>

class QCheckBox;
class QLabel;
class QSpinBox;

class WebSettingsDialog : public QDialog {
  Q_OBJECT

 public:
  WebSettingsDialog(const bool enabled, const int port, const QString &status_text, QWidget *parent);

  bool Enabled() const;
  int Port() const;

 private Q_SLOTS:
  void CheckPort();

 private:
  QCheckBox *enabled_ = nullptr;
  QSpinBox *port_ = nullptr;
  QLabel *status_ = nullptr;
};
