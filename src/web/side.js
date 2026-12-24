// The page around the game: mouse capture, canvas size, storage, invitation links. Used by src/web/web.cpp.
Module['RSSide'] = (function () {
  const canvas = () => Module['canvas'];
  let want = false, dx = 0, dy = 0, raw = true, asked = 0;
  const locked = () => document.pointerLockElement === canvas();
  function grab() {
    if (!want || locked() || performance.now() - asked < 100) return;
    asked = performance.now();
    let p;
    try { p = raw ? canvas().requestPointerLock({ unadjustedMovement: true }) : canvas().requestPointerLock(); } catch (e) { raw = false; }
    // No raw mouse on this system: ask again the plain way. Too soon after Esc: the next click tries again.
    if (p && p.catch) p.catch((e) => { if (raw && e.name === 'NotSupportedError') { raw = false; asked = 0; grab(); } });
  }
  function hint() { const h = document.getElementById('grip'); if (h) h.hidden = !want || locked() || document.hidden; }
  const key = (f) => 'roedsnitt:' + f.replace(/^.*\//, '');
  const side = {
    playing: false, clicks: 0, start: ['', '', ''],
    init() {
      addEventListener('mousemove', (e) => { if (locked()) { dx += e.movementX; dy += e.movementY; } });
      for (const t of ['mousedown', 'mouseup', 'keyup']) addEventListener(t, (e) => { if (e.code !== 'Escape') grab(); });
      document.addEventListener('pointerlockchange', () => { dx = dy = 0; hint(); });
      // Keys the browser would react to in the middle of a fight. Ctrl+W cannot be stopped, so Ctrl does nothing in this version.
      addEventListener('keydown', (e) => {
        if (e.target instanceof HTMLInputElement) return;
        if (e.altKey || e.key === 'Alt' || ((e.ctrlKey || e.metaKey) && 'sdfgeqpurh'.includes(e.key.toLowerCase())) || ["'", '/', ' ', 'F1', 'F3'].includes(e.key)) e.preventDefault();
      }, true);
      addEventListener('paste', (e) => { if (!(e.target instanceof HTMLInputElement)) side.start[2] = e.clipboardData.getData('text').trim().replace(/^.*#rom=/, '').slice(0, 60); });
      addEventListener('contextmenu', (e) => e.preventDefault());
      canvas().addEventListener('mousedown', (e) => { if (e.button === 0) side.clicks++; });
      canvas().addEventListener('wheel', (e) => e.preventDefault(), { passive: false });
      addEventListener('beforeunload', (e) => { if (side.playing) { e.preventDefault(); e.returnValue = ''; } });
      addEventListener('pagehide', () => Module['_rs_leave']());
      // No frames are drawn in a tab nobody sees, but friends in the room still need the host to keep time.
      // Timers in a worker keep running then.
      const w = new Worker(URL.createObjectURL(new Blob(['setInterval(()=>postMessage(0),16)'], { type: 'text/javascript' })));
      w.onmessage = () => { if (document.hidden) Module['_rs_hidden_frame'](); };
      document.addEventListener('visibilitychange', hint);
    },
    size() {     // canvas pixels: the page in device pixels, never below what the menus need, never above 1440p
      let w = Math.max(1, innerWidth), h = Math.max(1, innerHeight), k = devicePixelRatio || 1;
      k = Math.min(k, Math.sqrt(2560 * 1440 / (w * h)));
      k = Math.max(k, 960 / w, 540 / h);
      return [Math.round(w * k), Math.round(h * k)];
    },
    want(on) { want = on; if (on) grab(); else if (locked()) document.exitPointerLock(); hint(); },       // the click that led here often still counts
    has: locked,
    take(axis) { const v = axis ? dy : dx; if (axis) dy = 0; else dx = 0; return v; },
    restore(f) { try { const s = localStorage.getItem(key(f)); if (s !== null) FS.writeFile(f, s); } catch (e) { } },
    store(f) { try { localStorage.setItem(key(f), FS.readFile(f, { encoding: 'utf8' })); } catch (e) { } },
    fullscreen(on) {
      if (on === !!document.fullscreenElement) return;
      if (!on) document.exitFullscreen();
      else document.documentElement.requestFullscreen({ navigationUI: 'hide' }).then(() => { if (navigator.keyboard && navigator.keyboard.lock) navigator.keyboard.lock(['Escape']).catch(() => {}); }, () => {});
    },
    copyLink(room) {
      const u = location.origin + location.pathname + location.search + '#rom=' + room;
      const done = () => side.note('Lenken er kopiert. Send den til vennene dine.');
      const ask = () => prompt('Kopier lenken og send den til vennene dine:', u);
      if (navigator.clipboard) navigator.clipboard.writeText(u).then(done, ask); else ask();
    },
    note(text) {
      const n = document.getElementById('lapp'); if (!n) return;
      n.textContent = text; n.hidden = false; clearTimeout(side.t); side.t = setTimeout(() => { n.hidden = true; }, 3500);
    },
    takeStart(k) { const s = side.start[k]; side.start[k] = ''; return s; },
  };
  // ---- sound: the page only passes messages between the game, the worker that renders and the worklet that mixes
  let node = null, tonic = 0, ready = [];
  side.sound = async (seed) => {
    const v = Module['version'] || '';
    try {
      const ctx = side.audio || (side.audio = new AudioContext({ sampleRate: 48000, latencyHint: 'interactive' }));
      const [, bytes] = await Promise.all([ctx.audioWorklet.addModule('lyd.js' + v), fetch('lyd.wasm' + v).then((r) => r.arrayBuffer())]);
      node = new AudioWorkletNode(ctx, 'lyd', { numberOfInputs: 0, outputChannelCount: [2], processorOptions: { bytes, seed } });
      node.port.onmessage = (m) => { if ('ready' in m.data) ready.push(m.data.ready); else tonic = m.data.tonic; };
      node.connect(ctx.destination);
      const pipe = new MessageChannel();
      node.port.postMessage({ samples: pipe.port1 }, [pipe.port1]);
      new Worker('lyd.js' + v).postMessage({ bytes }, [pipe.port2]);
      for (const t of ['mousedown', 'keydown']) addEventListener(t, () => { if (ctx.state === 'suspended') ctx.resume(); });
    } catch (e) { console.warn('Uten lyd:', e); }
  };
  side.soundReady = (p, cap) => { const l = ready.splice(0, cap); HEAP32.set(l, p >> 2); return l.length; };
  side.soundFrame = (p, n) => { if (node) { const d = HEAPU8.slice(p, p + n); node.port.postMessage(d.buffer, [d.buffer]); } return tonic; };
  return side;
})();
