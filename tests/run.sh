#!/bin/sh
# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# run.sh ELOD [CASE...]: every case at the same time, each one in its own
# private user, network and mount namespaces. AS_ROOT=1 (already root) keeps
# the real user namespace: some nftables rules are only accepted there.
cd "$(dirname "$0")" || exit 1
elod=$1; shift
out=$(mktemp -d)
[ -n "$AS_ROOT" ] && ns="unshare -nm" || ns="unshare -Urnm"
n=0
[ $# -gt 0 ] || set -- "both easy" "8 s apart" "ipv6 both" "ipv6 one side" "hard nat A" "hard nat B" "blocked, tcp" "blocked one side" "both hard"
for c; do
  n=$((n + 1))
  { timeout "${LIMIT:-150}" $ns --propagation private sh -c 'mount -t tmpfs t /run && mkdir -p /run/netns && exec python3 "$@"' x "${LAB:-lab.py}" "$elod" "$c" >"$out/$n" 2>&1
    r=$?; [ $r = 0 ] || grep -q '^FAIL' "$out/$n" || echo "FAIL $c ended early ($r)" >>"$out/$n"
    [ -z "$AGAIN" ] || ! grep '^FAIL' "$out/$n" >>"$AGAIN.lines" || echo "${LAB:-lab.py}|$USER_NET|$elod|$c" >>"$AGAIN"; } & # see again.sh
done
wait
grep -hv '^failures' "$out"/*
bad=$(cat "$out"/* | grep -c '^FAIL'); ok=$(cat "$out"/* | grep -c '^PASS')
rm -r "$out"
echo "passed $ok, failed $bad"; [ "$bad" = 0 ] && [ "$ok" -gt 0 ]
