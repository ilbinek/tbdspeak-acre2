/*
 * TBDSpeak, as far as the plugin can tell: runs main.wasm and audio.wasm in Node with
 * the calls and events of the plugin API 0.9. The clock is the caller's.
 */

import fs from 'node:fs';
import path from 'node:path';

const encoder = new TextEncoder();
const decoder = new TextDecoder();

export const Event = {
  start: 1, stop: 2, timer: 3, netOpen: 4, netMessage: 5, netClosed: 6, server: 7, people: 8, talking: 9,
  settings: 10, peer: 11, peerEvent: 12, uiAction: 13, shown: 14, language: 15, listen: 19, microphone: 22,
};
export const FRAME = 960;

const bytes = (v) => (typeof v === 'string' ? encoder.encode(v) : v);

function numbers(...parts) {
  const out = [];
  for (const [kind, value] of parts) {
    const b = Buffer.alloc(kind === 'u64' ? 8 : 4);
    if (kind === 'u64') b.writeBigUInt64LE(BigInt(value)); else b.writeUInt32LE(value >>> 0);
    out.push(b);
  }
  return Buffer.concat(out);
}

export class Host {
  constructor(folder, { onPeers = () => {}, onSend = () => {}, onMic = () => {}, onChannel = () => {}, onLog = () => {}, store = new Map() } = {}) {
    Object.assign(this, { folder, onPeers, onSend, onMic, onChannel, onLog, store });
    this.now = 1_000_000_000n;
    this.timers = new Map();
    this.plan = null;       // as voice_set gave it
    this.taken = false;
    this.params = null;     // as audio_params gave them
    this.state = '';
    this.sounds = new Map();
    this.playing = new Map();
    this.lastSound = 0;
    this.ui = {};
    this.closed = [];
    this.voiceBusy = false;
    this.calls = {};
    this.main = this.instantiate(new WebAssembly.Module(fs.readFileSync(path.join(folder, 'main.wasm'))));
    this.main._initialize();
  }

  memory() { return Buffer.from(this.main.memory.buffer); }

  read(p, n) {
    const m = this.memory();
    if ((p >>> 0) + (n >>> 0) > m.length) throw new Error('the plugin gave memory it does not have');
    return Buffer.from(m.subarray(p >>> 0, (p >>> 0) + (n >>> 0)));
  }

  give(value, p, n) {
    if (value === undefined) return -1;
    const b = bytes(value);
    if (b.length <= n) this.memory().set(b, p);
    return b.length;
  }

  instantiate(module) {
    const t = (p, n) => decoder.decode(this.read(p, n));
    const tbd = {
      yield: () => {},
      log: (level, p, n) => this.onLog(level, t(p, n)),
      now: () => this.now,
      timer_set: (id, ms) => { this.timers.set(id, { every: BigInt(ms) * 1_000_000n, next: this.now + BigInt(ms) * 1_000_000n }); return 0; },
      store_get: (k, kn, p, n) => this.give(this.store.get(t(k, kn)), p, n),
      store_set: (k, kn, p, n) => { this.store.set(t(k, kn), this.read(p, n)); return 0; },
      file_get: (k, kn, p, n) => {
        const file = path.join(this.folder, t(k, kn));
        return this.give(fs.existsSync(file) ? fs.readFileSync(file) : undefined, p, n);
      },
      net_send: (conn, kind, p, n) => { this.onSend(conn, this.read(p, n)); return 0; },
      net_close: (conn) => { this.closed.push(conn); return 0; },
      voice_take: () => { if (this.voiceBusy) return -5; this.taken = true; return 0; },
      voice_release: () => { this.taken = false; this.plan = null; return 0; },
      voice_set: (p, n) => { this.plan = parsePlan(this.read(p, n)); return 0; },
      mic_set: (gates) => { this.onMic((gates & 1) !== 0, (gates & 2) !== 0); return 0; },
      self_channel: (id, p, n) => { this.onChannel(Number(id), t(p, n)); return 0; },
      peers_state: (p, n) => { this.state = t(p, n); return n > 4096 ? -2 : 0; },
      peers_event: (to, p, n) => { this.onPeers(this.read(p, n)); return n > 4096 ? -2 : 0; },
      sound_load: (k, kn, p, n) => { this.sounds.set(t(k, kn), parseWave(this.read(p, n))); return 0; },
      sound_play: (p, n) => {
        const s = JSON.parse(t(p, n));
        if (!this.sounds.has(s.file)) return -3;
        this.playing.set(++this.lastSound, { samples: this.sounds.get(s.file), at: 0, ...place(s) });
        return this.lastSound;
      },
      sound_move: (id, p, n) => { if (this.playing.has(id)) Object.assign(this.playing.get(id), place(JSON.parse(t(p, n)))); return 0; },
      sound_stop: (id) => { this.playing.delete(id); return 0; },
      audio_params: (p, n) => { this.params = this.read(p, n); return 0; },
      ui_set: (surface, p, n) => { this.ui[surface] = JSON.parse(t(p, n)); return 0; },
    };
    for (const name of Object.keys(tbd)) {
      const call = tbd[name];
      tbd[name] = (...a) => { this.calls[name] = (this.calls[name] ?? 0) + 1; return call(...a); };
    }
    const u32 = (p, v) => this.memory().writeUInt32LE(v, p);
    const wasi = new Proxy({
      environ_sizes_get: (a, b) => { u32(a, 0); u32(b, 0); return 0; },
      environ_get: () => 0,
      clock_time_get: (id, precision, p) => { this.memory().writeBigUInt64LE(this.now, p); return 0; },
      fd_prestat_get: () => 8,
      fd_write: (fd, list, count, written) => {
        let n = 0, text = '';
        for (let i = 0; i < count; i++) {
          const m = this.memory();
          const at = m.readUInt32LE(list + 8 * i), size = m.readUInt32LE(list + 8 * i + 4);
          text += t(at, size);
          n += size;
        }
        this.onLog(3, text);
        u32(written, n);
        return 0;
      },
      proc_exit: (code) => { throw new Error(`the plugin ended itself (${code})`); },
    }, { get: (o, name) => o[name] ?? (() => 52) });
    const imports = {};
    for (const i of WebAssembly.Module.imports(module)) {
      const from = i.module === 'tbd' ? tbd : wasi;
      if (i.module === 'tbd' && !tbd[i.name]) throw new Error(`there is no tbd.${i.name}`);
      (imports[i.module] ??= {})[i.name] = from[i.name];
    }
    return new WebAssembly.Instance(module, imports).exports;
  }

  send(...events) {
    const parts = [];
    for (const [kind, payload] of events) {
      const body = bytes(typeof payload === 'object' && !(payload instanceof Uint8Array) ? JSON.stringify(payload) : payload ?? '');
      const head = Buffer.alloc(8);
      head.writeUInt16LE(kind, 0);
      head.writeUInt32LE(body.length, 4);
      parts.push(head, body, Buffer.alloc((8 - (body.length % 8)) % 8));
    }
    const batch = Buffer.concat(parts);
    const at = this.main.tbd_buffer(batch.length);
    this.memory().set(batch, at >>> 0);
    this.main.tbd_handle(at, batch.length);
  }

  start(lang = 'en') { this.send([Event.start, { api: '0.8', app: 'test', lang, version: '0.1.0' }]); }
  open(conn, name) { this.send([Event.netOpen, Buffer.concat([numbers(['u32', conn], ['u32', 0]), bytes(name)])]); }
  message(conn, data) { this.send([Event.netMessage, Buffer.concat([numbers(['u32', conn], ['u32', 2], ['u64', this.now]), bytes(data)])]); }
  close(conn) { this.send([Event.netClosed, numbers(['u32', conn], ['u32', 0])]); }
  peer(id, running, state) { this.send([Event.peer, Buffer.concat([numbers(['u32', id], ['u32', running ? 1 : 0]), bytes(state)])]); }
  peerEvent(id, data) { this.send([Event.peerEvent, Buffer.concat([numbers(['u32', id], ['u32', 0]), bytes(data)])]); }

  advance(ms) {
    const until = this.now + BigInt(Math.round(ms * 1e6));
    for (;;) {
      let due = null;
      for (const [id, timer] of this.timers) if (timer.next <= until && (!due || timer.next < due[1].next)) due = [id, timer];
      if (!due) break;
      this.now = due[1].next;
      due[1].next += due[1].every;
      this.send([Event.timer, numbers(['u32', due[0]], ['u32', 0], ['u64', this.now])]);
    }
    this.now = until;
  }
}

function place(s) {
  return { left: s.gain * (s.placed ? s.left ?? 0 : 1), right: s.gain * (s.placed ? s.right ?? 0 : 1) };
}

function parseWave(b) {
  if (b.toString('latin1', 0, 4) !== 'RIFF' || b.readUInt32LE(24) !== 48000 || b.readUInt16LE(22) !== 1) throw new Error('not a 48 kHz mono wave');
  return new Int16Array(b.buffer.slice(b.byteOffset + 44, b.byteOffset + 44 + b.readUInt32LE(40)));
}

export function parsePlan(b) {
  let at = 0;
  const u8 = () => b.readUInt8(at++);
  const u16 = () => { at += 2; return b.readUInt16LE(at - 2); };
  const u32 = () => { at += 4; return b.readUInt32LE(at - 4); };
  const f32 = () => { at += 4; return b.readFloatLE(at - 4); };
  const f64 = () => { at += 8; return b.readDoubleLE(at - 8); };
  const text = () => { const n = u16(); at += n; return b.toString('utf8', at - n, at); };
  if (u32() !== 2) throw new Error('the plan has another version');
  const plan = { hearing: f64(), voices: new Map() };
  for (let n = u32(); n > 0; n--) {
    const id = u32();
    const paths = [];
    for (let m = u32(); m > 0; m--) {
      const p = { effect: u8(), ear: u8(), key: text(), gain: f64(), left: f64(), right: f64() };
      at += 32;
      if (p.effect === 7) p.params = Array.from({ length: 16 }, f32);
      paths.push(p);
    }
    if (plan.voices.has(id)) throw new Error('somebody is in the plan twice');
    plan.voices.set(id, paths);
  }
  if (u32() !== 0 || at !== b.length) throw new Error('the plan is not whole');
  return plan;
}

// audio.wasm, and the mixing around it
export class Audio {
  constructor(folder) {
    this.module = new WebAssembly.Module(fs.readFileSync(path.join(folder, 'audio.wasm')));
    this.wasm = new WebAssembly.Instance(this.module, { tbd: { yield: () => {} } }).exports;
    this.wasm._initialize?.();
    this.at = this.wasm.tbd_audio_open(48000, FRAME);
    if (!this.at) throw new Error('audio.wasm does not open');
    const m = this.wasm.memory.buffer;
    this.in = new Float32Array(m, this.at, FRAME);
    this.out = new Float32Array(m, this.at + 4 * FRAME, 2 * FRAME);
    this.path = new Float32Array(m, this.at + 12 * FRAME, 16);
    this.params = new Uint8Array(m, this.at + 12 * FRAME + 64 + 1024, 65536);
    this.slots = new Map();
  }

  // One frame of 20 ms: voices is a Map of ids and their samples (s16). Returns left, right, … as floats.
  frame(host, voices) {
    const mix = new Float64Array(2 * FRAME);
    const plan = host.taken ? host.plan : null;
    if (host.params) this.params.set(host.params);

    const wanted = new Set();
    for (const [id, paths] of plan?.voices ?? []) for (const p of paths) if (p.effect === 7) wanted.add(`${id} ${p.key}`);
    for (const key of this.slots.keys()) if (!wanted.has(key)) this.slots.delete(key);

    for (const [id, samples] of voices) {
      const paths = plan?.voices.get(id);
      if (!paths) {
        for (let i = 0; i < 2 * FRAME; i++) mix[i] += samples[i >> 1] / 32768;
        continue;
      }
      for (const p of paths) {
        if (p.effect !== 7) {
          for (let i = 0; i < 2 * FRAME; i++) mix[i] += (samples[i >> 1] / 32768) * p.gain * (i & 1 ? p.right : p.left);
          continue;
        }
        const key = `${id} ${p.key}`;
        let state = 0;
        if (!this.slots.has(key)) {
          const used = new Set(this.slots.values());
          let slot = 0;
          while (used.has(slot)) slot++;
          if (slot >= 256) throw new Error('too many voices');
          this.slots.set(key, slot);
          state = 1;
        }
        for (let i = 0; i < FRAME; i++) this.in[i] = samples[i] / 32768;
        this.path.set(p.params);
        this.wasm.tbd_audio_voice(this.slots.get(key), state);
        for (let i = 0; i < 2 * FRAME; i++) mix[i] += this.out[i] * p.gain * (i & 1 ? p.right : p.left);
      }
    }

    for (const [id, s] of host.playing) {
      for (let i = 0; i < FRAME && s.at < s.samples.length; i++, s.at++) {
        mix[2 * i] += (s.samples[s.at] / 32768) * s.left;
        mix[2 * i + 1] += (s.samples[s.at] / 32768) * s.right;
      }
      if (s.at >= s.samples.length) host.playing.delete(id);
    }
    return mix;
  }
}
