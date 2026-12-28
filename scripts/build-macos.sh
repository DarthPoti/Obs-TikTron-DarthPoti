#!/usr/bin/env bash
# TikTron by DarthPoti - compila el plugin para macOS (Apple Silicon e Intel)
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Ejecutar en macOS con Xcode Command Line Tools.
# Uso: OBS_SRC=/ruta/obs-studio VOSK_DYLIB=/ruta/libvosk.dyld OBS_DEPS_DIR=/ruta/macos-deps \
#      [QT_DIR=...] [MODEL_ES=...] [MODEL_EN=...] [VERSION=1.0.0] scripts/build-macos.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
: "${OBS_SRC:?Indica OBS_SRC (codigo de OBS Studio)}"
: "${VOSK_DYLIB:?Indica VOSK_DYLIB (libvosk de la rueda macOS de Vosk)}"
: "${OBS_DEPS_DIR:?Indica OBS_DEPS_DIR (obs-deps de macOS con el FFmpeg de OBS)}"
VERSION=${VERSION:-1.0.0-beta.2}
OUT="$ROOT/build/macos"
NAME="TikTron-$VERSION-macos"
BUNDLE="$OUT/$NAME/tiktron.plugin"
rm -rf "$OUT"; mkdir -p "$OUT/shim" "$BUNDLE/Contents/MacOS" "$BUNDLE/Contents/Resources"

cat > "$OUT/shim/obsconfig.h" <<'H'
#pragma once
#define OBS_RELEASE_CANDIDATE 0
#define OBS_BETA 0
H

cp "$VOSK_DYLIB" "$BUNDLE/Contents/MacOS/libvosk.dylib"
install_name_tool -id @rpath/libvosk.dylib "$BUNDLE/Contents/MacOS/libvosk.dylib"

ARCH="-arch arm64 -arch x86_64 -mmacosx-version-min=11.0"
mkdir -p "$OUT/obj"
QTDEF=""
if [ -n "${QT_DIR:-}" ] && [ -d "$QT_DIR/lib/QtWidgets.framework" ]; then
  # ventana de la guia: cabeceras del Qt de obs-deps; los simbolos de Qt los
  # pone OBS al cargar el plugin (-undefined dynamic_lookup)
  QF="$QT_DIR/lib"
  clang++ $ARCH -O2 -std=c++17 -fPIC -Wall -DQT_NO_DEBUG \
    -F"$QF" -I"$QF/QtCore.framework/Headers" -I"$QF/QtGui.framework/Headers" -I"$QF/QtWidgets.framework/Headers" \
    -c "$ROOT/src/guide-qt.cpp" -o "$OUT/obj/guide-qt.o"
else
  echo "AVISO: sin QT_DIR; la guia usara las ventanas del sistema"
  QTDEF="-DCT_NO_QT"
fi
for f in "$ROOT"/src/*.c; do
  clang $ARCH -O2 -std=gnu11 -Wall -Wno-unused-parameter -Wno-missing-braces $QTDEF \
    -DTIKTRON_VERSION="\"$VERSION\"" -DTIKTRON_UPDATER_POSIX \
    -I"$OUT/shim" -I"$OBS_SRC/libobs" -I"$OBS_SRC/UI/obs-frontend-api" -I"$ROOT/include" \
    -c "$f" -o "$OUT/obj/$(basename "${f%.c}").o"
done
clang++ $ARCH "$OUT"/obj/*.o -bundle -undefined dynamic_lookup -lcurl \
  -o "$BUNDLE/Contents/MacOS/tiktron"

# trabajador: FFmpeg de OBS (@rpath/libavcodec.dylib...), que esta en
# OBS.app/Contents/Frameworks; el plugin ademas lo pone en DYLD_FALLBACK_LIBRARY_PATH
D="$OBS_DEPS_DIR"
clang $ARCH -O2 -Wall -Wno-unused-parameter -Wno-unused-function -DVERSION_TT="\"$VERSION\"" \
  -I"$ROOT/include" -I"$D/include" "$ROOT"/worker/*.c -o "$BUNDLE/Contents/MacOS/tiktron-render" \
  -L"$D/lib" -lavformat -lavcodec -lavutil -lswscale -lswresample \
  "$BUNDLE/Contents/MacOS/libvosk.dylib" \
  -Wl,-rpath,@executable_path -Wl,-rpath,/Applications/OBS.app/Contents/Frameworks
otool -L "$BUNDLE/Contents/MacOS/tiktron-render"

cp -r "$ROOT/data/." "$BUNDLE/Contents/Resources/"
mkdir -p "$BUNDLE/Contents/Resources/modelos"
for L in es en; do
  V="MODEL_$(echo $L | tr a-z A-Z)"
  if [ -n "${!V:-}" ] && [ -d "${!V}" ]; then
    cp -r "${!V}" "$BUNDLE/Contents/Resources/modelos/$L"
  else
    echo "AVISO: sin modelo de voz '$L'"
  fi
done
cat > "$BUNDLE/Contents/Info.plist" <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>tiktron</string>
  <key>CFBundleIdentifier</key><string>com.darthpoti.tiktron</string>
  <key>CFBundleExecutable</key><string>tiktron</string>
  <key>CFBundlePackageType</key><string>BNDL</string>
  <key>CFBundleShortVersionString</key><string>$VERSION</string>
  <key>CFBundleVersion</key><string>$VERSION</string>
  <key>NSHumanReadableCopyright</key><string>Copyright (C) 2026 DarthPoti - GPL-3.0-or-later</string>
  <key>LSMinimumSystemVersion</key><string>11.0</string>
</dict></plist>
PL
# firma local (sin cuenta de Apple Developer): necesaria para cargar en Apple Silicon
codesign --force --sign - "$BUNDLE/Contents/MacOS/libvosk.dylib"
codesign --force --sign - "$BUNDLE/Contents/MacOS/tiktron-render"
codesign --force --deep --sign - "$BUNDLE"

cp "$ROOT/LICENSE" "$ROOT/README.md" "$ROOT/TERCEROS.md" "$OUT/$NAME/"
cat > "$OUT/$NAME/instalar.command" <<'SH'
#!/bin/bash
# TikTron by DarthPoti - instala el plugin para tu usuario (doble clic)
set -e
cd "$(dirname "$0")"
DEST="$HOME/Library/Application Support/obs-studio/plugins"
mkdir -p "$DEST"
rm -rf "$DEST/tiktron.plugin"
cp -R tiktron.plugin "$DEST/"
xattr -r -d com.apple.quarantine "$DEST/tiktron.plugin" 2>/dev/null || true
echo "TikTron instalado. Abre OBS: la guía se abre sola (Herramientas › CodePoti › TikTron)."
SH
chmod +x "$OUT/$NAME/instalar.command"
cat > "$OUT/$NAME/LEEME-PRIMERO.txt" <<'TXT'
TikTron by DarthPoti - instalacion en Mac

1. Cierra OBS.
2. Haz doble clic en instalar.command.

Si macOS dice que no se puede abrir y ofrece "Trasladar a la papelera":
(pasa porque el plugin aun no esta firmado con un certificado de pago de Apple)
  a. Pulsa "Hecho" (no lo mandes a la papelera).
  b. Abre Ajustes del Sistema > Privacidad y seguridad, baja hasta el final
     y pulsa "Abrir igualmente" junto al aviso de instalar.command.
  c. Vuelve a hacer doble clic en instalar.command y pulsa "Abrir".

Si no aparece "Abrir igualmente":
  abre Terminal, escribe   xattr -dr com.apple.quarantine   (con un espacio
  al final), arrastra esta carpeta a la ventana, pulsa Intro y vuelve a abrir
  instalar.command.

Mas informacion: README.md
TXT
(cd "$OUT" && ditto -c -k --keepParent "$NAME" "$NAME.zip")
echo "Listo: $OUT/$NAME.zip"
