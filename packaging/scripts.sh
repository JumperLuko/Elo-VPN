# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# What the packages run when they are installed and removed. build.sh copies
# these functions into the scripts of each format.
enlace_1x() { # before an update. Up to 1.8.0 the service had the names of Elo: what it saved stays in /var/lib/elo
  unit=/usr/lib/systemd/system/elo.service
  grep -qs '^Description=Enlace' $unit || return 0 # the one of Elo, that is beside this one, or none
  if [ -d /run/systemd/system ]; then systemctl stop elo.socket elo.service || :; fi
  systemctl disable elo.socket elo.service >/dev/null 2>&1 || :
  if [ -e /etc/udev/rules.d/70-elo-pads.rules ]; then mv /etc/udev/rules.d/70-elo-pads.rules /etc/udev/rules.d/70-enlace-pads.rules || :; fi
}
elo_start() { # the first time
  systemctl enable enlace.socket >/dev/null 2>&1 || :
  if [ -d /run/systemd/system ]; then
    systemctl daemon-reload || :
    systemctl start enlace.socket || :
    if command -v nmcli >/dev/null 2>&1; then nmcli general reload conf >/dev/null 2>&1 || :; fi
  fi
}
elo_renew() { # a new version: the tray icon and the window call the service again
  systemctl enable enlace.socket >/dev/null 2>&1 || :
  if [ -d /run/systemd/system ]; then
    # both at once: a tray icon that calls in between would start the service,
    # and systemd does not open a socket whose service already runs
    systemctl stop enlace.socket enlace.service || :
    systemctl daemon-reload || :
    systemctl start enlace.socket || :
    if grep -qs -e --stay /etc/enlace/service.env; then systemctl -q enable enlace.service; systemctl start enlace.service || :; fi
  fi
}
elo_serve() { # enlace-server, the first time: on with the PC, for ever. "server off" leaves the file there, empty
  [ ! -e /etc/enlace/service.env ] || return 0
  mkdir -p /etc/enlace && echo ELOD_ARGS=--stay >/etc/enlace/service.env
  systemctl enable enlace.service >/dev/null 2>&1 || :
  if [ -d /run/systemd/system ]; then systemctl start enlace.service || :; fi
}
elo_stop() {
  # the permission for controllers, when somebody gave it
  if [ -e /etc/udev/rules.d/70-enlace-pads.rules ]; then /usr/lib/enlace/enlace-pads off >/dev/null 2>&1 || rm -f /etc/udev/rules.d/70-enlace-pads.rules; fi
  if [ -d /run/systemd/system ]; then systemctl stop enlace.socket enlace.service || :; fi
  systemctl disable enlace.socket enlace.service >/dev/null 2>&1 || :
  rm -f /etc/enlace/service.env; rmdir /etc/enlace 2>/dev/null || :
}
elo_gone() {
  if [ -d /run/systemd/system ]; then systemctl daemon-reload || :; fi
}
