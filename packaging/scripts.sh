# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# What the packages run when they are installed and removed. build.sh copies
# these functions into the scripts of each format.
elo_start() { # the first time
  systemctl enable elo.socket >/dev/null 2>&1 || :
  if [ -d /run/systemd/system ]; then
    systemctl daemon-reload || :
    systemctl start elo.socket || :
    if command -v nmcli >/dev/null 2>&1; then nmcli general reload conf >/dev/null 2>&1 || :; fi
  fi
}
elo_renew() { # a new version: the tray icon and the window call the service again
  systemctl enable elo.socket >/dev/null 2>&1 || :
  if [ -d /run/systemd/system ]; then
    # both at once: a tray icon that calls in between would start the service,
    # and systemd does not open a socket whose service already runs
    systemctl stop elo.socket elo.service || :
    systemctl daemon-reload || :
    systemctl start elo.socket || :
    if grep -qs -e --stay /etc/enlace/service.env; then systemctl start elo.service || :; fi
  fi
}
elo_serve() { # enlace-server, the first time: on with the PC, for ever. "server off" leaves the file there, empty
  [ ! -e /etc/enlace/service.env ] || return 0
  mkdir -p /etc/enlace && echo ELOD_ARGS=--stay >/etc/enlace/service.env
  systemctl enable elo.service >/dev/null 2>&1 || :
  if [ -d /run/systemd/system ]; then systemctl start elo.service || :; fi
}
elo_stop() {
  # the permission for controllers, when somebody gave it
  if [ -e /etc/udev/rules.d/70-elo-pads.rules ]; then /usr/lib/elo/elo-pads off >/dev/null 2>&1 || rm -f /etc/udev/rules.d/70-elo-pads.rules; fi
  if [ -d /run/systemd/system ]; then systemctl stop elo.socket elo.service || :; fi
  systemctl disable elo.socket elo.service >/dev/null 2>&1 || :
  rm -f /etc/enlace/service.env; rmdir /etc/enlace 2>/dev/null || :
}
elo_gone() {
  if [ -d /run/systemd/system ]; then systemctl daemon-reload || :; fi
}
