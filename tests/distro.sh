# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Runs inside each container of distros.sh. /t has the releases old and new,
# bad (package changed after the signature) and forged (signed by another key).
d=$1
ok() { n=$1; shift; if "$@"; then echo "PASS $d: $n"; else echo "FAIL $d: $n"; tail -n 8 /tmp/log 2>/dev/null | sed 's/^/     /'; fi; }
wait_() { for _ in $(seq "$1"); do sh -c "$2" >/dev/null 2>&1 && return 0; sleep .25; done; return 1; }
wait_ 120 "systemctl is-system-running | grep -E 'running|degraded'"
export ENLACE_SERVER=0 ENLACE_NO_START=1 ELO_NO_START=1 LANG=C.UTF-8
inst() { ENLACE_URL=file:///t/$1 sh /t/$1/install.sh >/tmp/log 2>&1; }
ok "tampered release is refused" sh -c '! ENLACE_URL=file:///t/forged sh /t/old/install.sh >/tmp/log 2>&1 && grep -q "signature" /tmp/log'
# who had Elo keeps everything
ok "Elo is there first" sh -c 'curl -fsSL https://raw.githubusercontent.com/Kxinha/Elo-VPN/main/install.sh | sh >/tmp/log 2>&1 && elod --version | grep -q "^elo "'
wait_ 60 "elod status | grep '\"on\":true'"; elod create Before >/dev/null; elod status | grep -o '"ip":"[^"]*"' >/tmp/before
ok "installs, in the place of Elo" inst old
v=$(elod --version | cut -d' ' -f2)
ok "the part in Rust works here" sh -c '[ "$(elod --check)" = ok ]'
ok "service answers" wait_ 60 "elod status | grep '\"on\":true.*\"error\":\"\"'"
ok "address and network of Elo are still there" sh -c 'elod status | grep -F "$(head -n 1 /tmp/before)" | grep -q "\"name\":\"Before\""'
ok "socket enabled" systemctl -q is-enabled elo.socket
ok "network is there" sh -c 'ip -br addr show elo0 | grep -q 10.66.'
elod create Test >/dev/null
# asks elo-media for the size and for a picture, 320 x 180, of a file of each kind
shows() { truncate -s 921600 /dev/shm/m; printf 'V\0\0\0\0\0\0\0\100\001\0\0\264\0\0\0\0\0\0\0\0\0\0\0' | /usr/lib/elo/elo-media 3 4 230400 "$1" 3<"/t/samples/$1" 4<>/dev/shm/m 2>/tmp/log | cat >/tmp/media; [ "$(cut -zc1 /tmp/media | tr -d '\0' | head -c1)$(tail -c +33 /tmp/media | head -c1)" = IV ] && [ "$(head -c 230400 /dev/shm/m | tr -d '\0\377' | head -c 999 | wc -c)" = 999 ]; }
for f in photo.jpg photo.avif moving.webp h264.mp4 hevc.mp4 vp8.webm; do ok "media: $f" shows $f; done
ok "ports are allowed" sh -c 'elod allow 25565,7777-7780 >/tmp/log && elod deny 7777-7780 >>/tmp/log && nft list table inet elo | grep -q "tcp dport 25565 .*accept"'
elod status | grep -o '"ip":"[^"]*"' >/tmp/ip
for x in bad forged; do ok "elo-update refuses: $x" sh -c "! /usr/lib/elo/elo-update install /t/$x >/tmp/log 2>&1 && [ \"\$(elod --version)\" = 'enlace $v' ]"; done
ok "elo-update refuses the same version" sh -c '! /usr/lib/elo/elo-update install /t/old >/tmp/log 2>&1 && grep -q "not newer" /tmp/log'
# the app: tray icon, window without a screen, update accepted inside the window
mkdir -p /run/user/0; export XDG_RUNTIME_DIR=/run/user/0 QT_QPA_PLATFORM=offscreen ELO_UPDATE_URL=file:///t/new/ ELO_UPDATE_GO=1
command -v dbus-run-session >/dev/null || echo "INFO $d: no dbus-run-session"
dbus-run-session -- elo >/tmp/app.log 2>&1 &
wait_ 40 'pgrep -x elo && pgrep -x elo-window'; tray=$(pgrep -x elo); win=$(pgrep -x elo-window)
cp /tmp/app.log /tmp/log
ok "tray icon and window run" [ -n "$tray" -a -n "$win" ]
ok "the app updates itself" wait_ 240 '[ "$(elod --version)" = "enlace 9.9.9" ]'
ok "and opens again as the new version" wait_ 60 "[ \"\$(pgrep -x elo)\" = '$tray' ] && w=\$(pgrep -x elo-window) && [ \"\$w\" != '$win' ] && readlink /proc/$tray/exe | grep -qx /usr/bin/elo && readlink /proc/\$w/exe | grep -qx /usr/lib/elo/elo-window"
ok "service is the new one" wait_ 60 "elod status >/tmp/log 2>&1; grep '\"enlace\":\"9.9.9\",\"on\":true.*\"error\":\"\"' /tmp/log"
ok "address, network and ports kept" sh -c 'elod status | grep -F "$(cat /tmp/ip)" | grep "both/25565" | grep -q "\"name\":\"Test\""'
pkill -x elo
ok "uninstalls" sh -c 'sh /t/new/install.sh uninstall --purge >/tmp/log 2>&1'
ok "nothing left" sh -c '! ls /usr/bin/elo* /usr/bin/enlace* /usr/lib/elo /var/lib/private/elo /var/lib/elo /usr/lib/systemd/system/elo.* 2>/dev/null | grep . && ! ip link show elo0 2>/dev/null'
