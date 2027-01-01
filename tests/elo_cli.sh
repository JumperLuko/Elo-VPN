#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
#
# elo-cli with the official Elo: elo_cli.sh [VERSION]. Without one, the newest.
# Elo is built from its own source, as in compat.sh. What is built has no pass,
# so the two PCs of the lab understand each other, and no official one.
#
#   ELO=PATH   an elod that is there already, instead of building one
set -eu
cd "$(dirname "$0")/.."
from=${ELO_FROM:-https://github.com/Kxinha/Elo-VPN}
if [ -z "${ELO:-}" ]; then
  d=$PWD/build/elo-${1:-newest}
  if [ ! -d "$d" ]; then git -c advice.detachedHead=false clone -q --depth 1 ${1:+-b "v$1"} "$from" "$d"; elif [ -z "${1:-}" ]; then git -C "$d" pull -q --ff-only || :; fi
  make -s -C "$d" build/elod build/elod-user
  ELO=$d/build/elod
fi
bash -n elo-cli/elo-cli && sh -n elo-cli/install.sh
# without the WireGuard of the kernel it is the engine of Windows, that Elo also has
unshare -Urn ip link add w type wireguard 2>/dev/null || export USER_NET=abc
LAB=lab2.py LIMIT=${LIMIT:-200} tests/run.sh "$ELO" elo_cli
