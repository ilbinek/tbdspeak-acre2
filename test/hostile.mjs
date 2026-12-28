/*
 * What Arma never says, and what somebody with a changed plugin might:
 *
 *   node hostile.mjs <plugin folder> [seed] [messages]     to the plugin; it must go on answering
 *   node hostile.mjs --script <file> [seed] [messages]     a script for reference.exe, built with the
 *                                                          address sanitizer from the changed sources
 */

import fs from 'node:fs';
import { Audio, Event, FRAME, Host } from './host.mjs';
import { arma, peer, Random, script } from './scenarios.mjs';

const args = process.argv.slice(2);
const asScript = args[0] === '--script' && args.splice(0, 1);
const [target, seed = '1', count = '4000'] = args;
const r = new Random(+seed * 104729);

const words = ['', '0', '1', '-1', '7', '2', '3', '99999999999999999999', '-2147483648', '2147483647', '4294967296', 'nan', '-nan', 'inf', '-inf', '1e38', '-1e38', '1e-45', '3.4e39', '%s%s%n', '%x', ',,', '<null>',
  ':', '..\\..\\x', '../../x', 'a'.repeat(300), '9'.repeat(1500), 'x'.repeat(3900), '\u0001', '\u00ff\u00fe', ' ', '\t', '"', '\\', 'ACRE', 'd', 'r', 'i', 'z', 'g', 's', 'm'];
const names = ['getClientID', 'setVoiceCurveModel', 'updateSpeakingData', 'ext_remoteStartSpeaking', 'ext_remoteStopSpeaking', 'ext_handleGetClientID', 'getPluginVersion', 'localMute', 'setMuted', 'startRadioSpeaking',
  'stopRadioSpeaking', 'startGodModeSpeaking', 'stopGodModeSpeaking', 'startIntercomSpeaking', 'stopIntercomSpeaking', 'startZeusSpeaking', 'stopZeusSpeaking', 'setPTTKeys', 'loadSound', 'playLoadedSound',
  'setSoundSystemMasterOverride', 'ext_reset', 'updateSelf', 'setSelectableVoiceCurve', 'setSetting', 'setTs3ChannelDetails', 'getVOIPServerName', 'getVOIPChannelName', 'getVOIPChannelUID', 'getVOIPServerUID', 'nothing', '', 'x'];

const waves = (() => {
  const good = (size, sizes = {}) => {
    const b = Buffer.alloc(44 + size);
    b.write('RIFF', 0); b.writeUInt32LE(36 + size, 4); b.write('WAVEfmt ', 8); b.writeUInt32LE(sizes.format ?? 16, 16); b.writeUInt16LE(1, 20); b.writeUInt16LE(sizes.channels ?? 1, 22);
    b.writeUInt32LE(48000, 24); b.writeUInt32LE(96000, 28); b.writeUInt16LE(2, 32); b.writeUInt16LE(16, 34); b.write('data', 36); b.writeUInt32LE(sizes.data ?? size, 40);
    return b;
  };
  return [good(960), good(961), good(0), good(100, { data: 0x7ffffff0 }), good(100, { data: 0xffffffff }), good(100, { data: 1 }), good(400, { format: 18 }), good(400, { format: 0xffff }), good(960, { channels: 0 }), good(960).subarray(0, 40),
    good(960).subarray(0, 13), Buffer.from('RIFF'), Buffer.alloc(200, 0x64), Buffer.alloc(0)].map((b) => b.toString('base64'));
})();

function ordinary() {
  const id = r.of([2, 3, 4, 5]);
  const radio = () => ({ volume: r.in(-1, 3), quality: r.in(-1, 3), loud: r.next() < 0.5, pos: [r.in(-1e4, 1e4), r.in(-1e4, 1e4), 0] });
  return r.of([
    () => peer.start(id, r.int(-1, 9), 'ACRE_PRC343_ID_1', r.in(-2, 3)), () => peer.stop(id), () => arma.muted([id, 0]), () => arma.curveModel(r.int(-1, 5), 1),
    () => arma.direct(r.of(['d', 'i', 'z']), id, r.next() < 0.5, r.in(-1, 3), [r.in(-1e4, 1e4), r.in(-1e4, 1e4), 0], [0, 0, 0]), () => arma.radio(id, r.next() < 0.5, ...Array.from({ length: r.int(0, 12) }, radio)),
    () => arma.self([0, 0, 0], [0, 0, 0]), () => arma.startRadio('x'), () => arma.stopRadio(), () => arma.loadSound(`s${r.int(0, 20)}`, r.of(waves)), () => arma.playSound(`s${r.int(0, 20)}`, [r.in(-9, 9), 0, 0], [0, 0, 0], r.in(-1, 9), r.next() < 0.5),
    () => arma.setting(r.of(['globalVolume', 'premixGlobalVolume']), r.of([0, 1, 1, 1, -1])), () => arma.spectator(id, r.in(-1, 3)),
  ])();
}

function mutate(line) {
  const at = line.startsWith('peer') ? line.indexOf(' ', 5) + 1 : 4;
  let text = line.slice(at);
  for (let n = r.int(1, 3); n > 0; n--) {
    const parts = text.split(',');
    switch (r.int(0, 6)) {
      case 0: parts[r.int(0, parts.length - 1)] = r.of(words); text = parts.join(','); break;
      case 1: parts.length = r.int(0, parts.length); text = parts.join(','); break;
      case 2: text = text.slice(0, r.int(0, text.length)); break;
      case 3: { const i = r.int(0, text.length); text = text.slice(0, i) + String.fromCharCode(r.int(1, 255)) + text.slice(i + 1); break; }
      case 4: text = r.of(names) + text.slice(Math.max(0, text.indexOf(':'))); break;
      case 5: parts.splice(r.int(0, parts.length), 0, ...Array.from({ length: r.of([1, 2, 1100]) }, () => (r.next() < 0.5 ? '' : '1'))); text = parts.join(','); break;
      case 6: text = `${r.of(names)}:${Array.from({ length: r.int(0, 12) }, () => r.of(words)).join(',')}`; break;
    }
  }
  return line.slice(0, at) + text.replace(/[\n\r\0]/g, ' ').slice(0, 4000);
}

const start = script('pushToTalk').split('\n').slice(0, 20).filter((l) => !l.startsWith('key'));
const body = [];
for (const id of [2, 3, 4, 5]) body.push(`talk ${id} 1`);
while (body.length < +count) {
  for (const line of [ordinary()].flat()) {
    const bad = r.next() < 0.5 ? mutate(line) : line;
    body.push(r.next() < 0.3 && bad.startsWith('rpc') ? `peer ${r.int(2, 5)} ${bad.slice(4) || 'x'}` : bad);
  }
  if (r.next() < 0.1) body.push('audio 1');
}

if (asScript) {
  // Not to other channels: names from here would only move the player away from those who speak
  fs.writeFileSync(target, [...start, ...body.filter((l) => !/setTs3|MasterOverride/.test(l))].join('\n') + '\n', 'latin1');
  process.exit(0);
}

let answers = 0, sent = 0;
const host = new Host(target, { onSend: (c, d) => { sent++; if (d.toString('latin1').startsWith('pong:')) answers++; if (d.length > 4096) throw new Error('longer than the game reads'); } });
const audio = new Audio(target);
host.start();
host.send([Event.server, { connected: true, connection: 1, self: 7, name: 'x', fingerprint: 'y', channels: [{ id: 1, name: 'Lobby' }, { id: 2, name: 'ACRE' }] }]);
host.send([Event.people, { all: true, set: [2, 3, 4, 5, 7].map((id) => ({ id, name: `P${id}`, uid: '', channel: 2, volume: 1 })) }]);
host.send([Event.shown, Buffer.from([2, 0, 0, 0, 1, 0, 0, 0])]);
host.open(1, 'from-ts');
host.open(2, 'to-ts');
let pings = 0, loudest = 0, frames = 0;
const noise = new Map([2, 3, 4, 5].map((id) => [id, Int16Array.from({ length: FRAME }, () => r.int(-32768, 32767))]));
const started = Date.now();
for (const line of body) {
  if (line.startsWith('rpc ')) host.message(2, Buffer.from(line.slice(4), 'latin1'));
  else if (line.startsWith('peer ')) {
    const from = +line.split(' ')[1], data = Buffer.from(line.slice(line.indexOf(' ', 5) + 1), 'latin1');
    if (r.next() < 0.2) host.peer(from, r.next() < 0.8, r.next() < 0.5 ? data : Buffer.concat([Buffer.from('2.14\n'), data])); else host.peerEvent(from, data);
  } else if (line.startsWith('audio')) {
    for (const v of audio.frame(host, noise)) { if (!Number.isFinite(v)) throw new Error('not a number in the sound'); loudest = Math.max(loudest, Math.abs(v)); }
    frames++;
  }
  host.message(2, 'ping:');
  pings++;
  host.advance(20);
  if (answers !== pings) throw new Error(`no answer after: ${line.slice(0, 300)}`);
}
console.log(`${body.length} messages, ${pings} pings answered, ${sent} sent, ${frames} frames of sound, loudest ${loudest.toFixed(2)}, memory ${(host.memory().length / 1048576).toFixed(1)} MB, ${Date.now() - started} ms`);
