#!/bin/sh
# The plugin's own tests: the tile's logic on this computer, then every fetch against Transitous' live answers through
# the Tessera app's code. Run from anywhere; needs clang++ (or c++), and the bench of tessera-plugins beside this
# repository (its Python has PyYAML and its cache the app's code), or PYTHON and TESSERA_APP.
set -e
cd "$(dirname "$0")/.."
PLUGINS=${PLUGINS:-../tessera-plugins}
PYTHON=${PYTHON:-$PLUGINS/tools/.cache/preview-venv/bin/python}
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -I components tests/test_departures.cpp -o "$OUT/test_departures"
"$OUT/test_departures"
"$PYTHON" tests/test_fetches.py
