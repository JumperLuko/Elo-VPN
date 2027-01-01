# SPDX-License-Identifier: GPL-3.0-or-later
#
# As distro.sh, for enlace-server: a PC without a desktop. Runs in each
# container of SERVER=1 distros.sh, and once more after the PC was restarted.
d=$1
ok() { n=$1; shift; if "$@"; then echo "PASS $d server: $n"; else echo "FAIL $d server: $n"; tail -n 8 /tmp/log 2>/dev/null | sed 's/^/     /'; fi; }
wait_() { for _ in $(seq "$1"); do sh -c "$2" >/dev/null 2>&1 && return 0; sleep .25; done; return 1; }
wait_ 120 "systemctl is-system-running | grep -E 'running|degraded'"
export LANG=C.UTF-8
if [ "$2" = again ]; then
  ok "on by itself after the PC restarts" wait_ 60 "systemctl -q is-active enlace.service && ip -br addr show enlace0 | grep -q 10.77."
  ok "with the same network" sh -c 'enlace-cli status >/tmp/log 2>&1; grep -q Casa /tmp/log'
  ok "uninstalls" sh -c 'sh /t/new/install.sh uninstall --purge >/tmp/log 2>&1'
  ok "nothing left" sh -c '! ls /usr/bin/enlace* /usr/lib/enlace /etc/enlace /var/lib/private/enlace /var/lib/enlace /usr/lib/systemd/system/enlace.* 2>/dev/null | grep . && ! ip link show enlace0 2>/dev/null'
  exit
fi
size() { du -sxm / 2>/dev/null | cut -f1; }
command -v apt-get >/dev/null && apt-get update -qq; was=$(size)
ok "without a desktop, the installer chooses it" sh -c 'ENLACE_URL=file:///t/old sh /t/old/install.sh >/tmp/log 2>&1 && grep -q "version for a server" /tmp/log && ! ls /usr/bin/enlace /usr/lib/enlace/enlace-window 2>/dev/null'
echo "INFO $d server: $(($(size) - was)) MB more on the disk"
v=$(enlaced --version | cut -d' ' -f2)
ok "the part in Rust works here" sh -c '[ "$(enlaced --check)" = ok ]'
ok "no Qt came with it" sh -c '! ls /usr/lib*/libQt6* /usr/lib/*/libQt6* 2>/dev/null | grep .'
ok "on, and it starts with the PC" sh -c 'systemctl -q is-active enlace.service && systemctl -q is-enabled enlace.service && enlace-cli server status | grep -q on'
ok "creates a network" sh -c 'enlace-cli new Casa >/tmp/log 2>&1 && enlace-cli allow tcp/22 >>/tmp/log 2>&1 && enlace-cli status | grep -q Casa'
ok "has a code for who invites" sh -c 'enlace-cli code | tee /tmp/log | grep -q ^enlace-'
useradd -m friend >/dev/null 2>&1
command -v setpriv >/dev/null && [ -e /etc/pam.d/login ] || dnf install -y util-linux >/dev/null 2>&1   # the image of Fedora has little
ok "who is logged in may use it, also from outside" sh -c 'systemd-run -q --pipe --wait -p PAMName=login -p User=friend enlace-cli status >/tmp/log 2>&1; grep -q Casa /tmp/log'
ok "somebody who is not may not" sh -c 'setpriv --reuid=friend --regid=friend --clear-groups enlace-cli status >/tmp/log 2>&1; grep -q sudo /tmp/log'
pid=$(systemctl show -p MainPID --value enlace.service)
enlace-cli check >/tmp/log 2>&1; ok "nothing wrong in the diagnosis" sh -c '! grep -q "✗" /tmp/log'
sleep 75
ok "still on when nobody used it for a minute" sh -c "[ \"\$(systemctl show -p MainPID --value enlace.service)\" = $pid ] && ip -br addr show enlace0 | grep -q 10.77."
ok "updates itself" sh -c 'ELO_UPDATE_URL=file:///t/new/ enlace-cli update >/tmp/log 2>&1; [ "$(enlaced --version)" = "enlace 9.9.9" ]'
ok "on again as the new version, with the network" wait_ 60 'systemctl -q is-active enlace.service && enlace-cli status | grep Casa'
ok "and there is nothing newer" sh -c 'ELO_UPDATE_URL=file:///t/new/ enlace-cli update 2>&1 | tee /tmp/log | grep -q newest'
ok "refuses a changed package" sh -c '! ELO_UPDATE_URL=file:///t/forged/ /usr/lib/enlace/enlace-update install /t/forged >/tmp/log 2>&1'
ok "server mode off" sh -c 'enlace-cli server off >/tmp/log 2>&1; ! systemctl -q is-enabled enlace.service && ! enlace-cli server status >/dev/null'
ok "and on" sh -c 'enlace-cli server on >/tmp/log 2>&1 && enlace-cli server status >/dev/null && systemctl -q is-active enlace.service'
if [ -n "$WINDOW" ]; then # to the one with the window and back: everything stays. Downloads Qt.
  ok "to the version with the window" sh -c 'ENLACE_SERVER=0 ENLACE_NO_START=1 ENLACE_URL=file:///t/new sh /t/new/install.sh >/tmp/log 2>&1 && [ -x /usr/bin/enlace ]'
  ok "which has the network" wait_ 60 'enlaced status | grep "\"name\":\"Casa\""'
  ok "Elo comes beside it, with elo-cli" sh -c 'ELO_NO_START=1 ELO_CLI_SERVER=1 sh /t/elo-cli/install.sh >/tmp/log 2>&1 && elo-cli server status >>/tmp/log 2>&1 && systemctl -q is-active elo.service && elo-cli new Festa >>/tmp/log 2>&1'
  ok "and each menu has its own networks" sh -c 'elo-cli status >/tmp/log 2>&1; enlace-cli status >/tmp/log2 2>&1; grep -q Festa /tmp/log && ! grep -q Casa /tmp/log && grep -q Casa /tmp/log2 && ! grep -q Festa /tmp/log2'
  ok "elo-cli and Elo go away" sh -c 'sh /t/elo-cli/install.sh uninstall >/tmp/log 2>&1 && [ ! -e /usr/local/bin/elo-cli ] && [ ! -e /etc/systemd/system/elo.service.d ] && curl -fsSL https://raw.githubusercontent.com/Kxinha/Elo-VPN/main/install.sh | sh -s -- uninstall --purge >>/tmp/log 2>&1 && [ ! -e /usr/bin/elod ]'
  ok "and it goes on" wait_ 20 'enlaced status | grep "\"on\":true.*\"error\":\"\".*\"name\":\"Casa\"" && ip -br addr show enlace0 | grep 10.77. && nft list table inet enlace'
  ok "and back" sh -c 'ENLACE_SERVER=1 ENLACE_URL=file:///t/new sh /t/new/install.sh >/tmp/log 2>&1 && [ ! -e /usr/bin/enlace ]'
  ok "on, with the network" wait_ 60 'systemctl -q is-active enlace.service && enlace-cli server status && enlace-cli status | grep Casa'
fi
