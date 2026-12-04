#!/bin/sh
# Puts a Chosen web site together: the launcher (this folder), the port's game.js and the engine files,
# then the zip a relay installs at /play/ (the release asset ending in -web.zip).
#   build-site.sh <site dir> <game.js> <version> <zip name> <engine files...>
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
SITE=$1; GAMEJS=$2; VERSION=$3; ZIP=$4
shift 4
rm -rf "$SITE"
mkdir -p "$SITE"
cp "$HERE/index.html" "$HERE/app.js" "$HERE/sw.js" "$SITE/"
cp "$GAMEJS" "$SITE/game.js"
for f in "$@"; do cp "$f" "$SITE/"; done
HASH=$(cat "$SITE"/* | sha256sum | cut -c1-12)
sed -i "s/__VERSION__/$VERSION/g; s/__BUILD__/$HASH/g" "$SITE"/index.html "$SITE"/app.js "$SITE"/sw.js
for f in "$SITE"/*.wasm "$SITE"/*.js; do gzip -9 -k -n "$f"; done
# "-": no zip (the caller puts several sites together)
if [ "$ZIP" != "-" ]; then
    rm -f "$ZIP"
    (cd "$SITE" && zip -q -r -9 "$ZIP" .)
fi
echo "web site: $SITE -> $ZIP ($VERSION, $HASH)"
