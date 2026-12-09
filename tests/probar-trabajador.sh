#!/usr/bin/env bash
# TikTron by DarthPoti - prueba del trabajador: codificadores disponibles y
# las 4 disposiciones con el clip de prueba. Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
# Uso: tests/probar-trabajador.sh <tiktron-render> <carpeta-modelo> <carpeta-salida>
set -euo pipefail
BIN=$1; MODELO=$2; OUT=$3
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
FUENTE="$ROOT/data/fuentes/Oswald-Bold.ttf"
CLIP=${CLIP:-clip-prueba.mp4}
mkdir -p "$OUT"
{
  echo "== $(uname -a)"
  "$BIN" --version
  "$BIN" --probar-encoders
} | tee "$OUT/informe.txt"
# cada disposicion con un estilo distinto de los de Patricia
for par in camara:tactico centro:bloque desenfoque:neon; do
  modo=${par%%:*}; estilo=${par##*:}
  echo "== modo $modo, estilo $estilo" | tee -a "$OUT/informe.txt"
  "$BIN" --entrada "$CLIP" --salida "$OUT/vertical-$modo.mp4" --srt "$OUT/subtitulos.srt" \
    --modo "$modo" --cam 40,770,480,270 --modelo "$MODELO" --fuente "$FUENTE" --palabras 5 \
    --estilo "$estilo" --marca DARTHPOTI | grep -v '^PROGRESO' | tee -a "$OUT/informe.txt"
  grep -q "^LISTO" "$OUT/informe.txt"
done
# a 30 fps (opcion para equipos justos)
echo "== modo camara a 30 fps" | tee -a "$OUT/informe.txt"
"$BIN" --entrada "$CLIP" --salida "$OUT/vertical-camara-30fps.mp4" --modo camara --cam 40,770,480,270 \
  --modelo "$MODELO" --fuente "$FUENTE" --palabras 5 --fps 30 \
  --estilo franja --tono azul | grep -v '^PROGRESO' | tee -a "$OUT/informe.txt"
echo "== estilo progreso" | tee -a "$OUT/informe.txt"
"$BIN" --entrada "$CLIP" --salida "$OUT/vertical-progreso.mp4" --modo centro --max-seg 8 \
  --modelo "$MODELO" --fuente "$FUENTE" --estilo progreso | grep -v '^PROGRESO' | tee -a "$OUT/informe.txt"
test -s "$OUT/vertical-progreso.mp4"
test -s "$OUT/vertical-camara.mp4"
test -s "$OUT/subtitulos.srt"
echo "OK"
