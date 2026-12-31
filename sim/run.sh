#!/bin/sh
set -eu
cd "$(dirname "$0")"
build=../.pio/kitchen-mac
live=""
app=core2-demo
if [ "${1:-}" = "--test" ]; then app=test; shift; fi
if [ "${1:-}" = "--offline" ]; then app=kitchen; shift; fi
if [ "${1:-}" = "--live" ]; then
    live="${2:?Missing tablet IP}"
    shift 2
fi
cmake -S . -B "$build" "$@"
cmake --build "$build" --parallel 8
ctest --test-dir "$build" --output-on-failure
if [ "$app" = test ]; then exit 0; fi
if [ -n "$live" ]; then exec "$build/kitchen" --live "$live"; fi
exec "$build/$app"
