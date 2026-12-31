#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Do Enlace and Elo still understand each other? compat.sh [VERSION...]
#
# Each VERSION is a release of Elo, as 0.24.0, and is built from the source of
# its own repository. Without one it is the Elo that is inside this Enlace. Then
# the lab runs with that Elo on the PC of a friend, and on the PC of the owner
# of the network. Run it before each release, and when a new Elo comes out.
#
#   ELO=PATH     an elod that is there already, instead of building one
#   PARTS=...    only these parts of tests/lab2.py
#   USER_NET=abc without the WireGuard and the nftables of the kernel
set -eu
cd "$(dirname "$0")/.."
from=${ELO_FROM:-https://github.com/Kxinha/Elo-VPN}
[ $# -gt 0 ] || set -- "$(sed -n 's/^#define ELO_VERSION "\(.*\)"/\1/p' src/elo.h)"
make -s build/elod build/elod-user build/elo
bad=0
for v; do
  if [ -n "${ELO:-}" ]; then elod=$ELO
  else
    d=$PWD/build/elo-$v elod=$PWD/build/elo-$v/build/elod${USER_NET:+-user}
    if [ ! -x "$elod" ]; then
      rm -rf "$d"
      git -c advice.detachedHead=false clone -q --depth 1 -b "v$v" "$from" "$d"
      make -s -C "$d" "build/elod${USER_NET:+-user}"
    fi
  fi
  # a member with Elo, and then the owner of the network
  for at in b a; do
    parts=${PARTS:-chat crowd voice return again rejoin two_nets group lossy secret}
    [ -n "${PARTS:-}" ] || [ ! -x build/t_voice ] || parts="$parts voices"   # with the windows, that need Qt
    [ $at = a ] || [ -n "${PARTS:-}" ] || parts="$parts mixed"
    [ "$(printf '%s\n' 0.25.0 "$v" | sort -V | head -1)" != 0.25.0 ] || parts="$parts control"   # the use of the PC of a friend
    echo "== Elo $v on PC $at"
    lab() { ELO=$elod ELO_AT=$at LAB=lab2.py LIMIT=${LIMIT:-280} tests/run.sh "$PWD/build/elod" $parts; }
    # some parts measure time, and a busy PC fails them. What does not work fails twice
    lab || { echo "== once more"; lab; } || bad=1
  done
  # it gets in by the invitation of a second administrator, and one of them goes back to that Elo
  if [ -z "${PARTS:-}" ]; then
    echo "== Elo $v in a network with two administrators, with a manager, and with an invitation that is one text"
    chairs() { ELO=$elod LAB=lab2.py LIMIT=${LIMIT:-280} tests/run.sh "$PWD/build/elod" admins_elo managers tickets; }
    chairs || { echo "== once more"; chairs; } || bad=1
  fi
done
exit $bad
