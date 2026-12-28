// What a player hears of the others' messages when these come late, not at all, or after the state that belongs to them.
//   node test/order.mjs <the plugin's folder>
import { Event, Host } from './host.mjs';

const START = (radio) => `ext_remoteStartSpeaking:2,0,2:8,${radio ? 1 : 0},${radio},1.000000,`;
const STOP = 'ext_remoteStopSpeaking:2,2:8,';
const state = (speaking) => `2.14.0.1064\n${speaking}`;
let failed = 0;

function run(name, steps, expected) {
  const said = [];
  const host = new Host(process.argv[2], { onSend: (c, d) => { const m = d.toString('latin1').replace(/\0.*$/s, ''); if (/^remote.*Speaking:2,/.test(m)) said.push(m); } });
  host.start();
  host.send([Event.server, { connected: true, connection: 1, self: 7, name: 'x', fingerprint: 'y', channels: [{ id: 1, name: 'Lobby' }, { id: 2, name: 'ACRE' }] }]);
  host.send([Event.people, { all: true, set: [2, 7].map((id) => ({ id, name: `P${id}`, uid: '', channel: 2, volume: 1 })) }]);
  host.open(1, 'from-ts');
  host.open(2, 'to-ts');
  host.peer(2, true, state(''));
  host.advance(100);
  said.length = 0;
  for (const [kind, value] of steps) {
    if (kind === 'event') host.peerEvent(2, value); else if (kind === 'state') host.peer(2, true, state(value)); else host.advance(value);
    host.message(2, 'ping:');
  }
  const got = said.map((m) => `${m.startsWith('remoteStart') ? 'start' : 'stop'} ${m.split(',').find((p) => p.startsWith('ACRE_')) ?? '-'}`).join('; ');
  const ok = got === expected;
  if (!ok) failed++;
  console.log(`${ok ? 'ok  ' : 'FAIL'} ${name}: ${got || 'nothing'}${ok ? '' : `, expected ${expected || 'nothing'}`}`);
}

const A = START('ACRE_A');
run('in order', [['event', A], ['state', A], ['wait', 2000], ['event', STOP], ['state', ''], ['wait', 2000]], 'start ACRE_A; stop ACRE_A');
run('the state first', [['state', A], ['event', A], ['wait', 2000], ['state', ''], ['event', STOP], ['wait', 2000]], 'start ACRE_A; stop ACRE_A');
run('a state older than the message', [['event', A], ['state', ''], ['wait', 60], ['state', A], ['wait', 2000]], 'start ACRE_A');
run('a short press after its state', [['state', ''], ['event', A], ['event', STOP], ['wait', 2000]], 'start ACRE_A; stop ACRE_A');
run('a state that never came', [['event', A], ['wait', 5000]], 'start ACRE_A');
run('a lost start', [['state', A], ['wait', 2000]], 'start ACRE_A');
run('a lost stop', [['event', A], ['state', A], ['wait', 2000], ['state', ''], ['wait', 2000]], 'start ACRE_A; stop ACRE_A');
process.exit(failed ? 1 : 0);
