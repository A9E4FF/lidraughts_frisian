#!/bin/sh
# Assembles the local site in dist/local-site (open dist/local-site/index.html from disk).
#
#   ui/local/build.sh          uses what ./ui/build and the rules JS build already produced
#   ui/local/build.sh --full   runs both first: ./ui/build dev, then (cd core && sbt draughtsJS/rulesJs)
#
# The first needs Node 14 (see .nvmrc), the second JDK 8 and sbt.
set -e
cd "$(dirname "$0")/../.."
if [ "$1" = "--full" ]; then
  PATH="$PWD/node_modules/.bin:$PATH" ./ui/build dev
  (cd core && sbt draughtsJS/rulesJs)
fi
node ui/local/build.js
