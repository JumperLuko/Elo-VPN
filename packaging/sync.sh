#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Brings a newer Elo into Enlace: sync.sh [REF]. REF is a branch or a tag of
# Elo, main when nothing is said. The merge is left without a commit, to be
# looked at and tested.
set -eu
cd "$(dirname "$0")/.."
[ -z "$(git status --porcelain)" ] || { echo "sync: commit first" >&2; exit 1; }
git fetch -q --no-tags "${ELO_FROM:-https://github.com/Kxinha/Elo-VPN}" "${1:-main}"
new=$(git rev-parse FETCH_HEAD) base=$(git merge-base HEAD FETCH_HEAD)
[ "$base" != "$new" ] || { echo "sync: nothing new in Elo"; exit 0; }
echo "New in Elo:"; git log --oneline --no-merges "$base..$new" | sed 's/^/  /'
git config merge.ours.driver true   # .gitattributes: the files that are only ours
git config merge.ours-first.driver 'git merge-file --ours -q %A %O %B'
git -c merge.conflictStyle=zdiff3 merge --no-commit --no-ff "$new" || :
packaging/manual.sh "$new"; git add docs/elo.md docs/elo-changelog.md
echo; echo "Conflicts:"; git diff --name-only --diff-filter=U | sed 's/^/  /' | grep . || echo "  none"
echo; echo "Changed there, and ours stayed. See if something is for us too:"
git diff --stat "$base" "$new" -- README.md CONTRIBUTING.md .github packaging/enlace-vpn.spec packaging/elo-vpn.spec | sed 's/^/  /'
echo; echo "install.sh there. Where both changed the same lines, ours stayed:"
git diff "$base" "$new" -- install.sh | sed 's/^/  /'
echo; echo "The Elo inside is now $(sed -n 's/^#define ELO_VERSION "\(.*\)".*/\1/p' src/elo.h). Then: make && make check && tests/compat.sh, and commit."
