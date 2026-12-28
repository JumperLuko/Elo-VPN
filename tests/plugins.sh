#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# The plugins, from the catalog to the call, with a key and a site of its own.
# Needs build/t_plugins. With SHOT=DIR it leaves pictures of the tab there.
set -eu
cd "$(dirname "$0")/.."
w=$(mktemp -d); trap 'kill $site 2>/dev/null || true; rm -r "${w:?}"' EXIT; site=
mkdir -p "$w/bin" "$w/www" "$w/home"
openssl genpkey -algorithm ed25519 -out "$w/key"
pub=$(openssl pkey -in "$w/key" -pubout -outform DER | tail -c 32 | od -An -tx1 | tr -d ' \n')
make -s build/elod >/dev/null
cc -D_GNU_SOURCE -O1 -std=gnu11 -w "-DELO_UPDATE_KEY=\"$pub\"" -o "$w/bin/elod" src/elod.c src/chat.c src/nl.c src/code.c src/helper.c vendor/monocypher.c vendor/monocypher-ed25519.c
cp -r plugins "$w/plugins"; mkdir -p "$w/build/plugins"
one() { # ID USES PLATFORMS: a plugin that misbehaves
    mkdir -p "$w/plugins/$1"
    cat >"$w/plugins/$1/plugin.json" <<J
{"id": "$1", "version": "1.0.0", "api": 1, "name": {"en": "Try $1", "pt": "Teste $1"}, "about": {"en": "Only for the tests.", "pt": "Só para os testes."}, "author": "tests", "license": "GPL-3.0-or-later",
 "uses": [$2], "platforms": ["$3"], "settings": [
  {"key": "do", "type": "text", "name": {"en": "What", "pt": "O que"}, "default": "${1%%-*}"},
  {"key": "secret", "type": "text", "secret": true, "name": {"en": "A file", "pt": "Um arquivo"}, "default": "$w/home/secret"},
  {"key": "often", "type": "number", "min": 1, "max": 9, "name": {"en": "How often", "pt": "Quantas vezes"}, "default": 3},
  {"key": "loud", "type": "switch", "name": {"en": "Loud", "pt": "Alto"}, "default": false}]}
J
    printf '#!/bin/sh\ncc -static -O1 -w -I. -o "$2" ../../tests/plugin_try.c -lpthread\n' >"$w/plugins/$1/build.sh"; echo x >"$w/plugins/$1/README.md"; echo x >"$w/plugins/$1/LICENSES"
}
mkdir -p "$w/tests"; cp tests/plugin_try.c "$w/tests/"
p=linux-$(uname -m)
one nosy '"voice"' "$p"; one nosy-online '"voice", "network"' "$p"; one slow '"voice"' "$p"; one crash '"voice"' "$p"; one deaf '"voice"' "$p"; one other '"voice"' windows-i686
export PLATFORMS="$p"
some="louder-voice nosy nosy-online slow crash deaf"
publish() { packaging/sign.sh "$w/www/$1" "$w/key" >/dev/null; }
make_() { sh "$w/plugins/build.sh" "$w/www/$1" $some >/dev/null; publish "$1"; }
make_ good
# 2: a newer version of one, and another one taken back
sed -i 's/^number .*/number 2/' "$w/plugins/catalog.txt"; echo 'taken-back crash' >>"$w/plugins/catalog.txt"
sed -i 's/"version": "1.0.0"/"version": "1.0.1"/' "$w/plugins/louder-voice/plugin.json"; some="louder-voice nosy slow deaf"; make_ next
cp -r "$w/www/good" "$w/www/changed"; printf x | dd bs=1 count=1 conv=notrunc status=none of="$w/www/changed/slow-1.0.0-$p"                       # the program is not the one that was signed
cp -r "$w/www/good" "$w/www/forged"; sed -i 's/Only for/Not for/' "$w/www/forged/catalog.json"          # the list is not
cp -r "$w/www/good" "$w/www/stranger"; openssl genpkey -algorithm ed25519 -out "$w/other"; packaging/sign.sh "$w/www/stranger" "$w/other" >/dev/null
some=louder-voice; make_ sample
echo mine >"$w/home/secret"
python3 -I -c '
import http.server, functools, sys
class H(http.server.SimpleHTTPRequestHandler):
    def copyfile(self, src, dst):
        # Cancellation and oversized downloads intentionally close the socket.
        try: super().copyfile(src, dst)
        except (BrokenPipeError, ConnectionResetError): pass
    def log_message(self, *a):
        with open(sys.argv[2], "a") as f: f.write(self.path + "\n")
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(H, directory=sys.argv[1]))
open(sys.argv[3], "w").write(str(s.server_port)); s.serve_forever()' "$w/www" "$w/asked" "$w/port" & site=$!
while [ ! -s "$w/port" ]; do kill -0 "$site" || exit 1; sleep .1; done; : >"$w/asked"
export PATH="$w/bin:$PATH" ELO_UPDATE_URL=x TRY_PORT="$(cat "$w/port")" XDG_DATA_HOME="$w/home/data" XDG_CONFIG_HOME="$w/home/config" QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}" ELO_SOCK="$w/none"
build/t_plugins "http://127.0.0.1:$(cat "$w/port")" "$w/asked"
