// Mock player used by the demo: simulates a running Strawberry instance.
#include "playerbackend.h"

#include <QDateTime>
#include <QTimer>

class MockPlayer : public PlayerBackend {
  Q_OBJECT

 public:
  explicit MockPlayer(QObject *parent = nullptr);

  int QueueCount() const override { return static_cast<int>(queue_.size()); }
  int CurrentIndex() const override { return current_; }
  TrackView TrackAt(const int index) const override;
  qint64 PositionMs() const override { return position_ms_; }
  bool IsPlaying() const override { return playing_; }
  int Volume() const override { return volume_; }
  bool IsMuted() const override { return muted_; }
  ArtworkView Artwork(const int index, const int size) const override;

  void PlayPause() override;
  void Play() override;
  void Pause() override;
  void Stop() override;
  void Next() override;
  void Previous() override;
  void SeekTo(const qint64 position_ms) override;
  void SetVolume(const int volume) override;
  void SetMuted(const bool muted) override;
  void PlayIndex(const int index) override;

 private Q_SLOTS:
  void Tick();

 private:
  void SelectTrack(const int index, const bool playing);

  QList<TrackView> queue_;
  int current_ = 0;
  qint64 position_ms_ = 0;
  bool playing_ = true;
  int volume_ = 62;
  bool muted_ = false;
  QTimer *ticker_ = nullptr;
  qint64 last_tick_ms_ = 0;
};
