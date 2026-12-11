# HTTP API 契约（v1）

> demo 与插件共用这一份契约。所有 JSON 为 UTF-8；服务只监听 `127.0.0.1`，无鉴权、无 CORS。

- Base URL：`http://127.0.0.1:<port>`（默认 721）
- 响应头：`X-Content-Type-Options: nosniff`；API 一律 `Cache-Control: no-store`
- 错误体：`{"error":{"code":"<code>","message":"<说明>"}}`（`code` 为字符串或 HTTP 码）
- 所有 `POST` 都是**幂等**的：重复调用结果一致，不需要事务或 csrf token
- 写操作成功返回 **完整 state**（见 §3），前端不必再拉一次

---

## 1. 端点一览

| 方法 | 路径 | 说明 |
|---|---|---|
| GET | `/` | 单页界面 |
| GET | `/app.css` `/app.js` `/favicon.svg` | 静态资源 |
| GET | `/api/capabilities` | 能力与版本 |
| GET | `/api/state` | 当前完整状态 |
| GET | `/api/events` | **SSE** 状态推送 |
| GET | `/api/queue?offset=0&limit=200` | 当前播放队列（分页） |
| GET | `/api/cover?index=0&size=480` | 封面图（演示为 SVG，插件为内嵌图） |
| POST | `/api/player/playpause` | 播放 / 暂停切换 |
| POST | `/api/player/play` | 播放 |
| POST | `/api/player/pause` | 暂停 |
| POST | `/api/player/stop` | 停止 |
| POST | `/api/player/next` | 下一首 |
| POST | `/api/player/previous` | 上一首 |
| POST | `/api/player/seek` | `{"position_ms": 12345}` |
| POST | `/api/player/volume` | `{"volume": 0-100}` |
| POST | `/api/player/mute` | `{"muted": true}`；省略时切换 |
| POST | `/api/queue/play` | `{"index": 3}` 从队列点播 |

未匹配 → `404`；方法不对 → `404`（本服务不区分 405，保持简单）。

---

## 2. `/api/capabilities`

前端据此隐藏不可用功能（例如没接宿主时禁用传输按钮）。

```json
{
  "name": "strawberry-web",
  "version": "0.1.0",
  "demo": true,
  "host_api": 0,
  "port": 721,
  "features": {
    "queue": true, "seek": true, "volume": true, "cover": true,
    "playlists": false, "library": false, "lyrics": false
  }
}
```

| 字段 | 说明 |
|---|---|
| `demo` | `true` = 模拟后端；`false` = 已接真实播放器 |
| `host_api` | 宿主 API 版本（0 = 无宿主，2 = v2） |
| `features.*` | 二阶段功能位；前端缺省按 `false` 处理 |

---

## 3. `/api/state`

```json
{
  "server": {"name":"strawberry-web","version":"0.1.0","demo":true,"port":721,"clients":1},
  "playback": {
    "playing": true,
    "position_ms": 42000,
    "length_ms": 247902,
    "volume": 62,
    "muted": false,
    "current_index": 0
  },
  "track": {
    "index": 0, "id": "m1", "file_path": "",
    "title": "stranger_think", "artist": "C418", "album": "2 years of failure"
  },
  "queue": {"count": 6, "current": 0},
  "ts_ms": 1796965739456
}
```

- `ts_ms` 仅出现在对外响应里；**SSE 去重比较时不包含它**，避免空闲时反复推送。
- `track` 为空对象表示没有曲目；`current_index = -1`。
- `length_ms = 0` 表示时长未知（流媒体）。

---

## 4. `/api/events`（SSE）

```
HTTP/1.1 200 OK
Content-Type: text/event-stream; charset=utf-8
Cache-Control: no-store
Connection: keep-alive
```

连接后立即收到一次：

```
retry: 2000

event: state
data: {…完整 state…}

```

- 状态变化时推 `event: state`（播放中约 4-5 次/秒；暂停时只在真正变化时推）
- 无变化时每 15 秒推一行注释心跳：`: ping`
- 返回 `retry: 2000`，浏览器断线后 2 秒重连
- 前端断线时回退 `GET /api/state` 每 2 秒轮询，重连成功后停止

---

## 5. `/api/queue`

```json
{
  "total": 6,
  "current": 0,
  "offset": 0,
  "items": [
    {"index":0,"title":"stranger_think","artist":"C418","album":"2 years of failure","length_ms":247902,"id":"m1"}
  ]
}
```

- `limit` 上限 500（服务端截断）
- 队列很大时前端按需翻页，不要一次拉全量

---

## 6. `/api/cover`

- 参数：`index`（省略 = 当前曲目）、`size`（96–1024，默认 480）
- demo：`image/svg+xml`，按曲目生成
- 插件：从音频文件内嵌图解码 → 缩放的 **JPEG/PNG**，带 `ETag` 与 `Cache-Control: public, max-age=86400`
- 没有封面 → `404`（前端显示占位，不重试）

---

## 7. 并发与安全约定

- 同时最多 32 个连接；超过直接断开
- 请求头上限 32 KB，请求体上限 64 KB
- 静态资源 `Connection: close`，SSE 长连接；避免浏览器同源 6 连接被耗尽
- 不做文件系统浏览、不接受任意路径参数（封面只接受队列内索引）
- 响应头带 `Content-Security-Policy: default-src 'self'`（静态页）
- 局域网模式（后续）：必须带 `X-Token`，否则只读

---

## 8. 版本策略

- 路径前缀固定 `/api/`，字段**只增不删**；删除或改语义时升 `/api/v2/`
- 前端以 `capabilities` 判断功能，不靠版本号硬编码
