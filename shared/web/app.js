/* Strawberry Web — demo client.
   Talks to the plugin's HTTP API: GET /api/state, GET /api/queue,
   POST /api/player/*, and GET /api/events (SSE). */

(function () {
  'use strict';

  const $ = (id) => document.getElementById(id);

  // Neutral artwork used when the track has no playable current row / no cover.
  const COVER_PLACEHOLDER = 'data:image/svg+xml;charset=utf-8,' + encodeURIComponent(
    '<svg xmlns="http://www.w3.org/2000/svg" width="480" height="480" viewBox="0 0 480 480">' +
    '<defs><linearGradient id="g" x1="0" y1="0" x2="1" y2="1">' +
    '<stop offset="0" stop-color="#2a2230"/><stop offset="1" stop-color="#141019"/>' +
    '</linearGradient></defs>' +
    '<rect width="480" height="480" fill="url(#g)"/>' +
    '<circle cx="330" cy="150" r="150" fill="rgba(255,255,255,0.03)"/>' +
    '<g fill="none" stroke="rgba(255,255,255,0.22)" stroke-width="9" stroke-linecap="round">' +
    '<path d="M196 318V176l104-26v136"/>' +
    '<circle cx="176" cy="320" r="26" fill="rgba(255,255,255,0.22)" stroke="none"/>' +
    '<circle cx="280" cy="288" r="26" fill="rgba(255,255,255,0.22)" stroke="none"/></g></svg>');

  const ui = {
    status: $('status'),
    statusText: $('status-text'),
    cover: $('cover'),
    title: $('title'),
    artist: $('artist'),
    album: $('album'),
    progress: $('progress'),
    progressFill: $('progress-fill'),
    progressKnob: $('progress-knob'),
    timeCurrent: $('time-current'),
    timeTotal: $('time-total'),
    btnPlay: $('btn-play'),
    btnPrev: $('btn-prev'),
    btnNext: $('btn-next'),
    btnMute: $('btn-mute'),
    volume: $('volume'),
    volumeFill: $('volume-fill'),
    volumeKnob: $('volume-knob'),
    volumeValue: $('volume-value'),
    queue: $('queue'),
    queueCount: $('queue-count'),
    queueNow: $('queue-now'),
    queueEmpty: $('queue-empty'),
    toast: $('toast'),
  };

  const state = {
    playing: false,
    positionMs: 0,
    lengthMs: 0,
    volume: 62,
    muted: false,
    currentIndex: -1,
    trackId: '',
    queueTotal: 0,
    coverKey: '',
    // interpolation base
    basePosition: 0,
    baseTime: 0,
  };

  let queueSignature = '';
  let dragging = null; // 'seek' | 'volume'
  let dragRatio = 0;
  let covered = false;
  let online = false;
  let pollTimer = null;
  let toastTimer = null;

  /* ------------------------------------------------------------------ */
  /* helpers                                                             */
  /* ------------------------------------------------------------------ */

  function clamp(value, min, max) {
    return Math.min(max, Math.max(min, value));
  }

  function formatTime(ms) {
    if (!Number.isFinite(ms) || ms < 0) ms = 0;
    const total = Math.floor(ms / 1000);
    const m = Math.floor(total / 60);
    const s = total % 60;
    return m + ':' + String(s).padStart(2, '0');
  }

  function toast(message) {
    ui.toast.textContent = message;
    ui.toast.classList.add('show');
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => ui.toast.classList.remove('show'), 2200);
  }

  async function api(path, options) {
    const response = await fetch(path, Object.assign({
      cache: 'no-store',
      headers: { 'Content-Type': 'application/json' },
    }, options));
    if (!response.ok) {
      throw new Error('HTTP ' + response.status);
    }
    return response.json();
  }

  function command(path, body) {
    return api(path, { method: 'POST', body: JSON.stringify(body || {}) })
      .catch((error) => {
        toast('操作失败：' + error.message);
        throw error;
      });
  }

  /* ------------------------------------------------------------------ */
  /* rendering                                                           */
  /* ------------------------------------------------------------------ */

  function currentPosition() {
    if (!state.playing || dragging === 'seek') {
      return state.positionMs;
    }
    return state.basePosition + (performance.now() - state.baseTime);
  }

  function renderTransport() {
    document.body.classList.toggle('is-playing', state.playing);
    document.body.classList.toggle('is-paused', !state.playing);
    document.body.classList.toggle('is-muted', state.muted);

    ui.btnPlay.setAttribute('aria-label', state.playing ? '暂停' : '播放');

    const volume = state.muted ? 0 : state.volume;
    ui.volumeFill.style.width = volume + '%';
    ui.volumeKnob.style.left = volume + '%';
    ui.volumeValue.textContent = state.muted ? '静音' : String(state.volume);
    ui.volume.setAttribute('aria-valuenow', String(volume));
  }

  function renderProgress() {
    const length = state.lengthMs || 0;
    const position = clamp(currentPosition(), 0, length || 1);
    const ratio = length > 0 ? position / length : 0;
    const shown = dragging === 'seek' ? dragRatio : ratio;

    ui.progressFill.style.width = (shown * 100).toFixed(2) + '%';
    ui.progressKnob.style.left = (shown * 100).toFixed(2) + '%';
    ui.timeCurrent.textContent = formatTime(dragging === 'seek' ? dragRatio * length : position);
    ui.timeTotal.textContent = formatTime(length);
    ui.progress.setAttribute('aria-valuenow', String(Math.round(shown * 100)));
    ui.progress.setAttribute('aria-valuetext',
      formatTime(dragging === 'seek' ? dragRatio * length : position) + ' / ' + formatTime(length));
  }

  function renderTrack() {
    const track = state.track || {};
    ui.title.textContent = track.title || '未在播放';
    ui.artist.textContent = track.artist || '—';
    ui.album.textContent = track.album || '';

    document.title = track.title
      ? track.title + ' · ' + (track.artist || 'Strawberry Web')
      : 'Strawberry Web';

    const key = (track.id || '') + '|' + (track.index != null ? track.index : '');
    if (key !== state.coverKey) {
      state.coverKey = key;
      covered = false;
      ui.cover.classList.remove('is-fallback');
      ui.cover.src = track.index != null
        ? '/api/cover?index=' + encodeURIComponent(track.index) + '&size=480&v=' + encodeURIComponent(track.id || '')
        : COVER_PLACEHOLDER;
    }
  }

  function renderQueueMeta() {
    ui.queueCount.textContent = state.queueTotal ? '(' + state.queueTotal + ')' : '';
    ui.queueNow.textContent = (state.currentIndex >= 0 && state.queueTotal)
      ? (state.currentIndex + 1) + ' / ' + state.queueTotal
      : '';
  }

  function renderQueue(items) {
    const signature = items.map((item) => item.index + ':' + item.id).join(',');
    if (signature !== queueSignature) {
      queueSignature = signature;
      ui.queue.textContent = '';

      items.forEach((item) => {
        const li = document.createElement('li');
        const button = document.createElement('button');
        button.className = 'queue-item';
        button.type = 'button';
        button.dataset.index = String(item.index);

        const num = document.createElement('span');
        num.className = 'num';
        num.textContent = String(item.index + 1);

        const name = document.createElement('span');
        name.className = 'name';
        const title = document.createElement('span');
        title.className = 't';
        title.textContent = item.title || '未知曲目';
        const artist = document.createElement('span');
        artist.className = 'a';
        artist.textContent = item.artist || '';
        name.appendChild(title);
        name.appendChild(artist);

        const duration = document.createElement('span');
        duration.className = 'dur';
        duration.textContent = formatTime(item.length_ms || 0);

        button.appendChild(num);
        button.appendChild(name);
        button.appendChild(duration);
        button.addEventListener('click', () => {
          command('/api/queue/play', { index: item.index }).then((next) => {
            applyState(next, true);
            toast('已切到：' + (item.title || ''));
          }).catch(() => {});
        });

        li.appendChild(button);
        ui.queue.appendChild(li);
      });
    }

    ui.queueEmpty.hidden = items.length > 0;
    updateQueueCurrent();
  }

  function updateQueueCurrent() {
    let currentElement = null;
    ui.queue.querySelectorAll('.queue-item').forEach((element) => {
      const isCurrent = Number(element.dataset.index) === state.currentIndex;
      element.classList.toggle('current', isCurrent);
      if (isCurrent) currentElement = element;
    });

    if (currentElement && !queueUserScrolledRecently()) {
      ensureVisible(ui.queue, currentElement);
    }
  }

  // Scroll only the queue container, never the page (mobile layouts are taller
  // than the viewport, and scrollIntoView would jump the whole document).
  function ensureVisible(container, element) {
    const containerRect = container.getBoundingClientRect();
    const elementRect = element.getBoundingClientRect();
    if (elementRect.top < containerRect.top) {
      container.scrollTop -= (containerRect.top - elementRect.top);
    } else if (elementRect.bottom > containerRect.bottom) {
      container.scrollTop += (elementRect.bottom - containerRect.bottom);
    }
  }

  let lastUserScroll = 0;
  ui.queue.addEventListener('scroll', () => { lastUserScroll = Date.now(); }, { passive: true });
  function queueUserScrolledRecently() {
    return Date.now() - lastUserScroll < 4000;
  }

  /* ------------------------------------------------------------------ */
  /* state plumbing                                                      */
  /* ------------------------------------------------------------------ */

  function applyState(raw) {
    if (!raw || !raw.playback) return;

    const previousIndex = state.currentIndex;
    const previousTotal = state.queueTotal;

    const playback = raw.playback;
    state.playing = !!playback.playing;
    state.lengthMs = playback.length_ms || 0;
    state.volume = typeof playback.volume === 'number' ? playback.volume : state.volume;
    state.muted = !!playback.muted;
    state.currentIndex = playback.current_index != null ? playback.current_index : -1;
    state.track = raw.track || {};
    state.trackId = state.track.id || '';
    state.queueTotal = raw.queue ? raw.queue.count : 0;

    if (dragging !== 'seek') {
      state.positionMs = playback.position_ms || 0;
      state.basePosition = state.positionMs;
      state.baseTime = performance.now();
    }

    renderTrack();
    renderTransport();
    renderQueueMeta();
    renderProgress();

    if (state.currentIndex !== previousIndex) {
      updateQueueCurrent();
    }
    if (state.queueTotal !== previousTotal) {
      loadQueue();
    }
  }

  async function loadQueue() {
    try {
      const data = await api('/api/queue?offset=0&limit=500');
      state.queueTotal = data.total;
      renderQueueMeta();
      renderQueue(data.items || []);
    } catch (error) {
      console.warn('queue load failed', error);
    }
  }

  function setOnline(value, text) {
    if (online === value && ui.statusText.textContent === text) return;
    online = value;
    ui.status.classList.toggle('online', value);
    ui.status.classList.toggle('offline', !value);
    ui.statusText.textContent = text;
  }

  /* ------------------------------------------------------------------ */
  /* SSE + fallback polling                                              */
  /* ------------------------------------------------------------------ */

  let source = null;

  function stopPolling() {
    if (pollTimer) {
      clearInterval(pollTimer);
      pollTimer = null;
    }
  }

  function startPolling() {
    if (pollTimer) return;
    const tick = () => api('/api/state').then((data) => {
      applyState(data);
      setOnline(true, '已连接（轮询）');
    }).catch(() => setOnline(false, '已断开'));
    tick();
    pollTimer = setInterval(tick, 2000);
  }

  function connect() {
    if (source) source.close();

    source = new EventSource('/api/events');

    source.addEventListener('open', () => {
      setOnline(true, '已连接');
      stopPolling();
      loadQueue();
    });

    source.addEventListener('state', (event) => {
      try {
        applyState(JSON.parse(event.data));
        setOnline(true, '已连接');
      } catch (error) {
        console.warn('bad state payload', error);
      }
    });

    source.addEventListener('error', () => {
      setOnline(false, '重连中…');
      startPolling();
    });
  }

  /* ------------------------------------------------------------------ */
  /* interactions                                                        */
  /* ------------------------------------------------------------------ */

  function bindButton(element, path, body) {
    element.addEventListener('click', () => {
      command(path, body).then(applyState).catch(() => {});
    });
  }

  bindButton(ui.btnPlay, '/api/player/playpause');
  bindButton(ui.btnPrev, '/api/player/previous');
  bindButton(ui.btnNext, '/api/player/next');
  bindButton(ui.btnMute, '/api/player/mute', {});

  function ratioFromEvent(element, event) {
    const rect = element.getBoundingClientRect();
    return clamp((event.clientX - rect.left) / rect.width, 0, 1);
  }

  function beginDrag(kind, event) {
    dragging = kind;
    dragRatio = ratioFromEvent(kind === 'seek' ? ui.progress : ui.volume, event);
    (kind === 'seek' ? ui.progress : ui.volume).classList.add('dragging');
    event.preventDefault();
  }

  function moveDrag(event) {
    if (!dragging) return;
    dragRatio = ratioFromEvent(dragging === 'seek' ? ui.progress : ui.volume, event);
    if (dragging === 'seek') {
      renderProgress();
    } else {
      ui.volumeFill.style.width = (dragRatio * 100) + '%';
      ui.volumeKnob.style.left = (dragRatio * 100) + '%';
      ui.volumeValue.textContent = String(Math.round(dragRatio * 100));
    }
  }

  function endDrag() {
    if (!dragging) return;
    const kind = dragging;
    const element = kind === 'seek' ? ui.progress : ui.volume;
    dragging = null;
    element.classList.remove('dragging');

    if (kind === 'seek') {
      const target = Math.round(dragRatio * (state.lengthMs || 0));
      command('/api/player/seek', { position_ms: target }).then(applyState).catch(() => {});
    } else {
      command('/api/player/volume', { volume: Math.round(dragRatio * 100) }).then(applyState).catch(() => {});
    }
  }

  ui.progress.addEventListener('pointerdown', (event) => {
    beginDrag('seek', event);
    ui.progress.setPointerCapture(event.pointerId);
  });
  ui.volume.addEventListener('pointerdown', (event) => {
    beginDrag('volume', event);
    ui.volume.setPointerCapture(event.pointerId);
  });
  window.addEventListener('pointermove', moveDrag);
  window.addEventListener('pointerup', endDrag);
  window.addEventListener('pointercancel', endDrag);

  // Keyboard: space / arrows / n p m
  window.addEventListener('keydown', (event) => {
    const tag = (event.target.tagName || '').toLowerCase();
    if (tag === 'input' || tag === 'textarea') return;

    switch (event.key) {
      case ' ':
        event.preventDefault();
        command('/api/player/playpause').then(applyState).catch(() => {});
        break;
      case 'ArrowRight':
        event.preventDefault();
        command('/api/player/seek', { position_ms: Math.min(state.lengthMs, state.positionMs + 5000) })
          .then(applyState).catch(() => {});
        break;
      case 'ArrowLeft':
        event.preventDefault();
        command('/api/player/seek', { position_ms: Math.max(0, state.positionMs - 5000) })
          .then(applyState).catch(() => {});
        break;
      case 'ArrowUp':
        event.preventDefault();
        command('/api/player/volume', { volume: Math.min(100, state.volume + 5) }).then(applyState).catch(() => {});
        break;
      case 'ArrowDown':
        event.preventDefault();
        command('/api/player/volume', { volume: Math.max(0, state.volume - 5) }).then(applyState).catch(() => {});
        break;
      case 'n': case 'N':
        command('/api/player/next').then(applyState).catch(() => {});
        break;
      case 'p': case 'P':
        command('/api/player/previous').then(applyState).catch(() => {});
        break;
      case 'm': case 'M':
        command('/api/player/mute').then(applyState).catch(() => {});
        break;
      default:
        break;
    }
  });

  ui.cover.addEventListener('error', () => {
    if (covered) return;
    covered = true;
    ui.cover.classList.add('is-fallback');
    ui.cover.src = COVER_PLACEHOLDER;
    ui.cover.alt = '无封面';
  });

  /* ------------------------------------------------------------------ */
  /* boot                                                                */
  /* ------------------------------------------------------------------ */

  function tick() {
    if (!dragging) renderProgress();
    requestAnimationFrame(tick);
  }

  api('/api/capabilities').then((info) => {
    document.querySelector('.badge').textContent = info.demo ? 'DEMO' : 'LIVE';
    document.querySelector('.hint').textContent = info.demo
      ? '演示数据 · 模拟播放器'
      : '已连接真实播放器';
  }).catch(() => {});

  api('/api/state').then((data) => {
    applyState(data);
    loadQueue();
    connect();
  }).catch(() => {
    setOnline(false, '无法连接');
    connect();
  });

  requestAnimationFrame(tick);
})();
