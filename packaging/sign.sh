#!/bin/sh
# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Signs the list of files of a release: sign.sh [DIR [KEY]]
# The key (Ed25519, PEM) never leaves the computer of the maintainer. Its
# public half is src/update_key.h; a release with another one is refused by
# every Enlace already installed.
set -eu
dir=${1:-$(dirname "$0")/../dist} key=${2:-$HOME/.config/enlace-release/key.pem}
cd "$dir"
sha256sum -c --quiet SHA256SUMS
openssl pkeyutl -sign -rawin -inkey "$key" -in SHA256SUMS -out SHA256SUMS.sig
echo "signed $(pwd)/SHA256SUMS"
