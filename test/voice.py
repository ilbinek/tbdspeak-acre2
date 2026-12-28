"""Makes something like speech, 48 kHz s16 mono, for the tests: voice.py <file>"""
import math, random, struct, sys

random.seed(5)
out, phase = [], 0.0
for i in range(48000 * 5):
    t = i / 48000
    pitch = 120 + 30 * math.sin(2 * math.pi * 0.7 * t) + 8 * math.sin(2 * math.pi * 5 * t)
    phase += pitch / 48000
    loud = max(0.0, math.sin(2 * math.pi * 1.9 * t)) ** 0.5 * (0.55 + 0.45 * math.sin(2 * math.pi * 0.31 * t))
    v = sum(math.sin(2 * math.pi * k * phase) / (1 + abs(k * pitch - 600 - 300 * math.sin(2 * math.pi * 0.9 * t)) / 250) for k in range(1, 24))
    hiss = random.uniform(-1, 1) * max(0.0, math.sin(2 * math.pi * 1.9 * t + 2.5)) ** 4 * 0.35
    out.append(int(max(-32000, min(32000, 32000 * (loud * v * 0.28 + hiss)))))
open(sys.argv[1], "wb").write(struct.pack("<%dh" % len(out), *out))
