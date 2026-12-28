/*
 * What Arma says to the plugin, for compare.mjs: made after the SQF in addons/, since
 * there is no recording. Each function names where its message comes from; numbers are
 * written as Arma writes them, with six digits.
 */

const n = (v) => String(+Number(v).toPrecision(6)); // SQF's str and format
const list = (a) => a.flat(9).map((v) => (typeof v === 'boolean' ? (v ? '1' : '0') : typeof v === 'number' ? n(v) : v)).join(',') + ',';

// sys_rpc/fnc_callRemoteProcedure.sqf
const rpc = (name, params) => `rpc ${name}:${Array.isArray(params) ? list(params) : params}`;

export const arma = {
  getClientID: (netId, uid) => rpc('getClientID', [netId, uid]),                                    // sys_core/fnc_getClientIdLoop.sqf
  updateVOIPInfo: () => [rpc('getPluginVersion', ','), rpc('getVOIPChannelName', ''), rpc('getVOIPChannelUID', ''), // sys_core/fnc_updateVOIPInfo.sqf
    rpc('getVOIPServerName', ''), rpc('getVOIPServerUID', '')],
  channel: (name, password, server) => rpc('setTs3ChannelDetails', `${name},${password},${server}`), // sys_io/fnc_ts3ChannelMove.sqf
  curveModel: (model, scale) => rpc('setVoiceCurveModel', `${n(model)},${n(scale)},`),              // sys_core/fnc_utilityFunction.sqf
  // 1 is "do" also for the names that begin with disable
  setting: (name, value) => rpc('setSetting', [name, value]),                                       // sys_core/fnc_setPluginSetting.sqf
  override: (on) => rpc('setSoundSystemMasterOverride', [on]),                                      // sys_core/XEH_postInit.sqf
  self: (pos, dir, language = 0) => rpc('updateSelf', [pos, dir, language]),                        // sys_core/fnc_updateSelf.sqf
  muted: (...pairs) => rpc('setMuted', pairs.map(([id, on]) => `${n(id)},${on},`).join('')),        // sys_core/fnc_muting.sqf
  localMute: (on) => rpc('localMute', String(on)),                                                  // sys_core/fnc_aliveMonitor.sqf
  curve: (scale) => rpc('setSelectableVoiceCurve', `${n(scale)},`),                                 // api/fnc_setSelectableVoiceCurve.sqf
  direct: (type, id, babel, volume, pos, dir) => rpc('updateSpeakingData', [type, id, babel, volume, pos, dir]), // sys_core/fnc_processDirectSpeaker.sqf
  radio: (id, babel, ...radios) => rpc('updateSpeakingData', ['r', id, babel, radios.length, radios.map((r) =>   // sys_core/fnc_speaking.sqf
    [r.volume, r.quality, r.model ?? 0, r.loud ?? false, r.pos ?? [0, 0, 0]])]),
  silent: (id) => rpc('updateSpeakingData', ['m', id, 0]),
  god: (id, volume) => rpc('updateSpeakingData', ['g', id, 0, volume]),
  spectator: (id, volume) => rpc('updateSpeakingData', ['s', id, 0, volume]),
  startRadio: (radio) => rpc('startRadioSpeaking', radio),                                          // sys_core/fnc_handleMultiPttKeyPress.sqf
  stopRadio: () => rpc('stopRadioSpeaking', ','),
  startIntercom: () => rpc('startIntercomSpeaking', ''),                                            // sys_intercom
  stopIntercom: () => rpc('stopIntercomSpeaking', ''),
  startGod: () => rpc('startGodModeSpeaking', ''),                                                  // sys_godmode
  stopGod: () => rpc('stopGodModeSpeaking', ''),
  startZeus: () => rpc('startZeusSpeaking', ''),                                                    // sys_zeus
  stopZeus: () => rpc('stopZeusSpeaking', ''),
  headVector: (v) => rpc('setHeadVector', `[${v.map(n).join(',')}]`),                               // sys_core/fnc_handleGetHeadVector.sqf
  loadSound: (name, base64) => {                                                                    // sys_sounds/fnc_loadSound.sqf
    const parts = base64.match(/.{1,2048}/g) ?? [];
    return [...parts, ''].map((p, i) => rpc('loadSound', [name, i + 1, parts.length, p]));
  },
  playSound: (name, pos, dir, volume, world) => rpc('playLoadedSound', [name, pos, dir, volume, world]), // sys_sounds/fnc_playSound.sqf
};

// What the plugin of somebody else says
export const peer = {
  start: (id, type = 0, radio = '', scale = 1, language = 0) => `peer ${id} ext_remoteStartSpeaking:${id},${language},2:${id},${type},${radio},${scale.toFixed(6)},`,
  stop: (id) => `peer ${id} ext_remoteStopSpeaking:${id},2:${id},`,
  id: (id) => `peer ${id} ext_handleGetClientID:${id},2:${id},`,
  reset: (id) => `peer ${id} ext_reset:${id},`,
};

export class Random {
  constructor(seed) { this.s = seed >>> 0 || 1; }
  next() { this.s ^= this.s << 13; this.s >>>= 0; this.s ^= this.s >>> 17; this.s ^= this.s << 5; this.s >>>= 0; return this.s / 4294967296; }
  in(a, b) { return a + (b - a) * this.next(); }
  int(a, b) { return Math.floor(this.in(a, b + 1)); }
  of(a) { return a[this.int(0, a.length - 1)]; }
  vector() { const a = this.in(0, 2 * Math.PI), z = this.in(-0.7, 0.7), r = Math.sqrt(1 - z * z); return [Math.cos(a) * r, Math.sin(a) * r, z]; }
}

const world = (mode, others = [2, 3, 4, 5]) => [
  'channel 1 0 0 Lobby', 'channel 2 0 0 ACRE', 'channel 3 0 0 Other', 'self 7', 'person 7 1 Me',
  ...others.map((id) => `person ${id} 2 Player ${id}`), `mode ${mode}`, 'start',
];
const begin = (mode = 'ptt', others) => [...world(mode, others), 'open', arma.channel('', '', 'A server'), arma.getClientID('2:7', '76561198000000000'),
  arma.curveModel(0, 1), arma.override(0), arma.self([1000, 1000, 5], [0, 1, 0])];

// 48 kHz mono, 16 bits, as the sounds in addons/sys_sounds are
function wave(seconds, hz) {
  const samples = Math.round(seconds * 48000), b = Buffer.alloc(44 + samples * 2);
  b.write('RIFF', 0); b.writeUInt32LE(36 + samples * 2, 4); b.write('WAVEfmt ', 8); b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20); b.writeUInt16LE(1, 22);
  b.writeUInt32LE(48000, 24); b.writeUInt32LE(96000, 28); b.writeUInt16LE(2, 32); b.writeUInt16LE(16, 34); b.write('data', 36); b.writeUInt32LE(samples * 2, 40);
  for (let i = 0; i < samples; i++) b.writeInt16LE(Math.round(30000 * Math.sin((2 * Math.PI * hz * i) / 48000)), 44 + 2 * i);
  return b.toString('base64');
}

export const scenarios = {
  startup: () => [...world('ptt'), 'open', arma.channel('', '', 'A server'), arma.updateVOIPInfo(), arma.getClientID('2:7', '7656'), arma.curveModel(1, 1),
    ['disableUnmuteClients', 'disableTS3ChannelSwitch', 'disableRadioNoise', 'globalVolume', 'premixGlobalVolume'].map((s) => arma.setting(s, 1)),
    arma.setting('nothing', 1), arma.updateVOIPInfo(), arma.headVector([0, 1, 0]), rpc('nothing', 'x,'), peer.id(2), peer.id(3), peer.reset(2),
    'close', 'open', arma.updateVOIPInfo(), arma.getClientID('2:7', '7656')],

  // Which channel, with every rule: the exact name, words, distance, none, passwords
  channels: () => {
    const lines = ['channel 1 0 0 Lobby', 'channel 2 0 0 ACRE', 'channel 3 0 0 ACRE Alpha', 'channel 4 0 0 ACRE Tactical Server One', 'channel 5 0 0 Private', 'channel 6 0 0 [ACRE] Bravo',
      'channel 8 0 0 ACRE Tactical Two', 'self 7', 'person 7 1 Me', 'mode ptt', 'start', 'open'];
    for (const [name, password, server] of [['', '', 'Tactical Server One'], ['Private', 'secret', 'x'], ['Private', '', 'x'], ['', '', 'Alpha'], ['', '', 'Alfa'], ['Nowhere to be found at all', '', 'Tactical Two'],
      ['', '', 'Completely different thing here'], ['', '', 'Bravo'], ['ACRE Alpha', 'pw', 'x'], ['', 'pw', 'Alpha'], ['', '', 'Server Tactical'], ['Bravo', '', 'Alpha']]) {
      lines.push(arma.channel(name, password, server));
    }
    lines.push('channel 9 0 0 Alpha', arma.channel('Alpha', '', 'x'), 'channel 9 0 0 Gone', 'close');
    lines.push('person 7 3 Me', 'open', arma.setting('disableTS3ChannelSwitch', 0), arma.channel('', '', 'Bravo'), 'close', 'open', arma.setting('disableTS3ChannelSwitch', 1), arma.channel('', '', 'Bravo'), 'close');
    return lines;
  },

  // Keys, with push-to-talk: each alone, one after another, and one in another
  pushToTalk: () => [...begin('ptt'),
    'key 1', 'key 0', arma.startRadio('ACRE_PRC343_ID_1'), arma.stopRadio(), 'key 1', arma.startRadio('ACRE_PRC343_ID_1'), arma.stopRadio(), 'key 0',
    arma.startIntercom(), arma.stopIntercom(), arma.startGod(), arma.stopGod(), arma.startZeus(), arma.stopZeus(),
    arma.startRadio('ACRE_PRC152_ID_2'), arma.localMute(1), arma.stopRadio(), arma.localMute(0), 'key 1', arma.localMute(1), arma.localMute(0), 'key 0',
    arma.startRadio('ACRE_PRC152_ID_2'), arma.startGod(), arma.stopRadio(), arma.stopGod(), arma.curve(0.5), 'key 1', arma.curve(1.3), 'key 0'],

  voiceActivation: () => [...begin('vad'),
    'voice 1', 'voice 0', 'voice 1', arma.startRadio('ACRE_PRC343_ID_1'), 'voice 0', 'voice 1', arma.stopRadio(), 'voice 0',
    arma.startRadio('ACRE_PRC343_ID_1'), 'voice 1', arma.stopRadio(), 'voice 0', arma.startIntercom(), 'voice 1', arma.stopIntercom(), 'voice 0', 'voice 1', arma.startIntercom(), arma.stopIntercom(),
    arma.startGod(), arma.stopGod(), arma.startZeus(), arma.stopZeus(), arma.localMute(1), arma.localMute(0), 'voice 0'],

  others: () => [...begin(), peer.id(2), peer.start(2), arma.direct('d', 2, false, 1, [1005, 1000, 5], [0, 1, 0]), peer.start(2, 0, '', 1.3), arma.direct('d', 2, false, 1, [1005, 1000, 5], [0, 1, 0]), 'talk 2 1', 'audio 10',
    peer.stop(2), peer.start(2, 1, 'ACRE_PRC343_ID_3'), 'audio 5', arma.silent(2), 'audio 5', arma.muted([2, 1], [3, 1], [4, 0]), 'audio 5', arma.muted([2, 0]), 'audio 5', peer.stop(2), 'audio 5',
    arma.muted([2, 1]), arma.override(1), 'audio 5', peer.reset(3), 'audio 5', arma.override(0), 'audio 5'],
};

// The same for each curve model and scale: somebody walks around the player
for (const model of [0, 1, 2, 3]) {
  scenarios[`direct${model}`] = () => {
    const r = new Random(10 + model), lines = [...begin(), arma.curveModel(model, 1), 'talk 2 1'];
    for (const scale of [0.1, 0.4, 1, 1.3, 1.7]) {
      lines.push(peer.start(2, 0, '', scale));
      for (let i = 0; i < 12; i++) {
        const far = [1, 3, 10, 40, 100, 300][i % 6];
        lines.push(arma.self([1000, 1000, 5], r.vector()), arma.direct('d', 2, false, r.of([1, 0.6, 0.05]), [1000 + r.in(-far, far), 1000 + r.in(-far, far), 5 + r.in(-1, 2)], r.vector()), 'audio 3');
      }
      lines.push(peer.stop(2));
    }
    return lines;
  };
}

scenarios.babel = () => [...begin(), 'talk 2 1', peer.start(2, 0, '', 1, 3), arma.direct('d', 2, true, 1, [1003, 1002, 5], [0, 1, 0]), 'audio 40', peer.stop(2),
  peer.start(2, 1, 'ACRE_PRC343_ID_3'), arma.radio(2, true, { volume: 0.8, quality: 1 }), 'audio 40'];

// Somebody who speaks goes out of reach and comes back: silent until they begin again, in TeamSpeak too
scenarios.outofreach = () => [...begin(), 'talk 2 1', peer.start(2), arma.direct('d', 2, false, 1, [1003, 1002, 5], [0, 1, 0]), 'audio 10', arma.silent(2), 'audio 10',
  arma.direct('d', 2, false, 1, [1003, 1002, 5], [0, 1, 0]), 'audio 10', peer.stop(2), peer.start(2), arma.direct('d', 2, false, 1, [1003, 1002, 5], [0, 1, 0]), 'audio 10'];

scenarios.sameplace = () => [...begin(), 'talk 2 1', peer.start(2), arma.direct('d', 2, false, 1, [1000, 1000, 5], [0, 1, 0]), 'audio 10', arma.direct('d', 2, false, 1, [1000, 1000, 5.2], [0, 1, 0]), 'audio 10',
  arma.direct('d', 2, false, 1, [1000, 1000.3, 5], [0, -1, 0]), 'audio 10'];

for (const type of ['i', 'z']) {
  scenarios[`direct-${type}`] = () => [...begin(), 'talk 2 1', peer.start(2, type === 'i' ? 3 : 6), arma.direct(type, 2, false, 1, [1002, 1001, 5], [0, 1, 0]), 'audio 20',
    arma.direct(type, 2, false, 0.4, [1002, 1021, 5], [0, 1, 0]), 'audio 20', arma.direct('d', 2, false, 0.4, [1002, 1021, 5], [0, 1, 0]), 'audio 20'];
}

// One radio with noise, through the whole range
scenarios.radio = () => {
  const lines = [...begin(), 'talk 2 1'];
  for (let q = 0; q <= 1.001; q += 0.05) {
    lines.push(peer.start(2, 1, 'ACRE_PRC343_ID_3'), arma.radio(2, false, { volume: 0.9, quality: Math.min(1, q) }), 'audio 12', arma.radio(2, false, { volume: 0.5, quality: Math.min(1, q), pos: [q < 0.5 ? -2 : 2, 0, 0] }), 'audio 6', peer.stop(2));
  }
  return lines;
};

scenarios.loudspeaker = () => {
  const lines = [...begin(), 'talk 2 1', peer.start(2, 1, 'ACRE_PRC152_ID_3')];
  for (const q of [1, 0.6, 0.2]) {
    for (const pos of [[1001, 1000, 4], [990, 1010, 5], [1000, 1060, 5]]) lines.push(arma.radio(2, false, { volume: 1, quality: q, loud: true, pos }), 'audio 10');
  }
  return lines;
};

scenarios.spectator = () => [...begin(), 'talk 2 1', peer.start(2, 4), arma.spectator(2, 1), 'audio 10', arma.spectator(2, 0.3), 'audio 10', arma.god(2, 0.7), 'audio 10', arma.spectator(2, 0), 'audio 10'];

// Several people and radios at once. Without noise: it comes from one generator for all in TeamSpeak.
scenarios.together = () => {
  const lines = [...begin(), arma.setting('disableRadioNoise', 0), arma.setting('premixGlobalVolume', 0.3), arma.setting('globalVolume', 0.7), 'talk 2 1', 'talk 3 1', 'talk 4 1', 'talk 5 1',
    peer.start(2), peer.start(3, 1, 'ACRE_PRC343_ID_3'), peer.start(4, 3), peer.start(5, 1, 'ACRE_PRC117F_ID_9')];
  for (let i = 0; i < 20; i++) {
    lines.push(arma.direct('d', 2, i > 10, 0.8, [1004 - i, 1001, 5], [0, 1, 0]), arma.radio(3, false, { volume: 0.6, quality: 0.9 }, { volume: 0.2, quality: 0.3, pos: [2, 0, 0] }, { volume: 0.4, quality: 0.7, loud: true, pos: [1002, 1002 + i, 5] }),
      arma.direct('d', 3, false, 0.7, [1001, 1007, 5], [0, -1, 0]), arma.direct('i', 4, false, 0.9, [1000, 999, 5], [1, 0, 0]), arma.radio(5, true, { volume: 1, quality: 1 - i / 20 }), 'audio 4');
  }
  return lines;
};

scenarios.sounds = () => [...begin(), arma.loadSound('Acre_GenericClickOn', wave(0.31, 700)), arma.playSound('Acre_GenericClickOn', [0, 0, 0], [0, 0, 0], 0.7, false), 'audio 25',
  arma.playSound('nothing', [0, 0, 0], [0, 0, 0], 1, false), arma.loadSound('Acre_Squawk', wave(0.7, 330)), arma.playSound('Acre_Squawk', [1003, 1004, 5], [0, 1, 0], 1, true), 'audio 40',
  arma.playSound('Acre_Squawk', [-1, 0, 0], [0, 1, 0], 1, false), 'audio 5', arma.playSound('Acre_GenericClickOn', [2, 0, 0], [0, 1, 0], 0.4, false), 'audio 50', arma.setting('globalVolume', 0.5),
  arma.playSound('Acre_GenericClickOn', [0, 0, 0], [0, 0, 0], 1, false), 'audio 25'];

// Anything Arma can say, in any order
for (let seed = 1; seed <= 8; seed++) {
  scenarios[`random${seed}`] = () => {
    const r = new Random(seed * 7919), lines = [...begin(seed % 2 ? 'ptt' : 'vad'), arma.setting('disableRadioNoise', 0), arma.setting('premixGlobalVolume', 0.3)], held = new Set(), saying = new Set();
    let input = false;
    const press = { radio: ['startRadio', 'stopRadio'], intercom: ['startIntercom', 'stopIntercom'], god: ['startGod', 'stopGod'], zeus: ['startZeus', 'stopZeus'] };
    for (let i = 0; i < 260; i++) {
      const id = r.int(2, 5);
      const radio = () => ({ volume: r.next(), quality: r.next(), loud: r.next() < 0.3, pos: [1000 + r.in(-9, 9), 1000 + r.in(-9, 9), 5] });
      switch (r.int(0, 13)) {
        case 0: case 1:
          if (saying.has(id)) { lines.push(peer.stop(id), `talk ${id} 0`); saying.delete(id); } else { lines.push(peer.start(id, r.int(0, 6), r.of(['', 'ACRE_PRC343_ID_1']), r.of([0.4, 1, 1.3])), `talk ${id} 1`); saying.add(id); }
          break;
        case 2: lines.push(arma.radio(id, r.next() < 0.3, ...Array.from({ length: r.int(1, 4) }, radio))); break;
        case 3: case 4: lines.push(arma.direct(r.of(['d', 'd', 'i', 'z']), id, r.next() < 0.2, r.next(), [1000 + r.in(-30, 30), 1000 + r.in(-30, 30), 5], r.vector())); break;
        case 5: lines.push(r.of([arma.silent(id), arma.god(id, r.next()), arma.spectator(id, r.next())])); break;
        case 6: lines.push(arma.muted([id, r.int(0, 1)], [r.int(2, 5), r.int(0, 1)])); break;
        case 7: lines.push(arma.self([1000 + r.in(-5, 5), 1000 + r.in(-5, 5), 5], r.vector(), r.int(0, 3))); break;
        case 8: lines.push(r.of([arma.curveModel(r.int(0, 3), 1), arma.curve(r.of([0.4, 1, 1.3])), peer.id(id), peer.reset(id), ...arma.updateVOIPInfo()])); break;
        case 9: case 10: {
          // One key at a time: what happens when the player's own overlaps is different on purpose, see README.md
          if (held.size) { const k = [...held][0]; lines.push(arma[press[k][1]]()); held.delete(k); } else if (!input || !(seed % 2)) { const k = r.of(Object.keys(press)); lines.push(arma[press[k][0]]('ACRE_PRC152_ID_1')); held.add(k); }
          break;
        }
        case 11:
          if (!held.size || !(seed % 2)) { input = !input; lines.push(`${seed % 2 ? 'key' : 'voice'} ${input ? 1 : 0}`); }
          break;
        default: lines.push('audio 2');
      }
    }
    return lines;
  };
}

export const script = (name) => scenarios[name]().flat(9).join('\n') + '\n';
