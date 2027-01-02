#!/bin/sh
# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Pictures of the window in every state, never on the screen: shots.sh DIR
cd "$(dirname "$0")/.." || exit 1
D=$1; mkdir -p "$D/data/icons/hicolor/scalable/apps"; cp assets/icons/*.svg "$D/data/icons/hicolor/scalable/apps/"
shot() {
  python3 tests/fake_service.py "$D/$2.sock" "$1" >/dev/null & f=$!; sleep .5
  env -u WAYLAND_DISPLAY -u DISPLAY -u LC_ALL -u LC_MESSAGES LANG=$3 XDG_DATA_DIRS="$D/data:/usr/share" QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=$4 \
    ELO_SOCK="$D/$2.sock" ELO_SHOT="$D/$2" ELO_SHOT_MS=700 XDG_CONFIG_HOME="$D/cfg" timeout 20 build/enlace-window 2>&1 | grep -v "QStandardPaths\|This plugin" | head -5; kill $f
}
shot full pt pt_BR.UTF-8 kde & shot empty empty en_US.UTF-8 kde & shot off off pt_BR.UTF-8 kde & shot full plain en_US.UTF-8 none & shot full-code code pt_BR.UTF-8 kde & shot full-heard heard pt_BR.UTF-8 kde & shot full-fresh fresh en_US.UTF-8 kde & wait
ls "$D" | grep png
