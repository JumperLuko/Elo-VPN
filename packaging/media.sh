#!/bin/sh
# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# media.sh [TARGET]: the part of FFmpeg that reads pictures, videos and sound,
# with dav1d for AV1, as build/media/lib and its headers. Only what opens a
# file: no encoder, no network, nothing under the GPL. enlace-media carries it, so
# every system opens the same files and nothing is installed.
#   TARGET: empty for this PC, or x86_64-w64-mingw32, i686-w64-mingw32
# MEDIA_OUT is another folder for the result.
# Needs nasm, make, meson, ninja, zlib and a C compiler. "media.sh fetch" only
# downloads the source, for the builds without a network.
set -eu
cd "$(dirname "$0")/.."
ff=9.1 ff_sum=1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433
av=1.5.5 av_sum=ca96b1d0ba3f01f55de7231d775892b64994ba061aaeeaaa4f662a390b3abf9e
mkdir -p build
get() { # FILE SUM URL
    ! echo "$2  build/$1" | sha256sum -c --status 2>/dev/null || return 0
    t=$(mktemp build/media.XXXXXX)
    trap 'rm -f "$t"' EXIT
    curl -fsSL --retry 3 --proto '=https' --proto-redir '=https' "$3" -o "$t"
    echo "$2  $t" | sha256sum -c --quiet
    mv "$t" "build/$1"
    trap - EXIT
}
get ffmpeg.tar.xz $ff_sum "https://ffmpeg.org/releases/ffmpeg-$ff.tar.xz"
get dav1d.tar.xz $av_sum "https://downloads.videolan.org/pub/videolan/dav1d/$av/dav1d-$av.tar.xz"
[ "${1:-}" != fetch ] || exit 0

out=${MEDIA_OUT:-$PWD/build/media${1:+-$1}} target=${1:-} cross=${1:+$1-}
for p in nasm meson ninja; do command -v $p >/dev/null || { echo "media.sh: install $p" >&2; exit 1; }; done
w=$(mktemp -d "${TMPDIR:-/tmp}/enlace-media.XXXXXX")
trap 'rm -rf "$w"' EXIT
tar -xJf build/ffmpeg.tar.xz -C "$w"; tar -xJf build/dav1d.tar.xz -C "$w"
jobs=$(nproc 2>/dev/null || echo 4); pre=$w/pre
set --
if [ -n "$target" ]; then
    cpu=${target%%-*}; [ "$cpu" = x86_64 ] && family=x86_64 || family=x86
    printf "[binaries]\nc = '%sgcc'\nar = '%sar'\nstrip = '%sstrip'\nwindres = '%swindres'\n[host_machine]\nsystem = 'windows'\ncpu_family = '%s'\ncpu = '%s'\nendian = 'little'\n" \
        "$cross" "$cross" "$cross" "$cross" $family "$cpu" >"$w/cross"
    set -- --cross-file "$w/cross"
fi
(meson setup "$w/dav1d-$av" "$w/a" "$@" --prefix "$pre" --libdir lib --buildtype release -Ddefault_library=static -Denable_tools=false -Denable_tests=false -Denable_examples=false &&
    ninja -C "$w/a" install) >"$w/log" 2>&1 || { tail -n 30 "$w/log" >&2; exit 1; }

video=h264,hevc,vp8,vp9,libdav1d,mpeg4,msmpeg4v1,msmpeg4v2,msmpeg4v3,mpeg1video,mpeg2video,h263,flv,wmv1,wmv2,wmv3,vc1,theora,mjpeg,prores,rawvideo
image=gif,png,apng,webp,webp_anim,bmp,tiff
audio=aac,aac_latm,mp3float,mp2float,ac3,eac3,opus,vorbis,flac,alac,wmav1,wmav2,wmapro,amrnb,amrwb,adpcm_ms,adpcm_ima_wav,pcm_u8,pcm_s16le,pcm_s16be,pcm_s24le,pcm_s24be,pcm_s32le,pcm_s32be,pcm_f32le,pcm_f32be,pcm_f64le,pcm_alaw,pcm_mulaw
files=mpegvideo,m4v,h264,hevc,ac3,eac3,mov,matroska,avi,flv,asf,mpegts,mpegps,ogg,mp3,aac,wav,w64,flac,aiff,amr,gif,apng,webp_anim,image_png_pipe,image_jpeg_pipe,image_webp_pipe,image_bmp_pipe,image_tiff_pipe
parts=h264,hevc,vp8,vp9,av1,mpeg4video,mpegvideo,mpegaudio,h263,vc1,aac,aac_latm,ac3,opus,vorbis,flac,mjpeg,png,gif,webp,bmp
set -- --prefix="$pre" --disable-everything --disable-autodetect --disable-programs --disable-doc --disable-debug --disable-network --disable-iconv \
    --disable-avdevice --disable-avfilter --enable-static --disable-shared --enable-pic --enable-zlib --enable-libdav1d --pkg-config-flags=--static \
    --enable-decoder=$video,$image,$audio --enable-demuxer=$files --enable-parser=$parts --extra-cflags='-ffunction-sections -fdata-sections'
[ -z "$target" ] || set -- "$@" --enable-cross-compile --cross-prefix="$cross" --target-os=mingw32 --arch="$cpu" --pkg-config=pkg-config --enable-w32threads --disable-pthreads
mkdir "$w/f"
(cd "$w/f" && PKG_CONFIG_LIBDIR=$pre/lib/pkgconfig "../ffmpeg-$ff/configure" "$@" && make -s -j"$jobs" install) >"$w/log" 2>&1 ||
    { tail -n 30 "$w/log" >&2; tail -n 20 "$w/f/ffbuild/config.log" >&2; exit 1; }
! grep -q '^#define CONFIG_GPL 1' "$w/f/config.h" || { echo "media.sh: GPL parts came in" >&2; exit 1; }
rm -rf "$out"; mkdir -p "$out/lib" "$out/include"
cp "$pre"/lib/lib*.a "$out/lib/"
cp -r "$pre"/include/lib* "$out/include/"
cp "$w/ffmpeg-$ff/COPYING.LGPLv2.1" "$out/LICENSE.ffmpeg"; cp "$w/dav1d-$av/COPYING" "$out/LICENSE.dav1d"
echo "$ff" >"$out/ffmpeg-version"
