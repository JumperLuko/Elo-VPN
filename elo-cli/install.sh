#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Installs elo-cli, the menus in the terminal for the official Elo.
#
#   curl -fsSL https://raw.githubusercontent.com/JumperLuko/Enlace/main/elo-cli/install.sh | sh
#
# When Elo is not here, it runs the installer of Kxinha first, as it is. Then it
# puts one file in /usr/local/bin, and jq with the package manager. Run it again
# to update elo-cli; Elo is updated with "elo-cli update", or in its window.
# "| sh -s -- uninstall" takes elo-cli away. Elo and its networks stay.
#
#   ELO_CLI_SERVER=1       on with the PC, and never turns off. It is chosen by
#                          itself when the PC has no desktop; 0 says no
#   ELO_CLI_REF=branch     from another branch of the repository
set -eu
main() {
  bin=/usr/local/bin/elo-cli
  has() { command -v "$1" >/dev/null 2>&1; }
  say() { printf '%s\n' "elo-cli: $*"; }
  die() { printf '%s\n' "elo-cli: $*" >&2; exit 1; }
  root() {
    if [ "$(id -u)" = 0 ]; then "$@"
    elif has sudo && { sudo -n true 2>/dev/null || (: </dev/tty) 2>/dev/null; }; then sudo "$@"
    elif has pkexec; then pkexec "$@"
    else die "this needs root: install sudo or run as root"; fi
  }
  [ "$(uname -s)" = Linux ] || die "elo-cli runs only on Linux"
  if [ "${1-}" = uninstall ]; then
    [ ! -e /etc/systemd/system/elo.service.d/elo-cli.conf ] || "$bin" server off || die "server mode could not be turned off, nothing was removed"
    root rm -f "$bin"
    say "removed. Elo and its networks are still here"
    return
  fi
  [ $# = 0 ] || die "unknown option $1"
  has curl || die "curl is missing"
  has bash || die "bash is missing"

  # the two are the same service on the PC, and the installer of Elo would clash with it
  for p in enlace-vpn enlace-server; do
    if { has dpkg && dpkg -s $p 2>/dev/null | grep -q '^Status: .* installed$'; } || { has rpm && rpm -q $p >/dev/null 2>&1; } || { has pacman && pacman -Qq $p >/dev/null 2>&1; }; then
      die "this PC has Enlace, which takes the place of Elo. Its menus are enlace-cli. Nothing was changed"
    fi
  done

  tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
  case $0 in
    */install.sh) cp "${0%/*}/elo-cli" "$tmp/elo-cli" ;; # of a copy of the repository
    *) curl -fsSL --retry 2 -o "$tmp/elo-cli" "https://raw.githubusercontent.com/JumperLuko/Enlace/${ELO_CLI_REF:-main}/elo-cli/elo-cli" || die "GitHub did not answer" ;;
  esac
  { head -n 1 "$tmp/elo-cli" | grep -q '^#!/usr/bin/env bash$' && bash -n "$tmp/elo-cli"; } 2>/dev/null || die "the download is not complete, nothing was installed"

  if ! has elod; then
    say "Elo is not here. Running its official installer, of github.com/Kxinha/Elo-VPN"
    if curl -fsSL -o "$tmp/elo.sh" https://raw.githubusercontent.com/Kxinha/Elo-VPN/main/install.sh; then sh "$tmp/elo.sh" </dev/null || die "the installer of Elo did not finish"
    elif curl -fsSL -o "$tmp/elo.sh" https://gitlab.com/kxinha/Elo-VPN/-/raw/main/install.sh; then ELO_MIRROR=gitlab sh "$tmp/elo.sh" </dev/null || die "the installer of Elo did not finish"
    else die "no answer from GitHub and GitLab"; fi
  fi
  if ! has jq; then
    say "installing jq"
    if has rpm-ostree && [ -e /run/ostree-booted ]; then root rpm-ostree install -y jq
    elif has apt-get; then root apt-get install -yq jq </dev/null || { root apt-get update -q && root apt-get install -yq jq </dev/null; }
    elif has dnf; then root dnf install -y jq
    elif has zypper; then root zypper --non-interactive install jq
    elif has pacman; then root pacman -S --noconfirm jq
    elif has yum; then root yum install -y jq
    fi || die "jq could not be installed. Install it and run this again"
  fi
  root mkdir -p /usr/local/bin
  root install -m 755 "$tmp/elo-cli" "$bin"

  if ! has elod; then say "installed. Restart the PC to use Elo, and then run: elo-cli"; return; fi # rpm-ostree
  desktop() {
    [ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] || return 0
    for f in /usr/share/wayland-sessions/*.desktop /usr/share/xsessions/*.desktop; do [ ! -e "$f" ] || return 0; done
    return 1
  }
  case ${ELO_CLI_SERVER:-} in 0) on= ;; ?*) on=1 ;; *) on=; desktop || on=1 ;; esac
  if [ "$on" ] && [ -d /run/systemd/system ]; then
    if "$bin" server on; then say "installed, and Elo is on. It starts with the PC and does not turn off by itself. Now run: elo-cli"; return; fi
    say "server mode did not turn on. Try: elo-cli server on"
  fi
  say "installed. Now run: elo-cli"
}
main "$@"
