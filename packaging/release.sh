#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Signs the packages that GitHub built and publishes them. For the PC that has
# the key: release.sh [FOLDER]
#
# It downloads the branch "build", checks that it was made from the last commit
# of main, shows what it is and asks. Then it signs the list of files with
# ~/.config/enlace-release/key.pem, which never leaves this PC, and pushes the
# branches "updates" and "plugins". FOLDER is where it works, and stays there.
# Needs only git and OpenSSL 3.
#
#   ENLACE_RELEASE_KEY=file   another key
#   ENLACE_REPO=url           where to push, for example over SSH
#   YES=1                     do not ask
set -eu
die() { echo "release: $*" >&2; exit 1; }
repo=${ENLACE_REPO:-https://github.com/JumperLuko/Enlace}
key=${ENLACE_RELEASE_KEY:-$HOME/.config/enlace-release/key.pem}
w=${1:-${XDG_CACHE_HOME:-$HOME/.cache}/enlace-release}
[ -r "$key" ] || die "no key in $key"
mkdir -p "$w"; cd "$w"; w=$PWD

get() { # BRANCH: its last commit in $w/BRANCH, or a new empty branch
  rm -rf "${w:?}/$1"
  if git ls-remote --exit-code --heads "$repo" "$1" >/dev/null; then git clone -q --depth 1 --single-branch -b "$1" "$repo" "$1"
  else git init -q -b "$1" "$1"; git -C "$1" remote add origin "$repo"; fi
}
who() { git -C "$1" config user.email >/dev/null || git -C "$1" config user.email JumperLuko@users.noreply.github.com; git -C "$1" config user.name >/dev/null || git -C "$1" config user.name JumperLuko; }
echo "downloading what GitHub built"
get build; [ -s build/COMMIT ] || die "GitHub did not build anything yet"
commit=$(cat build/COMMIT)
[ "$commit" = "$(git ls-remote --heads "$repo" main | cut -f1)" ] || echo "note: main has newer commits than this build"
(cd build/dist && sha256sum -c --quiet SHA256SUMS) || die "a file is damaged"
v=$(sed -n 's/^[0-9a-f]*  enlace-vpn-\([0-9.]*\)\.tar\.gz$/\1/p' build/dist/SHA256SUMS)
[ -n "$v" ] || die "no version in the list"
# the key has to be the one that this version, and the installer, will ask for
public=$(openssl pkey -in "$key" -pubout -outform DER | tail -c 32 | od -An -tx1 | tr -d ' \n')
inside=$(tar -xzOf "build/dist/enlace-vpn-$v.tar.gz" "enlace-vpn-$v/src/update_key.h" | sed -n 's/^#define ELO_UPDATE_KEY "\(.*\)".*/\1/p')
[ "$public" = "$inside" ] || die "this is not the key that is inside Enlace $v"

get updates; who updates
new=1; [ ! -e "updates/v$v" ] || new=
if [ -n "$new" ]; then
  echo; echo "Enlace $v, from the commit $commit"; sed 's/^/  - /' build/dist/CHANGES.txt | cut -c1-160
  echo; sed 's/^[0-9a-f]*  /  /' build/dist/SHA256SUMS
  if [ -z "${YES:-}" ]; then printf '\nSign and publish it? [y/N] '; read -r a; case $a in y|Y|yes|s|S|sim) ;; *) die "nothing was done" ;; esac; fi
  openssl pkeyutl -sign -rawin -inkey "$key" -in build/dist/SHA256SUMS -out build/dist/SHA256SUMS.sig
  mkdir -p updates/latest "updates/v$v"
  cp build/dist/* "updates/v$v/"; cp build/dist/SHA256SUMS build/dist/SHA256SUMS.sig updates/latest/
  git -C updates add -A
  git -C updates commit -q -m "Enlace $v"
else echo "Enlace $v is already published"; fi

# the catalog of plugins, when it changed
get plugins; who plugins
if [ -s build/plugins/SHA256SUMS ] && ! cmp -s build/plugins/SHA256SUMS plugins/SHA256SUMS; then
  (cd build/plugins && sha256sum -c --quiet SHA256SUMS) || die "a file of the plugins is damaged"
  openssl pkeyutl -sign -rawin -inkey "$key" -in build/plugins/SHA256SUMS -out build/plugins/SHA256SUMS.sig
  git -C plugins rm -rq --ignore-unmatch . >/dev/null; cp build/plugins/* plugins/
  git -C plugins add -A; git -C plugins commit -q -m "Plugins"
  echo "signed the catalog of plugins"
fi
for b in plugins updates; do
  git -C $b rev-parse -q --verify HEAD >/dev/null || continue
  git -C $b push -q origin "HEAD:$b" || die "signed, but git could not push the branch $b. Everything is ready in $w/$b: run \"git push origin HEAD:$b\" there when git can log in"
done
echo "published: https://github.com/JumperLuko/Enlace/tree/updates/v$v"
