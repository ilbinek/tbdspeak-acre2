/*
 * The plugin, carrying out the same scripts as reference.cpp:
 *
 *   node plugin.mjs <plugin folder> <script> <voice, 48 kHz s16 mono> <output folder>
 */

import fs from 'node:fs';
import path from 'node:path';
import { Audio, Event, FRAME, Host } from './host.mjs';

export function run(folder, scriptFile, voiceFile, outputFolder) {
  const voice = fs.readFileSync(voiceFile);
  const speech = new Int16Array(voice.buffer.slice(voice.byteOffset, voice.byteOffset + (voice.length & ~1)));
  const channels = new Map(), people = new Map();
  let self = 0, vad = false, key = false, speaking = false, shut = false, open = false, talking = false, started = false;
  let home = null, line = 0, frame = 0;
  const output = [], sound = [], log = [];
  const write = (text) => output.push(`${line} ${text}`);

  const host = new Host(folder, {
    onLog: (level, text) => log.push(`${line} [${level}] ${text}`),
    onSend: (conn, data) => {
      if (conn !== 1) throw new Error('a message on the wrong pipe');
      if (data[data.length - 1] !== 0) throw new Error('a message without its end');
      const text = data.toString('latin1', 0, data.length - 1);
      if (!text.startsWith('pong:')) write(`game ${text}`);
    },
    onPeers: (data) => write(`peers ${data.toString('latin1')}`),
    onMic: (s, o) => { shut = s; open = o; },
    onChannel: (id, password) => {
      if (id === 0) { id = home; home = null; } else home ??= people.get(self).channel;
      if (!channels.has(id)) throw new Error('to a channel there is not');
      write(`move ${id} ${password}`);
      moves.push(id);
    },
  });
  const moves = [];
  let most = 0;
  const audio = new Audio(folder);

  const server = () => host.send([Event.server, {
    connected: true, connection: 1, self, uid: 'u', name: 'Test server', fingerprint: 'fingerprint',
    channels: [...channels].map(([id, c]) => ({ id, name: c.name, parent: c.parent, heading: c.heading })),
  }]);
  const person = (id) => ({ id, name: people.get(id).name, uid: `u${id}`, channel: people.get(id).channel, volume: 1 });

  // What TBDSpeak does with what the plugin has asked for
  const settle = () => {
    for (let i = 0; i < 10; i++) {
      const sending = !shut && (open || (vad ? speaking : key));
      if (sending !== talking) {
        talking = sending;
        write(`talking ${talking ? 1 : 0}`);
      }
      host.send([Event.microphone, { mode: vad ? 'voice' : 'key', sending, key }]);
      host.advance(20);
      while (moves.length) {
        people.get(self).channel = moves.shift();
        host.send([Event.people, { set: [person(self)] }]);
      }
      if (sending === (!shut && (open || (vad ? speaking : key)))) return;
    }
  };

  for (const text of fs.readFileSync(scriptFile, 'utf8').split('\n')) {
    line++;
    if (!text || text.startsWith('#')) continue;
    const [command] = text.split(' ', 1);
    const rest = text.slice(command.length + 1);
    const w = rest.split(' ');
    switch (command) {
      case 'channel':
        channels.set(+w[0], { parent: +w[1], heading: w[2] === '1', name: w.slice(3).join(' ') });
        if (started) server();
        break;
      case 'person':
        people.set(+w[0], { talking: false, ...people.get(+w[0]), channel: +w[1], name: w.slice(2).join(' ') });
        if (started) host.send([Event.people, { set: [person(+w[0])] }]);
        break;
      case 'left':
        people.delete(+w[0]);
        host.send([Event.people, { gone: [+w[0]] }], [Event.peer, Buffer.from(new Uint32Array([+w[0], 0]).buffer)]);
        break;
      case 'self': self = +w[0]; break;
      case 'mode': vad = rest === 'vad'; break;
      case 'start':
        started = true;
        host.start();
        server();
        host.send([Event.people, { all: true, set: [...people.keys()].map(person) }]);
        break;
      case 'key': key = rest === '1'; break;
      case 'voice': speaking = rest === '1'; break;
      case 'open': host.open(1, 'from-ts'); host.open(2, 'to-ts'); write('opened 1'); host.message(2, 'ping:'); break;
      case 'close': host.close(2); host.close(1); break;
      case 'rpc': host.message(2, rest); break;
      case 'peer': host.peerEvent(+w[0], rest.slice(w[0].length + 1)); break;
      case 'talk': people.get(+w[0]).talking = w[1] === '1'; break;
      case 'audio':
        write(`audio ${frame} ${rest}`);
        for (let n = +rest; n > 0; n--, frame++) {
          const voices = new Map();
          for (const [id, p] of people) {
            if (id === self || !p.talking || p.channel !== people.get(self).channel) continue;
            const samples = new Int16Array(FRAME);
            for (let i = 0; i < FRAME; i++) samples[i] = speech[(frame * FRAME + i + id * 4801) % speech.length];
            voices.set(id, samples);
          }
          const mix = audio.frame(host, voices);
          most = Math.max(most, audio.slots.size + host.playing.size);
          sound.push(Int16Array.from(mix, (v) => Math.max(-32768, Math.min(32767, Math.round(v * 32768)))));
          host.advance(20);
        }
        break;
      default: throw new Error(`line ${line}: what is ${command}?`);
    }
    if (started) settle();
  }
  fs.writeFileSync(path.join(outputFolder, 'plugin.txt'), output.map((l) => l + '\n').join(''), 'latin1');
  fs.writeFileSync(path.join(outputFolder, 'plugin.raw'), Buffer.concat(sound.map((s) => Buffer.from(s.buffer))));
  fs.writeFileSync(path.join(outputFolder, 'plugin.log'), log.join('\n'));
  return { host, most };
}

if (process.argv[1]?.endsWith('plugin.mjs')) {
  run(...process.argv.slice(2));
}
