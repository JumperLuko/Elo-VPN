#!/bin/sh
# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Copy a signed build into a separate checkout of the updates branch.
# Does not commit, push or change existing version directories.
set -eu
cd "$(dirname "$0")/.."
out=${1:?pass the path of the updates worktree}
[ "$(git -C "$out" branch --show-current)" = updates ] || { echo "Expected the updates branch" >&2; exit 1; }
v=$(sed -n 's/^#define ELO_VERSION "\(.*\)".*/\1/p' src/elo.h)
[ ! -e "$out/v$v" ] || { echo "Version $v already exists" >&2; exit 1; }
build/elod verify dist/SHA256SUMS dist/SHA256SUMS.sig
(cd dist && sha256sum -c --quiet SHA256SUMS)
for f in "elo-vpn-$v-windows-setup.exe" "elo-vpn-$v-windows.zip" "elo-vpn-$v.tar.gz" \
    "elo-vpn-$v-1-x86_64.pkg.tar.zst" "elo-vpn-$v-1.x86_64.rpm" "elo-vpn_${v}-1_amd64.deb" CHANGES.txt install.sh; do
    grep -Fqx "$(cd dist && sha256sum "$f")" dist/SHA256SUMS
done
[ "$(wc -l <dist/SHA256SUMS)" -eq 8 ]
mkdir -p "$out/latest" "$out/v$v"
while read -r hash f; do cp "dist/$f" "$out/v$v/"; done <dist/SHA256SUMS
cp dist/SHA256SUMS dist/SHA256SUMS.sig "$out/v$v/"
cp dist/SHA256SUMS dist/SHA256SUMS.sig "$out/latest/"
echo "Ready to commit latest and v$v in $out"
