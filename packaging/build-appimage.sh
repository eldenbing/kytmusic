#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_DIR="$REPO_ROOT/build-appimage"
TOOLS_DIR="$BUILD_DIR/tools"
APPDIR="$REPO_ROOT/AppDir"
OUTPUT_APPIMAGE="$REPO_ROOT/KytMusic-x86_64.AppImage"

CLEAN=0
BUNDLE_YTDLP=0

while (($# > 0)); do
    case "$1" in
        --clean)
            CLEAN=1
            ;;
        --bundle-yt-dlp)
            BUNDLE_YTDLP=1
            ;;
        -h|--help)
            cat <<'EOF'
Usage: packaging/build-appimage.sh [OPTIONS]

Options:
  --clean           Remove previous build-appimage/ (preserving tools/) and AppDir/
  --bundle-yt-dlp   Download standalone yt-dlp_linux as a fallback binary inside AppImage
  -h, --help        Show this help message
EOF
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            exit 1
            ;;
    esac
    shift
done

if ((CLEAN == 1)); then
    echo "==> Cleaning build artifacts (preserving cached tools)"
    if [[ -d "$BUILD_DIR" ]]; then
        find "$BUILD_DIR" -mindepth 1 -maxdepth 1 ! -name "tools" -exec rm -rf {} +
    fi
    rm -rf "$APPDIR" "$OUTPUT_APPIMAGE"
fi

# 1. Detect Qt 6 qmake
detect_qmake6() {
    local candidate
    for candidate in "${QMAKE:-}" "/usr/lib/qt6/bin/qmake" "$(command -v qmake6 2>/dev/null || true)" "$(command -v qmake 2>/dev/null || true)"; do
        [[ -n "$candidate" && -x "$candidate" ]] || continue
        local ver
        ver="$("$candidate" -query QT_VERSION 2>/dev/null || true)"
        if [[ "$ver" == 6.* ]]; then
            echo "$candidate"
            return 0
        fi
    done
    return 1
}

QMAKE_BIN="$(detect_qmake6 || true)"
if [[ -z "$QMAKE_BIN" ]]; then
    echo "Error: Could not find Qt 6 qmake (set QMAKE=/path/to/qt6/bin/qmake)." >&2
    exit 1
fi

QT_PLUGINS_DIR="$("$QMAKE_BIN" -query QT_INSTALL_PLUGINS)"
QT_QML_DIR="$("$QMAKE_BIN" -query QT_INSTALL_QML)"
echo "==> Using Qt 6 qmake: $QMAKE_BIN ($("$QMAKE_BIN" -query QT_VERSION))"
echo "    Plugins: $QT_PLUGINS_DIR"
echo "    QML:     $QT_QML_DIR"

# 2. Configure, build & install into AppDir
echo "==> Configuring and building KytMusic"
cmake -S "$REPO_ROOT" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DBUILD_TESTING=OFF

cmake --build "$BUILD_DIR" -j"$(nproc)"

echo "==> Installing into $APPDIR"
rm -rf "$APPDIR"
DESTDIR="$APPDIR" cmake --install "$BUILD_DIR"

DESKTOP_FILE="$APPDIR/usr/share/applications/org.kde.kytmusic.desktop"
ICON_FILE="$APPDIR/usr/share/icons/hicolor/scalable/apps/org.kde.kytmusic.svg"

if [[ -f "$DESKTOP_FILE" ]]; then
    sed -i 's|^Exec=/usr/bin/kytmusic|Exec=kytmusic|' "$DESKTOP_FILE"
else
    echo "Error: Missing desktop file at $DESKTOP_FILE" >&2
    exit 1
fi

if [[ ! -f "$ICON_FILE" ]]; then
    echo "Error: Missing icon file at $ICON_FILE" >&2
    exit 1
fi

# 3. Locate or download + cache AppImage tools
mkdir -p "$TOOLS_DIR"

ensure_tool() {
    local name="$1"
    local alt_name="$2"
    local url="$3"
    local cached="$TOOLS_DIR/$alt_name"

    if command -v "$name" >/dev/null 2>&1; then
        command -v "$name"
        return 0
    fi
    if command -v "$alt_name" >/dev/null 2>&1; then
        command -v "$alt_name"
        return 0
    fi
    if [[ ! -x "$cached" ]]; then
        echo "==> Downloading $alt_name to $cached" >&2
        curl -fL --retry 3 --retry-delay 2 -o "${cached}.tmp" "$url"
        chmod +x "${cached}.tmp"
        mv "${cached}.tmp" "$cached"
    fi
    if [[ "$name" != "$alt_name" ]]; then
        ln -sf "$alt_name" "$TOOLS_DIR/$name"
    fi
    echo "$cached"
}

LINUXDEPLOY="$(ensure_tool linuxdeploy linuxdeploy-x86_64.AppImage \
    https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage)"
LINUXDEPLOY_QT="$(ensure_tool linuxdeploy-plugin-qt linuxdeploy-plugin-qt-x86_64.AppImage \
    https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage)"
APPIMAGETOOL="$(ensure_tool appimagetool appimagetool-x86_64.AppImage \
    https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage)"

export PATH="$TOOLS_DIR:$PATH"
export APPIMAGE_EXTRACT_AND_RUN=1

# 4. Create filtered Qt plugin mirror & qmake wrapper (skips Arch optional kimg_*/unused sqldrivers)
FILTERED_PLUGINS="$BUILD_DIR/qt-plugins-filtered"
rm -rf "$FILTERED_PLUGINS"
mkdir -p "$FILTERED_PLUGINS"

for sub in platforms wayland-shell-integration wayland-graphics-integration-client wayland-decoration-client \
           tls iconengines xcbglintegrations egldeviceintegrations networkinformation generic kf6 styles platformthemes; do
    if [[ -d "$QT_PLUGINS_DIR/$sub" ]]; then
        ln -s "$QT_PLUGINS_DIR/$sub" "$FILTERED_PLUGINS/$sub"
    fi
done

mkdir -p "$FILTERED_PLUGINS/imageformats"
for plugin in libqsvg.so libqjpeg.so libqwebp.so libqgif.so libqico.so; do
    if [[ -f "$QT_PLUGINS_DIR/imageformats/$plugin" ]]; then
        ln -s "$QT_PLUGINS_DIR/imageformats/$plugin" "$FILTERED_PLUGINS/imageformats/$plugin"
    fi
done

mkdir -p "$FILTERED_PLUGINS/sqldrivers"
if [[ -f "$QT_PLUGINS_DIR/sqldrivers/libqsqlite.so" ]]; then
    ln -s "$QT_PLUGINS_DIR/sqldrivers/libqsqlite.so" "$FILTERED_PLUGINS/sqldrivers/libqsqlite.so"
fi

mkdir -p "$FILTERED_PLUGINS/platforminputcontexts"
for plugin in libcomposeplatforminputcontextplugin.so libibusplatforminputcontextplugin.so; do
    if [[ -f "$QT_PLUGINS_DIR/platforminputcontexts/$plugin" ]]; then
        ln -s "$QT_PLUGINS_DIR/platforminputcontexts/$plugin" "$FILTERED_PLUGINS/platforminputcontexts/$plugin"
    fi
done

QMAKE_WRAPPER="$TOOLS_DIR/qmake-appimage-wrapper"
cat > "$QMAKE_WRAPPER" <<EOF
#!/usr/bin/env bash
if [[ "\${1:-}" == "-query" ]]; then
    if [[ "\${2:-}" == "QT_INSTALL_PLUGINS" ]]; then
        printf '%s\n' "$FILTERED_PLUGINS"
        exit 0
    fi
    if [[ \$# -eq 1 ]]; then
        "$QMAKE_BIN" -query | sed "s|^QT_INSTALL_PLUGINS:.*|QT_INSTALL_PLUGINS:$FILTERED_PLUGINS|"
        exit 0
    fi
fi
exec "$QMAKE_BIN" "\$@"
EOF
chmod +x "$QMAKE_WRAPPER"

# 5. Run linuxdeploy + Qt plugin
echo "==> Running linuxdeploy with Qt plugin ($LINUXDEPLOY_QT)"
export QMAKE="$QMAKE_WRAPPER"
export QML_SOURCES_PATHS="$REPO_ROOT/src/qml"
export EXTRA_PLATFORM_PLUGINS="libqwayland.so;libqxcb.so"
export NO_STRIP=1

"$LINUXDEPLOY" \
    --appdir "$APPDIR" \
    --executable "$APPDIR/usr/bin/kytmusic" \
    --desktop-file "$DESKTOP_FILE" \
    --icon-file "$ICON_FILE" \
    --plugin qt

# 5. Explicitly stage required KDE/Qt6 QML modules & plugins
echo "==> Staging KDE Frameworks 6 & Qt 6 QML modules and plugins"

copy_qml_module() {
    local rel="$1"
    local src="$QT_QML_DIR/$rel"
    local dst="$APPDIR/usr/qml/$rel"
    if [[ -d "$src" && ! -d "$dst" ]]; then
        mkdir -p "$(dirname "$dst")"
        cp -a "$src" "$dst"
    fi
}

QML_MODULES=(
    "org/kde/kirigami"
    "org/kde/desktop"
    "org/kde/qqc2desktopstyle"
    "org/kde/sonnet"
    "org/kde/iconthemes"
    "org/kde/i18n"
    "org/kde/ki18n"
    "org/kde/coreaddons"
    "org/kde/guiaddons"
    "org/kde/config"
    "org/kde/kitemmodels"
    "QtQuick/Shapes"
    "QtQuick/Controls/Basic"
    "QtQuick/Controls/Fusion"
)

for mod in "${QML_MODULES[@]}"; do
    copy_qml_module "$mod"
done

copy_plugin_file() {
    local rel="$1"
    local src="$QT_PLUGINS_DIR/$rel"
    local dst="$APPDIR/usr/plugins/$rel"
    if [[ -f "$src" && ! -f "$dst" ]]; then
        mkdir -p "$(dirname "$dst")"
        cp -a "$src" "$dst"
    fi
}

copy_plugin_dir() {
    local rel="$1"
    local src="$QT_PLUGINS_DIR/$rel"
    local dst="$APPDIR/usr/plugins/$rel"
    if [[ -d "$src" ]]; then
        mkdir -p "$dst"
        for f in "$src"/*.so; do
            [[ -f "$f" ]] || continue
            local base
            base="$(basename "$f")"
            [[ -f "$dst/$base" ]] || cp -a "$f" "$dst/$base"
        done
    fi
}

copy_plugin_file "platforms/libqwayland.so"
copy_plugin_file "platforms/libqxcb.so"
copy_plugin_file "platforms/libqoffscreen.so"

copy_plugin_dir "wayland-shell-integration"
copy_plugin_dir "wayland-graphics-integration-client"
copy_plugin_dir "wayland-decoration-client"

copy_plugin_file "sqldrivers/libqsqlite.so"
rm -f \
    "$APPDIR/usr/plugins/sqldrivers/libqsqlmysql.so" \
    "$APPDIR/usr/plugins/sqldrivers/libqsqlpsql.so" \
    "$APPDIR/usr/plugins/sqldrivers/libqsqlodbc.so" \
    "$APPDIR/usr/plugins/sqldrivers/libqsqlibase.so" \
    "$APPDIR/usr/plugins/sqldrivers/libqsqlmimer.so"

copy_plugin_file "tls/libqopensslbackend.so"
copy_plugin_file "tls/libqcertonlybackend.so"
copy_plugin_file "iconengines/libqsvgicon.so"

copy_plugin_file "imageformats/libqsvg.so"
copy_plugin_file "imageformats/libqjpeg.so"
copy_plugin_file "imageformats/libqwebp.so"
copy_plugin_file "imageformats/libqgif.so"
copy_plugin_file "imageformats/libqico.so"
rm -f "$APPDIR/usr/plugins/imageformats"/kimg_*.so

copy_plugin_file "kf6/kirigami/platform/org.kde.desktop.so"
copy_plugin_file "kf6/kirigami/platform/org.kde.breeze.so"
copy_plugin_file "kf6/kirigami/platform/KirigamiPlasmaStyle.so"
copy_plugin_file "styles/breeze6.so"
copy_plugin_file "platformthemes/libqxdgdesktopportal.so"

# Resolve shared library dependencies for staged plugins and QML modules
echo "==> Resolving dependencies for staged Qt6/KF6 plugins and QML modules"
"$LINUXDEPLOY" \
    --appdir "$APPDIR" \
    --deploy-deps-only="$APPDIR/usr/plugins" \
    --deploy-deps-only="$APPDIR/usr/qml"

# Ensure qt.conf points to relative usr/plugins and usr/qml
cat > "$APPDIR/usr/bin/qt.conf" <<'EOF'
[Paths]
Prefix = ..
Plugins = plugins
QmlImports = qml
EOF

# 6. Optional fallback yt-dlp bundle
if ((BUNDLE_YTDLP == 1)); then
    echo "==> Bundling fallback yt-dlp_linux"
    mkdir -p "$APPDIR/usr/lib/kytmusic-fallback-bin"
    curl -fL --retry 3 --retry-delay 2 \
        -o "$APPDIR/usr/lib/kytmusic-fallback-bin/yt-dlp" \
        https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp_linux
    chmod +x "$APPDIR/usr/lib/kytmusic-fallback-bin/yt-dlp"
fi

# 7. Write custom AppRun (remove any symlink created by linuxdeploy so we don't overwrite usr/bin/kytmusic)
rm -f "$APPDIR/AppRun"
cat > "$APPDIR/AppRun" <<'EOF'
#!/usr/bin/env bash
HERE="$(dirname "$(readlink -f "$0")")"

export QT_PLUGIN_PATH="${HERE}/usr/plugins${QT_PLUGIN_PATH:+:${QT_PLUGIN_PATH}}"
export QML_IMPORT_PATH="${HERE}/usr/qml${QML_IMPORT_PATH:+:${QML_IMPORT_PATH}}"
export QML2_IMPORT_PATH="${HERE}/usr/qml${QML2_IMPORT_PATH:+:${QML2_IMPORT_PATH}}"
export XDG_DATA_DIRS="${HERE}/usr/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"

if [[ -z "${SSL_CERT_FILE:-}" ]]; then
    for cert in /etc/ssl/certs/ca-certificates.crt /etc/pki/tls/certs/ca-bundle.crt /etc/ssl/ca-bundle.pem; do
        if [[ -r "$cert" ]]; then
            export SSL_CERT_FILE="$cert"
            break
        fi
    done
fi

# Prefer host system yt-dlp; use bundled fallback only if host yt-dlp is absent
export PATH="${PATH}:${HERE}/usr/lib/kytmusic-fallback-bin"

exec "${HERE}/usr/bin/kytmusic" "$@"
EOF
chmod +x "$APPDIR/AppRun"

# 8. Verify top-level desktop integration files, cache runtime, & build AppImage
[[ -f "$APPDIR/org.kde.kytmusic.desktop" ]] || cp -a "$DESKTOP_FILE" "$APPDIR/org.kde.kytmusic.desktop"
[[ -e "$APPDIR/org.kde.kytmusic.svg" ]] || cp -a "$ICON_FILE" "$APPDIR/org.kde.kytmusic.svg"

if command -v rsvg-convert >/dev/null 2>&1; then
    mkdir -p "$APPDIR/usr/share/icons/hicolor/256x256/apps"
    rsvg-convert -w 256 -h 256 "$ICON_FILE" -o "$APPDIR/usr/share/icons/hicolor/256x256/apps/org.kde.kytmusic.png"
    rm -f "$APPDIR/.DirIcon" "$APPDIR/org.kde.kytmusic.png"
    ln -sf "usr/share/icons/hicolor/256x256/apps/org.kde.kytmusic.png" "$APPDIR/org.kde.kytmusic.png"
    ln -sf "org.kde.kytmusic.png" "$APPDIR/.DirIcon"
else
    [[ -e "$APPDIR/.DirIcon" ]] || ln -sf org.kde.kytmusic.svg "$APPDIR/.DirIcon"
fi

RUNTIME_FILE="$TOOLS_DIR/runtime-x86_64"
if [[ ! -s "$RUNTIME_FILE" ]]; then
    echo "==> Downloading AppImage type2 runtime to $RUNTIME_FILE"
    curl -fL --retry 3 --retry-delay 2 \
        -o "${RUNTIME_FILE}.tmp" \
        https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64
    mv "${RUNTIME_FILE}.tmp" "$RUNTIME_FILE"
fi

echo "==> Packaging $OUTPUT_APPIMAGE"
ARCH=x86_64 "$APPIMAGETOOL" --runtime-file "$RUNTIME_FILE" "$APPDIR" "$OUTPUT_APPIMAGE"
chmod +x "$OUTPUT_APPIMAGE"

echo "==> Done: $OUTPUT_APPIMAGE ($(du -h "$OUTPUT_APPIMAGE" | cut -f1))"
