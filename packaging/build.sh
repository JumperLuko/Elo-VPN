#!/usr/bin/env bash
# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds everything of a release in dist/:
#
#   enlace-vpn-V.tar.gz                 source
#   enlace-vpn-V-1-x86_64.pkg.tar.zst   Arch and derivatives
#   enlace-vpn_V-1_amd64.deb            Debian, Ubuntu and derivatives
#   enlace-vpn-V-1.x86_64.rpm           Fedora, openSUSE and the others
#   enlace-server, in the same three      only the service and enlace-cli
#   install.sh, CHANGES.txt, SHA256SUMS
#
# The programs are compiled once, in a container of Ubuntu 22.04: the oldest
# Qt 6 and C library that Elo supports, so the same files run on every newer
# system.
# Needs podman, bsdtar, dpkg-deb and rpmbuild, and no root.
# packaging/sign.sh signs the result.
#
# For the tests: ELO_AS=9.9.9 pretends to be another version, ELO_KEY=<hex>
# builds in another release key, OUT=dir writes somewhere else. WINDOWS=1 also
# makes the version for Windows, as Elo does. It is not published: Enlace is for
# Linux, and that part is kept only so that it can come back.
set -euo pipefail
top=$(cd "$(dirname "$0")/.." && pwd)
cd "$top"
die() { echo "build: $*" >&2; exit 1; }
version=$(sed -n 's/^#define ENLACE_VERSION "\(.*\)".*/\1/p' src/enlace.h)
elo=$(sed -n 's/^#define ELO_VERSION "\(.*\)".*/\1/p' src/elo.h)
grep -q "^#define ELO_VERSION \"$elo\"" src/elo.c || die "src/elo.c has another version of Elo"
sed -n "/^## $version\$/,/^## /p" CHANGELOG.md | sed '/^## /d' | sed 's/^- //; /^$/d; s/\[\([^]]*\)\]([^)]*)/\1/g' > /tmp/elo-changes.$$ # plain text: of a link, only the words
[ -s /tmp/elo-changes.$$ ] || die "CHANGELOG.md says nothing about $version"
[ -n "${ELO_AS:-}${ELO_KEY:-}${ALLOW_DIRTY:-}" ] || [ -z "$(git status --porcelain)" ] || die "commit first (or ALLOW_DIRTY=1)"
export SOURCE_DATE_EPOCH=$(git log -1 --format=%ct 2>/dev/null || date +%s)
out=${OUT:-$top/dist}
work=$(mktemp -d "${TMPDIR:-/tmp}/elo-build.XXXXXX")
trap 'rm -rf "$work" /tmp/elo-changes.$$' EXIT
rm -rf "$out"; mkdir -p "$out"

mkdir "$work/tree"
# The optional catalog and plugin sources have their own distribution channel.
git ls-files -co --exclude-standard -z -- . ':!plugins' ':!tests/plugin_try.c' ':!tests/t_plugins.cpp' ':!tests/plugins.sh' | while IFS= read -r -d '' f; do [ ! -e "$f" ] || printf '%s\0' "$f"; done | tar --null -T - -cf - | tar -C "$work/tree" -xf -
if [ -n "${ELO_AS:-}" ]; then
  sed -i "s/^#define ENLACE_VERSION \"$version\"/#define ENLACE_VERSION \"$ELO_AS\"/" "$work"/tree/src/enlace.h
  version=$ELO_AS
fi
[ -z "${ELO_KEY:-}" ] || sed -i "s/^#define ELO_UPDATE_KEY .*/#define ELO_UPDATE_KEY \"$ELO_KEY\"/" "$work/tree/src/update_key.h"
name=enlace-vpn-$version
mv "$work/tree" "$work/$name"
tar -C "$work" --sort=name --mtime="@$SOURCE_DATE_EPOCH" --owner=0 --group=0 --numeric-owner -cf - "$name" | gzip -9n > "$out/$name.tar.gz"

if [ "${WINDOWS:-0}" = 1 ]; then packaging/audio.sh windows; else packaging/audio.sh; fi
packaging/video.sh fetch
packaging/card.sh fetch
mkdir -p "$work/$name/build"
cp build/miniaudio.h build/rnnoise.tar.gz build/vpx.tar.gz build/ffmpeg.tar.xz build/dav1d.tar.xz build/libva.tar.gz "$work/$name/build/"
# ---- Windows, at the same time as the rest
if [ "${WINDOWS:-0}" = 1 ]; then
  image=localhost/elo-build-win:$(cat packaging/windows/{Containerfile,qt.sh} | sha256sum | cut -c1-12)
  podman image exists $image || podman build -t $image packaging/windows
  cp -a "$work/$name" "$work/windows"
  cp build/opus.tar.gz "$work/windows/build/"
  podman run --rm --network none -e SOURCE_DATE_EPOCH -v "$work/windows:/src:Z" -v "$out:/out:Z" $image sh /src/packaging/windows/build.sh /src /out > "$work/windows.log" 2>&1 & windows=$!
fi

# Rust: this version and no other, with the sums from the manifest of the Rust project
rust=1.100.1 rust_day=2026-11-27
rust_files="cargo:f0a81f7ea2e3238e85fadb3b9f5bc03111ed368697a04dd350567f6ed836d638
 rustc:e8e8f0a79da23a7526aea34f2da59e96ea8f51e4ef5e5a3831f71f41e63a495e
 rust-std:27c6ff8ce7d6a968dc98c74e0c214a92a1e7b61d7c2b027189040bc649a4bdc1"
image=localhost/elo-build-card:22.04-rust$rust
podman image exists $image || podman build -q -t $image - <<D
FROM docker.io/library/ubuntu:22.04
RUN export DEBIAN_FRONTEND=noninteractive; apt-get -qq update && apt-get -qq install -y --no-install-recommends gcc g++ make pkg-config libopus-dev libpipewire-0.3-dev qt6-base-dev libgl-dev libegl-dev binutils nasm perl meson ninja-build patch libdrm-dev zlib1g-dev xz-utils curl ca-certificates && rm -rf /var/lib/apt/lists/*
RUN set -e; cd /tmp; for f in $(echo $rust_files); do n=\${f%:*}-$rust-x86_64-unknown-linux-gnu; curl -fsSLO https://static.rust-lang.org/dist/$rust_day/\$n.tar.xz; echo "\${f#*:}  \$n.tar.xz" | sha256sum -c -; tar -xJf \$n.tar.xz; \$n/install.sh --prefix=/usr/local --disable-ldconfig --without=rust-docs >/dev/null; rm -rf \$n*; done; cargo --version
D
podman run --rm --network none -v "$work/$name:/src:Z" -w /src $image make -j4 -s all QT_CFLAGS="-I/usr/include/x86_64-linux-gnu/qt6 -I/usr/include/x86_64-linux-gnu/qt6/QtCore -I/usr/include/x86_64-linux-gnu/qt6/QtGui -I/usr/include/x86_64-linux-gnu/qt6/QtWidgets -I/usr/include/x86_64-linux-gnu/qt6/QtDBus" QT_LIBS="-lQt6DBus -lQt6Widgets -lQt6Gui -lQt6Core"
stage=$work/stage
make -s -o all -C "$work/$name" DESTDIR="$stage" install
make -s -o build/elod -C "$work/$name" DESTDIR="$stage-server" install-server
find "$stage" "$stage-server" -exec touch -h -d "@$SOURCE_DATE_EPOCH" {} +
libc=$(objdump -T "$stage"/usr/bin/enlaced "$stage"/usr/lib/enlace/enlace-window "$stage"/usr/lib/enlace/enlace-media "$stage"/usr/lib/enlace/enlace-card "$stage"/usr/lib/enlace/enlace-grab | grep -o 'GLIBC_[0-9.]*' | sed 's/GLIBC_//' | sort -V | tail -1)
qt=$(objdump -T "$stage"/usr/lib/enlace/enlace-window | grep -o 'Qt_6[0-9.]*' | sort -Vu | tail -1)
cxx=$(objdump -T "$stage"/usr/lib/enlace/enlace-window | grep -o 'GLIBCXX_[0-9.]*' | sed 's/GLIBCXX_//' | sort -V | tail -1)
echo "needs glibc $libc, libstdc++ $cxx, Qt $qt"
[ "$(printf '%s\n' 2.34 "$libc" | sort -V | tail -1)" = 2.34 ] || { echo "build.sh: Alma 9 and Leap 15.6 have an older glibc than $libc" >&2; exit 1; }
[ "$(printf '%s\n' 3.4.29 "$cxx" | sort -V | tail -1)" = 3.4.29 ] || { echo "build.sh: Alma 9 has an older libstdc++ than $cxx" >&2; exit 1; }
size=$(du -sk "$stage" | cut -f1)
functions=$(sed '/^#/d' packaging/scripts.sh)
summary='Direct virtual network between friends, with no servers in the middle'
summary_server='Enlace for a server: the service and its menus in the terminal, without a window'
url=https://github.com/JumperLuko/Enlace
size_server=$(du -sk "$stage-server" | cut -f1)
who='JumperLuko <JumperLuko@users.noreply.github.com>'

# ---- pacman
a=$work/arch; cp -a "$stage" "$a"
{ echo "$functions"; echo 'pre_upgrade() { enlace_1x; }
post_install() { elo_start; }
post_upgrade() { elo_renew; }
pre_remove() { elo_stop; }
post_remove() { elo_gone; }'; } > "$a/.INSTALL"
cat > "$a/.PKGINFO" <<P
pkgname = enlace-vpn
pkgbase = enlace-vpn
xdata = pkgtype=pkg
pkgver = $version-1
pkgdesc = $summary
url = $url
builddate = $SOURCE_DATE_EPOCH
packager = $who
size = $((size * 1024))
arch = x86_64
license = GPL-3.0-or-later
conflict = enlace-server
depend = glibc
depend = gcc-libs
depend = systemd
depend = nftables
depend = iproute2
depend = curl
depend = polkit
depend = qt6-base
depend = opus
depend = libpipewire
depend = libpulse
depend = zlib
optdepend = jq: enlace-cli, the menus in the terminal
optdepend = libva: the graphics card compresses the screen that you share
optdepend = tor: friends find each other again, and invitations without your IP address
optdepend = qt6-svg: the icon of the window on X11
optdepend = xdg-desktop-portal-impl: share the screen
optdepend = noto-fonts-emoji: emoji in the chat
P
pack() { # DIR NAME: closes a package of pacman
(cd "$1" && LANG=C bsdtar -czf .MTREE --format=mtree --uid 0 --gid 0 --uname root --gname root --options='!all,use-set,type,uid,gid,mode,time,size,md5,sha256,link' .PKGINFO .INSTALL usr
 LANG=C bsdtar --zstd -cf "$out/$2-$version-1-x86_64.pkg.tar.zst" --uid 0 --gid 0 --uname root --gname root .PKGINFO .MTREE .INSTALL usr)
}
pack "$a" enlace-vpn
s=$work/arch-server; cp -a "$stage-server" "$s"
{ echo "$functions"; echo 'pre_upgrade() { enlace_1x; }
post_install() { elo_start; elo_serve; }
post_upgrade() { elo_renew; }
pre_remove() { elo_stop; }
post_remove() { elo_gone; }'; } > "$s/.INSTALL"
{ sed -n '/^pkgname\|^pkgbase/s/enlace-vpn/enlace-server/p; /^xdata\|^pkgver/p; /^url\|^builddate\|^packager/p; /^arch\|^license/p' "$a/.PKGINFO"
  echo "pkgdesc = $summary_server"; echo "size = $((size_server * 1024))"; printf 'conflict = %s\n' enlace-vpn; printf 'depend = %s\n' glibc systemd nftables iproute2 curl jq bash; echo 'optdepend = tor: friends find each other again, and invitations without your IP address'; } > "$s/.PKGINFO"
pack "$s" enlace-server

# ---- deb
d=$work/deb; cp -a "$stage" "$d"; mkdir -p "$d/DEBIAN" "$d/usr/share/doc/enlace-vpn"
{ cat LICENSE; echo; echo "vendor/monocypher (the cryptography library):"; echo; cat vendor/LICENCE.md; echo; echo "Rust:"; echo; cat rust/LICENSE.core; echo; echo "libvpx (the VP9 codec):"; echo; cat "$work/$name/build/video/LICENSE.libvpx"; echo; echo "RNNoise (takes the noise out of the microphone):"; echo; cat "$work/$name/build/rnnoise/COPYING"; echo; echo "libyuv:"; echo; cat "$work/$name/build/video/LICENSE.libyuv"; echo; echo "FFmpeg (opens the pictures and videos of the chat, inside enlace-media, and talks to the graphics card, inside enlace-card; built by packaging/media.sh and card.sh, with packaging/card-rate.patch):"; echo; cat "$work/$name/build/media/LICENSE.ffmpeg"; echo; echo "dav1d (AV1, inside enlace-media):"; echo; cat "$work/$name/build/media/LICENSE.dav1d"; } > "$d/usr/share/doc/enlace-vpn/copyright"
rm -r "$d/usr/share/licenses"
cat > "$d/DEBIAN/control" <<P
Package: enlace-vpn
Version: $version-1
Section: net
Conflicts: enlace-server
Replaces: enlace-server
Priority: optional
Architecture: amd64
Depends: libopus0, libpulse0, libpipewire-0.3-0t64 | libpipewire-0.3-0, libqt6dbus6t64 (>= 6.2) | libqt6dbus6 (>= 6.2), libc6 (>= $libc), libstdc++6, libqt6widgets6t64 (>= 6.2) | libqt6widgets6 (>= 6.2), qt6-qpa-plugins, zlib1g, systemd, nftables, iproute2, curl, pkexec | policykit-1
Recommends: qt6-wayland, qt6-svg-plugins | libqt6svg6, jq, libva-drm2
Suggests: fonts-noto-color-emoji, xdg-desktop-portal, tor
Maintainer: $who
Installed-Size: $size
Homepage: $url
Description: $summary
 Enlace joins the computers of friends in a private network over the Internet,
 as if they were in the same room. The connection is direct and encrypted from
 end to end by WireGuard in the kernel. There is no account, no central
 service and no relay.
P
s() { { echo '#!/bin/sh'; echo "$functions"; echo "$2"; } > "$d/DEBIAN/$1"; chmod 755 "$d/DEBIAN/$1"; }
s preinst '[ "$1" != upgrade ] || enlace_1x'
s postinst '[ "$1" != configure ] || if [ -n "${2-}" ]; then elo_renew; else elo_start; fi'
s prerm '[ "$1" != remove ] || elo_stop'
s postrm 'elo_gone
if [ "$1" = purge ] && [ ! -e /usr/bin/enlaced ]; then rm -rf /var/lib/private/enlace /var/lib/enlace; fi'
(cd "$d" && find usr -type f -print0 | sort -z | xargs -0 md5sum > DEBIAN/md5sums)
dpkg-deb --root-owner-group -Zxz --build "$d" "$out/enlace-vpn_$version-1_amd64.deb" >/dev/null
v=$d; d=$work/deb-server; cp -a "$stage-server" "$d"; mkdir -p "$d/DEBIAN" "$d/usr/share/doc/enlace-server"
{ cat LICENSE; echo; echo "vendor/monocypher (the cryptography library):"; echo; cat vendor/LICENCE.md; echo; echo "Rust:"; echo; cat rust/LICENSE.core; } > "$d/usr/share/doc/enlace-server/copyright"
rm -r "$d/usr/share/licenses"
cat > "$d/DEBIAN/control" <<P
Package: enlace-server
Version: $version-1
Section: net
Conflicts: enlace-vpn
Replaces: enlace-vpn
Priority: optional
Architecture: amd64
Depends: libc6 (>= $libc), systemd, nftables, iproute2, curl, jq, bash (>= 4.4)
Suggests: tor
Maintainer: $who
Installed-Size: $size_server
Homepage: $url
Description: $summary_server
 The same private network between friends as enlace-vpn, for a PC without a
 desktop. It starts with the PC and stays on. Run enlace-cli for the menus.
P
s postinst '[ "$1" != configure ] || { if [ -n "${2-}" ]; then elo_renew; else elo_start; fi; elo_serve; }'
cp "$v/DEBIAN/preinst" "$v/DEBIAN/prerm" "$v/DEBIAN/postrm" "$d/DEBIAN/"
(cd "$d" && find usr -type f -print0 | sort -z | xargs -0 md5sum > DEBIAN/md5sums)
dpkg-deb --root-owner-group -Zxz --build "$d" "$out/enlace-server_$version-1_amd64.deb" >/dev/null

# ---- rpm (format 4 with xz: every rpm in use reads it)
for p in enlace-vpn enlace-server; do
  python3 -I - "$functions" packaging/$p.spec "$work/$p.spec" <<'P'
import sys
open(sys.argv[3], 'w').write(open(sys.argv[2]).read().replace('@FUNCTIONS@', sys.argv[1]))
P
  from=$stage; [ $p = enlace-vpn ] || from=$stage-server
  rpmbuild --quiet --nodeps --define "_topdir $work/rpm" --define "stage $from" --define "elo_version $version" --define "_buildhost elo" \
    --define "_rpmformat 4" --define "_binary_payload w9.xzdio" --define "use_source_date_epoch_as_buildtime 1" --define "clamp_mtime_to_source_date_epoch 1" \
    -bb "$work/$p.spec" > "$work/rpm.log" 2>&1 || { cat "$work/rpm.log"; die "rpmbuild"; }
  cp "$work/rpm/RPMS/x86_64/$p-$version-1.x86_64.rpm" "$out/"
done

if [ "${WINDOWS:-0}" = 1 ]; then wait $windows || { cat "$work/windows.log"; die "windows"; }; fi

cp install.sh "$out/"
if [ -n "${ELO_KEY:-}" ]; then sed -i "s|^KEY=.*|KEY='$(echo "302a300506032b6570032100$ELO_KEY" | xxd -r -p | base64)'|" "$out/install.sh"; fi
cp /tmp/elo-changes.$$ "$out/CHANGES.txt"
(cd "$out" && sha256sum -- enlace-vpn* enlace-server* install.sh CHANGES.txt > SHA256SUMS)
ls -l "$out"
