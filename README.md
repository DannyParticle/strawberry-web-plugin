# Strawberry Web — 本地 Web 端遥控插件

给 [Strawberry Music Player](https://www.strawberrymusicplayer.org/) 的本地 Web 界面插件：
在播放器进程内起一个**只监听 `127.0.0.1:721`** 的 HTTP/SSE 服务，浏览器打开
<http://127.0.0.1:721> 即可看到实时播放状态、真实内嵌封面、播放队列，并直接控制播放器。

![播放器界面](docs/screenshot-demo.png)

> 非官方插件，与 Strawberry 上游作者无关。需要带**插件宿主 API v2** 的构建（见下）。

---

## 功能

- **正在播放**：内嵌封面、标题 / 艺术家 / 专辑、真实进度
- **传输控制**：播放暂停、上一首 / 下一首、拖动 seek、音量、静音
- **播放队列**：当前播放列表、当前项高亮 + 跳动指示、点击即播、自动滚动
- **封面**：从音频文件内嵌图片读取（ID3v2 APIC / FLAC PICTURE / Ogg Xiph / MP4 covr），
  同名 `cover.jpg` 等旁挂图兜底；服务端缩放并做 LRU 缓存
- **实时**：SSE 推送（约 4-5 次/秒，空转时不推）、断线自动重连、轮询兜底
- **界面**：深色单页、移动端单列、键盘快捷键（空格 / ←→ / ↑↓ / N / P / M）
- **开关与端口**：菜单栏「Web 控制」勾选启用/停用，设置里改端口并立即生效

---

## 要求

| 项 | 值 |
|---|---|
| 系统 | Windows x64（源码本身跨平台，仅 Windows 验证过） |
| 主程序 | Strawberry **带插件宿主 API v2** 的构建（`api_version() == 2`） |
| 运行时 | 与主程序同版本 Qt（当前 6.12.1）、同一 CRT |

主程序需要宿主侧补 v2 接口：做法见 [docs/HOST-API-V2.md](docs/HOST-API-V2.md)，
头文件见 [src/strawberryplugin.h](src/strawberryplugin.h)。

## 安装

从 [Releases](../../releases) 下载 `strawberry-web-plugin-<version>.zip`，解压后：

```powershell
# 关闭 Strawberry 后执行（不需要管理员）
copy .\strawberry-web.dll "$env:LOCALAPPDATA\Programs\Strawberry\plugins\"
```

或者直接使用包内的 `install.ps1 -Restart`。启动后菜单栏出现 **「Web 控制」**。

## 使用

```
☑ 启用本地 Web 控制
   在浏览器中打开
   复制访问地址
   设置…
   状态：运行中  http://127.0.0.1:721
```

![设置对话框](docs/settings.png)

- 设置存 `HKCU\Software\Strawberry\Strawberry\web\{enabled,port}`
- 关闭播放器**不会**关闭「启用」开关（下次启动仍按设置自启）
- 端口被占用时弹窗提示，可在设置里用「检测占用」换端口；**不会静默改端口**
- 默认端口 721（`0721` 的前导 0 会被浏览器规范化）

---

## 独立 demo（不需要播放器）

同一套 Web UI 与 HTTP 接口，后端换成模拟播放器：

```powershell
.\build.ps1 -DemoOnly
.\dist\run-demo.cmd          # http://127.0.0.1:721
```

`strawberry-web-demo.exe --port 1721 --open --web .\shared\web` 可以直接从磁盘加载界面，
改 CSS/JS 不用重编译。

---

## 从源码构建

依赖 MSYS2 UCRT64：`gcc`、`cmake`、`ninja`、`pkgconf`、`qt6-base`、`taglib`。

```powershell
.\build.ps1              # 插件 DLL + demo
.\install.ps1 -Restart   # 安装并重启播放器
```

手动构建：

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_PLUGIN=ON -DBUILD_DEMO=ON
cmake --build build
```

> 两个 Windows 坑已在 `build.ps1` 里处理：非 ASCII 路径要用 `subst` 映射成 ASCII 盘符；
> gcc 的临时目录必须指向 ASCII 路径。

## 目录结构

```text
shared/                插件与 demo 共用
  webserver.{h,cpp}    HTTP/1.1 + SSE（Qt6::Network，无第三方依赖）
  playerbackend.h      播放器后端抽象
  web/                 界面（原生 JS + CSS，编译进 qrc）
src/                   插件
  webplugin.{h,cpp}    入口：菜单、开关、生命周期
  hostplayer.{h,cpp}   宿主 API v2 → PlayerBackend
  coverreader.{h,cpp}  TagLib 读取内嵌封面
  websettingsdialog.*  端口 / 启用 / 状态对话框
demo/                  独立 demo（模拟播放器）
tools/                 coverprobe / settingspreview（开发辅助）
docs/                  API、设计说明、宿主接口、截图
```

## 接口

HTTP API 契约见 [docs/API.md](docs/API.md)：

| 方法 | 路径 |
|---|---|
| GET | `/api/state`、`/api/capabilities`、`/api/events`(SSE)、`/api/queue`、`/api/cover` |
| POST | `/api/player/{playpause,play,pause,stop,next,previous,seek,volume,mute}`、`/api/queue/play` |

## 隐私

纯本地：不联网、无遥测，只监听回环地址；只读取播放状态与媒体文件内嵌封面，
只写入两个注册表值。详见 [PRIVACY.md](PRIVACY.md)。
发布前可运行 `python scripts/privacy_scan.py` 自检。

## 已知限制

- HTTP 服务运行在 GUI 线程：本地单用户无感，超大队列请求会让界面短暂停顿
  （373 首 `/api/queue` 约 200 ms，含 curl 启动开销）
- 只有当前播放列表，暂无曲库浏览 / 保存的播放列表 / 歌词面板
- 只监听本机，未实现局域网/手机访问

## 许可

GPL-3.0-or-later，与 Strawberry 主程序一致。见 [LICENSE](LICENSE)。
