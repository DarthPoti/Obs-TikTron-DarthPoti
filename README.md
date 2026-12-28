# TikTron by DarthPoti

Plugin de OBS (Windows, macOS y Linux) que convierte tus clips en vídeos verticales 9:16 con subtítulos automáticos, listos para TikTok, YouTube Shorts e Instagram Reels. Gratis, en local y sin internet. Parte de la gama Tron de [CodePoti](https://codepoti.com).

Autor: DarthPoti · Licencia: GPL-3.0-or-later

<p align="center"><img src="assets/tiktron-social-preview-1280x640.png" alt="TikTron by DarthPoti" width="640"></p>

> Estado: **1.0.0-beta.2** (beta).

## Qué hace
- Cada vez que guardas el buffer de repetición (con [Clipatron](https://github.com/DarthPoti/Obs-Clipatron-DarthPoti), una tecla o un Stream Deck), TikTron crea la versión vertical en la carpeta `TikTron` de tus grabaciones (o la que elijas).
- **Modo automático:** cámara + juego (cámara arriba o abajo, en tres tamaños), juego recortado al centro, o juego con fondo desenfocado. La webcam se localiza leyendo tu escena de OBS en el momento del clip.
- **Modo Aitum Vertical:** si usas [Aitum Vertical](https://github.com/Aitum/obs-vertical-canvas) con el Backtrack encendido, se guarda a la vez el clip de tu lienzo vertical y TikTron solo le añade los subtítulos.
- Subtítulos de 1 a 5 palabras en mayúsculas con la palabra que suena resaltada, transcritos en tu PC con el modelo pequeño de [Vosk](https://alphacephei.com/vosk/) (español o inglés). También guarda un `.srt` para corregirlos.
- **Editar un clip:** texto propio, sitio de la cámara y subtítulos corregidos, sin volver a transcribir.
- **Textos propios:** uno por clip o uno fijo en todos, con sitio, estilo y duración.
- El vídeo se procesa en un programa aparte (`tiktron-render`) con prioridad baja: no puede colgar OBS y tu directo va primero. Usa la tarjeta gráfica si puede (NVENC, AMF, Quick Sync, VideoToolbox) o x264.
- Duración: la del clip, hasta 3 minutos.

## Instalación
Descarga la última versión en [Releases](https://github.com/DarthPoti/Obs-TikTron-DarthPoti/releases).
- **Windows:** ejecuta el instalador con OBS cerrado.
- **macOS:** descomprime el zip y abre `instalar.command` (lee `LEEME-PRIMERO.txt` si macOS lo bloquea).
- **Linux:** descomprime el `.tar.gz` y ejecuta `instalar.sh` (Ubuntu 24.04 o parecido, con FFmpeg 6 del sistema).

Al abrir OBS se muestra una guía. Todo está en **Herramientas › CodePoti › TikTron**: Ajustes, Clips verticales, Convertir el último clip, Guía de uso y Buscar actualizaciones.

## Ajustes
| Ajuste | De serie |
|---|---|
| Convertir cada clip automáticamente | Sí (si no, eliges en el panel cuáles convertir) |
| Esperar a que acabe el directo | No (convierte durante el directo con prioridad baja) |
| Disposición | Cámara + juego (arriba, mediana) |
| Texto fijo en todos los clips | Vacío (opcional) |
| Subtítulos / palabras por pantalla / idioma | Sí / 5 / el de OBS (español o inglés) |
| Estilo de los subtítulos | Táctico (también Bloque, Neón Tron, Franja y Progreso) |
| Color del resaltado | Rojo (o azul) |
| Tu marca en el vídeo | Vacío (opcional) |

## Compilar
`scripts/build-linux.sh`, `scripts/build-windows.sh` (MinGW, contra el FFmpeg de obs-deps) y `scripts/build-macos.sh`; la ventana de la guía en Windows se compila con MSVC (`scripts/build-guia-windows.cmd`). El workflow `.github/workflows/release.yml` lo hace todo y publica al crear una etiqueta `v*`. Prueba completa con OBS real: `tests/obs_real.py`.

El trabajador también se puede usar solo:
```
tiktron-render --entrada clip.mp4 --salida vertical.mp4 --modo camara --cam 40,770,480,270 \
  --modelo modelos/es --fuente data/fuentes/Oswald-Bold.ttf --palabras 5 --srt clip.srt
```

## Uso de IA
Este proyecto se desarrolla con ayuda de IA (Claude, de Anthropic), dirigido por DarthPoti. Cada versión se prueba de forma automática en un OBS real en Windows, macOS y Linux (`tests/obs_real.py`).

## Terceros
Ver [TERCEROS.md](TERCEROS.md): FFmpeg (el que trae OBS), Vosk y sus modelos, stb_truetype, fuente Oswald, Qt.
