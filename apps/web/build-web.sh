#!/bin/sh
# Builds Nestalis for the web: the build with threads, the one without, the single page, and the
# site put together from them (see apps/web/README.md).
#
#   source emsdk/emsdk_env.sh            # Emscripten 5.0.5, activated
#   apps/web/build-web.sh [site-folder]  # default: site (and Nestalis-web.html next to it)
#
# QT_WASM   the Qt 6.12 folder with wasm_multithread, wasm_singlethread and gcc_64 (default ~/Qt/6.12.1)
# BUILD_DIR where the three builds go (default build-web)
# NESTALIS_CMAKE_ARGS more CMake settings, e.g. "-DNESTALIS_HOMEPAGE=https://… -DNESTALIS_DONATE_URL=https://…"
set -e
cd "$(dirname "$0")/../.."
QT="${QT_WASM:-$HOME/Qt/6.12.1}"
B="${BUILD_DIR:-build-web}"
OUT="${1:-site}"
command -v emcc > /dev/null || { echo "Emscripten is not active: source emsdk/emsdk_env.sh" >&2; exit 1; }
common="-G Ninja -Wno-dev -DCMAKE_BUILD_TYPE=Release -DQT_HOST_PATH=$QT/gcc_64 -DBUILD_SHARED_LIBS=OFF
        -DNESTALIS_BUILD_SHARED=OFF -DNESTALIS_BUILD_TESTS=OFF -DNESTALIS_GUI_CHECKS=OFF $NESTALIS_CMAKE_ARGS"
# shellcheck disable=SC2086 # the settings are meant to be split into words
"$QT/wasm_multithread/bin/qt-cmake" -S . -B "$B/mt" $common -DCMAKE_CXX_FLAGS=-pthread -DCMAKE_C_FLAGS=-pthread
# shellcheck disable=SC2086
"$QT/wasm_singlethread/bin/qt-cmake" -S . -B "$B/st" $common
# shellcheck disable=SC2086
"$QT/wasm_singlethread/bin/qt-cmake" -S . -B "$B/single" $common -DNESTALIS_WEB_SINGLE_FILE=ON
for kind in mt st single; do
   cmake --build "$B/$kind" --target nestalis_gui
done
python3 apps/web/make-site.py --mt "$B/mt/apps/gui" --st "$B/st/apps/gui" --out "$OUT" \
        --single "$B/single/apps/gui/Nestalis.js" --single-out "$(dirname "$OUT")/Nestalis-web.html"
