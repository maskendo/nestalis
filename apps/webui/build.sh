#!/bin/sh
# Builds Nestalis for the web: the engine alone for WebAssembly (with threads and without) and the
# web interface, and puts the site together, with the classic version (the desktop program in the
# browser, apps/web) under clasico/ when it is given. See apps/webui/README.md.
#
#   source emsdk/emsdk_env.sh               # Emscripten 5.0.5, activated; Node.js 20 or later
#   apps/webui/build.sh [site] [classic]    # default: site-webui; classic: a site made by apps/web/build-web.sh
#
# BUILD_DIR             where the engine builds go (default build-web)
# NESTALIS_DONATE_URL   the address of Help › Support Nestalis (none: the entry is not shown)
set -e
cd "$(dirname "$0")/../.."
B="${BUILD_DIR:-build-web}"
OUT="${1:-site-webui}"
CLASSIC="$2"
command -v emcc > /dev/null || { echo "Emscripten is not active: source emsdk/emsdk_env.sh" >&2; exit 1; }
common="-G Ninja -Wno-dev -DCMAKE_BUILD_TYPE=Release -DNESTALIS_BUILD_SHARED=OFF -DNESTALIS_BUILD_TESTS=OFF
        -DNESTALIS_BUILD_GUI=OFF -DNESTALIS_BUILD_WEBENGINE=ON $NESTALIS_ENGINE_CMAKE_ARGS"
# shellcheck disable=SC2086 # the settings are meant to be split into words
emcmake cmake -S . -B "$B/engine-st" $common -DCMAKE_CXX_FLAGS=-fwasm-exceptions
# shellcheck disable=SC2086
emcmake cmake -S . -B "$B/engine-mt" $common "-DCMAKE_CXX_FLAGS=-fwasm-exceptions -pthread" -DCMAKE_C_FLAGS=-pthread
cmake --build "$B/engine-st" --target nestalis_engine
cmake --build "$B/engine-mt" --target nestalis_engine
mkdir -p apps/webui/public/engine
for f in nestalis-engine.js nestalis-engine.wasm; do cp "$B/engine-st/apps/webengine/$f" apps/webui/public/engine/; done
for f in nestalis-engine-mt.js nestalis-engine-mt.wasm; do cp "$B/engine-mt/apps/webengine/$f" apps/webui/public/engine/; done
version=$(sed -n 's/^project(Nestalis VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
NESTALIS_BUILD="$version-$(git rev-parse --short HEAD 2> /dev/null || date +%s)"
export NESTALIS_BUILD
[ -n "$CLASSIC" ] && NESTALIS_CLASSIC=1 && export NESTALIS_CLASSIC
(cd apps/webui && npm ci --no-audit --no-fund && npm run build)
python3 apps/webui/make-site.py --ui apps/webui/dist --out "$OUT" ${CLASSIC:+--classic "$CLASSIC"}
