#!/bin/sh
# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# video.sh [TARGET]: libvpx (the VP9 codec) and the parts of libyuv that come
# with it, as build/video/libelovideo.a and its headers. Elo carries its own
# copy, so that every system encodes the same way and nothing is installed.
#   TARGET: empty for this PC, or x86_64-w64-mingw32, i686-w64-mingw32
# VIDEO_OUT is another folder for the result.
# Needs nasm or yasm, make, perl and a C++ compiler. "video.sh fetch" only
# downloads the source, for the builds without a network.
set -eu
cd "$(dirname "$0")/.."
v=1.17.0 sum=1020f184046187baa2985dbde38e0691f49c44088bca7a1842b0236c6081dc0a
mkdir -p build
if ! echo "$sum  build/vpx.tar.gz" | sha256sum -c --status 2>/dev/null; then
    t=$(mktemp build/vpx.XXXXXX)
    trap 'rm -f "$t"' EXIT
    curl -fsSL --retry 3 --proto '=https' --proto-redir '=https' "https://github.com/webmproject/libvpx/archive/refs/tags/v$v.tar.gz" -o "$t"
    echo "$sum  $t" | sha256sum -c --quiet
    mv "$t" build/vpx.tar.gz
    trap - EXIT
fi
[ "${1:-}" != fetch ] || exit 0

out=${VIDEO_OUT:-$PWD/build/video${1:+-$1}} cross=${1:+$1-}
case ${1:-} in
    '') set -- ;;
    x86_64-*) set -- --target=x86_64-win64-gcc ;;
    i686-*) set -- --target=x86-win32-gcc ;;
esac
for as in nasm yasm none; do ! command -v $as >/dev/null || break; done
[ $as != none ] || { echo "video.sh: install nasm" >&2; exit 1; }
w=$(mktemp -d "${TMPDIR:-/tmp}/elo-video.XXXXXX")
trap 'rm -rf "$w"' EXIT
tar -xzf build/vpx.tar.gz -C "$w"
src=$w/libvpx-$v; mkdir -p "$w/b" "$w/y" "$out/include"
jobs=$(nproc 2>/dev/null || echo 4)
# only VP9 in real time; nobody can send a picture larger than 8K
(cd "$w/b" && AS=$as CROSS=$cross "../libvpx-$v/configure" "$@" --disable-vp8 --enable-realtime-only --enable-pic --enable-runtime-cpu-detect --enable-static --disable-shared \
    --disable-examples --disable-tools --disable-docs --disable-unit-tests --disable-webm-io --disable-libyuv --disable-install-bins --size-limit=7680x4320 >configure.log 2>&1 &&
    make -s -j"$jobs" libvpx.a >make.log 2>&1) || { tail -n 30 "$w"/b/*.log >&2; exit 1; }
yuv=$src/third_party/libyuv
for f in "$yuv"/source/*.cc; do
    case $f in *jpeg*|*neon*|*msa*|*compare*) continue ;; esac
    echo "$f"
done | xargs -P "$jobs" -I{} sh -c '"$1" -O2 -fPIC -fno-exceptions -ffunction-sections -fdata-sections -w -I"$2/include" -c "$3" -o "$4/$(basename "$3" .cc).yuv.o"' x "${cross}g++" "$yuv" {} "$w/y"
cp "$w/b/libvpx.a" "$out/libelovideo.a"
"${cross}ar" qs "$out/libelovideo.a" "$w"/y/*.o
rm -rf "$out/include"; mkdir -p "$out/include"
cp -r "$src/vpx" "$yuv/include/libyuv" "$out/include/"
cp "$src/LICENSE" "$out/LICENSE.libvpx"; cp "$yuv/LICENSE" "$out/LICENSE.libyuv"
