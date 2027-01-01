#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Does this Enlace still talk to the ones of before? compat.sh [VERSION...]
#
# Each VERSION is a release of Enlace, from 2.0.0 on, and is built from its
# source. Without one it is the first release and the one before this. Then the
# lab runs with that one on the PC of a friend, and on the PC of the owner of
# the network. What was before 2.0.0 had another network, and does not connect.
#
#   ELO=PATH     an enlaced that is there already, instead of building one
#   PARTS=...    only these parts of tests/lab2.py
#   USER_NET=abc without the WireGuard and the nftables of the kernel
set -eu
cd "$(dirname "$0")/.."
from=${FROM:-https://github.com/JumperLuko/Enlace} me=$(sed -n 's/^#define ENLACE_VERSION "\(.*\)"/\1/p' src/enlace.h)
if [ $# = 0 ] && [ -z "${ELO:-}" ]; then
  older=$(out=$(mktemp -d); git clone -q --depth 1 --filter=blob:none --no-checkout -b updates "$from" "$out"; git -C "$out" ls-tree --name-only HEAD | sed -n 's/^v\([0-9.]*\)$/\1/p' | { cat; echo "$me"; } | sort -Vu | sed -n "/^$(echo "$me" | sed 's/\./\\./g')\$/q; /^1\./!{/^0\./!p}")
  set -- $(printf '%s\n' "$older" | sed -n '1p;$p' | uniq)
  [ $# -gt 0 ] || { echo "PASS there is no Enlace before $me that talks to it"; exit 0; }
fi
[ $# -gt 0 ] || set -- before
make -s build/elod build/elod-user build/elo
bad=0
for v; do
  if [ -n "${ELO:-}" ]; then elod=$ELO
  else
    d=$PWD/build/enlace-$v elod=$PWD/build/enlace-$v/build/elod${USER_NET:+-user}
    if [ ! -x "$elod" ]; then
      rm -rf "$d"
      mkdir -p "$d"; curl -fsSL "https://raw.githubusercontent.com/JumperLuko/Enlace/updates/v$v/enlace-vpn-$v.tar.gz" | tar -xz -C "$d" --strip-components=1
      make -s -C "$d" "build/elod${USER_NET:+-user}"
    fi
  fi
  # a member with it, and then the owner of the network
  for at in b a; do
    parts=${PARTS:-chat crowd voice return again rejoin two_nets group lossy secret control access_ask}
    [ -n "${PARTS:-}" ] || [ ! -x build/t_voice ] || parts="$parts voices"   # with the windows, that need Qt
    echo "== Enlace $v on PC $at"
    lab() { ELO=$elod ELO_AT=$at LAB=lab2.py LIMIT=${LIMIT:-280} tests/run.sh "$PWD/build/elod" $parts; }
    # some parts measure time, and a busy PC fails them. What does not work fails twice
    lab || { echo "== once more"; lab; } || bad=1
  done
  # Cid has it: in a network with two administrators, with a manager, in an organic one, and by an invitation that is one text
  if [ -z "${PARTS:-}" ]; then
    echo "== Enlace $v on PC c"
    chairs() { ELO=$elod LAB=lab2.py LIMIT=${LIMIT:-280} tests/run.sh "$PWD/build/elod" admins_more managers tickets; }
    chairs || { echo "== once more"; chairs; } || bad=1
  fi
done
exit $bad
