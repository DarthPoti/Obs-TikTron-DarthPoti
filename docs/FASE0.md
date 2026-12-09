# TikTron by DarthPoti · Fase 0 (prueba técnica)

Autor: DarthPoti · Fecha: 2026-12-09

## Resultado
El trabajador `tiktron-render` funciona en Windows, macOS y Linux enlazado contra el FFmpeg que ya trae OBS 33 (obs-deps 2026-10-23, FFmpeg 8: avcodec-62). No hace falta incluir FFmpeg propio.

## Codificadores H.264 disponibles (`--probar-encoders`)
| Sistema | FFmpeg de OBS trae | Funciona en la CI | Usado |
| --- | --- | --- | --- |
| Windows 11 (runner sin GPU) | NVENC, AMF, Media Foundation, x264 | Media Foundation, x264 | h264_mf |
| macOS (Apple Silicon) | VideoToolbox, x264 | VideoToolbox, x264 | h264_videotoolbox |
| Linux (Ubuntu 24.04, FFmpeg del sistema) | NVENC, QSV, x264 | x264 | libx264 |

En un PC con gráfica NVIDIA o AMD se usa NVENC o AMF automáticamente (se prueban en ese orden y, si no abren, se pasa al siguiente). x264 está en todos como último recurso.

## Tiempos (clip de 15 s, 1920×1080 a 60 fps, prioridad baja)
| Sistema | Cámara arriba | Centro | Fondo desenfocado | Cámara a 30 fps |
| --- | --- | --- | --- | --- |
| macOS M1 (CI) | 10,2 s | 10,2 s | 12,1 s | 8,6 s |
| Windows (CI, 4 núcleos, sin GPU) | 26,7 s | 27,2 s | 35,4 s | 17,8 s |
| Linux (4 núcleos, x264 2 hilos) | 15,1 s | 18,6 s | 18,7 s | 11,9 s |

La transcripción con Vosk pequeño tarda 1,2–2,3 s por cada 15 s de audio. Un clip de 60 s de Clipatron tarda entre 40 s (Mac) y 2 min (PC sin GPU). Mejoras previstas en la fase 1: componer directamente en YUV (ahora pasa por RGB) y no decodificar fotogramas que se descartan a 30 fps.

## Modo Aitum Vertical
- Probado: un clip vertical 720×1280 sale a 1080×1920 sin recolocar nada, solo con subtítulos (sin fondo desenfocado cuando ya es 9:16).
- Comprobado en el código de [obs-vertical-canvas](https://github.com/Aitum/obs-vertical-canvas) (GPL-2.0; no se copia código):
  - vendor `aitum-vertical-canvas` con la orden `save_backtrack` (parámetro `filename`) y `status` (campo `backtrack`).
  - su salida de Backtrack es un `replay_buffer` normal de OBS: emite la señal `saved` y responde a `get_last_replay` (ruta del archivo).
- Llamada prevista desde Clipatron/TikTron, dentro de OBS y sin red, con la API de obs-websocket (`obs-websocket-api.h`, GPL-2.0-or-later):
  ```c
  obs_data_t *req = obs_data_create();
  obs_data_set_string(req, "vendorName", "aitum-vertical-canvas");
  obs_data_set_string(req, "requestType", "save_backtrack");
  obs_data_t *datos = obs_data_create();
  obs_data_set_string(datos, "filename", "2026-12-09_21-30-00_clip");
  obs_data_set_obj(req, "requestData", datos);
  obs_websocket_request_response *r = obs_websocket_call_request("CallVendorRequest", req);
  ```
  Plan B sin obs-websocket: buscar la salida `replay_buffer` que no es la de OBS y llamar a su `proc_handler` `save`.
- Pendiente de probar con OBS real: que funcione con el servidor de obs-websocket apagado y si Aitum remuxa el archivo tras guardarlo.

## Decisiones técnicas confirmadas
- Programa aparte con prioridad baja (`BELOW_NORMAL` en Windows, `nice 10` en Mac/Linux).
- Windows: el ejecutable se enlaza directamente con las DLL de OBS (`avcodec-62.dll`…) y con `libvosk.dll` (la de Clipatron/Censortron). El plugin lo lanzará con `bin/64bit` y `obs-plugins/64bit` en el PATH.
- Subtítulos con stb_truetype (campos de distancia: contorno y sombra baratos) y fuente Oswald Bold (OFL).
- Audio AAC copiado tal cual; si el clip trae otro formato, se recodifica a AAC.

## Siguiente: fase 1
Plugin dentro de OBS: evento de repetición guardada, posición de la webcam desde la escena, cola y panel, guía, instalador, menú Herramientas › CodePoti › TikTron, y llamada a Aitum desde Clipatron.
