#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Only the tests that a change can break: quick.sh [TEST...]
# Without a TEST it takes the files that differ from the main branch of Enlace,
# committed or not, and the table below. TEST is a part of lab2.py, or t_wg,
# fuzz_chat, plugins.sh, compat... Everything runs on GitHub, at each push.
# BASE=COMMIT compares with something else.
cd "$(dirname "$0")/.." || exit 1
service='firewall who access chat net again return lossy t_wg fuzz_join' # access sees that a closed port ends what came by it
tests_of() { case $1 in
  src/access_ui.h) echo access_window ;;
  src/access*.h|src/guest.h) echo access access_time access_ask access_block block_remote fuzz_access ;;
  src/forward.h|rust/src/forward.rs|tests/forward.py) echo rust forward.py forward forward_cli ;;
  src/forward_ui.h) echo access_window ;;
  src/passage.h) echo passage access firewall net fuzz_access ;;
  src/passage_ui.h) echo access_window ;;
  src/ultra.h) echo ultra ultra_falls ultra_three tor_invite firewall net ;;
  src/look.h|src/look_ui.h) echo t_look window ;;
  src/ultra_ui.h) echo ultra_window window ;;
  src/history.h) echo history chat group net ;;
  src/history_ui.h) echo access_window talk groups ;;
  src/compat.h) echo access_ask fuzz_access admins_more compat ;;
  src/council.h|src/manager.h|tests/sim_council.c) echo sim_council admins admins_more managers net compat ;;
  src/admins_ui.h) echo access_window ;;
  src/invite_ui.h) echo invite_window window ;;
  src/domain.h) echo domain organic net compat ;;
  src/domain_ui.h|src/onion_ui.h) echo window ;;
  src/onion.h) echo fuzz_onion tor_invite tor_more tor_back tor_bad tickets net compat ;;
  src/organic.h|tests/sim_organic.c) echo sim_organic organic tickets net compat ;;
  src/organic_ui.h) echo organic_window window ;;
  src/ticket.h) echo tickets fuzz_ticket fuzz_join ;;
  src/chat.[ch]) echo history chat crowd control fuzz_chat ;;
  src/remote_ui.h|src/control.h|src/hands*|src/wayland.h) echo remote alone control fuzz_remote ;;
  src/chat_ui.h) echo talk ;;
  src/group.h) echo history group muted fuzz_group ;;
  src/group_ui.h) echo groups ;;
  src/plug.h) echo plugins fuzz_plug ;;
  src/plugin*|plugins/*|tests/plugin*) echo plugin_windows plugins.sh ;;
  src/voice.h) echo voice group ;;
  src/voice_ui.h|src/audio.*) echo voices ;;
  src/spoken_ui.h|src/voice_note.*) echo spoken ;;
  src/screen_ui.h|src/room_ui.h|src/capture*|src/video.*) echo screen ;;
  src/media*) echo files ;;
  src/shades.*|src/screen_codec.*|src/card*|src/live.h|packaging/card*) echo t_card card card_groups card_remote ;;
  src/window.cpp|src/signs.h|src/photo_ui.h) echo window ;;
  rust/*|src/rust.h|tests/fuzz_book.c) echo rust sim_council sim_organic ;;
  src/talk_apps.h) echo t_talk ;;
  src/elo.c|src/own_tray.h|src/rt.h|src/dbus.h) echo icon ;;
  data/enlace-cli) echo cli forward_cli history passage ultra_cli ;;
  tests/term.py) echo cli elo_cli.sh ;;
  elo-cli/*.md) ;;
  elo-cli/*|tests/elo_cli.sh) echo elo_cli.sh ;;
  tests/lab2.py|tests/lab_own.py) git diff -U0 "$base" -- "$1" | grep -E '^(@@|\+def)' | grep -oE 'def part_[a-z0-9_]+' | cut -c10- ;;
  tests/t_*.c*|tests/fuzz_*.c) t=${1##*/}; t=${t%.c*}; for x in "${!window[@]}"; do [ "${window[$x]}" != "$t" ] || t=$x; done; echo "${t/t_plugins/plugins.sh}" ;;
  src/grab.[ch]|src/capture_grab.h) echo screen ;; # and tests/grab.sh, on GitHub
  *.md|*.txt|.git*|LICENSE*|assets/*|data/*|docs/*|install.sh|packaging/*|src/win/*|src/*_win.*|tests/*) ;; # GitHub, or eyes
  src/elod.c|src/own*.h|src/wg.[ch]|src/filter.[ch]|src/nl.c|src/code.c|src/helper.c|src/tunnel.*|src/elo.h|Makefile|enlace.mk) echo $service ;;
  *) echo "quick: $1 is not in the table, so it gets the tests of the service" >&2; echo $service ;;
esac; }
# the parts of the lab that have a window, and the program that is their window
declare -A window=([access_window]=t_access [invite_window]=t_invite [organic_window]=t_organic [voices]=t_voice [spoken]=t_spoken [groups]=t_group [talk]=t_chat [screen]=t_screen [card]=t_screen [card_groups]=t_group [card_remote]=t_remote [remote]=t_remote [alone]=t_remote [files]=t_files [window]=t_window [plugin_windows]=t_link)

if [ $# = 0 ]; then
  remote=$(git remote -v | awk 'tolower($2) ~ /\/enlace(\.git)?$/ { print $1; exit }')
  base=${BASE:-$(git merge-base HEAD "${remote:-origin}/main")} || exit 1
  set -- $({ git diff --name-only "$base"; git ls-files -o --exclude-standard; } | while read -r f; do tests_of "$f"; done | awk '!seen[$0]++' | tr ' ' '\n' | awk '!seen[$0]++')
  [ $# -gt 0 ] || { echo "quick: nothing in this change has a quick test"; exit 0; }
fi
q=build/quick make=build/quick.mk out=$(mktemp -d); trap 'rm -r "$out"' EXIT; mkdir -p $q
# The same rules in a folder of its own. The windows go without the sanitizers, and a mistake ends t_wg: much quicker to compile
sed -E 's#build/(t_|fuzz_|sim_|elod|plugin_talk)#build/quick/\1#g; s/-O1 -g -fsanitize=address,undefined -std=c\+\+17/-O0 -std=c++17/; s/undefined -o/undefined -fno-sanitize-recover=all -o/' <(sed -e '/^include enlace.mk/{r enlace.mk' -e 'd}' Makefile) >$make.new
cmp -s $make.new $make && rm $make.new || mv $make.new $make
need=$q/elod; ln -sfn ../enlace-media $q/enlace-media; ln -sfn ../samples $q/samples
unshare -Urn ip link add w type wireguard 2>/dev/null || { export USER_NET=abc; need+=" $q/elod-user" note=' (no WireGuard in this kernel: its firewall was left out)'; }
for t; do case $t in
  plugins.sh) need+=" $q/t_plugins" ;; compat|rust|elo_cli.sh|forward.py) ;; t_card) need+=" build/pretend/t_card" ;; t_*|fuzz_*|sim_*) need+=" $q/$t" ;;
  *) grep -qs "^def part_$t(" tests/lab2.py tests/lab_own.py || { echo "quick: there is no test called $t"; exit 2; }
     [ -z "${window[$t]}" ] || need+=" $q/${window[$t]}"; [ $t != files ] || need+=" build/samples.ok"; [[ $t != card* ]] || need+=" build/pretend/enlace-card" ;;
esac; done
make -s -j"$(nproc)" -f $make $need >"$out/make" 2>&1 || { grep -iE 'error|undefined|\*\*\*' "$out/make" | head -20; echo "quick: it does not compile"; exit 1; }
built=$SECONDS

run() { case $1 in # its text goes to a file
  rust) make -s check-rust ;;
  compat) PARTS='chat return two_nets' tests/compat.sh ;;
  elo_cli.sh) tests/elo_cli.sh ;;
  forward.py) tests/forward.py $q/elod ;;
  plugins.sh) T_PLUGINS=$q/t_plugins tests/plugins.sh ;;
  t_card) build/pretend/t_card ;;
  t_*|fuzz_*|sim_*) $q/"$1" && echo "PASS $1" || echo "FAIL $1 ended with $?" ;;
  *) LAB=lab2.py LIMIT=200 tests/run.sh "$PWD/$q/elod" "$1" ;;
esac >"$out/$1" 2>&1; ! grep -q '^FAIL' "$out/$1" && grep -q '^PASS' "$out/$1"; }
for t; do { run "$t" || touch "$out/$t.bad"; } & done; wait
for t; do [ ! -e "$out/$t.bad" ] || run "$t" || bad+=" $t"; done # once more and alone: some measure time
for t in $bad; do echo "== $t"; { grep '^FAIL' "$out/$t" || tail -15 "$out/$t"; } | cut -c1-300; done
echo "quick: $(cat "$out"/* | grep -c '^PASS') passed in $SECONDS s, $built of them to compile$note${bad:+. FAILED:$bad}  [$*]"
[ -z "$bad" ]
