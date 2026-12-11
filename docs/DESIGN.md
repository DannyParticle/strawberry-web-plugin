# 设计说明

这份文档记录 Strawberry Web 插件在实现上的关键取舍，方便后续维护与二次开发。

## 1. 目标与约束

- 在**不修改主程序 UI** 的前提下，给播放器加一个本地 Web 遥控界面。
- 只监听 `127.0.0.1`，不对外网暴露。
- 插件交付物尽量单一：一个 DLL，界面资源编译进 DLL。
- 必须与主程序使用同一套 Qt / 编译器 / CRT（Qt 6.12.1 + MinGW-w64 GCC 16.2 UCRT64）。

## 2. 进程内结构

```
strawberry.exe
├─ GUI 线程
│   ├─ 宿主 PluginHostImpl（宿主 API v2）
│   └─ strawberry-web 插件
│        ├─ 菜单「Web 控制」+ 设置对话框
│        ├─ HostPlayer      宿主 API → PlayerBackend
│        ├─ CoverReader     TagLib 读内嵌封面
│        └─ WebServer       QTcpServer：静态资源 / JSON API / SSE
└─ 浏览器 http://127.0.0.1:721
```

插件与独立 demo 共用 `shared/`：`WebServer`、`PlayerBackend` 接口与 `web/` 前端资源。
demo 用 `MockPlayer` 模拟播放器，插件用 `HostPlayer` 调宿主 API——前端一行不用改。

## 3. 为什么是 SSE，不是 WebSocket

- 本机 Qt 6.12 只装了 `Qt6Core/Gui/Widgets/Network/Sql/...`，**没有 Qt6WebSockets / Qt6HttpServer**。
- 引 WebSocket 需要额外发布 `Qt6WebSockets.dll`，增加插件加载失败的排查面。
- 交互 90% 是「服务端推状态」，`EventSource` 自带重连，命令走普通 `POST` 即可。
- 实现上就是 `QTcpServer` + HTTP/1.1 响应 + `text/event-stream`，零第三方依赖。

## 4. 线程模型

第一版把 HTTP 服务放在 **GUI 线程**：

- 宿主 API 文档要求所有方法在 GUI 线程调用，同线程最简单、无跨线程编排。
- 本地单用户，状态推送 ~4-5 次/秒，队列分页读取；373 首 `/api/queue` 约 200 ms
  （含 curl 启动开销），实际界面无感。
- 若将来接入曲库浏览/歌词解析等重活，再把网络层挪到 `QThread`，
  宿主调用通过 `QMetaObject::invokeMethod(..., Qt::BlockingQueuedConnection)` 回投。

## 5. 端口、开关与设置

- 默认端口 **721**（用户指定 `0721`，浏览器把前导 0 规范化为 721）。
- 只绑 `QHostAddress::LocalHost`。
- 端口占用**不静默改**：启动失败弹窗提示，设置对话框里有「检测占用」（临时 listen 探测）。
- 设置存 `HKCU\Software\Strawberry\Strawberry\web\{enabled,port}`。
- 「启用」是用户意图：退出播放器只停服务，**不**把 enabled 写成 false；
  只有用户主动关闭或启动失败才改。
- 改端口后立即在新端口重启监听；失败保留旧配置。

## 6. 封面

`FileRef::tag()` 在 TagLib 2.x 返回 `TagUnion` 包装，`dynamic_cast<ID3v2::Tag*>` 会失败，
必须走具体文件类型：

| 容器 | 入口 |
|---|---|
| MP3 / WAV / AIFF | `MPEG::File::ID3v2Tag()` / `RIFF::WAV::File::ID3v2Tag()` / `RIFF::AIFF::File::tag()` |
| FLAC | `FLAC::File::pictureList()` |
| Ogg / Opus / Vorbis | `XiphComment::pictureList()` |
| MP4 / M4A | `MP4::Tag::item("covr").toCoverArtList()` |

找不到内嵌图时回退到目录里的 `cover/folder/front/albumart.<jpg|png|webp>`。
输出统一缩放并转 JPEG（88），带 64 条 LRU 缓存，键为 `路径|mtime|尺寸`。

## 7. 宿主 API v2

插件依赖宿主在 `StrawberryPluginHost` 末尾追加的 14 个方法（播放控制、音量、队列访问），
且 `api_version() == 2`。接口细节见 [HOST-API-V2.md](HOST-API-V2.md)。

ABI 红线：

1. 只在类末尾追加虚函数，绝不重排/改签名；
2. **不要改动 `StrawberryTrackInfo` 的字段布局**（按值返回的结构体，旧插件按旧大小接收）；
3. 队列条目用「调用方传指针」的 `QueueItemAt(int, StrawberryTrackInfo*)`。

## 8. 参考项目

- [Beefweb](https://github.com/hyperblast/beefweb)：单状态端点 + SSE + `/artwork` 的做法
- [foo_httpcontrol](https://github.com/regorxxx/foo_httpcontrol_fb2kc)：播放器内嵌 httpd、IP 白名单
- [myMPD](https://github.com/jcorporation/myMPD)：PWA、封面多尺寸 URI
- [Navidrome](https://www.navidrome.org/docs/developers/subsonic-api/)：封面不透明 ID + 懒加载
- [VLC HTTP](https://wiki.videolan.org/Documentation:Modules/http_intf/)：极简 command/val 语义

## 9. 已知限制

- HTTP 服务在 GUI 线程（见 §4）。
- 只有当前播放列表；曲库浏览/保存的播放列表/歌词面板尚未实现。
- 只监听本机，未做局域网+token。
- 仅 Windows 验证；源码本身跨平台。
