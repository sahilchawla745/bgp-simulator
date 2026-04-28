#!/usr/bin/env bash
set -e
echo "Compiling..."
emcc bgp_sim.cpp -O2 -std=c++17 \
    -s EXPORTED_FUNCTIONS='["_run_sim"]' \
    -s EXPORTED_RUNTIME_METHODS='["cwrap","FS"]' \
    -s ALLOW_MEMORY_GROWTH=1 \
    -s INITIAL_MEMORY=67108864 \
    -s MAXIMUM_MEMORY=2147483648 \
    -s FORCE_FILESYSTEM=1 \
    -s MODULARIZE=1 \
    -s EXPORT_NAME='BGPModule' \
    -s ENVIRONMENT='web' \
    -o bgp_sim.js
echo "Done. Files: index.html  bgp_sim.js  bgp_sim.wasm"
echo "Test: python3 -m http.server 8080"
