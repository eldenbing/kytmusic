#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_DIR="${1:-$REPO_ROOT/build-win}"
DIST_DIR="$REPO_ROOT/dist/KytMusic-windows-x86_64"
PREFIX="${MSYSTEM_PREFIX:-/ucrt64}"
BIN_DIR="$PREFIX/bin"

QMAKE_BIN=""
for candidate in qmake6 qmake-qt6 qmake; do
    if command -v "$candidate" >/dev/null 2>&1; then
        ver="$("$candidate" -query QT_VERSION 2>/dev/null | tr -d '\r' || true)"
        if [[ "$ver" == 6.* ]]; then
            QMAKE_BIN="$(command -v "$candidate")"
            break
        fi
    fi
done

if [[ -n "$QMAKE_BIN" ]]; then
    QT_PLUGINS_DIR="$(cygpath -u "$("$QMAKE_BIN" -query QT_INSTALL_PLUGINS | tr -d '\r')")"
    QT_QML_DIR="$(cygpath -u "$("$QMAKE_BIN" -query QT_INSTALL_QML | tr -d '\r')")"
else
    QT_PLUGINS_DIR="$PREFIX/share/qt6/plugins"
    QT_QML_DIR="$PREFIX/share/qt6/qml"
fi

WINDEPLOYQT=""
for candidate in windeployqt6 windeployqt-qt6 windeployqt; do
    if command -v "$candidate" >/dev/null 2>&1; then
        WINDEPLOYQT="$(command -v "$candidate")"
        break
    fi
done

EXE_PATH=""
for candidate in "$BUILD_DIR/bin/kytmusic.exe" "$BUILD_DIR/kytmusic.exe"; do
    if [[ -f "$candidate" ]]; then
        EXE_PATH="$candidate"
        break
    fi
done
if [[ -z "$EXE_PATH" ]]; then
    echo "Error: Could not find built kytmusic.exe under $BUILD_DIR (checked bin/kytmusic.exe and kytmusic.exe)" >&2
    exit 1
fi

echo "==> Staging portable Windows package into $DIST_DIR"
rm -rf "$DIST_DIR"
mkdir -p "$DIST_DIR" "$DIST_DIR/plugins" "$DIST_DIR/qml" "$DIST_DIR/data"
cp -f "$EXE_PATH" "$DIST_DIR/kytmusic.exe"

if [[ -n "$WINDEPLOYQT" ]]; then
    echo "==> Running $WINDEPLOYQT"
    "$WINDEPLOYQT" \
        --qmldir "$(cygpath -m "$REPO_ROOT/src/qml")" \
        --plugindir "$(cygpath -m "$DIST_DIR/plugins")" \
        --no-translations \
        --no-compiler-runtime \
        --no-system-d3d-compiler \
        --no-opengl-sw \
        "$(cygpath -m "$DIST_DIR/kytmusic.exe")"
fi

# windeployqt sometimes places QML module dirs at top-level next to the .exe
for entry in "$DIST_DIR"/*; do
    [[ -d "$entry" ]] || continue
    base="$(basename "$entry")"
    case "$base" in
        plugins|qml|data)
            ;;
        *)
            echo "==> Relocating QML dir $base -> qml/$base"
            mkdir -p "$DIST_DIR/qml/$base"
            cp -a "$entry/." "$DIST_DIR/qml/$base/"
            rm -rf "$entry"
            ;;
    esac
done

copy_qml_module() {
    local rel="$1"
    local src="$QT_QML_DIR/$rel"
    local dst="$DIST_DIR/qml/$rel"
    if [[ -d "$src" ]]; then
        mkdir -p "$(dirname "$dst")"
        cp -a "$src" "$dst"
    fi
}

echo "==> Staging Qt 6 & KDE Frameworks 6 QML modules"
QML_MODULES=(
    "QtQuick"
    "QtQml"
    "QtCore"
    "Qt"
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
)
for mod in "${QML_MODULES[@]}"; do
    copy_qml_module "$mod"
done

copy_plugin_file() {
    local rel="$1"
    local src="$QT_PLUGINS_DIR/$rel"
    local dst="$DIST_DIR/plugins/$rel"
    if [[ -f "$src" && ! -f "$dst" ]]; then
        mkdir -p "$(dirname "$dst")"
        cp -a "$src" "$dst"
    fi
}

copy_plugin_dir() {
    local rel="$1"
    local src="$QT_PLUGINS_DIR/$rel"
    local dst="$DIST_DIR/plugins/$rel"
    if [[ -d "$src" ]]; then
        mkdir -p "$dst"
        for f in "$src"/*.dll; do
            [[ -f "$f" ]] || continue
            local base
            base="$(basename "$f")"
            [[ -f "$dst/$base" ]] || cp -a "$f" "$dst/$base"
        done
    fi
}

echo "==> Staging Qt 6 & KDE Frameworks 6 plugins"
copy_plugin_file "platforms/qwindows.dll"
copy_plugin_file "platforms/qoffscreen.dll"

copy_plugin_file "imageformats/qsvg.dll"
copy_plugin_file "imageformats/qjpeg.dll"
copy_plugin_file "imageformats/qwebp.dll"
copy_plugin_file "imageformats/qgif.dll"
copy_plugin_file "imageformats/qico.dll"

copy_plugin_file "sqldrivers/qsqlite.dll"
rm -f \
    "$DIST_DIR/plugins/sqldrivers/qsqlmysql.dll" \
    "$DIST_DIR/plugins/sqldrivers/qsqlpsql.dll" \
    "$DIST_DIR/plugins/sqldrivers/qsqlodbc.dll" \
    "$DIST_DIR/plugins/sqldrivers/qsqlibase.dll"

copy_plugin_dir "tls"
copy_plugin_file "iconengines/qsvgicon.dll"
copy_plugin_dir "kiconthemes6/iconengines"
copy_plugin_dir "styles"
copy_plugin_dir "kf6/kirigami/platform"

# Stage Breeze icon resources + CA bundle + app icon
STAGED_BREEZE_ICONS=0
for rcc_src in \
    "$BIN_DIR/data/icontheme.rcc" \
    "$BIN_DIR/data/icons/breeze/breeze-icons.rcc" \
    "$PREFIX/share/icons/breeze/breeze-icons.rcc"; do
    if [[ -s "$rcc_src" ]]; then
        cp -f "$rcc_src" "$DIST_DIR/data/icontheme.rcc"
        STAGED_BREEZE_ICONS=1
        echo "==> Staged Breeze icontheme.rcc from $rcc_src"
        break
    fi
done

for dark_rcc_src in \
    "$BIN_DIR/data/icons/breeze-dark/breeze-icons-dark.rcc" \
    "$PREFIX/share/icons/breeze-dark/breeze-icons-dark.rcc"; do
    if [[ -s "$dark_rcc_src" ]]; then
        mkdir -p "$DIST_DIR/data/icons/breeze-dark"
        cp -f "$dark_rcc_src" "$DIST_DIR/data/icons/breeze-dark/breeze-icons-dark.rcc"
        echo "==> Staged Breeze dark RCC from $dark_rcc_src"
        break
    fi
done

if ((STAGED_BREEZE_ICONS == 0)); then
    for dir_src in \
        "$BIN_DIR/data/icons/breeze" \
        "$PREFIX/share/icons/breeze"; do
        if [[ -f "$dir_src/index.theme" ]]; then
            mkdir -p "$DIST_DIR/data/icons"
            cp -a "$dir_src" "$DIST_DIR/data/icons/"
            STAGED_BREEZE_ICONS=1
            echo "==> Staged Breeze icon directory from $dir_src"
            break
        fi
    done
    for dark_dir_src in \
        "$BIN_DIR/data/icons/breeze-dark" \
        "$PREFIX/share/icons/breeze-dark"; do
        if [[ -f "$dark_dir_src/index.theme" ]]; then
            mkdir -p "$DIST_DIR/data/icons"
            cp -a "$dark_dir_src" "$DIST_DIR/data/icons/"
            break
        fi
    done
fi

if [[ ! -s "$DIST_DIR/data/icontheme.rcc" && ! -f "$DIST_DIR/data/icons/breeze/index.theme" ]]; then
    echo "Error: Failed to locate and stage Breeze icon theme (.rcc or directory) under $PREFIX" >&2
    exit 1
fi
cp -f "$REPO_ROOT/data/icons/org.kde.kytmusic.svg" "$DIST_DIR/data/org.kde.kytmusic.svg"

for ca_src in "$PREFIX/etc/ssl/certs/ca-bundle.crt" "/etc/ssl/certs/ca-bundle.crt"; do
    if [[ -f "$ca_src" ]]; then
        cp -f "$ca_src" "$DIST_DIR/data/ca-bundle.crt"
        break
    fi
done

cat > "$DIST_DIR/qt.conf" <<'EOF'
[Paths]
Prefix = .
Plugins = plugins
QmlImports = qml
EOF

echo "==> Resolving runtime DLL dependencies with ntldd"
PYTHON_BIN="$PREFIX/bin/python3"
if [[ ! -x "$PYTHON_BIN" ]]; then
    PYTHON_BIN="$(command -v python3)"
fi
"$PYTHON_BIN" - "$(cygpath -m "$DIST_DIR")" "$(cygpath -m "$BIN_DIR")" <<'PY'
import os
import shutil
import subprocess
import sys

dist_dir = os.path.abspath(sys.argv[1])
bin_dir = os.path.abspath(sys.argv[2])

bin_lookup = {}
for name in os.listdir(bin_dir):
    if name.lower().endswith(".dll"):
        bin_lookup[name.lower()] = os.path.join(bin_dir, name)

checked = set()
copied = 0

while True:
    targets = []
    for root, _, files in os.walk(dist_dir):
        for f in files:
            low = f.lower()
            if low.endswith(".exe") or low.endswith(".dll"):
                full = os.path.join(root, f)
                if full not in checked:
                    targets.append(full)
    if not targets:
        break

    new_copied = 0
    for target in targets:
        checked.add(target)
        res = subprocess.run(
            ["ntldd", target],
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True,
        )
        for line in res.stdout.splitlines():
            if "=>" not in line:
                continue
            left, right = line.split("=>", 1)
            dll_name = left.strip()
            resolved = right.strip().split(" (", 1)[0].strip()
            low_name = dll_name.lower()
            if low_name not in bin_lookup:
                # Skip Windows system DLLs (not in MSYS2 bin_dir)
                continue
            src = bin_lookup[low_name]
            dst = os.path.join(dist_dir, os.path.basename(src))
            if not os.path.exists(dst):
                shutil.copy2(src, dst)
                copied += 1
                new_copied += 1
    if new_copied == 0:
        # Process any newly copied DLLs until fixed point reached
        pass

print(f"Copied {copied} runtime DLLs from {bin_dir}")
PY

echo "==> Downloading bundled yt-dlp.exe"
curl -fL --retry 3 --retry-delay 2 \
    -o "$DIST_DIR/yt-dlp.exe" \
    https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe

echo "==> Packaged Windows build cleanly at $DIST_DIR"
