#!/bin/sh
# Starts the Frisian Draughts local site on http://localhost:8080/ (needs only Node 14 or newer).
# Run it from the unzipped site folder: sh start-server.sh   (or pass a port: sh start-server.sh 9000)
cd "$(dirname "$0")" || exit 1
if ! command -v node >/dev/null 2>&1; then
  echo "Node is not installed. Get it from https://nodejs.org/ and run this again."
  exit 1
fi
exec node serve.js "$@"
