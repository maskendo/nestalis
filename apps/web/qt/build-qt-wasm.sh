#!/bin/sh
# Qt for WebAssembly as Nestalis for the web uses it, from Ubuntu 24.04's packages (no other
# downloads): Emscripten 3.1.6, the host Qt 6.4.2 and qtbase 6.4.2's source.
#
#   sudo apt install emscripten qt6-base-dev qt6-base-dev-tools dpkg-dev   (and deb-src enabled)
#   sh apps/web/qt/build-qt-wasm.sh <work folder> <install folder>
#
# About one hour on two cores. Then build Nestalis with <install folder>/bin/qt-cmake.
set -e
WORK=$(realpath "$1"); PREFIX=$(realpath -m "$2"); HERE=$(dirname "$(realpath "$0")")
mkdir -p "$WORK" && cd "$WORK"

# Qt looks for Emscripten in an "emsdk": a small one pointing at Ubuntu's.
mkdir -p emsdk/upstream/emscripten
for f in /usr/share/emscripten/*; do ln -sf "$f" emsdk/upstream/emscripten/; done
ln -sf /usr/bin/emcc emsdk/upstream/emscripten/emcc; ln -sf /usr/bin/em++ emsdk/upstream/emscripten/em++
echo "EMSCRIPTEN_ROOT = 'upstream/emscripten'" > emsdk/.emscripten
export EMSDK="$WORK/emsdk"

apt-get source --download-only qt6-base
tar xf qt6-base_6.4.2+dfsg.orig.tar.xz
# Windows that wait for an answer inside other such windows (a question inside the
# postprocessors window): the clicks and keys go through Qt's event loop, not straight from
# the browser, so each window waits in turn (without it the page loops for ever).
patch -d qtbase-everywhere-src-6.4.2 -p1 < "$HERE/qtbase-6.4.2-wasm-nested-dialogs.patch"

mkdir -p build && cd build
cmake -G Ninja ../qtbase-everywhere-src-6.4.2 \
  -DCMAKE_TOOLCHAIN_FILE=/usr/share/emscripten/cmake/Modules/Platform/Emscripten.cmake \
  -DQT_HOST_PATH=/usr -DQT_HOST_PATH_CMAKE_DIR=/usr/lib/x86_64-linux-gnu/cmake \
  -DCMAKE_INSTALL_PREFIX="$PREFIX" -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF \
  -DQT_BUILD_EXAMPLES=OFF -DQT_BUILD_TESTS=OFF \
  -DFEATURE_sql=OFF -DFEATURE_testlib=OFF -DFEATURE_dbus=OFF -DFEATURE_printsupport=OFF \
  -DFEATURE_thread=OFF -DFEATURE_opengl=ON -DFEATURE_egl=ON -DFEATURE_network=ON \
  -DQT_QMAKE_TARGET_MKSPEC=wasm-emscripten "-DQT_QMAKE_DEVICE_OPTIONS=QT_EMSCRIPTEN_ASYNCIFY=1"
ninja && ninja install
