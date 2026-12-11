#include "hostplayer.h"

#include <QBuffer>
#include <QFileInfo>
#include <QImage>
#include <QString>

#include "coverreader.h"

namespace {
constexpr int kMaxArtworkCacheEntries = 64;
}

HostPlayer::HostPlayer(StrawberryPluginHost *host, QObject *parent)
    : PlayerBackend(parent), host_(host) {}

int HostPlayer::QueueCount() const {
  return host_ ? host_->QueueCount() : 0;
}

int HostPlayer::CurrentIndex() const {
  return host_ ? host_->QueueCurrentIndex() : -1;
}

StrawberryTrackInfo HostPlayer::InfoAt(const int index) const {

  StrawberryTrackInfo info;
  if (!host_) {
    return info;
  }
  if (!host_->QueueItemAt(index, &info)) {
    return StrawberryTrackInfo();
  }
  return info;

}

TrackView HostPlayer::ToView(const StrawberryTrackInfo &info, const int index) {

  TrackView view;
  view.index = index;
  view.id = info.id >= 0 ? QString::number(info.id) : info.file_path;
  view.title = info.title;
  view.artist = info.artist;
  view.album = info.album;
  view.file_path = info.file_path;
  view.length_ms = info.length_ms;
  return view;

}

TrackView HostPlayer::TrackAt(const int index) const {
  return ToView(InfoAt(index), index);
}

qint64 HostPlayer::PositionMs() const {
  return host_ ? host_->PositionMs() : 0;
}

bool HostPlayer::IsPlaying() const {
  return host_ ? host_->IsPlaying() : false;
}

int HostPlayer::Volume() const {
  return host_ ? host_->Volume() : 0;
}

bool HostPlayer::IsMuted() const {
  return host_ ? host_->IsMuted() : false;
}

ArtworkView HostPlayer::Artwork(const int index, const int size) const {

  const StrawberryTrackInfo info = InfoAt(index);
  if (info.file_path.isEmpty()) {
    return ArtworkView();
  }

  const QFileInfo file_info(info.file_path);
  const QString key = info.file_path + QLatin1Char('|') +
                      QString::number(file_info.lastModified().toMSecsSinceEpoch()) +
                      QLatin1Char('|') + QString::number(size);

  const auto cached = art_cache_.constFind(key);
  if (cached != art_cache_.constEnd()) {
    return cached.value();
  }

  ArtworkView view;
  const CoverData cover = CoverReader::Read(info.file_path);
  if (cover.ok()) {
    const QImage image = QImage::fromData(cover.bytes);
    if (!image.isNull()) {
      const QImage scaled = image.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
      QByteArray encoded;
      QBuffer buffer(&encoded);
      if (buffer.open(QIODevice::WriteOnly) && scaled.save(&buffer, "JPEG", 88)) {
        view.data = encoded;
        view.mime = QByteArrayLiteral("image/jpeg");
      }
    }
    if (!view.ok()) {
      // Not decodable by Qt (rare): hand the raw bytes over with their own mime.
      view.data = cover.bytes;
      view.mime = cover.mime;
    }
  }

  if (art_cache_.size() >= kMaxArtworkCacheEntries) {
    art_cache_.clear();
  }
  art_cache_.insert(key, view);
  return view;

}

void HostPlayer::PlayPause() { if (host_) host_->PlayPause(); }
void HostPlayer::Play() { if (host_) host_->Play(); }
void HostPlayer::Pause() { if (host_) host_->Pause(); }
void HostPlayer::Stop() { if (host_) host_->Stop(); }
void HostPlayer::Next() { if (host_) host_->Next(); }
void HostPlayer::Previous() { if (host_) host_->Previous(); }

void HostPlayer::SeekTo(const qint64 position_ms) {
  if (host_) host_->SeekToMs(position_ms);
}

void HostPlayer::SetVolume(const int volume) {
  if (host_) host_->SetVolume(volume);
}

void HostPlayer::SetMuted(const bool muted) {
  if (host_) host_->SetMuted(muted);
}

void HostPlayer::PlayIndex(const int index) {
  if (host_) host_->PlayQueueIndex(index);
}
