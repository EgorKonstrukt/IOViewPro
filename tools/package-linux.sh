#!/usr/bin/env bash
# Package IOViewPro Linux artifacts from a built binary + Qt prefix:
#   * portable tarball   IOViewPro-<ver>-linux-x64-portable.tar.gz
#   * Debian package     IOViewPro-<ver>-linux-x64.deb
#   * AppImage           IOViewPro-<ver>-x86_64.AppImage
#
# Qt runtime libraries/plugins are bundled (the .deb only depends on the
# system GL/fontconfig/xcb stack), so every artifact runs on any modern
# x86_64 distro. Used by .github/workflows/release.yml and verifiable
# locally (see docs/PUBLISHING.md).
#
# Usage:
#   tools/package-linux.sh --qt /opt/Qt/6.8.0/gcc_64 --build build/linux-release \
#       --version 2.0.0 --out dist [--arch amd64|arm64] [--tarball|--deb|--appimage|--all]
set -euo pipefail

APP_ID="io.github.EgorKonstrukt.IOViewPro"
QT_PREFIX="" BUILD_DIR="" VERSION="" OUT_DIR="dist"
PKG_ARCH="amd64"
WANT_TARBALL=0 WANT_DEB=0 WANT_APPIMAGE=0

while [ $# -gt 0 ]; do
    case "$1" in
        --qt) QT_PREFIX="$2"; shift 2 ;;
        --build) BUILD_DIR="$2"; shift 2 ;;
        --version) VERSION="$2"; shift 2 ;;
        --out) OUT_DIR="$2"; shift 2 ;;
        --arch) PKG_ARCH="$2"; shift 2 ;;
        --tarball) WANT_TARBALL=1; shift ;;
        --deb) WANT_DEB=1; shift ;;
        --appimage) WANT_APPIMAGE=1; shift ;;
        --all) WANT_TARBALL=1; WANT_DEB=1; WANT_APPIMAGE=1; shift ;;
        *) echo "unknown argument: $1" >&2; exit 2 ;;
    esac
done
if [ $((WANT_TARBALL + WANT_DEB + WANT_APPIMAGE)) -eq 0 ]; then
    WANT_TARBALL=1; WANT_DEB=1; WANT_APPIMAGE=1
fi
[ -n "$QT_PREFIX" ] && [ -n "$BUILD_DIR" ] && [ -n "$VERSION" ] || {
    echo "required: --qt PREFIX --build DIR --version X.Y.Z" >&2; exit 2; }
BIN="$BUILD_DIR/IOViewPro"
[ -x "$BIN" ] || { echo "binary not found/executable: $BIN (build first)" >&2; exit 1; }
[ -d "$QT_PREFIX/plugins" ] || { echo "Qt plugins dir not found: $QT_PREFIX/plugins" >&2; exit 1; }
command -v patchelf >/dev/null || { echo "patchelf required (apt install patchelf)" >&2; exit 1; }

case "$PKG_ARCH" in
    amd64) PKG_LABEL="linux-x64" ;;
    arm64) PKG_LABEL="linux-arm64" ;;
    *) echo "unsupported --arch: $PKG_ARCH (amd64|arm64)" >&2; exit 2 ;;
esac
if [ "$WANT_APPIMAGE" = 1 ] && [ "$PKG_ARCH" != "amd64" ]; then
    echo "AppImage packaging supports amd64 only (got $PKG_ARCH); use --tarball/--deb." >&2
    exit 2
fi

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DESKTOP="$REPO_ROOT/packaging/$APP_ID.desktop"
METAINFO="$REPO_ROOT/packaging/$APP_ID.metainfo.xml"
ICON="$REPO_ROOT/assets/app-icon.png"
mkdir -p "$OUT_DIR"
OUT_DIR="$(cd "$OUT_DIR" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

# System libraries that must come from the host (glibc core). Everything
# else in the ldd closure (Qt, GL, fontconfig, xcb, ...) is bundled.
is_system_lib() {
    case "$(basename "$1")" in
        libc.so.*|libpthread.so.*|libdl.so.*|libm.so.*|librt.so.*|ld-linux*.so.*|linux-vdso*) return 0 ;;
        *) return 1 ;;
    esac
}

# Copy the non-system ldd closure of the given files into $2, flattening
# soname symlinks the way the historical tarball staging did (cp without
# -a dereferences, so libQt6Core.so.6 becomes a real file).
collect_libs() {
    local dest="$1"; shift
    mkdir -p "$dest"
    # Fail loudly if the build environment itself is missing a runtime lib
    # (ldd prints "not found" and the bundle would silently not run on a
    # clean system — e.g. libxcb-icccm4/libxcb-xkb1 for the xcb plugin).
    local missing
    missing=$(ldd "$@" 2>/dev/null | grep 'not found' | awk '{print $1}' | sort -u || true)
    if [ -n "$missing" ]; then
        echo "ERROR: libraries not found in build environment:" >&2
        echo "$missing" >&2
        echo "Install the matching runtime packages (e.g. libxcb-icccm4 libxcb-keysyms1 libxcb-xkb1 libxkbcommon-x11-0) and retry." >&2
        exit 1
    fi
    local lib
    for lib in $(ldd "$@" 2>/dev/null | awk '/=> \//{print $3}' | sort -u); do
        is_system_lib "$lib" && continue
        cp -n "$lib" "$dest/" 2>/dev/null || true
    done
}

PLUGIN_DIRS="platforms imageformats iconengines styles tls platforminputcontexts"

# stage_plugins <dest-plugins-dir> <srcdir...>: copy plugin groups.
stage_plugins() {
    local dest="$1"; mkdir -p "$dest"
    local d sub
    for d in $PLUGIN_DIRS; do
        [ -d "$QT_PREFIX/plugins/$d" ] && cp -r "$QT_PREFIX/plugins/$d" "$dest/$d"
    done
}

fix_rpath() { # fix_rpath <file...> <new-rpath>
    local rpath="${@: -1}"; local files=("${@:1:$#-1}")
    local f
    for f in "${files[@]}"; do patchelf --set-rpath "$rpath" "$f" 2>/dev/null || true; done
}

make_tarball() {
    echo "-- portable tarball"
    local stage="$WORK/tarball"; mkdir -p "$stage/bin" "$stage/lib/qt6" \
        "$stage/share/applications" "$stage/share/icons/hicolor/256x256/apps" "$stage/share/metainfo"
    cp "$BIN" "$stage/bin/"
    cp "$REPO_ROOT/LICENSE" "$REPO_ROOT/README.md" "$stage/"
    cp "$DESKTOP" "$stage/share/applications/"
    cp "$METAINFO" "$stage/share/metainfo/"
    cp "$ICON" "$stage/share/icons/hicolor/256x256/apps/$APP_ID.png"
    local plugins=(); local d
    for d in $PLUGIN_DIRS; do [ -d "$QT_PREFIX/plugins/$d" ] && plugins+=("$QT_PREFIX/plugins/$d"/*.so); done
    collect_libs "$stage/lib" "$BIN" "${plugins[@]}"
    stage_plugins "$stage/lib/qt6/plugins"
    printf '[Paths]\nPrefix=..\nPlugins=lib/qt6/plugins\n' > "$stage/bin/qt.conf"
    fix_rpath "$stage/bin/IOViewPro" '$ORIGIN/../lib'
    fix_rpath "$stage"/lib/*.so* '$ORIGIN'
    find "$stage/lib/qt6/plugins" -name '*.so' -exec patchelf --set-rpath '$ORIGIN/../../..' {} \; 2>/dev/null || true
    tar -czf "$OUT_DIR/IOViewPro-$VERSION-$PKG_LABEL-portable.tar.gz" -C "$stage" .
}

make_deb() {
    echo "-- deb package"
    command -v dpkg-deb >/dev/null || { echo "dpkg-deb required (apt install dpkg-dev)" >&2; return 1; }
    local root="$WORK/debroot"
    mkdir -p "$root/usr/bin" "$root/usr/lib/ioviewpro/qt6" \
        "$root/usr/share/applications" "$root/usr/share/metainfo" \
        "$root/usr/share/icons/hicolor/256x256/apps" "$root/usr/share/doc/ioviewpro"
    cp "$BIN" "$root/usr/bin/"
    cp "$DESKTOP" "$root/usr/share/applications/"
    cp "$METAINFO" "$root/usr/share/metainfo/"
    cp "$ICON" "$root/usr/share/icons/hicolor/256x256/apps/$APP_ID.png"
    cp "$REPO_ROOT/LICENSE" "$REPO_ROOT/README.md" "$root/usr/share/doc/ioviewpro/"
    local plugins=(); local d
    for d in $PLUGIN_DIRS; do [ -d "$QT_PREFIX/plugins/$d" ] && plugins+=("$QT_PREFIX/plugins/$d"/*.so); done
    collect_libs "$root/usr/lib/ioviewpro" "$BIN" "${plugins[@]}"
    stage_plugins "$root/usr/lib/ioviewpro/qt6/plugins"
    printf '[Paths]\nPrefix=..\nPlugins=lib/ioviewpro/qt6/plugins\n' > "$root/usr/bin/qt.conf"
    fix_rpath "$root/usr/bin/IOViewPro" '$ORIGIN/../lib/ioviewpro'
    fix_rpath "$root"/usr/lib/ioviewpro/*.so* '$ORIGIN'
    find "$root/usr/lib/ioviewpro/qt6/plugins" -name '*.so' -exec patchelf --set-rpath '$ORIGIN/../../..' {} \; 2>/dev/null || true
    local depends="libc6 (>= 2.34), libgl1, libegl1, libfontconfig1, libxkbcommon0, libxkbcommon-x11-0, libxcb-cursor0, libxcb-icccm4, libxcb-keysyms1, libxcb-xkb1"
    ldd "$BIN" "${plugins[@]}" 2>/dev/null | grep -q 'libdbus-1' && depends="$depends, libdbus-1-3"
    mkdir -p "$root/DEBIAN"
    cat > "$root/DEBIAN/control" <<EOF
Package: ioviewpro
Version: $VERSION
Section: devel
Priority: optional
Architecture: $PKG_ARCH
Maintainer: EgorKonstrukt
Depends: $depends
Homepage: https://github.com/EgorKonstrukt/IOViewPro
Description: Professional low-level USB/COM/TCP/UDP debugger
 IOViewPro is a low-level debugger for serial/COM (USB-UART), USB device
 inspection, TCP and UDP — built for firmware and hardware engineers.
 Persistent listener, hex dump, macros, auto-reconnect, logging, CRC tools.
 Qt runtime libraries are bundled by this package.
EOF
    dpkg-deb --build --root-owner-group "$root" "$OUT_DIR/IOViewPro-$VERSION-$PKG_LABEL.deb"
}

make_appimage() {
    echo "-- AppImage"
    local appdir="$WORK/AppDir"
    mkdir -p "$appdir/usr/bin" "$appdir/usr/lib/qt6" \
        "$appdir/usr/share/applications" "$appdir/usr/share/metainfo" \
        "$appdir/usr/share/icons/hicolor/256x256/apps"
    cp "$BIN" "$appdir/usr/bin/"
    cp "$DESKTOP" "$appdir/"
    cp "$DESKTOP" "$appdir/usr/share/applications/"
    cp "$METAINFO" "$appdir/usr/share/metainfo/"
    cp "$ICON" "$appdir/usr/share/icons/hicolor/256x256/apps/$APP_ID.png"
    ln -sf "usr/share/icons/hicolor/256x256/apps/$APP_ID.png" "$appdir/.DirIcon"
    local plugins=(); local d
    for d in $PLUGIN_DIRS; do [ -d "$QT_PREFIX/plugins/$d" ] && plugins+=("$QT_PREFIX/plugins/$d"/*.so); done
    collect_libs "$appdir/usr/lib" "$BIN" "${plugins[@]}"
    stage_plugins "$appdir/usr/lib/qt6/plugins"
    printf '[Paths]\nPrefix=..\nPlugins=lib/qt6/plugins\n' > "$appdir/usr/bin/qt.conf"
    fix_rpath "$appdir/usr/bin/IOViewPro" '$ORIGIN/../lib'
    fix_rpath "$appdir"/usr/lib/*.so* '$ORIGIN'
    find "$appdir/usr/lib/qt6/plugins" -name '*.so' -exec patchelf --set-rpath '$ORIGIN/../../..' {} \; 2>/dev/null || true
    cat > "$appdir/AppRun" <<'EOF'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$HERE/usr/lib/qt6/plugins${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"
exec "$HERE/usr/bin/IOViewPro" "$@"
EOF
    chmod +x "$appdir/AppRun"
    local tool="${APPIMAGETOOL:-}"
    if [ -z "$tool" ]; then
        tool="$WORK/appimagetool-x86_64.AppImage"
        echo "downloading appimagetool..."
        curl -fL -o "$tool" "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage"
        chmod +x "$tool"
    fi
    # --appimage-extract needs no FUSE (CI containers / WSL have none).
    local toolrun="$WORK/tool"
    mkdir -p "$toolrun"; (cd "$toolrun" && "$tool" --appimage-extract >/dev/null 2>&1)
    local apprun="$toolrun/squashfs-root/AppRun"
    [ -x "$apprun" ] || apprun="$tool"
    ARCH=x86_64 "$apprun" "$appdir" "$OUT_DIR/IOViewPro-$VERSION-x86_64.AppImage"
}

[ "$WANT_TARBALL" = 1 ] && make_tarball
[ "$WANT_DEB" = 1 ] && make_deb
[ "$WANT_APPIMAGE" = 1 ] && make_appimage
echo ""
echo "OK  artifacts in $OUT_DIR:"
ls -lh "$OUT_DIR"/IOViewPro-"$VERSION"* 2>/dev/null || true
