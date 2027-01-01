#!/usr/bin/env python3
# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later

"""Makes docs/images/tour.gif and docs/images/social.png from the pictures of
the README. Needs Pillow, ffmpeg, rsvg-convert and Noto Sans: docs/tools/tour.py"""
import pathlib, subprocess, tempfile
from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parents[2]
IMG = ROOT / "docs/images"
BG, TEXT, SOFT, LINE = (17, 18, 20), (244, 244, 246), (160, 163, 171), (52, 54, 61)
W, H, FPS = 960, 540, 10


def font(size, bold=False):
    return ImageFont.truetype(f"/usr/share/fonts/noto/NotoSans-{'Bold' if bold else 'Regular'}.ttf", size)


def icon(size):
    with tempfile.NamedTemporaryFile(suffix=".png") as t:
        subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size), "-o", t.name, ROOT / "assets/icons/enlace-vpn.svg"], check=True)
        return Image.open(t.name).convert("RGBA").copy()


def shot(name, w, h):
    p = Image.open(IMG / name).convert("RGB")
    p.thumbnail((w, h), Image.LANCZOS)
    return p


def paste(im, p, x, y, r=14):
    m = Image.new("L", (p.width * 4, p.height * 4))
    ImageDraw.Draw(m).rounded_rectangle((0, 0, m.width - 1, m.height - 1), r * 4, fill=255)
    im.paste(p, (x, y), m.resize(p.size, Image.LANCZOS))
    ImageDraw.Draw(im).rounded_rectangle((x - 1, y - 1, x + p.width, y + p.height), r, outline=LINE)


def scene(title, text, name, step=None):
    im = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(im)
    wide = name == "group.png"
    p = shot(name, 600 if wide else 420, 480)
    paste(im, p, W - p.width - (30 if wide else 70), (H - p.height) // 2)
    y = 190
    if step:
        d.text((50, y - 34), step, font=font(17), fill=SOFT)
    d.multiline_text((50, y), title, font=font(30, True), fill=TEXT, spacing=4)
    y = d.multiline_textbbox((50, y), title, font=font(30, True), spacing=4)[3]
    d.multiline_text((50, y + 18), text, font=font(18), fill=SOFT, spacing=6)
    return im


def tour():
    end = Image.new("RGB", (W, H), BG)
    i = icon(110)
    end.paste(i, ((W - 110) // 2, 120), i)
    d = ImageDraw.Draw(end)
    for y, s, f, c in ((275, "Elo VPN", font(42, True), TEXT), (325, "Free and open source, for Linux and Windows", font(20), SOFT),
                       (385, "github.com/Kxinha/Elo-VPN", font(20, True), TEXT)):
        d.text((W // 2, y), s, font=f, fill=c, anchor="mm")
    scenes = [
        (scene("Your friends,\none local network", "Play LAN games and share\nfiles from different homes.", "window.png"), 26),
        (scene("Your friend\nsends a code", "No account, no e-mail.\nThe code says nothing\nabout them.", "join.png", "Step 1"), 24),
        (scene("You send back\nan invitation", "Only the Elo of that\nfriend can open it.", "invite.png", "Step 2"), 24),
        (scene("Chat and\nsend files", "Any size, straight from\none PC to the other.", "chat.png"), 24),
        (scene("Call and share\nyour screens", "Up to 120 fps,\nwith sound.", "group.png"), 28),
        (end, 22),
    ]
    with tempfile.TemporaryDirectory() as t:
        n = 0
        for k, (im, hold) in enumerate(scenes):
            nxt = scenes[(k + 1) % len(scenes)][0]
            for f in [im] * hold + [Image.blend(im, nxt, a) for a in (.33, .67)]:
                f.save(f"{t}/{n:04}.png")
                n += 1
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-framerate", str(FPS), "-i", f"{t}/%04d.png", "-filter_complex",
                        "split[a][b];[a]palettegen=max_colors=192:stats_mode=full[p];[b][p]paletteuse=dither=none:diff_mode=rectangle",
                        "-loop", "0", IMG / "tour.gif"], check=True)


def social():
    im = Image.new("RGB", (1280, 640), BG)
    d = ImageDraw.Draw(im)
    p = shot("window.png", 400, 560)
    paste(im, p, 1280 - p.width - 90, 40, 18)
    i = icon(96)
    im.paste(i, (80, 110), i)
    d.text((196, 158), "Elo VPN", font=font(56, True), fill=TEXT, anchor="lm")
    d.multiline_text((80, 250), "Your friends,\none local network.", font=font(50, True), fill=TEXT, spacing=6)
    d.multiline_text((80, 415), "Direct and encrypted by WireGuard.\nNo account. No company in the middle.\nOpen source, for Linux and Windows.", font=font(26), fill=SOFT, spacing=10)
    im.save(IMG / "social.png", optimize=True)


tour()
social()
