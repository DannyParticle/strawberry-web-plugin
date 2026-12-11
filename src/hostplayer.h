// PlayerBackend implementation on top of the Strawberry host API v2.
#pragma once

#include <QHash>
#include <QObject>

#include "playerbackend.h"
#include "strawberryplugin.h"

class HostPlayer : public PlayerBackend {
  Q_OBJECT

 public:
  explicit HostPlayer(StrawberryPluginHost *host, QObject *parent = nullptr);

  int QueueCount() const override;
  int CurrentIndex() const override;
  TrackView TrackAt(int index) const override;
  qint64 PositionMs() const override;
  bool IsPlaying() const override;
  int Volume() const override;
  bool IsMuted() const override;
  ArtworkView Artwork(int index, int size) const override;

  void PlayPause() override;
  void Play() override;
  void Pause() override;
  void Stop() override;
  void Next() override;
  void Previous() override;
  void SeekTo(qint64 position_ms) override;
  void SetVolume(int volume) override;
  void SetMuted(bool muted) override;
  void PlayIndex(int index) override;

 private:
  StrawberryTrackInfo InfoAt(int index) const;
  static TrackView ToView(const StrawberryTrackInfo &info, int index);

  StrawberryPluginHost *host_ = nullptr;
  mutable QHash<QString, ArtworkView> art_cache_;
};
