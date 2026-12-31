#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# gpu_bench.sh PREFIX OUT: tests/gpu_bench.cpp as a program. PREFIX has FFmpeg
# (vaapi encoders and hwaccels, scale_vaapi, libdav1d) and dav1d, both static;
# libva and libdrm are the ones of the system.
set -eu
cd "$(dirname "$0")/.."
w=$(mktemp -d); trap 'rm -r "$w"' EXIT
sed -e '/#include "capture.h"/d' -e 's|"video.h"|"'"$PWD"'/src/video.h"|' -e '/^void Capture::put/,$d' src/video.cpp >"$w/video.cpp" # without the part that needs Qt
c="-std=c++17 -O2 -Wall -Wextra -I$1/include -Ibuild/video/include"
# shellcheck disable=SC2086
g++ $c "$w/video.cpp" tests/gpu_bench.cpp -o "$2" -static-libstdc++ -static-libgcc -L"$1/lib" -lavfilter -lavcodec -lavutil -ldav1d build/video/libelovideo.a -lva-drm -lva -ldrm -lm -lpthread
strip "$2"
