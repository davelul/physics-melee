// Network of the browser version: WebRTC data channels straight between the players' browsers, set up with PeerJS.
// Its public broker only introduces them to each other; the game itself never passes through it.
// Used by src/net/net_web.cpp, which does framing, pings and time-outs.
Module['RSNett'] = (function () {
  const PREFIX = 'roedsnitt1-', LETTERS = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789';
  const CONNECT = 0, DISCONNECT = 1, PACKET = 2, FAST = 50;       // FAST: number of the unreliable channel
  const LOCAL = globalThis.location && /^(localhost|127\.0\.0\.1)$/.test(location.hostname);
  const test = LOCAL && new URLSearchParams(location.search).get('megler');         // tests run a broker of their own: host:port
  const OPTIONS = test ? { host: test.split(':')[0], port: +test.split(':')[1], path: '/', secure: false, config: { iceServers: [] } } : {};
  const nets = {}; let nextId = 1;
  const random = (n) => Array.from(crypto.getRandomValues(new Uint8Array(n)), (b) => LETTERS[b % 32]).join('');

  function emit(net, kind, k, channel, bytes) {
    if (net.closed) return;
    const n = bytes ? bytes.length : 0;
    if (n) HEAPU8.set(bytes, Module['_rs_nett_buffer'](n)); else Module['_rs_nett_buffer'](0);
    Module['_rs_nett_event'](net.id, kind, k, channel, n);
  }
  // ---- the broker
  function broker(net) {
    if (net.closed) return;
    const pj = net.pj = net.host ? new Peer(PREFIX + net.code, OPTIONS) : new Peer(OPTIONS), mine = () => !net.closed && net.pj === pj;
    const again = () => {
      if (!mine()) return;
      net.open = false; net.pj = null; pj.destroy();
      if (net.host) { if (net.tries) net.problem = 'megler'; setTimeout(broker, Math.min(15000, 500 * 2 ** net.tries++), net); }
      else if (net.tries++ < 3) setTimeout(broker, 700, net);
      else { net.problem = 'megler'; emit(net, DISCONNECT, 0, 0); }
    };
    pj.on('open', () => {
      if (!mine()) return;
      net.open = net.wasOpen = true; net.tries = 0; net.problem = '';
      if (!net.host && !net.peers[0]) peer(net, 0, pj.connect(PREFIX + net.code, { reliable: true, serialization: 'raw' }));
    });
    pj.on('connection', (conn) => {
      let k = 0; while (k < net.max && net.peers[k]) k++;
      if (!mine() || !net.host || k >= net.max) conn.close(); else peer(net, k, conn);
    });
    // Players who are connected stay connected when the broker goes away; only newcomers need it.
    pj.on('disconnected', () => { net.open = false; if (mine() && net.host) setTimeout(() => { if (mine() && pj.disconnected && !pj.destroyed) pj.reconnect(); }, Math.min(15000, 1000 * 2 ** net.tries++)); });
    pj.on('error', (e) => {
      if (!mine()) return;
      if (e.type === 'unavailable-id' && !net.wasOpen) net.code = random(5);
      if (e.type === 'peer-unavailable') { if (!net.host && net.peers[0] && !net.peers[0].up) { net.problem = 'tomt'; drop(net, 0); } return; }
      if (net.peers.some((p) => p && p.up)) { if (pj.destroyed && net.host) { net.pj = null; setTimeout(broker, 3000, net); } return; }
      if (e.type !== 'webrtc') again();
    });
  }
  // ---- one connection
  function peer(net, k, conn) {
    const p = net.peers[k] = { k, conn, up: false, fast: null };
    conn.on('open', () => {
      if (net.peers[k] !== p) return;
      // The library's channel is reliable. Both ends add the same unreliable one next to it, without negotiation.
      const f = p.fast = conn.peerConnection.createDataChannel('rask', { negotiated: true, id: FAST, ordered: false, maxRetransmits: 0 });
      f.binaryType = 'arraybuffer';
      f.onmessage = (e) => got(1, e.data);
      f.onopen = () => {
        if (p.up || net.peers[k] !== p) return;
        p.up = true; clearTimeout(p.late); emit(net, CONNECT, k, 0);
        for (const d of p.early.splice(0)) emit(net, PACKET, k, 0, d);
        if (!net.host) setTimeout(() => { if (net.pj && !net.closed) net.pj.disconnect(); }, 8000);     // the broker is done
      };
    });
    p.early = [];
    const got = (channel, d) => {
      if (net.peers[k] !== p || !(d instanceof ArrayBuffer)) return;
      const b = new Uint8Array(d);
      if (p.up) emit(net, PACKET, k, channel, b); else if (channel === 0 && p.early.length < 64) p.early.push(b);
    };
    conn.on('data', (d) => got(0, d));
    conn.on('close', () => drop(net, k, p));
    conn.on('error', () => { if (!p.up) net.problem = net.problem || 'vei'; drop(net, k, p); });
    p.late = setTimeout(() => { if (!p.up) { net.problem = net.problem || 'vei'; drop(net, k, p); } }, 25000);
  }
  function drop(net, k, only) {
    const p = net.peers[k];
    if (!p || (only && p !== only)) return;
    net.peers[k] = null; clearTimeout(p.late); p.conn.close();
    if (p.up || !net.host) emit(net, DISCONNECT, k, 0);
  }

  return {
    open(host, code, max) {
      const id = nextId++;
      const net = nets[id] = { id, host, code: host ? random(5) : code, max, peers: [], pj: null, open: false, wasOpen: false, closed: false, tries: 0, problem: '' };
      setTimeout(broker, 0, net);
      return id;
    },
    send(id, k, ch, ptr, n) {
      const p = nets[id] && nets[id].peers[k];
      if (!p || !p.up) return 0;
      const c = ch ? p.fast : p.conn.dataChannel;
      if (!c || c.readyState !== 'open' || (ch === 1 && c.bufferedAmount > 48 << 10)) return 0;      // late is worse than lost
      const d = HEAPU8.slice(ptr, ptr + n);
      try { if (ch) c.send(d); else p.conn.send(d.buffer); } catch (e) { return 0; }
      return 1;
    },
    hangup(id, k, slowly) {
      const net = nets[id], p = net && net.peers[k];
      if (!p) return;
      net.peers[k] = null; clearTimeout(p.late);
      if (slowly) setTimeout(() => p.conn.close(), 400); else p.conn.close();       // let the farewell get out first
    },
    close(id) {
      const net = nets[id]; if (!net) return;
      net.closed = true; delete nets[id];
      for (const p of net.peers) if (p) clearTimeout(p.late);
      if (net.pj) { net.pj.disconnect(); setTimeout(() => net.pj.destroy(), 400); }
    },
    code: (id) => (nets[id] ? nets[id].code : ''),
    isOpen: (id) => !!(nets[id] && (nets[id].open || (nets[id].wasOpen && nets[id].tries < 3))),
    problem: (id) => (nets[id] ? nets[id].problem : ''),
    stats: (id) => { const n = nets[id]; return n ? n.peers.map((p) => p && [p.up, p.conn.peerConnection && p.conn.peerConnection.connectionState, p.fast && p.fast.bufferedAmount]) : null; },
  };
})();
