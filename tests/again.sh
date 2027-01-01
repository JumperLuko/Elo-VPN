#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# again.sh LOG: what failed in "make check", once more and alone. For a busy or
# slow computer, as the ones of GitHub: there tens of parts run at once, and the
# ones that measure time fail. Before: AGAIN=FILE make -i check | tee LOG, and
# run.sh writes in FILE which parts of the lab failed.
#
# What only measures how fast a screen is fails there alone too. It is shown, and
# does not count. Everything else that fails twice is a mistake.
cd "$(dirname "$0")/.." || exit 1
slow='media: moving\.webp|screen: .*[0-9] (ms|fps)|screen: 60 fps at once' # the ffmpeg of Ubuntu cannot read that WebP, to compare
touch "$AGAIN" "$AGAIN.lines"
# what is not of the lab has no second time
bad=$(grep '^FAIL' "$1" | grep -vxFf "$AGAIN.lines")
# a test that does not compile says nothing else
bad+=$'\n'$(sed -nE 's/^make[^:]*: \*?\*?\*? ?\[[^]]*: (build\/[^]]*)\] Error.*/FAIL \1 was not built/p' "$1")
while IFS='|' read -r lab user elod part <&3; do
  out=$(AGAIN='' LIMIT=280 LAB=$lab USER_NET=$user tests/run.sh "$elod" "$part" 2>&1 </dev/null | grep '^FAIL')
  echo "again: $part$([ -n "$out" ] && printf '\n%s' "$out" || echo ', and it works')"
  bad+=$'\n'$out
done 3< <(sort -u "$AGAIN")
# a window with one of those ends with an error, because of it
! grep -qE '^FAIL screen: .*[0-9] (ms|fps)' <<<"$bad" || slow+='|(screen|group) window ends well'
grep '^FAIL' <<<"$bad" | sort -u | grep -E "$slow" | sed 's/^FAIL /::warning::too slow here: /'
! grep '^FAIL' <<<"$bad" | sort -u | grep -vE "$slow"
