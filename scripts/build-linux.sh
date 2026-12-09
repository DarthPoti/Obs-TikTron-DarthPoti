#!/usr/bin/env bash
# TikTron by DarthPoti - compila el plugin y el trabajador para Linux x86_64
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Requiere: gcc, libobs-dev, qt6-base-dev, libcurl-dev, libav*-dev (FFmpeg)
# Uso: VOSK_DIR=/ruta/con/libvosk.so [MODEL_ES=...] [MODEL_EN=...] [VERSION=1.0.0] scripts/build-linux.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
: "${VOSK_DIR:?Indica VOSK_DIR (carpeta con libvosk.so)}"
VERSION=${VERSION:-1.0.0-beta.1}
OBS_INC=${OBS_INC:-/usr/include/obs}
OUT="$ROOT/build/linux"
NAME="TikTron-$VERSION-linux-x86_64"
PKG="$OUT/$NAME"
rm -rf "$OUT"; mkdir -p "$PKG/tiktron/bin/64bit" "$PKG/tiktron/data" "$OUT/obj"

# 1) plugin
QTDEF=""; QTLIBS=""
if pkg-config --exists Qt6Widgets; then
  g++ -fPIC -O2 -std=c++17 -Wall -DQT_NO_DEBUG $(pkg-config --cflags Qt6Widgets) \
    -c "$ROOT/src/guide-qt.cpp" -o "$OUT/obj/guide-qt.o"
  QTLIBS="$(pkg-config --libs Qt6Widgets)"
else
  echo "AVISO: sin Qt6 (qt6-base-dev): no habra panel ni guia con imagenes"
  QTDEF="-DCT_NO_QT"
fi
for f in "$ROOT"/src/*.c; do
  gcc -fPIC -O2 -std=gnu11 -Wall -Wno-unused-parameter $QTDEF \
    -DTIKTRON_VERSION="\"$VERSION\"" -DTIKTRON_UPDATER_POSIX \
    -I"$OBS_INC" -I"$ROOT/include" -c "$f" -o "$OUT/obj/$(basename "${f%.c}").o"
done
g++ -shared "$OUT"/obj/*.o -o "$PKG/tiktron/bin/64bit/tiktron.so" \
  -lobs -lobs-frontend-api $QTLIBS -lcurl -lm -lpthread

# 2) trabajador (FFmpeg del sistema, el mismo que usa OBS en Linux)
gcc -O2 -Wall -Wno-unused-parameter -Wno-unused-function -DVERSION_TT="\"$VERSION\"" -I"$ROOT/include" "$ROOT"/worker/*.c \
  -o "$PKG/tiktron/bin/64bit/tiktron-render" \
  $(pkg-config --cflags --libs libavformat libavcodec libswscale libswresample libavutil) \
  -L"$VOSK_DIR" -l:libvosk.so -Wl,-rpath,'$ORIGIN' -lm
cp "$VOSK_DIR/libvosk.so" "$PKG/tiktron/bin/64bit/"

# 3) datos
cp -r "$ROOT/data/." "$PKG/tiktron/data/"
mkdir -p "$PKG/tiktron/data/modelos"
for L in es en; do
  V="MODEL_${L^^}"
  if [ -n "${!V:-}" ] && [ -d "${!V}" ]; then
    cp -r "${!V}" "$PKG/tiktron/data/modelos/$L"
  else
    echo "AVISO: sin modelo de voz '$L'"
  fi
done
cp "$ROOT/LICENSE" "$ROOT/README.md" "$PKG/"
cp "$ROOT/TERCEROS.md" "$PKG/" 2>/dev/null || true
cat > "$PKG/instalar.sh" <<'SH'
#!/usr/bin/env bash
# TikTron by DarthPoti - instala el plugin para tu usuario
set -e
DEST="${XDG_CONFIG_HOME:-$HOME/.config}/obs-studio/plugins"
mkdir -p "$DEST"
rm -rf "$DEST/tiktron"
cp -r "$(dirname "$0")/tiktron" "$DEST/"
echo "TikTron instalado en $DEST/tiktron. Abre OBS: Herramientas > CodePoti > TikTron."
SH
chmod +x "$PKG/instalar.sh"
(cd "$OUT" && tar czf "$NAME.tar.gz" "$NAME")
echo "Listo: $OUT/$NAME.tar.gz"
