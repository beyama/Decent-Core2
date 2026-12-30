#!/bin/sh
set -eu
cd "$(dirname "$0")"
build=../.pio/kitchen-mac
live=""
if [ "${1:-}" = "--live" ]; then
    live="${2:?Tablet-IP fehlt}"
    shift 2
fi
cmake -S . -B "$build" "$@"
cmake --build "$build" --parallel 8
ctest --test-dir "$build" --output-on-failure
if [ -n "$live" ]; then exec "$build/kitchen" --live "$live"; fi
exec "$build/kitchen"
