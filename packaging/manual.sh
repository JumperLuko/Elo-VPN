#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Copies the README and the changelog of an Elo to docs/, as the manual of what
# Enlace has from it: manual.sh COMMIT
set -eu
cd "$(dirname "$0")/.."
c=${1:?pass the commit of Elo}
v=$(git show "$c:src/elo.h" | sed -n 's/^#define ELO_VERSION "\(.*\)".*/\1/p')
{
  echo "> This is the README of Elo $v, as [Kxinha](https://github.com/Kxinha/Elo-VPN) wrote it. Enlace came from it, so what it says about networks, connections, calls and screens is the same here, with other names: the programs are \`enlace\` and \`enlaced\`, the invitations begin with \`enlace-\` and the addresses with \`10.67\`. To install Enlace, and for what only it has, see [its own README](../README.md). The two do not connect to each other."
  echo
  # the links inside the repository start from docs/ here
  git show "$c:README.md" | sed -e 's|src="docs/images/|src="images/|g' -e 's|](\(LICENSE\|src/\|vendor/\|packaging/\|tests/\|plugins/\)|](../\1|g'
} > docs/elo.md
{
  echo "> What each version of Elo changed, as [Kxinha](https://github.com/Kxinha/Elo-VPN) wrote it. Enlace has everything up to $v. [What Enlace changed](../CHANGELOG.md) is in another list."
  echo
  git show "$c:CHANGELOG.md"
} > docs/elo-changelog.md
