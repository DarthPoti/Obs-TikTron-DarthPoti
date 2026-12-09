# TikTron by DarthPoti

Plugin de OBS (Windows, macOS y Linux) que convierte tus clips en vídeos verticales 9:16 con subtítulos automáticos, listos para TikTok, YouTube Shorts e Instagram Reels. Gratis, en local y sin internet. Parte de la gama Tron de [CodePoti](https://codepoti.com).

Autor: DarthPoti · Licencia: GPL-3.0-or-later

> Estado: **fase 0** (prueba técnica del trabajador `tiktron-render`). Todavía no hay plugin instalable.

## Cómo funcionará
- Cada vez que guardas el buffer de repetición (con [Clipatron](https://github.com/DarthPoti/Obs-Clipatron-DarthPoti), una tecla o un Stream Deck), TikTron crea la versión vertical.
- **Modo automático:** cámara arriba + juego abajo, juego recortado al centro, o juego con fondo desenfocado. La webcam se localiza leyendo tu escena de OBS.
- **Modo Aitum Vertical:** si usas [Aitum Vertical](https://github.com/Aitum/obs-vertical-canvas), se guarda a la vez el clip de tu lienzo vertical y TikTron solo le añade los subtítulos.
- Subtítulos de 1 a 5 palabras con la palabra que suena resaltada, transcritos en tu PC con el modelo pequeño de [Vosk](https://alphacephei.com/vosk/) (el mismo de Clipatron y Censortron). También guarda un `.srt`.
- El vídeo se procesa en un programa aparte con prioridad baja: no puede colgar OBS.

## Trabajador (fase 0)
```
tiktron-render --entrada clip.mp4 --salida vertical.mp4 --modo camara --cam 40,770,480,270 \
  --modelo vosk-model-small-es-0.42 --fuente data/fuentes/Oswald-Bold.ttf --palabras 3 --srt clip.srt
```
`tiktron-render --probar-encoders` muestra qué codificadores H.264 funcionan en tu equipo. Detalles y medidas en [docs/FASE0.md](docs/FASE0.md).

## Uso de IA
Este proyecto se desarrolla con ayuda de IA (Claude, de Anthropic), revisado y probado por DarthPoti.

## Terceros
FFmpeg (LGPL/GPL, el que trae OBS), Vosk y sus modelos (Apache-2.0), stb_truetype (dominio público), fuente Oswald (SIL OFL 1.1, `data/fuentes/OFL-Oswald.txt`).
