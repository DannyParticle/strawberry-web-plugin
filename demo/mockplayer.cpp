#include "mockplayer.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QTimer>

namespace {

qint64 NowMs() { return QDateTime::currentMSecsSinceEpoch(); }

TrackView MakeTrack(const int index, const QString &id, const QString &title, const QString &artist,
                    const QString &album, const qint64 length_ms) {
  TrackView track;
  track.index = index;
  track.id = id;
  track.title = title;
  track.artist = artist;
  track.album = album;
  track.length_ms = length_ms;
  return track;
}

}  // namespace

MockPlayer::MockPlayer(QObject *parent) : PlayerBackend(parent) {

  queue_ = {
      MakeTrack(0, QStringLiteral("m1"), QStringLiteral("Midnight Drive"), QStringLiteral("Demo Artist"), QStringLiteral("Night Lights"), 198000),
      MakeTrack(1, QStringLiteral("m2"), QStringLiteral("Neon Rain"), QStringLiteral("Pixel Choir"), QStringLiteral("Synthetic Dawn"), 214000),
      MakeTrack(2, QStringLiteral("m3"), QStringLiteral("Paper Planes"), QStringLiteral("The Quiet Hours"), QStringLiteral("Slow Static"), 232000),
      MakeTrack(3, QStringLiteral("m4"), QStringLiteral("Amber Light"), QStringLiteral("Hollow Coast"), QStringLiteral("Tidal Frames"), 205000),
      MakeTrack(4, QStringLiteral("m5"), QStringLiteral("Signal Lost"), QStringLiteral("Demo Artist"), QStringLiteral("Night Lights"), 241000),
      MakeTrack(5, QStringLiteral("m6"), QStringLiteral("玻璃海"), QStringLiteral("示例乐队"), QStringLiteral("演示专辑"), 226000),
  };

  current_ = 0;
  position_ms_ = 42000;
  last_tick_ms_ = NowMs();

  ticker_ = new QTimer(this);
  ticker_->setInterval(250);
  connect(ticker_, &QTimer::timeout, this, &MockPlayer::Tick);
  ticker_->start();

}

void MockPlayer::Tick() {

  if (!playing_) {
    last_tick_ms_ = NowMs();
    return;
  }

  const qint64 now = NowMs();
  const qint64 delta = now - last_tick_ms_;
  last_tick_ms_ = now;
  if (delta <= 0) {
    return;
  }

  position_ms_ += delta;
  if (position_ms_ >= queue_.at(current_).length_ms) {
    Next();
    return;
  }

  Q_EMIT Changed();

}

void MockPlayer::PlayPause() {
  playing_ = !playing_;
  last_tick_ms_ = NowMs();
  Q_EMIT Changed();
}

void MockPlayer::Play() {
  playing_ = true;
  last_tick_ms_ = NowMs();
  Q_EMIT Changed();
}

void MockPlayer::Pause() {
  playing_ = false;
  Q_EMIT Changed();
}

void MockPlayer::Stop() {
  playing_ = false;
  position_ms_ = 0;
  Q_EMIT Changed();
}

void MockPlayer::Next() {
  SelectTrack((current_ + 1) % queue_.size(), playing_);
}

void MockPlayer::Previous() {
  if (position_ms_ > 3000) {
    position_ms_ = 0;
    Q_EMIT Changed();
    return;
  }
  SelectTrack((current_ - 1 + queue_.size()) % queue_.size(), playing_);
}

void MockPlayer::SelectTrack(const int index, const bool playing) {
  if (queue_.isEmpty()) {
    return;
  }
  current_ = qBound(0, index, static_cast<int>(queue_.size()) - 1);
  position_ms_ = 0;
  playing_ = playing;
  last_tick_ms_ = NowMs();
  Q_EMIT Changed();
}

void MockPlayer::SeekTo(const qint64 position_ms) {
  if (queue_.isEmpty()) {
    return;
  }
  position_ms_ = qBound<qint64>(0, position_ms, queue_.at(current_).length_ms);
  last_tick_ms_ = NowMs();
  Q_EMIT Changed();
}

void MockPlayer::SetVolume(const int volume) {
  volume_ = qBound(0, volume, 100);
  if (volume_ > 0 && muted_) {
    muted_ = false;
  }
  Q_EMIT Changed();
}

void MockPlayer::SetMuted(const bool muted) {
  muted_ = muted;
  Q_EMIT Changed();
}

void MockPlayer::PlayIndex(const int index) {
  SelectTrack(index, true);
}

TrackView MockPlayer::TrackAt(const int index) const {
  if (index < 0 || index >= queue_.size()) {
    return TrackView();
  }
  return queue_.at(index);
}

ArtworkView MockPlayer::Artwork(const int index, const int size) const {

  if (queue_.isEmpty()) {
    return ArtworkView();
  }

  const TrackView &track = queue_.at(qBound(0, index, static_cast<int>(queue_.size()) - 1));

  // Deterministic palette per track.
  const QByteArray seed = QCryptographicHash::hash(track.id.toUtf8(), QCryptographicHash::Md5);
  const int hue = static_cast<quint8>(seed.at(0)) * 360 / 256;
  const int hue2 = (hue + 48) % 360;
  const QString initial = track.title.trimmed().left(1).toUpper();

  QString svg;
  svg += QStringLiteral(
      "<svg xmlns='http://www.w3.org/2000/svg' width='%1' height='%1' viewBox='0 0 512 512'>"
      "<defs>"
      "<linearGradient id='g' x1='0' y1='0' x2='1' y2='1'>"
      "<stop offset='0' stop-color='hsl(%2,58%,42%)'/>"
      "<stop offset='1' stop-color='hsl(%3,64%,24%)'/>"
      "</linearGradient>"
      "<radialGradient id='r' cx='0.28' cy='0.22' r='0.8'>"
      "<stop offset='0' stop-color='rgba(255,255,255,0.34)'/>"
      "<stop offset='0.55' stop-color='rgba(255,255,255,0)'/>"
      "</radialGradient>"
      "</defs>"
      "<rect width='512' height='512' fill='url(#g)'/>"
      "<circle cx='396' cy='118' r='162' fill='rgba(255,255,255,0.07)'/>"
      "<circle cx='112' cy='430' r='212' fill='rgba(0,0,0,0.18)'/>"
      "<rect width='512' height='512' fill='url(#r)'/>")
      .arg(QString::number(size), QString::number(hue), QString::number(hue2));

  svg += QStringLiteral(
      "<text x='46' y='430' font-family='Segoe UI,Helvetica,Arial,sans-serif'"
      " font-size='300' font-weight='700' fill='rgba(255,255,255,0.16)'>");
  svg += initial.toHtmlEscaped();
  svg += QStringLiteral("</text>");

  // Bottom label: artist (trimmed), keeps the cover informative in the demo.
  QString label = track.artist;
  if (label.size() > 26) {
    label = label.left(25) + QStringLiteral("…");
  }
  svg += QStringLiteral(
      "<text x='46' y='478' font-family='Segoe UI,Helvetica,Arial,sans-serif'"
      " font-size='26' letter-spacing='2' fill='rgba(255,255,255,0.62)'>");
  svg += label.toHtmlEscaped();
  svg += QStringLiteral("</text></svg>");

  ArtworkView art;
  art.data = svg.toUtf8();
  art.mime = QByteArrayLiteral("image/svg+xml");
  return art;

}
