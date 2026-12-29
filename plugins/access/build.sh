#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# build.sh PLATFORM PROGRAM: called by plugins/build.sh, in the folder of the plugin
set -eu
[ "$1" = linux-x86_64 ] || { echo "access is not made for $1" >&2; exit 1; }
"${CC:-cc}" -O2 -std=gnu11 -Wall -Wextra -Wshadow -fstack-protector-strong -static -s -Wl,-z,noexecstack -o "$2" access.c
