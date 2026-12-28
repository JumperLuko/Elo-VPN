#!/bin/sh
# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Fetch pinned audio dependencies: the sound devices, and RNNoise, which takes
# the noise out of the microphone. For the offline builds: nothing is
# downloaded by the app.
set -eu
mkdir -p build
get() {
    dst=build/$1
    if ! echo "$2  $dst" | sha256sum -c --status 2>/dev/null; then
        temp=$(mktemp build/audio.XXXXXX)
        trap 'rm -f "$temp"' EXIT
        curl -fsSL --retry 3 --proto '=https' --proto-redir '=https' "$3" -o "$temp"
        echo "$2  $temp" | sha256sum -c --quiet
        mv "$temp" "$dst"
    fi
}
get miniaudio.h 7e4f3f13c8fe66df2080ac3dd12a89193e3c2463cb7f067c798abd7331cd8ee6 https://raw.githubusercontent.com/mackron/miniaudio/0.11.23/miniaudio.h
get rnnoise.tar.gz 1641712c9ae31f3b364e8b2f2e0ec3ce24330e76055c151f695941b0ea5d3987 https://github.com/xiph/rnnoise/archive/refs/tags/v0.1.1.tar.gz
if [ "${1:-}" = windows ]; then
    get opus.tar.gz 6ffcb593207be92584df15b32466ed64bbec99109f007c82205f0194572411a1 https://downloads.xiph.org/releases/opus/opus-1.6.1.tar.gz
fi
