# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later

"""Damaged files of every kind: enlace-media may refuse them, but it always
answers, never hangs and never brings anything down.
  fuzz_media.py build/enlace-media DIR [ROUNDS]"""
import concurrent.futures as cf, os, random, shutil, sys, tempfile, time
ROUNDS = int(sys.argv[3]) if len(sys.argv) > 3 else 12; args = sys.argv[1:3]; sys.argv = ['x', *args]
exec(open(os.path.dirname(os.path.abspath(__file__)) + '/t_media.py').read().replace('main(); sys.exit(bool(bad))', ''))
tmp = tempfile.mkdtemp(); count = {}
def one(n, seed):
    r = random.Random(f'{n}{seed}'); b = bytearray(open(f'{DIR}/{n}', 'rb').read()); how = seed % 4
    if how == 0: b = b[:r.randrange(1, len(b))]
    elif how == 1:
        for _ in range(max(1, len(b) // 2000)): b[r.randrange(len(b))] = r.randrange(256)
    elif how == 2: # the head, where the sizes are
        for _ in range(8): b[r.randrange(min(len(b), 1500))] = r.choice([0, 1, 0x7f, 0x80, 0xff, r.randrange(256)])
    else: k = r.randrange(len(b)); b[k:k + r.randrange(1, 4000)] = bytes(r.randrange(256) for _ in range(r.randrange(1, 4000)))
    p = f'{tmp}/{seed}-{n}'; open(p, 'wb').write(b); t = time.time(); m = Media(p); k = 0
    if m.info and m.info[0] == 'I':
        for i in range(40):
            x = m.ask('V', i % 4, 160, 90) if m.info[6] & 1 else m.ask('A', w=4800)
            if not x or x[0] in 'eE': break
            k += 1
            if i == 20: m.ask('S', 0, at=r.randrange(3000000))
    c = m.end(); os.unlink(p); return n, seed, c, time.time() - t, k
with cf.ThreadPoolExecutor(max(2, (os.cpu_count() or 4) - 2)) as x: all_ = [f.result() for f in [x.submit(one, n, s) for n in FILES for s in range(ROUNDS)]]
shutil.rmtree(tmp); slow = max(all_, key=lambda r: r[3]); odd = [r for r in all_ if r[2] not in (0, 4)]
ok(f'{len(all_)} damaged files', not [r for r in odd if r[2] == 'hangs'] and slow[3] < 15, f'{sum(r[4] > 0 for r in all_)} still showed something, slowest {slow[3]:.1f} s ({slow[0]}), fell {len(odd)} {odd[:5]}')
sys.exit(bool(bad))
