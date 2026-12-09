#!/usr/bin/env bash
# TikTron by DarthPoti - prueba con OBS de verdad (Linux, xvfb)
# Abre OBS con una escena de prueba (un "juego" y una "webcam"), enciende el
# buffer de repeticion, lo guarda por obs-websocket y comprueba que TikTron
# crea el video vertical con subtitulos. Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
# Requiere: obs-studio (con obs-websocket), xvfb-run, python3 + websockets
# Uso: tests/obs_completo.sh <carpeta-del-paquete>/tiktron <clip-prueba.mp4>
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PLUGIN="$(cd "$1" && pwd)"
CLIP="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"
H="$(mktemp -d)"
export HOME="$H" XDG_CONFIG_HOME="$H/.config"
C="$XDG_CONFIG_HOME/obs-studio"
REC="$H/grabaciones"
mkdir -p "$C/plugins" "$C/basic/profiles/Prueba" "$C/basic/scenes" "$C/plugin_config/obs-websocket" \
  "$C/plugin_config/tiktron" "$REC"
cp -r "$PLUGIN" "$C/plugins/tiktron"

cat > "$C/global.ini" <<EOF
[General]
FirstRun=false
LastVersion=503316482
EnableAutoUpdates=false
[Basic]
Profile=Prueba
ProfileDir=Prueba
SceneCollection=Prueba
SceneCollectionFile=Prueba
[OBSWebSocket]
FirstLoad=false
ServerEnabled=true
ServerPort=4466
AuthRequired=false
AlertsEnabled=false
EOF
cat > "$C/basic/profiles/Prueba/basic.ini" <<EOF
[General]
Name=Prueba
[Output]
Mode=Simple
[SimpleOutput]
FilePath=$REC
RecFormat2=mp4
RecQuality=Small
RecEncoder=x264
RecRB=true
RecRBTime=12
[Video]
BaseCX=1920
BaseCY=1080
OutputCX=1920
OutputCY=1080
FPSType=0
FPSCommon=30
[Audio]
SampleRate=48000
ChannelSetup=Stereo
EOF
cat > "$C/plugin_config/obs-websocket/config.json" <<EOF
{"first_load":false,"server_enabled":true,"server_port":4466,"auth_required":false,"alerts_enabled":false}
EOF
# ajustes de TikTron: la "webcam" de la prueba es una fuente de color llamada Cam
cat > "$C/plugin_config/tiktron/ajustes.json" <<EOF
{"modo":"camara","camara":"Cam","palabras":5,"idioma":"es","estilo":"bloque","tono":"azul","marca":"DARTHPOTI"}
EOF
# la guia ya vista (si no, abre su ventana al arrancar)
echo '{"guia_version":"'"${VERSION:-1.0.0-beta.1}"'"}' > "$C/plugin_config/tiktron/estado.json"
python3 - "$C/basic/scenes/Prueba.json" "$CLIP" <<'PY'
import json, sys
ruta, clip = sys.argv[1], sys.argv[2]
def fuente(name, id, settings, uuid):
    return {"name": name, "id": id, "versioned_id": id, "uuid": uuid, "settings": settings, "enabled": True,
            "muted": False, "volume": 1.0, "mixers": 255, "monitoring_type": 0, "flags": 0}
juego = fuente("Juego", "ffmpeg_source", {"local_file": clip, "looping": True, "restart_on_activate": True},
               "11111111-1111-1111-1111-111111111111")
cam = fuente("Cam", "color_source_v3", {"color": 4278190335, "width": 480, "height": 270},
             "22222222-2222-2222-2222-222222222222")
item = lambda n, i, x, y: {"name": n, "source_uuid": "", "visible": True, "locked": False, "rot": 0.0,
    "pos": {"x": x, "y": y}, "scale": {"x": 1.0, "y": 1.0}, "align": 5, "bounds_type": 0,
    "bounds_align": 0, "bounds": {"x": 0, "y": 0}, "crop_left": 0, "crop_top": 0, "crop_right": 0,
    "crop_bottom": 0, "id": i, "group_item_backup": False, "scale_filter": "disable", "blend_method": "default",
    "blend_type": "normal", "show_transition": {"duration": 0}, "hide_transition": {"duration": 0}, "private_settings": {}}
escena = fuente("Escena", "scene", {"id_counter": 2, "custom_size": False,
    "items": [item("Juego", 1, 0, 0), item("Cam", 2, 1400, 760)]}, "33333333-3333-3333-3333-333333333333")
col = {"name": "Prueba", "current_scene": "Escena", "current_program_scene": "Escena",
       "scene_order": [{"name": "Escena"}], "sources": [juego, cam, escena], "groups": [],
       "transitions": [], "current_transition": "Fade", "transition_duration": 300}
json.dump(col, open(ruta, "w"))
PY

LOG="$H/obs.log"
( cd /usr/share/obs/obs-studio 2>/dev/null || true
  timeout 240 xvfb-run -a -s "-screen 0 1920x1080x24" obs --disable-shutdown-check --disable-updater --multi \
    --startreplaybuffer > "$LOG" 2>&1 ) &
OBSPID=$!

python3 - <<'PY'
import asyncio, json, sys, websockets, time
async def main():
    for _ in range(60):
        try:
            ws = await websockets.connect("ws://127.0.0.1:4466", max_size=None)
            break
        except Exception:
            await asyncio.sleep(1)
    else:
        print("sin obs-websocket"); sys.exit(1)
    await ws.recv()
    await ws.send(json.dumps({"op": 1, "d": {"rpcVersion": 1, "eventSubscriptions": 0}}))
    await ws.recv()
    async def req(t, data=None):
        rid = str(time.time())
        await ws.send(json.dumps({"op": 6, "d": {"requestType": t, "requestId": rid, "requestData": data or {}}}))
        while True:
            m = json.loads(await ws.recv())
            if m["op"] == 7 and m["d"]["requestId"] == rid:
                return m["d"]
    # OBS puede tardar en tener el buffer listo (CI lento): esperar hasta 60 s
    activo = False
    for _ in range(30):
        r = await req("GetReplayBufferStatus")
        print("buffer:", r.get("requestStatus"), r.get("responseData"))
        if (r.get("responseData") or {}).get("outputActive"):
            activo = True
            break
        print(await req("StartReplayBuffer"))
        await asyncio.sleep(2)
    if not activo:
        print("el buffer de repeticion no arranca"); sys.exit(1)
    await asyncio.sleep(14)
    for _ in range(5):
        st = (await req("SaveReplayBuffer"))["requestStatus"]
        print("guardar:", st)
        if st.get("result"):
            break
        await asyncio.sleep(2)
    await asyncio.sleep(3)
    print("ultimo:", (await req("GetLastReplayBufferReplay")).get("responseData"))
    await ws.close()
asyncio.run(main())
PY

# esperar el vertical (hasta ESPERA s; en CI, con OBS dibujando por CPU y el trabajador en prioridad baja, tarda mas)
OK=1
for i in $(seq 1 "${ESPERA:-360}"); do
  V=$(ls "$REC"/TikTron/*_vertical.mp4 2>/dev/null | head -1)
  if [ -n "$V" ] && grep -q "vertical listo" "$C/logs/"*.txt 2>/dev/null; then OK=0; break; fi
  sleep 1
done
kill $OBSPID 2>/dev/null; pkill -f "obs --disable-shutdown-check" 2>/dev/null; sleep 2
echo "== registro de OBS (TikTron)"
grep -h "TikTron" "$C/logs/"*.txt 2>/dev/null | tail -30
ls -la "$REC" "$REC/TikTron" 2>/dev/null
if [ $OK -eq 0 ]; then
  mkdir -p "${SALIDA:-salida-obs}"
  cp "$REC"/TikTron/* "${SALIDA:-salida-obs}/"
  ffprobe -v error -show_entries stream=codec_name,width,height -of csv=p=0 "$V"
  echo "OK: $V"
else
  echo "FALLO: no se ha creado el video vertical"; grep -iE "websocket|tiktron|error" "$LOG" | tail -40
fi
rm -rf "$H"
exit $OK
