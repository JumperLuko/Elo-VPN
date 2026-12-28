#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# build.sh OUT [ID...]: compiles the plugins, all of them or only those, and
# makes the catalog in OUT, a new or empty folder. Then packaging/sign.sh OUT,
# and what is in OUT goes to the branch plugins.
# PLATFORMS="linux-x86_64" leaves the others out.
set -eu
[ $# -gt 0 ] || { sed -n '3,7s/^# //p' "$0"; exit 2; }
mkdir -p "$1"; out=$(cd "$1" && pwd); shift
[ -z "$(ls -A "$out")" ] || { echo "$out is not empty" >&2; exit 1; }
cd "$(dirname "$0")"; mkdir -p ../build/plugins
[ $# -gt 0 ] || set -- $(for p in */plugin.json; do dirname "$p"; done)
for id; do
    python3 -I tools/catalog.py names "$id" > ../build/plugins/names
    while read -r platform program; do
        case " ${PLATFORMS:-$platform} " in *" $platform "*) ;; *) continue ;; esac
        (cd "$id" && sh ./build.sh "$platform" "$out/$program" </dev/null)
        chmod 755 "$out/$program"; echo "$program"
    done < ../build/plugins/names
done
python3 -I tools/catalog.py make "$out" "$@"
