#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# build.sh PLATFORM PROGRAM: called by plugins/build.sh, in the folder of the plugin
set -eu
case $1 in
linux-x86_64) set -- "$2" "${CC:-cc}" -Wl,-z,noexecstack ;;
windows-x86_64) set -- "$2" x86_64-w64-mingw32-gcc -Wl,--dynamicbase,--nxcompat,--high-entropy-va,--no-insert-timestamp ;;
*) echo "louder-voice is not made for $1" >&2; exit 1 ;;
esac
"$2" -O2 -std=gnu11 -Wall -Wextra -Wshadow -fstack-protector-strong -static -s "$3" -o "$1" louder.c
