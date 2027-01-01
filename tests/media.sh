#!/bin/sh
# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# media.sh: what reads pictures, videos and sound, and the player of the chat,
# with files of every kind. It sees no sound card and no screen of this PC.
cd "$(dirname "$0")/.." || exit 1
box() { env -u WAYLAND_DISPLAY -u DISPLAY -u PULSE_SERVER -u DBUS_SESSION_BUS_ADDRESS bwrap --dev-bind / / --dev /dev --proc /proc --tmpfs /run/user --tmpfs /tmp --unshare-net --setenv XDG_RUNTIME_DIR /tmp --setenv HOME /tmp --setenv QT_QPA_PLATFORM offscreen "$@"; }
# with a sound card that is not there, whose sound can be heard, and without any
heard='(pipewire & sleep .4; wireplumber & pipewire-pulse & sleep .8) >/dev/null 2>&1
  pactl load-module module-null-sink sink_name=t >/dev/null 2>&1 && pactl set-default-sink t && export ELO_HEARD=1 || echo "INFO player: no PipeWire here, nothing is heard"
  build/t_media build/samples $BRIEF; r=$?; trap "" TERM; kill -9 -1; exit $r'
[ -n "${ONLY:-}" ] && { box --unshare-pid sh -c "$heard"; exit; }
box python3 tests/t_media.py build/enlace-media build/samples > build/t_media.1 2>&1 & a=$!
box python3 tests/fuzz_media.py build/enlace-media build/samples ${1:-12} > build/t_media.2 2>&1 & b=$!
box --unshare-pid sh -c "$heard" > build/t_media.3 2>&1 & c=$!
echo leak:ma_init_pa_mainloop > build/t_media.quiet # miniaudio forgets a context when there is no server
box --setenv LSAN_OPTIONS suppressions=$PWD/build/t_media.quiet build/t_media build/samples > build/t_media.4 2>&1 & d=$!
bad=0; for p in $a $b $c $d; do wait $p || bad=1; done
cat build/t_media.1 build/t_media.2 build/t_media.3; grep -v "^PASS" build/t_media.4
[ $bad = 0 ] && echo "media: all passed" || echo "media: something FAILED"; exit $bad
