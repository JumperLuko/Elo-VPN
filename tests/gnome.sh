#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The window in a real GNOME on Wayland, which nobody sees, with a mouse that
# clicks: gnome.sh PACKAGE.rpm. In a container of Fedora with podman, as root.
# Qt alone, without a desktop, does not show what goes wrong only there.
set -e
rpm=$(realpath "$1"); cd "$(dirname "$0")"
printf 'FROM registry.fedoraproject.org/fedora:44\nRUN dnf install -y systemd curl openssl polkit procps-ng dbus-daemon gnome-shell python3-gobject qt6-qtwayland qt6-qtwayland-adwaita-decoration qt6-qtbase-gui glibc-langpack-en abattis-cantarell-vf-fonts xdg-desktop-portal-gnome\nSTOPSIGNAL SIGRTMIN+3\nCMD ["/usr/lib/systemd/systemd"]\n' | podman build -q -t elo-gnome - >/dev/null
podman rm -ft0 elo-gnome >/dev/null 2>&1 || :
podman run -d --name elo-gnome --systemd=always --cap-add NET_ADMIN,NET_RAW,SYS_ADMIN,AUDIT_WRITE,AUDIT_CONTROL,SYS_RESOURCE,SYS_NICE $PODMAN_ARGS -v "$PWD:/t:ro" -v "$rpm:/enlace.rpm:ro" elo-gnome >/dev/null
sleep 6
podman exec elo-gnome sh -c 'dnf install -y /enlace.rpm >/tmp/log 2>&1 || cat /tmp/log; enlaced name Luko; enlaced create Casa' >/dev/null
podman exec -e LANG=en_US.UTF-8 -e HOME=/root -e XDG_RUNTIME_DIR=/run/user/0 -e XDG_CURRENT_DESKTOP=GNOME -e XDG_SESSION_TYPE=wayland elo-gnome timeout 240 dbus-run-session sh -c '
  mkdir -p $XDG_RUNTIME_DIR; chmod 700 $XDG_RUNTIME_DIR
  gsettings set org.gnome.desktop.interface enable-animations false; gsettings set org.gnome.desktop.interface enable-hot-corners false; gsettings set org.gnome.desktop.notifications show-banners false
  gnome-shell --headless --wayland --unsafe-mode --virtual-monitor 1920x1200 >/tmp/shell.log 2>&1 &
  for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do sleep 1; [ -e $XDG_RUNTIME_DIR/wayland-0 ] && break; done; sleep 3
  WAYLAND_DISPLAY=wayland-0 python3 /t/gnome.py' 2>/dev/null | tee /tmp/elo-gnome.out | grep -E '^(PASS|FAIL|INFO)' || :
podman rm -ft0 elo-gnome >/dev/null
grep -q ^PASS /tmp/elo-gnome.out && ! grep -q ^FAIL /tmp/elo-gnome.out && grep -q '^END' /tmp/elo-gnome.out
