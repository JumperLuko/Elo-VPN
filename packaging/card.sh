#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
#
# card.sh: the part of FFmpeg that talks to the graphics card (VA-API), as
# build/card/lib and its headers, for elo-card. AV1, HEVC and H.264, to make
# and to open, what brings a picture in and makes it smaller, and nothing else: no file, no network, nothing under the GPL.
# FFmpeg is the same source that media.sh fetches, with one change of ours,
# card-rate.patch. libva is only compiled to link against it: the program uses
# the one of the system, which belongs to the driver, and it is this old so
# that it finds everything in the libva of older systems too.
# CARD_OUT is another folder for the result.
# Needs nasm, make, meson, ninja, patch, a C compiler and libdrm. "card.sh
# fetch" only downloads the source, for the builds without a network.
set -eu
cd "$(dirname "$0")/.."
va=2.20.0 va_sum=117f8d658a5fc9ea406ca80a3eb4ae1d70b15a54807c9ed77199c812bed73b60
packaging/media.sh fetch
if ! echo "$va_sum  build/libva.tar.gz" | sha256sum -c --status 2>/dev/null; then
    t=$(mktemp build/card.XXXXXX)
    trap 'rm -f "$t"' EXIT
    curl -fsSL --retry 3 --proto '=https' --proto-redir '=https' "https://github.com/intel/libva/archive/refs/tags/$va.tar.gz" -o "$t"
    echo "$va_sum  $t" | sha256sum -c --quiet
    mv "$t" build/libva.tar.gz
    trap - EXIT
fi
[ "${1:-}" != fetch ] || exit 0

out=${CARD_OUT:-$PWD/build/card} here=$PWD
for p in nasm meson ninja patch; do command -v $p >/dev/null || { echo "card.sh: install $p" >&2; exit 1; }; done
w=$(mktemp -d "${TMPDIR:-/tmp}/elo-card.XXXXXX")
trap 'rm -rf "$w"' EXIT
mkdir "$w/ff" "$w/va" "$w/f"
tar -xJf build/ffmpeg.tar.xz -C "$w/ff" --strip-components=1; tar -xzf build/libva.tar.gz -C "$w/va" --strip-components=1
(cd "$w/ff" && patch -s -p1 <"$here/packaging/card-rate.patch")
jobs=$(nproc 2>/dev/null || echo 4); pre=$w/pre
(meson setup "$w/va" "$w/a" --prefix "$pre" --libdir lib --buildtype release -Dwith_x11=no -Dwith_glx=no -Dwith_wayland=no -Ddisable_drm=false && ninja -C "$w/a" install) >"$w/log" 2>&1 ||
    { tail -n 30 "$w/log" >&2; exit 1; }
codecs=av1_vaapi,hevc_vaapi,h264_vaapi
(cd "$w/f" && PKG_CONFIG_PATH=$pre/lib/pkgconfig ../ff/configure --prefix="$pre" --disable-everything --disable-autodetect --disable-programs --disable-doc --disable-debug --disable-network --disable-iconv \
    --disable-avdevice --disable-avformat --disable-swscale --disable-swresample --enable-static --disable-shared --enable-pic --enable-vaapi --enable-libdrm --enable-filter=scale_vaapi \
    --enable-encoder=$codecs --enable-hwaccel=$codecs --enable-decoder=av1,hevc,h264 --extra-cflags='-ffunction-sections -fdata-sections' && make -s -j"$jobs" install) >"$w/log" 2>&1 ||
    { tail -n 30 "$w/log" >&2; tail -n 20 "$w/f/ffbuild/config.log" >&2; exit 1; }
! grep -q '^#define CONFIG_GPL 1' "$w/f/config.h" || { echo "card.sh: GPL parts came in" >&2; exit 1; }
rm -rf "$out"; mkdir -p "$out/lib" "$out/include"
cp "$pre"/lib/libav*.a "$out/lib/"; cp -P "$pre"/lib/libva.so* "$pre"/lib/libva-drm.so* "$out/lib/"
cp -r "$pre"/include/lib* "$pre/include/va" "$out/include/"
