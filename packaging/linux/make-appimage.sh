#!/usr/bin/env bash
# Makes Nestalis-x86_64.AppImage: one file that runs on any recent Linux, with its own Qt.
#
#   packaging/linux/make-appimage.sh <build dir> [output dir]
#
# Needs the program built (<build dir>/apps/gui/Nestalis), Qt's qmake or qtpaths in PATH (to
# find the plugins) and appimagetool (in PATH, or APPIMAGETOOL=/path/to/appimagetool).
# The libraries every Linux desktop has (glibc, OpenGL, X11, fontconfig...) are left out, as the
# AppImage project recommends; Qt and the rest go inside.
set -euo pipefail

BUILD=$(cd "${1:?build directory}" && pwd)
OUT=$(mkdir -p "${2:-.}" && cd "${2:-.}" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
BIN="$BUILD/apps/gui/Nestalis"
TOOL=${APPIMAGETOOL:-appimagetool}
[ -x "$BIN" ] || { echo "$BIN is missing: build the application first" >&2; exit 1; }

PLUGINS=$(qmake -query QT_INSTALL_PLUGINS 2>/dev/null || qtpaths --plugin-dir)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
APPDIR="$WORK/Nestalis.AppDir"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/lib" "$APPDIR/usr/plugins"

install -m 755 "$BIN" "$APPDIR/usr/bin/Nestalis"
strip "$APPDIR/usr/bin/Nestalis" || true
printf '[Paths]\nPrefix=..\nPlugins=plugins\n' > "$APPDIR/usr/bin/qt.conf"

# Qt plugins: the X11 window system, the image formats used to import pictures, the input methods.
for p in platforms/libqxcb.so platforms/libqwayland-generic.so platforms/libqoffscreen.so \
         xcbglintegrations imageformats/libqjpeg.so imageformats/libqgif.so imageformats/libqico.so \
         imageformats/libqsvg.so imageformats/libqwebp.so platforminputcontexts iconengines; do
   [ -e "$PLUGINS/$p" ] || continue
   mkdir -p "$APPDIR/usr/plugins/$(dirname "$p")"
   cp -r "$PLUGINS/$p" "$APPDIR/usr/plugins/$(dirname "$p")/"
done

# Libraries: everything the program and its plugins need, but what any desktop already has.
EXCLUDE='^(ld-linux|libc|libm|libdl|libpthread|librt|libresolv|libutil|libstdc\+\+|libgcc_s|libGL|libEGL|libGLX|libGLdispatch|libOpenGL|libdrm|libgbm|libX11|libX11-xcb|libxcb|libXau|libXdmcp|libXext|libXrender|libfontconfig|libfreetype|libharfbuzz|libz|libexpat|libuuid|libasound|libglib-2\.0|libgobject-2\.0|libgthread-2\.0|libgio-2\.0|libgmodule-2\.0|libdbus-1|libsystemd|libudev|libbsd|libmd|libselinux|libpcre|libpcre2-8|libffi|libpng16|libbz2|liblzma|libzstd|liblz4|libcap|libgcrypt|libgpg-error|libwayland-client|libwayland-cursor|libwayland-egl|libbrotlicommon|libbrotlidec|libgraphite2)\.so'
# libxcb itself stays out, its extensions (libxcb-icccm...) go in: not every system has them.
collect () {
   ldd "$1" 2>/dev/null | awk '/=> \//{print $3}' | while read -r lib; do
      name=$(basename "$lib")
      if [[ "$name" =~ ^libxcb-.+ ]] || ! [[ "$name" =~ $EXCLUDE ]]; then
         [ -e "$APPDIR/usr/lib/$name" ] || cp -L "$lib" "$APPDIR/usr/lib/$name"
      fi
   done
}
collect "$APPDIR/usr/bin/Nestalis"
while IFS= read -r -d '' so; do collect "$so"; done < <(find "$APPDIR/usr/plugins" -name '*.so' -print0)
strip --strip-unneeded "$APPDIR"/usr/lib/*.so* 2>/dev/null || true

install -m 755 "$HERE/AppRun" "$APPDIR/AppRun"
cp "$HERE/nestalis.desktop" "$APPDIR/nestalis.desktop"
cp "$ROOT/apps/gui/theme/logo.png" "$APPDIR/nestalis.png"
mkdir -p "$APPDIR/usr/share/applications" "$APPDIR/usr/share/icons/hicolor/256x256/apps"
cp "$HERE/nestalis.desktop" "$APPDIR/usr/share/applications/"
cp "$ROOT/apps/gui/theme/logo.png" "$APPDIR/usr/share/icons/hicolor/256x256/apps/nestalis.png"
# The licences travel with the program: Nestalis (MIT), its components, and Qt's (LGPL v3)
# with the copyright notices of the libraries copied in above.
DOC="$APPDIR/usr/share/doc/nestalis"
mkdir -p "$DOC"
cp "$ROOT/LICENSE" "$ROOT/THIRD_PARTY_NOTICES.md" "$DOC/"
cp "$ROOT/apps/gui/theme/Inter-LICENSE.txt" "$DOC/" 2>/dev/null || true
for pkg in libqt5core5t64 libqt5core5a libqt5gui5t64 libqt5gui5 libqt5widgets5t64 libqt5widgets5 libqt5network5t64 libqt5network5 libicu74 libicu72 libharfbuzz0b libpng16-16t64 libpng16-16 zlib1g libdouble-conversion3 libpcre2-16-0 libmd4c0; do
   [ -f "/usr/share/doc/$pkg/copyright" ] && cp "/usr/share/doc/$pkg/copyright" "$DOC/copyright.$pkg"
done

ARCH=x86_64 "$TOOL" --no-appstream "$APPDIR" "$OUT/Nestalis-x86_64.AppImage"
echo "Done: $OUT/Nestalis-x86_64.AppImage"
