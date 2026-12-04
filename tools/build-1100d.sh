#!/bin/sh
# Build the 1100D SD card zip inside Docker.
# Output: platform/1100D.105/build/magiclantern.zip
set -e
cd "$(dirname "$0")/.."
docker build -t magic-bulb-build docker
docker run --rm -v "$PWD":/src magic-bulb-build "$@"
