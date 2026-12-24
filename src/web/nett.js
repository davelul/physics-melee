// Network of the browser version: WebRTC data channels straight between the players' browsers.
// A public PeerJS broker only introduces them to each other (its plain JSON protocol, no library needed); the game
// itself never passes through it. Used by src/net/net_web.cpp, which does framing, pings and time-outs.
Module['RSNett'] = (function () {
  const LOCAL = /^(localhost|127\.0\.0\.1)$/.test(globalThis.location ? location.hostname : '');
  const q = new URLSearchParams(globalThis.location ? location.search : '');
  const BROKER = (LOCAL && q.get('megler')) || 'wss://0.peerjs.com/peerjs';       // tests run their own broker
  const ICE = LOCAL && q.get('megler') ? [] : [
    { urls: ['stun:stun.l.google.com:19302', 'stun:stun.cloudflare.com:3478'] },
    { urls: ['turn:eu-0.turn.peerjs.com:3478', 'turn:us-0.turn.peerjs.com:3478'], username: 'peerjs', credential: 'peerjsp' }];
  const PREFIX = 'roedsnitt1-', LETTERS = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789';
  const CONNECT = 0, DISCONNECT = 1, PACKET = 2;
  const nets = {}; let nextId = 1;
  const random = (n) => Array.from(crypto.getRandomValues(new Uint8Array(n)), (b) => LETTERS[b % 32]).join('');

  function emit(net, kind, peer, channel, bytes) {
    if (net.closed) return;
    let p = 0, n = 0;
    if (bytes) { n = bytes.length; p = Module['_rs_nett_buffer'](n); HEAPU8.set(bytes, p); }
    Module['_rs_nett_event'](net.id, kind, peer, channel, n);
  }
  function say(net, type, dst, payload) {
    if (net.ws && net.ws.readyState === 1) net.ws.send(JSON.stringify({ type, dst, payload }));
  }
  // ---- the broker
  function broker(net) {
    if (net.closed || net.ws) return;
    const ws = net.ws = new WebSocket(BROKER + '?key=peerjs&id=' + net.name + '&token=' + net.token + '&version=1.5.5');
    let opened = false;
    const beat = setInterval(() => { if (ws.readyState === 1) ws.send('{"type":"HEARTBEAT"}'); }, 5000);
    ws.onmessage = (e) => {
      let m; try { m = JSON.parse(e.data); } catch (x) { return; }
      if (!m || typeof m !== 'object') return;
      if (m.type === 'OPEN') { opened = true; net.open = true; net.tries = 0; net.problem = ''; if (!net.host) call(net); }
      else if (m.type === 'ID-TAKEN' && net.host && !net.wasOpen) { net.code = random(5); net.name = PREFIX + net.code; }
      else if (m.type === 'OFFER' && net.host) answer(net, m.src, m.payload);
      else if (m.type === 'ANSWER' || m.type === 'CANDIDATE') {
        const p = net.peers.find((p) => p && p.remote === m.src);
        if (p) signal(net, p, m.type, m.payload);
      } else if (m.type === 'EXPIRE' && !net.host && net.peers[0] && !net.peers[0].up) { net.problem = 'tomt'; drop(net, 0); }
      if (opened) net.wasOpen = true;
    };
    ws.onclose = () => {
      clearInterval(beat);
      if (net.ws === ws) net.ws = null;
      net.open = false;
      if (net.closed) return;
      if (net.host) { if (net.tries) net.problem = 'megler'; setTimeout(() => broker(net), Math.min(15000, 500 * 2 ** net.tries++)); }
      else if (!net.peers[0]) { if (net.tries++ < 3) setTimeout(() => broker(net), 700); else { net.problem = 'megler'; emit(net, DISCONNECT, 0, 0); } }
    };
  }
  // ---- one connection
  function peer(net, k, remote) {
    const pc = new RTCPeerConnection({ iceServers: ICE });
    const p = net.peers[k] = { k, remote, pc, up: false, early: [], ch: [] };
    // both ends declare the same two channels, so there is nothing to negotiate
    p.ch[0] = pc.createDataChannel('sikker', { negotiated: true, id: 0, ordered: true });
    p.ch[1] = pc.createDataChannel('rask', { negotiated: true, id: 1, ordered: false, maxRetransmits: 0 });
    p.ch.forEach((c, n) => {
      c.binaryType = 'arraybuffer';
      c.onopen = () => {
        if (p.up || net.peers[k] !== p || p.ch[0].readyState !== 'open' || p.ch[1].readyState !== 'open') return;
        p.up = true; clearTimeout(p.late); emit(net, CONNECT, k, 0);
        if (!net.host) setTimeout(() => { if (net.ws) { const w = net.ws; net.ws = null; w.close(); } }, 8000);   // the broker is done
      };
      c.onmessage = (e) => { if (net.peers[k] === p && e.data instanceof ArrayBuffer) emit(net, PACKET, k, n, new Uint8Array(e.data)); };
      c.onclose = () => drop(net, k, p);
    });
    pc.onicecandidate = (e) => { if (e.candidate) say(net, 'CANDIDATE', remote, { candidate: e.candidate.toJSON() }); };
    pc.onconnectionstatechange = () => { if (pc.connectionState === 'failed') { if (!p.up) net.problem = 'vei'; drop(net, k, p); } };
    p.late = setTimeout(() => { if (!p.up) { net.problem = net.problem || 'vei'; drop(net, k, p); } }, 25000);
    return p;
  }
  function drop(net, k, only) {
    const p = net.peers[k];
    if (!p || (only && p !== only)) return;
    net.peers[k] = null; clearTimeout(p.late); p.pc.close();
    if (p.up || !net.host) emit(net, DISCONNECT, k, 0);
  }
  async function signal(net, p, type, d) {
    try {
      if (type === 'CANDIDATE') {
        if (!d || !d.candidate) return;
        if (p.pc.remoteDescription) await p.pc.addIceCandidate(d.candidate); else if (p.early.length < 64) p.early.push(d.candidate);
      } else {
        await p.pc.setRemoteDescription({ type: type.toLowerCase(), sdp: String(d && d.sdp) });
        for (const c of p.early.splice(0)) await p.pc.addIceCandidate(c);
      }
    } catch (e) { console.warn('RSNett', type, e.message); }
  }
  async function call(net) {          // client: ring the host
    if (net.peers[0]) return;
    const dst = PREFIX + net.code, p = peer(net, 0, dst);
    await p.pc.setLocalDescription(await p.pc.createOffer());
    say(net, 'OFFER', dst, { sdp: p.pc.localDescription.sdp });
  }
  async function answer(net, src, d) {     // host: somebody rings
    if (typeof src !== 'string' || net.peers.some((p) => p && p.remote === src)) return;
    let k = 0; while (k < net.max && net.peers[k]) k++;
    if (k >= net.max) return;
    const p = peer(net, k, src);
    await signal(net, p, 'OFFER', d);
    try { await p.pc.setLocalDescription(await p.pc.createAnswer()); say(net, 'ANSWER', src, { sdp: p.pc.localDescription.sdp }); }
    catch (e) { drop(net, k, p); }
  }
  function end(p) { clearTimeout(p.late); setTimeout(() => p.pc.close(), 400); }       // let the farewell get out first

  return {
    open(host, code, max) {
      const id = nextId++, c = host ? random(5) : code;
      const net = nets[id] = { id, host, code: c, max, name: host ? PREFIX + c : 'roedsnitt-gjest-' + random(12), token: random(12), peers: [], ws: null, open: false, wasOpen: false, closed: false, tries: 0, problem: '' };
      setTimeout(() => broker(net), 0);
      return id;
    },
    send(id, k, ch, ptr, n) {
      const p = nets[id] && nets[id].peers[k];
      if (!p || !p.up) return 0;
      const c = p.ch[ch];
      if (c.readyState !== 'open' || (ch === 1 && c.bufferedAmount > 48 << 10)) return 0;      // late is worse than lost
      try { c.send(HEAPU8.slice(ptr, ptr + n)); } catch (e) { return 0; }
      return 1;
    },
    hangup(id, k, slowly) {
      const net = nets[id], p = net && net.peers[k];
      if (!p) return;
      net.peers[k] = null;
      if (slowly) end(p); else { clearTimeout(p.late); p.pc.close(); }
    },
    close(id) {
      const net = nets[id]; if (!net) return;
      net.closed = true; delete nets[id];
      for (const p of net.peers) if (p) end(p);
      if (net.ws) net.ws.close();
    },
    code: (id) => (nets[id] ? nets[id].code : ''),
    isOpen: (id) => !!(nets[id] && nets[id].open),
    problem: (id) => (nets[id] ? nets[id].problem : ''),
    stats: (id) => { const n = nets[id]; return n ? n.peers.map((p) => p && [p.up, p.pc.connectionState, p.ch[1].bufferedAmount]) : null; },
  };
})();
