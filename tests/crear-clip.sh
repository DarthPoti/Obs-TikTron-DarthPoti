#!/usr/bin/env bash
# TikTron by DarthPoti - crea un clip de prueba como los del buffer de OBS
# (1920x1080 60 fps, H.264 + AAC) con una "webcam" abajo a la izquierda y voz
# sintetica en espanol. Copyright (C) 2026 DarthPoti - GPL-3.0-or-later
# Requiere: ffmpeg, espeak-ng. Uso: tests/crear-clip.sh salida.mp4
set -euo pipefail
OUT=${1:-clip-prueba.mp4}
TMP=$(mktemp -d)
espeak-ng -v es -s 150 -w "$TMP/voz.wav" "Hola a todos, bienvenidos al directo. Hoy vamos a jugar una partida muy especial. Mirad esto, menuda jugada acabo de hacer, ha sido increíble. Vamos a por la victoria, no os vayáis que viene lo mejor."
ffmpeg -v error -y -f lavfi -i "mandelbrot=s=1920x1080:r=60" -f lavfi -i "smptebars=s=480x270:r=60" -i "$TMP/voz.wav" \
  -filter_complex "[0][1]overlay=40:770,drawbox=x=40:y=770:w=480:h=270:color=red:t=4[v]" \
  -map "[v]" -map 2:a -t 15 -c:v libx264 -preset veryfast -crf 23 -pix_fmt yuv420p -c:a aac -b:a 160k -shortest "$OUT"
rm -rf "$TMP"
echo "clip de prueba: $OUT (webcam en 40,770,480,270)"
