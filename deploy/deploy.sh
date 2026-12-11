#!/usr/bin/env bash
# Builds the WebAssembly version and publishes it to runwayperformance.com:8083.
#
# Files are uploaded to a staging directory and swapped in with a rename, so
# visitors never load a mix of old and new files. The previous version is kept
# in /var/www/kickoff.prev.
#
# One-time server setup (already done): deploy/Caddyfile.kickoff appended to
# /etc/caddy/Caddyfile.
#
#   deploy/deploy.sh
#   HOST=user@host URL=https://host:port deploy/deploy.sh
set -euo pipefail
cd "$(dirname "$0")/.."

HOST=${HOST:-root@runwayperformance.com}
URL=${URL:-https://runwayperformance.com:8083}
WEB_ROOT=/var/www/kickoff
OUT=build-web

GEN=()
command -v ninja >/dev/null && GEN=(-G Ninja)
emcmake cmake -S . -B "$OUT" "${GEN[@]}" -DCMAKE_BUILD_TYPE=Release
cmake --build "$OUT" -j

echo "Uploading to $HOST ..."
ssh "$HOST" "rm -rf $WEB_ROOT.new && mkdir -p $WEB_ROOT.new/sounds"
scp -q "$OUT"/index.html "$OUT"/index.js "$OUT"/index.wasm "$HOST:$WEB_ROOT.new/"
scp -q "$OUT"/sounds/*.ogg "$HOST:$WEB_ROOT.new/sounds/"
ssh "$HOST" "set -e
	find $WEB_ROOT.new -type d -exec chmod 755 {} + && find $WEB_ROOT.new -type f -exec chmod 644 {} +
	rm -rf $WEB_ROOT.prev
	if [ -d $WEB_ROOT ]; then mv $WEB_ROOT $WEB_ROOT.prev; fi
	mv $WEB_ROOT.new $WEB_ROOT"

# Verify the live site serves exactly what was just built.
if curl -fsS "$URL/index.wasm" | cmp -s - "$OUT"/index.wasm; then
	echo "Deployed: $URL/"
else
	echo "ERROR: $URL/index.wasm does not match the local build" >&2
	exit 1
fi
