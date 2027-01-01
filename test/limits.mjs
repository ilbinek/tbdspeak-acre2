// The version the game is told, and what must be refused: other players' calls, names of sounds, too long messages.
//   node test/limits.mjs <the plugin's folder>
import fs from 'node:fs';
import { Event, Host } from './host.mjs';

let failed = 0;
const check = (name, ok, got = '') => { if (!ok) failed++; console.log(`${ok ? 'ok  ' : 'FAIL'} ${name}${ok ? '' : `: ${got}`}`); };

const said = [], told = [];
const host = new Host(process.argv[2], {
  onSend: (c, d) => said.push(d.toString('latin1').replace(/\0.*$/s, '')),
  onPeers: (d) => told.push(d.toString('latin1').replace(/\0.*$/s, '')),
});
const game = (text) => { said.length = told.length = 0; host.message(2, text); host.advance(100); return said; };
const other = (text) => { said.length = told.length = 0; host.peerEvent(2, text); host.advance(100); return said; };
const alive = () => game('ping:').some((m) => m.startsWith('pong:'));

host.start();
host.send([Event.server, { connected: true, connection: 1, self: 7, name: 'x', fingerprint: 'y', channels: [{ id: 2, name: 'ACRE' }] }]);
host.send([Event.people, { all: true, set: [2, 7].map((id) => ({ id, name: `P${id}`, uid: '', channel: 2, volume: 1 })) }]);
host.open(1, 'from-ts');
host.open(2, 'to-ts');
host.advance(100);

const expected = /^MOD_VERSION = "(.*)"/m.exec(fs.readFileSync(new URL('../build.py', import.meta.url), 'utf8'))[1];
const version = game('getPluginVersion:,').find((m) => m.startsWith('handleGetPluginVersion:'));
check('the version', version === `handleGetPluginVersion:${expected}`, version);

// Only the game may call these, whoever they name
for (const call of ['getPluginVersion:2,', 'getVOIPServerName:2,', 'setMuted:2,1,', 'ext_nothing:2,', 'ext_remoteStartSpeaking:3,0,2:8,0,,1.0,']) {
  check(`from another player: ${call}`, !other(call).length, said.join(' '));
}
check('from another player: what they may say', other('ext_remoteStartSpeaking:2,0,2:8,0,,1.0,').some((m) => m.startsWith('remoteStartSpeaking:2,')));
other('ext_remoteStopSpeaking:2,2:8,');

const wave = Buffer.alloc(44 + 960);
wave.write('RIFF', 0); wave.writeUInt32LE(36 + 960, 4); wave.write('WAVEfmt ', 8); wave.writeUInt32LE(16, 16); wave.writeUInt16LE(1, 20); wave.writeUInt16LE(1, 22);
wave.writeUInt32LE(48000, 24); wave.writeUInt32LE(96000, 28); wave.writeUInt16LE(2, 32); wave.writeUInt16LE(16, 34); wave.write('data', 36); wave.writeUInt32LE(960, 40);
function plays(id) {
  game(`loadSound:${id},1,1,${wave.toString('base64')},`);
  game(`loadSound:${id},2,1,,`);
  const before = host.lastSound;
  game(`playLoadedSound:${id},1,0,0,0,1,0,1,1,`);
  return host.lastSound > before;
}
check('a sound', plays('Acre_GenericClickOn-1'));
for (const id of ['', '..\\x', '../x', 'a b', 'a.wav', 'x'.repeat(129)]) check(`not a sound: [${id.slice(0, 12)}]`, !plays(id));

game(`getClientID:${'n'.repeat(4075)},`);
check('a message that gets too long is not sent', !told.some((m) => m.startsWith('ext_handleGetClientID')) && !said.some((m) => m.length > 4096), told.join(' ').slice(0, 80));
check('it still answers', alive());
process.exit(failed ? 1 : 0);
