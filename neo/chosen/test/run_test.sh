#!/bin/sh
# Builds test_online and runs a host and a player through a local relay server.
# RELAY=path/to/NotBlood-Chosen/server/relay.py (needs python3 with aiohttp)
set -e
cd "$(dirname "$0")"
RELAY=${RELAY:-relay.py}
OUT=${TMPDIR:-/tmp}/chosen-test
mkdir -p "$OUT"
g++ -std=c++17 -O1 -Wall -o "$OUT/test_online" test_online.cpp ../chosen_online.cpp ../netrelay.cpp -lpthread
PORT=8723 BLOOD_KEY=k PUBLIC=1 WEB_UPDATE_HOURS=0 DATA_DIR="$OUT/data" python3 "$RELAY" > "$OUT/relay.log" 2>&1 &
relay=$!
trap 'kill $relay 2>/dev/null' EXIT
sleep 2
"$OUT/test_online" host 127.0.0.1:8723 27999 > "$OUT/host.log" 2>&1 &
host=$!
sleep 2
"$OUT/test_online" join 127.0.0.1:8723
wait $host && echo "host and player: OK"
