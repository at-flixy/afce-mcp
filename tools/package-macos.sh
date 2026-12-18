#!/bin/bash
# Build one native architecture with Qt 5.15 on PATH, after tools/fetch_parsers.py.
set -euo pipefail
cd "$(dirname "$0")/.."
root="$PWD"
if [[ "$(uname -s)" != Darwin ]] || [[ "$(qmake -query QT_VERSION)" != 5.15.* ]]; then
    echo 'Use macOS and Qt 5.15. Put "$(brew --prefix qt@5)/bin" first on PATH.' >&2
    exit 1
fi

arch="$(uname -m)"
build="$root/.local/macos-$arch"
bundle="$root/outputs/AFCE-MCP"
archive="$root/outputs/AFCE-MCP-macOS-$arch.zip"
app="$bundle/afce.app"
bin="$app/Contents/MacOS"
plugins="$app/Contents/PlugIns"
if [[ -e "$bundle" ]]; then
    echo "Move the previous $bundle before packaging a new release." >&2
    exit 1
fi

compile() (
    mkdir -p "$build/$1"
    cd "$build/$1"
    shift
    qmake "$@" CONFIG+=release CONFIG-=debug_and_release "QMAKE_APPLE_DEVICE_ARCHS=$arch"
    make -j"$(sysctl -n hw.ncpu)"
)

compile tests "$root/afce.pro" CONFIG+=afce_tests
cp -R generators help "$build/tests/"
QT_QPA_PLATFORM=offscreen "$build/tests/afce_tests"
compile editor "$root/afce.pro"
compile renderer "$root/native/afce-render.pro"

mkdir -p "$bundle/licenses"
ditto "$build/editor/afce.app" "$app"
cp "$build/renderer/release/afce-render" "$bin/"
test -s "$app/Contents/Resources/locale/afce_ru_RU.qm"
test -s "$app/Contents/Resources/help/en_US/index.html"
test -s "$app/Contents/Resources/generators/cpp.json"

# Include only the plug-ins used by the editor and the offscreen renderer.
# Auto-discovery brings in Homebrew's entire virtual keyboard and QML stack.
plugin_root="$(qmake -query QT_INSTALL_PLUGINS)"
deploy=("-executable=$bin/afce-render")
for plugin in platforms/libqcocoa platforms/libqoffscreen styles/libqmacstyle \
              iconengines/libqsvgicon imageformats/libq{svg,ico,jpeg,gif} \
              printsupport/libcocoaprintersupport; do
    src="$plugin_root/$plugin.dylib"
    if [[ ! -f "$src" ]]; then
        case "$plugin" in styles/*|printsupport/*) continue ;; esac
        echo "Missing Qt plug-in $plugin" >&2; exit 1
    fi
    dst="$plugins/$plugin.dylib"
    mkdir -p "$(dirname "$dst")"
    cp "$src" "$dst"
    chmod u+w "$dst"
    # Homebrew embeds an absolute LC_ID_DYLIB even on dynamically loaded plug-ins.
    if [[ -n "$(otool -D "$dst" | sed -n '2p')" ]]; then
        install_name_tool -id "@rpath/$plugin.dylib" "$dst"
    fi
    deploy+=("-executable=$dst")
done
macdeployqt "$app" "${deploy[@]}" -no-plugins -no-strip
printf '[Paths]\nPlugins = PlugIns\n' > "$app/Contents/Resources/qt.conf"

# The Homebrew Brotli decoder names its sibling via @rpath. Qt 5's
# macdeployqt follows the decoder but can miss that indirect dependency.
frameworks="$app/Contents/Frameworks"
decoder="$frameworks/libbrotlidec.1.dylib"
common=libbrotlicommon.1.dylib
if [[ -f "$decoder" ]] && otool -L "$decoder" | grep -Fq "@rpath/$common"; then
    if [[ ! -f "$frameworks/$common" ]]; then
        cp -L "$(brew --prefix brotli)/lib/$common" "$frameworks/"
    fi
    chmod u+w "$decoder" "$frameworks/$common"
    install_name_tool -change "@rpath/$common" "@loader_path/$common" "$decoder"
    install_name_tool -id "@rpath/$common" "$frameworks/$common"
fi

# A development machine with Homebrew installed can hide missing dependencies.
# Check every executable, framework, plug-in and transitive dylib before shipping.
external="$build/external.txt"
: > "$external"
find "$app/Contents" -type f -print0 | while IFS= read -r -d '' file; do
    if [[ "$(file -b "$file")" != *Mach-O* ]]; then continue; fi
    lipo "$file" -verify_arch "$arch"
    while read -r ref; do
        case "$ref" in
            @rpath/*) location="$frameworks/${ref#@rpath/}" ;;
            @executable_path/*) location="$bin/${ref#@executable_path/}" ;;
            @loader_path/*) location="$(dirname "$file")/${ref#@loader_path/}" ;;
            *) continue ;;
        esac
        if [[ ! -f "$location" ]]; then
            echo "Unresolved dependency in $file: $ref" >> "$external"
        fi
    done < <(otool -L "$file" | awk -v self="$(otool -D "$file" | sed -n '2p')" 'NR > 1 && $1 != self {print $1}')
    otool -L "$file" | awk 'NR > 1 && $1 ~ /^\// && $1 !~ /^\/(usr\/lib|System\/Library)\// {
        print "Unbundled dependency in", binary, $1
    }' binary="$file" >> "$external"
    otool -l "$file" | awk '
        $2 == "LC_VERSION_MIN_MACOSX" { old = 1 }
        $1 == "minos" || (old && $1 == "version") { print binary, "requires macOS", $2; old = 0 }
    ' binary="$(basename "$file")"
done
if [[ -s "$external" ]]; then cat "$external" >&2; exit 1; fi

# Re-sign from the inside out after macdeployqt has changed Mach-O load commands.
# This is a local ad hoc signature, without a Developer ID or notarization.
sign() { codesign --force --sign - --timestamp=none "$1"; }
find "$app/Contents/Frameworks" "$app/Contents/PlugIns" -type f -name '*.dylib' -print0 |
    while IFS= read -r -d '' dylib; do sign "$dylib"; done
for framework in "$app/Contents/Frameworks/"*.framework; do sign "$framework"; done
sign "$bin/afce-render"
sign "$app"
codesign --verify --deep --strict --verbose=2 "$app"

cp LICENSE CODE-IMPORT.md THIRD-PARTY.md mcp/{afce_mcp.py,register.py,requirements.txt,MCP.md,install.sh} "$bundle/"
chmod +x "$bundle/install.sh"
cp -R examples "$bundle/"
cp licenses/*.txt "$bundle/licenses/"
for name in tree-sitter tree-sitter-cpp tree-sitter-python tree-sitter-javascript; do
    cp ".deps/$name/LICENSE" "$bundle/licenses/$name.txt"
done
cp .deps/tree-sitter/lib/src/unicode/LICENSE "$bundle/licenses/unicode.txt"

# Retain Homebrew's source recipes, versions and any upstream license files
# distributed by the formulae that supplied libraries in this app.
if command -v brew >/dev/null && [[ -f "$(qmake -query QT_INSTALL_PREFIX)/.brew/qt@5.rb" ]]; then
    notices="$bundle/licenses/Homebrew"
    mkdir -p "$notices"
    deps="$(brew deps --installed --formula qt@5)"
    prefix="$(brew --prefix)"
    for formula in qt@5 $deps; do
        keg="$(cd "$prefix/opt/$formula" && pwd -P)"
        libs=()
        for lib in "$app/Contents/Frameworks/"*.dylib; do
            if [[ -f "$keg/lib/$(basename "$lib")" ]]; then libs+=("$(basename "$lib")"); fi
        done
        if [[ "$formula" != qt@5 && ${#libs[@]} == 0 ]]; then continue; fi
        printf '%s %s' "$formula" "$(basename "$keg")" >> "$notices/versions.txt"
        if (( ${#libs[@]} )); then printf ' %s' "${libs[@]}" >> "$notices/versions.txt"; fi
        printf '\n' >> "$notices/versions.txt"
        mkdir -p "$notices/$formula"
        for notice in "$keg"/.brew/*.rb "$keg"/{LICENSE,LICENCE,COPYING,NOTICE,COPYRIGHT}*; do
            if [[ -f "$notice" ]]; then cp -L "$notice" "$notices/$formula/"; fi
        done
    done
    cat "$notices/versions.txt"
fi
ditto -c -k --keepParent "$bundle" "$archive"
echo "$archive"
