# 宿主 API v2（插件依赖）

本插件需要带**插件宿主 API v2** 的 Strawberry 构建。上游 1.2.31 的插件接口只传
`Application*`，插件无法在 DLL 里安全地调用播放器；社区构建在宿主侧加了一个纯虚桥
`StrawberryPluginHost`，v2 在此基础上追加了播放控制与队列访问。

- 接口版本：`api_version() == 2`
- 头文件：[`src/strawberryplugin.h`](../src/strawberryplugin.h)（与宿主保持逐字节同步）
- 宿主示例实现：`src/plugins/pluginhost.{h,cpp}`（属于主程序源码，不在本仓库）

## 1. v1（已有）

`main_window()`、`CurrentTrack()`、`PositionMs()`、`IsPlaying()`、`SeekToMs()`、
`AddMenu()`、`AddDockWidget()`、`RemoveDockWidget()`、`DataDirectory()`、`ApplicationDirectory()`

## 2. v2 追加的 14 个方法

```cpp
// 播放控制
virtual void PlayPause();
virtual void Play();
virtual void Pause();
virtual void Stop();
virtual void Next();
virtual void Previous();
virtual int  Volume() const;              // 0-100
virtual void SetVolume(const int volume); // 宿主负责截断
virtual bool IsMuted() const;
virtual void SetMuted(const bool muted);  // 幂等

// 当前播放列表
virtual int  QueueCount() const;
virtual int  QueueCurrentIndex() const;   // 无曲目返回 -1
virtual bool QueueItemAt(const int index, StrawberryTrackInfo *out) const;
virtual void PlayQueueIndex(const int index);
```

默认实现为空操作，因此只实现部分方法的宿主也不会让插件崩溃。

## 3. ABI 规则（必须遵守）

1. **只在类末尾追加虚函数**，不删除、不重排、不改签名——vtable 顺序就是 ABI。
2. **不要修改 `StrawberryTrackInfo` 的字段布局**：它按值返回，旧插件按旧大小接收，
   宿主写更大结构会破坏调用方栈。队列条目用调用方传指针的 `QueueItemAt()`。
3. 新增结构/方法一律走「追加 + 新方法」，破坏性改动升 IID 到 `/2.0`。

## 4. 宿主侧实现要点

```cpp
// pluginhost.cpp
Playlist *PluginHostImpl::CurrentPlaylist() const {
  return app_ && app_->playlist_manager() ? app_->playlist_manager()->current() : nullptr;
}

void PluginHostImpl::PlayPause() { if (app_ && app_->player()) app_->player()->PlayPause(); }
int  PluginHostImpl::Volume() const { return app_ && app_->player() ? app_->player()->GetVolume() : 0; }
bool PluginHostImpl::IsMuted() const { return app_ && app_->player() && app_->player()->is_muted(); }
void PluginHostImpl::SetMuted(const bool muted) {
  if (app_ && app_->player() && app_->player()->is_muted() != muted) app_->player()->Mute(); // Mute() 是切换
}

bool PluginHostImpl::QueueItemAt(const int index, StrawberryTrackInfo *out) const {
  if (!out) return false;
  *out = StrawberryTrackInfo();
  Playlist *playlist = CurrentPlaylist();
  if (!playlist || !playlist->has_item_at(index)) return false;
  const PlaylistItemPtr item = playlist->item_at(index);
  if (!item) return false;
  const Song song = item->EffectiveMetadata();
  out->id = song.id();
  out->title = song.title();
  out->artist = song.artist();
  out->album = song.album();
  out->file_path = song.url().toLocalFile();
  out->length_ms = song.length_nanosec() / kNsecPerMsec;
  out->has_embedded_lyrics = !song.lyrics().isEmpty();
  return true;
}

void PluginHostImpl::PlayQueueIndex(const int index) {
  Playlist *playlist = CurrentPlaylist();
  if (!app_ || !app_->player() || !playlist || !playlist->has_item_at(index)) return;
  app_->player()->PlayAt(index, false, 0,
                         EngineBase::TrackChangeFlags(EngineBase::TrackChangeType::Manual),
                         Playlist::AutoScroll::Always, false);
}
```

已验证的宿主 API 事实：

- `Player::PlayPause()/Play()/Pause()/Stop()/Next()/Previous()` 都是 public
- `Player::GetVolume()` 返回 `uint`；`Player::SetVolume(uint)` 内部已 `qBound(0, v, 100)`
- `Player::Mute()` 是**切换**语义；`Player::SetMuted()` 是私有
- `Playlist` 是 `QAbstractItemModel`：`rowCount()`、`current_row()`、`has_item_at(int)`、`item_at(int)`

## 5. 构建与替换（Windows）

```powershell
# 用 ASCII 盘符映射构建目录（MinGW as/ld 不认非 ASCII 路径）
subst S: "<build-root>"
$env:PATH = "C:\msys64\ucrt64\bin;C:\msys64\usr\bin;$env:PATH"
$env:TEMP='S:\temp'; $env:TMP='S:\temp'; $env:TMPDIR='S:\temp'
ninja.exe -C S:\build            # 增量：pluginhost.cpp → libstrawberry_lib.a → strawberry.exe

# 先备份再替换，出问题可回滚
Copy-Item "$install\strawberry.exe" "$install\strawberry.exe.bak" -Force
Get-Process strawberry | Stop-Process
Copy-Item S:\build\strawberry.exe "$install\strawberry.exe" -Force
```

## 6. 验收

1. `strawberry.exe` 时间戳更新，冷启动正常，旧插件（如歌词插件）仍可用
2. 插件里 `host->api_version() == 2`
3. `QueueCount()` 与播放列表行数一致，`QueueCurrentIndex()` 与高亮行一致
4. `PlayQueueIndex(i)` 从第 i 行开始播放；`SetVolume(30)` 音量条变 30；`SetMuted(true)` 生效
5. 连续 `Next()` 20 次不崩溃
