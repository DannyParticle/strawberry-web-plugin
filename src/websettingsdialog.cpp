#include "websettingsdialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTcpServer>
#include <QVBoxLayout>

WebSettingsDialog::WebSettingsDialog(const bool enabled, const int port, const QString &status_text,
                                     QWidget *parent)
    : QDialog(parent) {

  setWindowTitle(QStringLiteral("Web 控制设置"));
  setMinimumWidth(430);

  enabled_ = new QCheckBox(QStringLiteral("启用本地 Web 控制"), this);
  enabled_->setChecked(enabled);

  port_ = new QSpinBox(this);
  port_->setRange(1, 65535);
  port_->setValue(port);
  port_->setFixedWidth(110);

  auto *check_button = new QPushButton(QStringLiteral("检测占用"), this);

  auto *port_row = new QHBoxLayout;
  port_row->addWidget(port_);
  port_row->addWidget(check_button);
  port_row->addStretch(1);

  status_ = new QLabel(status_text, this);
  status_->setWordWrap(true);

  auto *hint = new QLabel(
      QStringLiteral("只监听 127.0.0.1，仅本机可访问。修改端口后需要点「应用」，"
                     "监听会立即在新端口上重启。"),
      this);
  hint->setWordWrap(true);
  hint->setStyleSheet(QStringLiteral("color: palette(mid);"));

  auto *form = new QFormLayout;
  form->addRow(QString(), enabled_);
  form->addRow(QStringLiteral("端口"), port_row);
  form->addRow(QStringLiteral("状态"), status_);

  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("应用"));
  buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));

  auto *layout = new QVBoxLayout(this);
  layout->addLayout(form);
  layout->addWidget(hint);
  layout->addSpacing(6);
  layout->addWidget(buttons);

  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(check_button, &QPushButton::clicked, this, &WebSettingsDialog::CheckPort);

}

bool WebSettingsDialog::Enabled() const {
  return enabled_ && enabled_->isChecked();
}

int WebSettingsDialog::Port() const {
  return port_ ? port_->value() : 721;
}

void WebSettingsDialog::CheckPort() {

  if (!port_) {
    return;
  }

  QTcpServer probe;
  const quint16 port = static_cast<quint16>(port_->value());
  if (probe.listen(QHostAddress::LocalHost, port)) {
    probe.close();
    status_->setText(QStringLiteral("端口 %1 可用。").arg(port));
    status_->setStyleSheet(QStringLiteral("color: #3fa34d;"));
  }
  else {
    status_->setText(QStringLiteral("端口 %1 被占用：%2").arg(port).arg(probe.errorString()));
    status_->setStyleSheet(QStringLiteral("color: #c0392b;"));
  }

}
