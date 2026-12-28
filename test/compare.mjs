/*
 * Compares the plugin with ACRE2 in TeamSpeak, message by message and sample by sample:
 *
 *   node compare.mjs <plugin folder> <reference.exe> <voice> <work folder> [scenario …]
 *
 * reference.cpp says how the other side is made. Fails if a message differs, or a
 * sample by more than TOLERANCE says.
 */

import { spawn } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { run } from './plugin.mjs';
import { scenarios, script } from './scenarios.mjs';

// In steps of 16 bits: one for the mix and one for each voice in it, which is rounded by itself here and
// with the others there.
const TOLERANCE = 1;

const [folder, reference, voice, work, ...only] = process.argv.slice(2);
const names = only.length ? only : Object.keys(scenarios);

// The order in which the game and the others are told is not the same in two runs of the original either:
// they are two threads. What each of them is told is.
function streams(file) {
  const out = {};
  for (const line of fs.readFileSync(file, 'latin1').split('\n').filter(Boolean)) {
    const [, at, kind, rest] = /^(\d+) (\S+) ?(.*)$/s.exec(line);
    (out[kind] ??= []).push(`${at} ${rest}`);
  }
  return out;
}

let failed = 0;
for (const name of names) {
  const out = path.join(work, name);
  fs.mkdirSync(out, { recursive: true });
  fs.rmSync(path.join(out, 'acre2.ini'), { force: true });
  fs.rmSync(path.join(out, 'acre'), { recursive: true, force: true });
  fs.writeFileSync(path.join(out, 'script.txt'), script(name));
}

// Only one at a time: they share the names of the pipes
for (const name of names) {
  const out = path.join(work, name);
  const code = await new Promise((done) => spawn(reference, [path.join(out, 'script.txt'), voice, out], { cwd: out, stdio: ['ignore', 'ignore', 'inherit'] }).on('exit', done));
  if (code !== 0) { console.log(`${name}: the reference failed with ${code}`); failed++; continue; }
  const tolerance = TOLERANCE + run(folder, path.join(out, 'script.txt'), voice, out).most;

  const a = streams(path.join(out, 'reference.txt')), b = streams(path.join(out, 'plugin.txt'));
  const problems = [];
  let messages = 0;
  for (const kind of new Set([...Object.keys(a), ...Object.keys(b)])) {
    const x = a[kind] ?? [], y = b[kind] ?? [];
    messages += x.length;
    const at = x.findIndex((l, i) => l !== y[i]);
    if (at >= 0 || x.length !== y.length) {
      const i = at >= 0 ? at : x.length;
      problems.push(`${kind}: ${x.length} and ${y.length}; the first that differs: [${x[i]}] and [${y[i]}]`);
    }
  }

  const s16 = (f) => { const d = fs.readFileSync(path.join(out, f)); return new Int16Array(d.buffer, d.byteOffset, d.length >> 1); };
  const p = s16('reference.raw'), q = s16('plugin.raw');
  let most = 0, where = 0, over = 0, energy = 0, error = 0;
  if (p.length !== q.length) problems.push(`the sound is ${p.length} and ${q.length} long`);
  for (let i = 0; i < Math.min(p.length, q.length); i++) {
    const d = Math.abs(p[i] - q[i]);
    energy += p[i] * p[i];
    error += d * d;
    if (d > tolerance) over++;
    if (d > most) { most = d; where = i; }
  }
  if (over) problems.push(`${over} of ${p.length} samples differ by more than ${tolerance}, the most in frame ${Math.floor(where / 1920)} by ${most}`);
  const snr = energy ? (error ? `${(10 * Math.log10(energy / error)).toFixed(1)} dB below` : 'none') : 'silence';
  console.log(`${problems.length ? 'FAIL' : 'ok  '} ${name}: ${messages} messages, ${p.length / 1920} frames, largest difference ${most} of ${tolerance} allowed, error ${snr}`);
  for (const problem of problems) console.log(`     ${problem}`);
  if (problems.length) failed++;
}
console.log(failed ? `${failed} of ${names.length} failed` : `all ${names.length} are the same`);
process.exit(failed ? 1 : 0);
