// Both ends of the sound: as a worker it renders the samples, as an audio worklet it mixes them. See src/web/lyd.cpp.
function load(bytes) {
  // the module needs next to nothing from outside; whatever it asks for gets an empty answer
  const m = new WebAssembly.Module(bytes), env = {};
  for (const i of WebAssembly.Module.imports(m)) (env[i.module] ||= {})[i.name] = () => 0;
  const e = new WebAssembly.Instance(m, env).exports;
  if (e._initialize) e._initialize();
  return e;
}
if (typeof AudioWorkletProcessor === 'undefined') {
  onmessage = (msg) => {
    const e = load(msg.data.bytes), to = msg.ports[0], jobs = e.lyd_jobs();
    for (let j = 0; j < jobs; j++) {
      const n = e.lyd_job(j);
      if (!n) continue;
      const d = new Int16Array(e.memory.buffer, e.lyd_job_data(), n).slice();
      to.postMessage({ j, d, rate: e.lyd_job_rate(), loop: e.lyd_job_loop() }, [d.buffer]);
    }
    close();
  };
} else {
  registerProcessor('lyd', class extends AudioWorkletProcessor {
    constructor(o) {
      super();
      const e = this.e = load(o.processorOptions.bytes);
      e.lyd_init(o.processorOptions.seed);
      this.tonic = 0; this.fresh = [];
      this.port.onmessage = (m) => {
        if (m.data.samples) { m.data.samples.onmessage = (s) => this.sample(s.data); return; }
        const d = new Uint8Array(m.data), p = e.lyd_inbox(d.length);
        new Uint8Array(e.memory.buffer).set(d, p);
        const t = e.lyd_frame();
        if (t !== this.tonic) { this.tonic = t; this.port.postMessage({ tonic: t }); }
      };
    }
    sample(s) {
      const p = this.e.lyd_sample(s.j, s.d.length);
      new Int16Array(this.e.memory.buffer).set(s.d, p >> 1);
      this.e.lyd_ready(s.j, s.rate, s.loop);
      this.port.postMessage({ ready: s.j });
    }
    process(_, out) {
      const o = out[0], n = o[0].length;
      if (n !== 128) return true;
      const p = this.e.lyd_render() >> 2, f = new Float32Array(this.e.memory.buffer, p * 4, 256);
      o[0].set(f.subarray(0, 128)); if (o[1]) o[1].set(f.subarray(128, 256));
      return true;
    }
  });
}
