#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
json=.pio/libdeps/core2/ArduinoJson/src
test -d "$json" || { echo "Run pio run first"; exit 1; }
"${CXX:-c++}" -std=c++11 -Wall -Wextra -Werror -Isrc -I"$json" test/status.cpp -o .pio/check_status
.pio/check_status
