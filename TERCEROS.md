# Componentes de terceros en TikTron by DarthPoti

| Componente | Uso | Licencia |
|---|---|---|
| FFmpeg (libavcodec, libavformat, libavutil, libswscale, libswresample) | Leer y escribir vídeo. Se usa el que ya trae OBS (Windows y Mac) o el del sistema (Linux); no se distribuye con TikTron. | LGPL-2.1+ / GPL-2.0+ |
| Vosk (`libvosk`) | Transcribir la voz en tu PC para los subtítulos | Apache-2.0 |
| Modelos de voz `vosk-model-small-es-0.42` y `vosk-model-small-en-us-0.15` | Español e inglés | Apache-2.0 |
| stb_truetype (Sean Barrett) | Dibujar las letras de los subtítulos | Dominio público / MIT |
| Fuente Oswald (Vernon Adams y colaboradores) | Letra de los subtítulos | SIL Open Font License 1.1 (`data/fuentes/OFL-Oswald.txt`) |
| Qt 6 | Ventanas de la guía y del panel (la que trae OBS) | LGPL-3.0 |
| libcurl | Buscar actualizaciones (Mac y Linux) | curl (MIT/X) |

Aitum Vertical no forma parte de TikTron: TikTron solo le pide el clip a través de obs-websocket si lo tienes instalado.
