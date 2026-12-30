#!/usr/bin/env python3
# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later

"""icons.py DIR: draws the icons and the pictures of the installer from
assets/icons/*.svg, with rsvg-convert."""
import pathlib, struct, subprocess, sys, zlib

top = pathlib.Path(__file__).resolve().parents[2] / 'assets/icons'
out = pathlib.Path(sys.argv[1])


def png(svg, w, h=None):
    return subprocess.run(['rsvg-convert', '-w', str(w), '-h', str(h or w)], input=svg.encode(), stdout=subprocess.PIPE, check=True).stdout


def pixels(b):
    """The rows of a PNG of rsvg-convert (8 bits, RGBA or RGB), as BGRA."""
    at, data, w, h, n = 8, b'', 0, 0, 4
    while at < len(b):
        size, kind = struct.unpack('>I4s', b[at:at + 8])
        body = b[at + 8:at + 8 + size]
        if kind == b'IHDR':
            w, h, bits, color, _, _, lace = struct.unpack('>IIBBBBB', body)
            assert bits == 8 and color in (2, 6) and not lace
            n = 4 if color == 6 else 3
        elif kind == b'IDAT':
            data += body
        at += 12 + size
    raw, rows, last = zlib.decompress(data), [], bytes(w * n)
    for y in range(h):
        how, r = raw[y * (w * n + 1)], bytearray(raw[y * (w * n + 1) + 1:(y + 1) * (w * n + 1)])
        for i in range(w * n):
            a, b_, c = r[i - n] if i >= n else 0, last[i], last[i - n] if i >= n else 0
            p = a + b_ - c
            paeth = min((abs(p - a), 0, a), (abs(p - b_), 1, b_), (abs(p - c), 2, c))[2]
            r[i] = (r[i] + (0, a, b_, (a + b_) // 2, paeth)[how]) & 255
        last = bytes(r)
        rows.append(b''.join(bytes((r[x + 2], r[x + 1], r[x], r[x + 3] if n == 4 else 255)) for x in range(0, w * n, n)))
    return w, h, rows


def ico(name, svg, sizes):
    """256 is a PNG inside, as Windows wants it; the others are bitmaps, which everything reads."""
    parts = []
    for s in sizes:
        b = png(svg, s)
        if s < 256:
            _, _, rows = pixels(b)
            mask = bytes((s + 31) // 32 * 4) * s
            b = struct.pack('<IiiHHIIiiII', 40, s, 2 * s, 1, 32, 0, 4 * s * s + len(mask), 0, 0, 0, 0) + b''.join(reversed(rows)) + mask
        parts.append(b)
    at, head = 6 + 16 * len(parts), struct.pack('<HHH', 0, 1, len(parts))
    for s, b in zip(sizes, parts):
        head += struct.pack('<BBBBHHII', s & 255, s & 255, 0, 0, 1, 32, len(b), at)
        at += len(b)
    (out / name).write_bytes(head + b''.join(parts))


def bmp(name, svg, w, h):
    _, _, rows = pixels(png(svg, w, h))
    body = b''.join(b''.join(r[x:x + 3] for x in range(0, 4 * w, 4)) + bytes(-3 * w % 4) for r in reversed(rows))
    (out / name).write_bytes(struct.pack('<2sIHHI', b'BM', 54 + len(body), 0, 0, 54) + struct.pack('<IiiHHIIiiII', 40, w, h, 1, 24, 0, len(body), 0, 0, 0, 0) + body)


out.mkdir(parents=True, exist_ok=True)
app = (top / 'enlace-vpn.svg').read_text()
ico('elo.ico', app, (16, 20, 24, 32, 40, 48, 64, 96, 128, 256))
for state in ('off', 'online', 'call', 'sharing', 'call-sharing'):
    # an icon next to the clock is small: less empty space around it than on Linux
    svg = (top / f'enlace-vpn-{state}-symbolic.svg').read_text()
    assert 'viewBox="0 0 22 22" width="22" height="22"' in svg and '#fcfcfc' in svg
    svg = svg.replace('viewBox="0 0 22 22" width="22" height="22"', 'viewBox="0 .8 21.4 21.4"' if 'call' in state else 'viewBox="1.4 1.4 19.7 19.7"')
    for where, color in (('dark', '#fcfcfc'), ('light', '#1b1b1b')):
        ico(f'{state}-{where}.ico', svg.replace('#fcfcfc', color).replace('opacity=".45"', 'opacity=".5"'), (16, 20, 24, 28, 32, 40, 48, 64))

# the installer: the logo on the background of the window
logo = app[app.index('<defs>'):app.rindex('</svg>')]
bmp('side.bmp', f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 191 362"><rect width="191" height="362" fill="#1b1c20"/><g transform="translate(47.5 122) scale(1.5)">{logo}</g></svg>', 191, 362)
bmp('head.bmp', f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 175 66"><rect width="175" height="66" fill="#fff"/><g transform="translate(120 9) scale(.75)">{logo}</g></svg>', 175, 66)
