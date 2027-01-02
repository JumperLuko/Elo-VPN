#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The screen of a real GNOME, by the graphics card and by plain memory, with a window
# that is bent all the time: grab.sh, after make build/t_capture build/enlace-grab
# build/pretend/enlace-grab. In a container of Fedora with podman, as root. The card is
# the vgem of the kernel, which has no card: what is only of a real driver is not seen here.
set -e
cd "$(dirname "$0")/.."
modprobe vgem; t=$(mktemp -d); trap 'rm -r "$t"; podman rm -ft0 enlace-grab >/dev/null 2>&1 || :' EXIT
cp build/t_capture build/enlace-grab "$t"; cp build/pretend/enlace-grab "$t/pretend"; gcc -shared -fPIC -o "$t/card.so" tests/gnome_card.c -ldl
printf 'FROM registry.fedoraproject.org/fedora:44\nRUN dnf install -y systemd polkit procps-ng dbus-daemon gnome-shell python3-gobject pipewire wireplumber mesa-dri-drivers mesa-libgbm qt6-qtbase-gui pulseaudio-libs opus libX11 glibc-langpack-en\nSTOPSIGNAL SIGRTMIN+3\nCMD ["/usr/lib/systemd/systemd"]\n' | podman build -q -t enlace-grab - >/dev/null
podman run -d --name enlace-grab --systemd=always --privileged -v "$PWD/tests:/s:ro" -v "$t:/t" enlace-grab >/dev/null; sleep 6
timeout -k 5 300 podman exec -e MORE="$MORE" -e LANG=en_US.UTF-8 -e HOME=/root -e XDG_RUNTIME_DIR=/run/user/0 -e XDG_CURRENT_DESKTOP=GNOME -e XDG_SESSION_TYPE=wayland enlace-grab timeout 240 dbus-run-session bash -c '
  mkdir -p $XDG_RUNTIME_DIR; chmod 700 $XDG_RUNTIME_DIR; cd /t
  # the kernel makes room for pictures without a card only at the other door of vgem
  r=$(ls /sys/bus/platform/devices/vgem/drm /sys/devices/faux/vgem/drm 2>/dev/null | grep render); c=$(ls /sys/bus/platform/devices/vgem/drm /sys/devices/faux/vgem/drm 2>/dev/null | grep card)
  rm /dev/dri/$r; mknod -m 666 /dev/dri/$r c 226 ${c#card}
  pipewire >/dev/null 2>&1 & sleep 1; wireplumber >/dev/null 2>&1 & sleep 1; python3 /s/gnome_portal.py >portal.log 2>&1 &
  LD_PRELOAD=/t/card.so gnome-shell --headless --wayland --unsafe-mode --virtual-monitor 1920x1080 >shell.log 2>&1 &
  for i in $(seq 20); do sleep 1; [ -e $XDG_RUNTIME_DIR/wayland-0 ] && break; done; sleep 5
  export WAYLAND_DISPLAY=wayland-0 QT_QPA_PLATFORM=offscreen RED=1; python3 /s/gnome_bend.py
  conf=~/.config/enlace/enlace.conf
  one() { local n=$1 card=$2 red=$3 left=$4; shift 4; rm -f $conf; env "$@" timeout 60 ./t_capture ${S:-4} "" pic.png >out 2>&1; local r frames how stays=no
    r=$(sed -n "s/^red: //p" out) frames=$(sed -n "s/^frames: \([0-9]*\),.*/\1/p" out) how=$(grep -c "on the card" out) how=$((how > 0)) back=$(grep -c "in memory" out); grep -q "^grab=" $conf 2>/dev/null && stays=yes
    local all="$r red, $frames pictures, $how/$back, written down: $stays"
    if [ "$how/$back" = $card ] && [ $stays = $left ] && [ "${frames:-0}" -gt 0 ] && { [ $red = any ] || [ "${r:-0}" -gt 230000 ]; }; then echo "PASS grab: $n ($all)"; else echo "FAIL grab: $n ($all)"; tail -5 out; fi; }
  one "read by OpenGL: whole" 1/0 whole no ${GL:-A=1}
  one "a pretended reader: whole" 1/0 whole no GRAB_PRETEND=/t/pretend
  S=10 one "and for longer" 1/0 whole no GRAB_PRETEND=/t/pretend
  one "30 a second" 1/0 whole no GRAB_PRETEND=/t/pretend FPS=30
  one "for the remote access" 1/0 whole no GRAB_PRETEND=/t/pretend AWAY=1
  one "the card refuses: on in memory" 1/1 any no GRAB_PRETEND=/t/pretend GRAB_REFUSE=1
  one "it crashes: on in memory" 1/1 any yes GRAB_PRETEND=/t/pretend GRAB_CRASH=10
  one "it hangs: on in memory" 1/1 any yes GRAB_PRETEND=/t/pretend GRAB_HANG=10
  one "nothing to read with: in memory" 0/1 any no GRAB_PRETEND=/none
  env GRAB_PRETEND=/none timeout 40 ./t_capture 3 "" pic.png 2>/dev/null | sed -n "s/^red: /INFO with GNOME painting it again, red: /p"
  rpm -q gnome-shell mesa-dri-drivers | sed "s/^/INFO /"; [ -z "$MORE" ] || { env ${GL:-A=1} timeout 40 ./t_capture 2; cat portal.log; grep -v "^$" shell.log | tail -20; }; echo END' 2>/dev/null | tee "$t/all" | grep -E '^(PASS|FAIL|INFO)' || :
[ -z "$MORE" ] || cat "$t/all"
grep -q '^PASS' "$t/all" && ! grep -q '^FAIL' "$t/all" && grep -q '^END' "$t/all"
