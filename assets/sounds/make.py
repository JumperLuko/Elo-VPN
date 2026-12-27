#!/usr/bin/env python3
# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later

"""The sounds of Elo, put together from recordings of real instruments.

  make.py FOLDER_WITH_THE_RECORDINGS      writes message, calling, ringing, joined and online.opus

Every note is somebody playing: a kalimba from Tanzania, hand chimes, a marimba,
a small shaker and a wooden block, from the Versilian Community Sample Library
(https://github.com/sgossner/VCSL, CC0 1.0). Nothing here is synthesized; a
note is only moved to the right pitch, as a tape would do it. They all share one
idea: two notes that join, D and A, a fifth apart.

The recordings go in FOLDER with their path in the library as the name, "__"
in the place of "/". Needs numpy and ffmpeg."""
import glob, math, subprocess, sys
from pathlib import Path
import numpy as np
R = 48000
SRC, OUT = Path(sys.argv[1]), Path(__file__).parent
NOTE = {n: i for i, n in enumerate('C C# D D# E F F# G G# A A# B'.split())}
hz = lambda n: 440 * 2 ** ((NOTE[n[:-1]] + 12 * (int(n[-1]) + 1) - 69) / 12)
# what each recording really sounds like, measured
KALIMBA = {'C#4_k5': 557.4, 'D#4_k20': 627.5, 'F4_k3': 709.2, 'G4_k22': 799.3, 'B4_k23': 963.7, 'G2_k15': 200.3}
CHIME = {'A4': 880.7, 'C5': 1047.2, 'D4': 587.4, 'D5': 1173.0, 'E4': 660.3, 'F#4': 742.1, 'F#5': 1481.7}
MARIMBA = {'C2': 130.9, 'G2': 195.9, 'B2': 247.4, 'F3': 349.2, 'C4': 524.6, 'G4': 783.0}
def load(pattern, speed=1.0):
    f = sorted(p for p in glob.glob(str(SRC / '*')) if pattern in p)[0]
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', f, '-af', f'aresample={R},asetrate={R * speed:.3f},aresample={R}:resampler=swr', '-ac', '2', '-f', 'f32le', '-'], capture_output=True, check=True).stdout
    x = np.frombuffer(raw, np.float32).reshape(-1, 2).astype(np.float64)
    at = int(np.argmax(np.abs(x).max(1) > .04 * np.abs(x).max())); x = x[max(0, at - 48):]
    x[:48] *= np.linspace(0, 1, 48)[:, None]
    return x / np.abs(x).max()
def near(table, name): return min(table, key=lambda k: abs(math.log2(hz(name) / table[k])))
def kalimba(n): k = near(KALIMBA, n); return load(f'MBira3_pluck_Main_{k}_', hz(n) / KALIMBA[k])
def chime(n): k = near(CHIME, n); return load(f'Hand Chimes__sus_{k}_', hz(n) / CHIME[k])
def marimba(n): k = near(MARIMBA, n); return load(f'Outrigger_{k}_med', hz(n) / MARIMBA[k])
def mix(seconds, notes, fade=.5):
    b = np.zeros((int(seconds * R), 2))
    for at, x, gain, pan in notes:
        i = int(at * R); n = min(len(x), len(b) - i)
        b[i:i + n] += x[:n] * gain * np.array([min(1, 1 - pan), min(1, 1 + pan)])
    n = int(fade * R); b[-n:] *= (np.cos(np.linspace(0, math.pi, n)) * .5 + .5)[:, None]
    return b
def save(name, x, peak):
    x = x / np.abs(x).max() * 10 ** (peak / 20)
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'f32le', '-ar', str(R), '-ac', '2', '-i', '-', '-c:a', 'libopus', '-b:a', '80k', '-vbr', 'on', '-map_metadata', '-1', '-fflags', '+bitexact', str(OUT / f'{name}.opus')], input=x.astype(np.float32).tobytes(), check=True)
shake = [load(f'Mid_ShakerLowFaster_{d}_rr{r}') for r in (1, 2) for d in ('Down', 'Up')]
tap = load('wood_click_pp_rr1')

# a message: two notes that join, and a chime that stays for a moment
save('message', mix(1.15, [(0, kalimba('D5'), .8, -.15), (.115, kalimba('A5'), 1, .15), (.115, chime('A5'), .32, .1), (.115, chime('D6'), .1, -.2)], .55), -7)

# calling: the same two notes, far apart and soft, while the friend does not answer
save('calling', mix(3.4, [(0, chime('D5'), .8, -.2), (.42, chime('A5'), .62, .2), (0, marimba('D3'), .5, 0), (.84, marimba('A3'), .34, 0), (1.26, tap, .07, .3)], 1.2), -14)

# ringing: they turn into a small dance, with the hands on a shaker
b = 60 / 126 / 2 # half a beat
tune = 'D5 A5 F#5 A5 B5 A5 F#5 D5 E5 A5 F#5 A5 D6 A5'.split()
low = [(0, 'D3'), (3, 'A3'), (4, 'G3'), (7, 'D3'), (8, 'A3'), (11, 'E3'), (12, 'D3')]
save('ringing', mix(4.6, [(i * b, kalimba(n), 1 if i % 4 == 0 else .74, .18 * (-1) ** i) for i, n in enumerate(tune)] + [(i * b, marimba(n), .62, 0) for i, n in low]
     + [(i * b, shake[i % 4], .26 if i % 4 == 2 else .13, .35) for i in range(14)] + [(12 * b, chime('D6'), .3, -.2), (12 * b, chime('F#6'), .16, .25)], 1.0), -5)

# somebody came into the call: a knock on wood and the two notes on a marimba, low and
# short, under the voices of who is talking
save('joined', mix(.8, [(0, tap, .3, 0), (.02, marimba('D4'), .8, -.12), (.13, marimba('A4'), 1, .12), (.13, kalimba('A4'), .35, .12)], .4), -13)

# a friend came online: the same two notes far above, only chimes, soft
save('online', mix(1.5, [(0, chime('A5'), .55, -.2), (.16, chime('D6'), .75, .2), (.16, kalimba('D6'), .22, .2)], .9), -13)
