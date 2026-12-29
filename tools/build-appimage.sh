#!/usr/bin/env bash
# Run after building the Linux preset on x86_64.
set -euo pipefail
cd "$(dirname "$0")/.."
export ARCH=x86_64
app="$PWD/build/RLDraw.AppDir"
out="dist/RL-Draw-${1:-v0.5.0}-$ARCH.AppImage"
export PATH="$PATH:/usr/lib/qt6/bin"
rm -rf "$app"
mkdir -p dist "$app/usr/"{bin,lib/rldraw}
cp -a build/bin/{rldraw,org} "$app/usr/bin/"
cp -a build/share "$app/usr/"
cp -a build/lib/rldraw/plugins "$app/usr/lib/rldraw/"
cp -a build/engine-build/bin/libkrita*.so* "$app/usr/lib/"
cp -a "$(qtpaths6 --plugin-dir)" "$(qtpaths6 --query QT_INSTALL_QML)" "$app/usr/"
rm -f "$app/usr/plugins/imageformats/"kimg_{jxr,kra}.so
find "$app/usr/plugins/sqldrivers" -name "*.so" ! -name libqsqlite.so -delete
cp resources/org.rldraw.RLDraw.{desktop,svg} "$app/"
# File managers need a PNG for .DirIcon, even when the desktop icon is SVG.
rsvg-convert -w 256 -h 256 "$app/org.rldraw.RLDraw.svg" -o "$app/org.rldraw.RLDraw.png"
ln -s org.rldraw.RLDraw.png "$app/.DirIcon"
cat >"$app/usr/bin/qt.conf" <<'CONFIG'
[Paths]
Prefix=..
Plugins=plugins
QmlImports=qml
Libraries=lib
CONFIG
install -m755 tools/AppRun "$app/AppRun"
if [[ -n ${RL_GLIBC_ROOT:-} ]]; then
    runtime_lib="$RL_GLIBC_ROOT/usr/lib/x86_64-linux-gnu"
    mkdir -p "$app/usr/glibc"
    cp "$runtime_lib/ld-linux-x86-64.so.2" "$app/usr/bin/"
    cp "$runtime_lib"/{libc.so.6,libm.so.6,libresolv.so.2,libdl.so.2,libpthread.so.0,librt.so.1} "$app/usr/glibc/"
    cp "$RL_GLIBC_ROOT/usr/share/doc/libc6/copyright" "$app/usr/glibc/COPYING"
    chmod a+r "$app/usr/glibc/"*
    chmod a+x "$app/usr/bin/ld-linux-x86-64.so.2" "$app/usr/glibc/libc.so.6"
fi
export PATH="$PWD/build/local/usr/bin:$PATH"
find "$app/usr" -type f \( -name 'libkrita*.so*' -o -name rldraw -o -path '*/rldraw/plugins/*.so' \) -exec patchelf --remove-rpath {} \;
find "$app/usr" -type f ! -path "*/glibc/*" \( -name '*.so' -o -name rldraw \) -exec env LD_LIBRARY_PATH="$app/usr/lib:$PWD/build/local/usr/lib" ldd {} + >build/appimage-deps.txt
if grep '=> not found' build/appimage-deps.txt | sort -u; then exit 1; fi
sed -nE 's/^\s*([^ ]+) => (\/.*) \(0x.*$/\1 \2/p' build/appimage-deps.txt | sort -u |
while read -r name file; do
    case "$name" in
        /*|libc.so.*|libm.so.*|libdl.so.*|libpthread.so.*|libresolv.so.*|librt.so.*|libutil.so.*|libGL*.so.*|libEGL.so.*|libdrm*.so.*|libgbm.so.*|libvulkan.so.*) continue ;;
    esac
    if [[ ! -e "$app/usr/lib/$name" ]]; then cp -L "$file" "$app/usr/lib/$name"; fi
done
runtime=build/runtime-$ARCH
if [[ ! -s $runtime ]]; then
    head -c "$(appimagetool --appimage-offset)" "$(command -v appimagetool)" > "$runtime"
fi
appimagetool --runtime-file "$runtime" --comp zstd --no-appstream "$app" "$out"
(cd dist && sha256sum "${out##*/}" >"${out##*/}.sha256")
