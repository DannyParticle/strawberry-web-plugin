// Player backend abstraction shared by the plugin and the standalone demo.
//
// The plugin implements this on top of the Strawberry host API v2;
// the demo implements it with a simulated player.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

struct TrackView {
  int index = 0;
  /// Stable identity used for artwork cache busting (song id / file path).
  QString id;
  QString title;
  QString artist;
  QString album;
  /// Absolute local file path, empty for streams.
  QString file_path;
  qint64 length_ms = 0;
};

struct ArtworkView {
  QByteArray data;
  QByteArray mime;
  bool ok() const { return !data.isEmpty() && !mime.isEmpty(); }
};

class PlayerBackend : public QObject {
  Q_OBJECT

 public:
  explicit PlayerBackend(QObject *parent = nullptr) : QObject(parent) {}
  ~PlayerBackend() override = default;

  /// Number of tracks in the playlist currently shown in the player.
  virtual int QueueCount() const = 0;
  /// Row of the playing track, or -1.
  virtual int CurrentIndex() const = 0;
  /// One playlist row; returns a default TrackView when out of range.
  virtual TrackView TrackAt(int index) const = 0;
  virtual TrackView CurrentTrack() const { return TrackAt(CurrentIndex()); }

  virtual qint64 PositionMs() const = 0;
  virtual bool IsPlaying() const = 0;
  virtual int Volume() const = 0;
  virtual bool IsMuted() const = 0;

  /// Cover art for a playlist row, scaled to `size` pixels (longest edge).
  virtual ArtworkView Artwork(int index, int size) const = 0;

  virtual void PlayPause() = 0;
  virtual void Play() = 0;
  virtual void Pause() = 0;
  virtual void Stop() = 0;
  virtual void Next() = 0;
  virtual void Previous() = 0;
  virtual void SeekTo(qint64 position_ms) = 0;
  virtual void SetVolume(int volume) = 0;
  virtual void SetMuted(bool muted) = 0;
  virtual void PlayIndex(int index) = 0;

 Q_SIGNALS:
  void Changed();
};
