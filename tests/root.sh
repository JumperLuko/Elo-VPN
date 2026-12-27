#!/bin/sh
# The cases that need the real root (some nftables rules): still inside
# private namespaces, the network of this PC is not touched.
e=$(realpath "$1") || exit 1
cd "$(dirname "$0")" || exit 1
export AS_ROOT=1 LIMIT=260
./run.sh "$e" "hard nat A" "hard nat B" "both easy" "ipv6 both" & first=$!
LAB=lab2.py ./run.sh "$e" games return moved firewall router_tcp & second=$!
status=0
wait "$first" || status=1
wait "$second" || status=1
exit "$status"
