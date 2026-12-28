#!/usr/bin/env python3
"""TikTron by DarthPoti - prueba con OBS de verdad en Windows, macOS o Linux.
Copyright (C) 2026 DarthPoti - SPDX-License-Identifier: GPL-3.0-or-later

El plugin tiene que estar YA instalado con su instalador. Abre OBS como un
usuario cualquiera, guarda clips del buffer de repeticion y comprueba:
  1) primera vez: sale la guia; un clip guardado crea solo el vertical
  2) panel abierto; otra disposicion; el clip se renombra nada mas guardarlo
  3) la lista sigue ahi en otro arranque y se abre «Editar clip»
  4) texto propio, camara abajo y subtitulo corregido sin volver a transcribir
  5) cerrar OBS a mitad de una conversion: ni se cuelga ni deja el trabajador vivo
  6) OBS muere de golpe: el trabajador se quita solo y no deja video a medias
La carpeta de grabaciones lleva tildes a proposito (C:/Users/Jose con tilde).
Requiere: pip install websockets. Uso:
  obs_real.py --obs <ejecutable> --config <carpeta obs-studio> --clip clip.mp4 --salida <carpeta>
"""
import argparse, asyncio, json, os, shutil, signal, subprocess, sys, time
from pathlib import Path
import websockets

WIN, MAC = sys.platform == "win32", sys.platform == "darwin"
PUERTO = 4466
fallos = []


def nota(t):
    print(t, flush=True)
    with open(SAL / "resultado.txt", "a", encoding="utf-8") as f:
        f.write(t + "\n")


def comprobar(ok, t):
    nota(("OK    " if ok else "FALLO ") + t)
    if not ok:
        fallos.append(t)
    return ok


def configurar():
    # empezar de cero, menos los plugins (en macOS y Linux viven aqui)
    for x in CFG.iterdir() if CFG.exists() else []:
        if x.name != "plugins":
            shutil.rmtree(x) if x.is_dir() else x.unlink()
    for d in ("basic/profiles/Prueba", "basic/scenes", "plugin_config/obs-websocket", "plugin_config/tiktron"):
        (CFG / d).mkdir(parents=True)
    shutil.rmtree(REC, ignore_errors=True)
    REC.mkdir(parents=True)
    ini = ("[General]\nFirstRun=true\nLastVersion=553648131\nEnableAutoUpdates=false\nInfoIncrement=1000\n"
           "MacOSPermissionsDialogLastShown=1\nLanguage=es-ES\n"
           "[Basic]\nProfile=Prueba\nProfileDir=Prueba\nSceneCollection=Prueba\nSceneCollectionFile=Prueba\n"
           f"[OBSWebSocket]\nFirstLoad=false\nServerEnabled=true\nServerPort={PUERTO}\nAuthRequired=false\n")
    for f in ("global.ini", "user.ini"):
        (CFG / f).write_text(ini, encoding="utf-8")
    (CFG / "basic/profiles/Prueba/basic.ini").write_text(
        "[General]\nName=Prueba\n[Output]\nMode=Simple\n[SimpleOutput]\n"
        f"FilePath={REC.as_posix()}\nRecFormat2=mkv\nRecQuality=Small\nRecEncoder=x264\nRecRB=true\nRecRBTime=12\n"
        "[Video]\nBaseCX=1920\nBaseCY=1080\nOutputCX=1280\nOutputCY=720\nFPSType=0\nFPSCommon=30\n"
        "[Audio]\nSampleRate=48000\nChannelSetup=Stereo\n", encoding="utf-8")
    (CFG / "plugin_config/obs-websocket/config.json").write_text(json.dumps(
        {"first_load": False, "server_enabled": True, "server_port": PUERTO, "auth_required": False,
         "alerts_enabled": False}))

    def fuente(n, i, s, k):
        return {"name": n, "id": i, "versioned_id": i, "uuid": f"{k}" * 8 + f"-{str(k) * 4}" * 3 + "-" + f"{k}" * 12,
                "settings": s, "enabled": True, "muted": False, "volume": 1.0, "mixers": 255}

    def item(n, i, x, y, e=1.0):
        return {"name": n, "source_uuid": "", "visible": True, "locked": False, "rot": 0.0, "pos": {"x": x, "y": y},
                "scale": {"x": e, "y": e}, "align": 5, "bounds_type": 0, "bounds_align": 0, "bounds": {"x": 0, "y": 0},
                "crop_left": 0, "crop_top": 0, "crop_right": 0, "crop_bottom": 0, "id": i}
    juego = fuente("Juego", "ffmpeg_source", {"local_file": str(CLIP), "looping": True, "restart_on_activate": True}, 1)
    cam = fuente("Cám", "color_source_v3", {"color": 4278190335, "width": 960, "height": 540}, 2)
    esc = fuente("Escena", "scene", {"id_counter": 2, "custom_size": False,
                                     "items": [item("Juego", 1, 0, 0), item("Cám", 2, 1400, 760, 0.5)]}, 3)
    (CFG / "basic/scenes/Prueba.json").write_text(json.dumps(
        {"name": "Prueba", "current_scene": "Escena", "current_program_scene": "Escena",
         "scene_order": [{"name": "Escena"}], "sources": [juego, cam, esc], "groups": [], "transitions": [],
         "current_transition": "Fade", "transition_duration": 300}), encoding="utf-8")


def ajustes(**k):
    (CFG / "plugin_config/tiktron/ajustes.json").write_text(json.dumps(k), encoding="utf-8")


def registro():
    logs = sorted((CFG / "logs").glob("*.txt"), key=lambda p: p.stat().st_mtime)
    return logs[-1].read_text(encoding="utf-8", errors="replace") if logs else ""


def abrir(**entorno):
    shutil.rmtree(CFG / "logs", ignore_errors=True)
    shutil.rmtree(CFG / ".sentinel", ignore_errors=True)
    env = dict(os.environ, **entorno)
    return subprocess.Popen([str(OBS), "--disable-updater", "--disable-shutdown-check", "--multi",
                             "--startreplaybuffer"], cwd=OBS.parent, env=env,
                            stdout=open(SAL / "obs-salida.txt", "ab"), stderr=subprocess.STDOUT)


def estados():
    """estado de cada clip de la lista guardada (2 = listo, 5 = sin convertir)"""
    try:
        return [c.get("estado", 0) for c in
                json.loads((CFG / "plugin_config/tiktron/clips.json").read_text(encoding="utf-8"))["clips"]]
    except (OSError, KeyError, ValueError):
        return []


def trabajadores():
    if WIN:
        o = subprocess.run(["tasklist", "/FI", "IMAGENAME eq tiktron-render.exe"], capture_output=True, text=True).stdout
        return "tiktron-render" in o
    return subprocess.run(["pgrep", "-x", "tiktron-render"], capture_output=True).returncode == 0


def sin_trabajadores(limite=8):
    """OBS en Mac puede salir sin descargar los plugins: el trabajador lo nota y se quita solo"""
    for _ in range(limite * 4):
        if not trabajadores():
            return True
        time.sleep(0.25)
    return False


def captura(nombre):
    destino = str(SAL / f"{nombre}.png")
    try:
        if WIN:
            subprocess.run(["powershell", "-NoProfile", "-Command",
                            "Add-Type -AssemblyName System.Windows.Forms,System.Drawing;"
                            "$b=[Windows.Forms.SystemInformation]::VirtualScreen;"
                            "$i=New-Object Drawing.Bitmap $b.Width,$b.Height;"
                            "$g=[Drawing.Graphics]::FromImage($i);$g.CopyFromScreen(0,0,0,0,$i.Size);"
                            f"$i.Save('{destino}')"], timeout=60)
        elif MAC:
            subprocess.run(["screencapture", "-x", destino], timeout=60)
            # las ventanas de una en una: macOS tapa el centro con sus permisos
            import Quartz
            for i, w in enumerate(Quartz.CGWindowListCopyWindowInfo(
                    Quartz.kCGWindowListOptionOnScreenOnly, Quartz.kCGNullWindowID)):
                b = w["kCGWindowBounds"]
                if "OBS" in w.get("kCGWindowOwnerName", "") and b["Height"] > 100:
                    nota(f"      {nombre}: ventana {i} «{w.get('kCGWindowName', '')}» {b['Width']:.0f}x{b['Height']:.0f}")
                    subprocess.run(["screencapture", "-x", f"-l{w['kCGWindowNumber']}",
                                    str(SAL / f"{nombre}-v{i}.png")], timeout=60)
        else:
            subprocess.run(["import", "-window", "root", destino], timeout=60)
    except Exception as e:
        nota(f"      sin captura {nombre}: {e}")


def cerrar(p, nombre, limite=60):
    t0 = time.time()
    while p.poll() is None and time.time() - t0 < limite:
        if WIN:
            subprocess.run(["taskkill", "/PID", str(p.pid)], capture_output=True)
        else:
            p.send_signal(signal.SIGINT)
        try:
            p.wait(8)
        except subprocess.TimeoutExpired:
            pass
    s = time.time() - t0
    bien = p.poll() is not None
    if not bien:
        captura(f"{nombre}-no-cierra")
        p.kill()
        p.wait()
    comprobar(bien and p.returncode == 0, f"{nombre}: OBS se cierra bien (codigo {p.returncode}, {s:.0f} s)")
    comprobar(sin_trabajadores(), f"{nombre}: no queda tiktron-render en marcha")
    r = registro()
    (SAL / f"registro-{nombre}.txt").write_text(r, encoding="utf-8")
    caidas = [c for c in (CFG / "crashes").glob("*")] if (CFG / "crashes").exists() else []
    for c in caidas:
        shutil.copy(c, SAL)
    comprobar(not caidas, f"{nombre}: sin informes de cuelgue de OBS")


async def conectar(p):
    for _ in range(120):
        if p.poll() is not None:
            break
        try:
            ws = await websockets.connect(f"ws://127.0.0.1:{PUERTO}", max_size=None)
            await ws.recv()
            await ws.send(json.dumps({"op": 1, "d": {"rpcVersion": 1, "eventSubscriptions": 0}}))
            await ws.recv()
            return ws
        except OSError:
            await asyncio.sleep(1)
    return None


async def pedir(ws, tipo):
    rid = str(time.time())
    await ws.send(json.dumps({"op": 6, "d": {"requestType": tipo, "requestId": rid, "requestData": {}}}))
    while True:
        m = json.loads(await asyncio.wait_for(ws.recv(), 30))
        if m["op"] == 7 and m["d"]["requestId"] == rid:
            return m["d"]


async def parar_buffer(ws):
    """OBS lo arranca solo un poco despues: esperar a que este en marcha para pararlo
    (si no, al cerrar OBS pregunta «sigue activo» y se queda esperando)"""
    for _ in range(40):
        if ((await pedir(ws, "GetReplayBufferStatus")).get("responseData") or {}).get("outputActive"):
            break
        await asyncio.sleep(0.5)
    await pedir(ws, "StopReplayBuffer")
    await asyncio.sleep(2)


async def guardar_clip(ws):
    """espera a tener buffer, guarda y devuelve la ruta del clip"""
    for _ in range(30):
        if ((await pedir(ws, "GetReplayBufferStatus")).get("responseData") or {}).get("outputActive"):
            break
        await pedir(ws, "StartReplayBuffer")
        await asyncio.sleep(2)
    await asyncio.sleep(14)
    antes = set(REC.glob("*.mkv"))
    await pedir(ws, "SaveReplayBuffer")
    for _ in range(300):
        nuevos = set(REC.glob("*.mkv")) - antes
        if nuevos:
            return nuevos.pop()
        await asyncio.sleep(0.1)
    return None


async def esperar(texto, limite):
    t0 = time.time()
    while time.time() - t0 < limite:
        r = registro()
        if texto in r:
            return True
        if "[TikTron] ERROR" in r or "no se puede lanzar" in r:
            return False
        await asyncio.sleep(1)
    return False


def comprobar_video(patron, nombre, voz=True):
    v = sorted((REC / "TikTron").glob(patron))
    if not comprobar(bool(v), f"{nombre}: esta el video vertical en la carpeta con tildes"):
        return
    v = v[-1]
    comprobar(v.stat().st_size > 200000, f"{nombre}: {v.name} ({v.stat().st_size // 1024} KB)")
    srt = v.with_suffix(".srt")
    texto = srt.read_text(encoding="utf-8") if srt.exists() else ""
    comprobar("-->" in texto, f"{nombre}: subtitulos .srt con texto")
    lineas = [l for l in texto.splitlines() if l and "-->" not in l and not l.isdigit()]
    nota("      " + " / ".join(lineas))
    comprobar(all(len(l.split()) <= 5 for l in lineas), f"{nombre}: 5 palabras como mucho")
    shutil.copy(v, SAL / f"{nombre}.mp4")


async def control():
    """OBS sin TikTron y con un cliente de obs-websocket que no responde al
    cierre: para saber si un cierre lento es cosa nuestra o de OBS"""
    configurar()
    p = abrir()
    ws = await conectar(p)
    await asyncio.sleep(5)
    comprobar("[TikTron]" not in registro(), "control: OBS sin TikTron")
    if ws:
        await pedir(ws, "StopReplayBuffer")
    await asyncio.sleep(2)
    cerrar(p, "control", 40)


async def principal():
    configurar()
    # 1) primera vez: ajustes de serie + camara elegida; con la guia abierta
    ajustes(camara="Cám", idioma="es", marca="CANAL DE JOSÉ")
    p = abrir()
    ws = await conectar(p)
    if not comprobar(ws is not None, "1: OBS arranca"):
        cerrar(p, "1-guia")
        return
    r = registro()
    nota("      " + next((l for l in r.splitlines() if "OBS 3" in l), "version de OBS desconocida"))
    comprobar("[TikTron] by DarthPoti" in r, "1: OBS carga TikTron")
    comprobar("no se pudo cargar la parte Qt" not in r and "el panel necesita" not in r, "1: ventanas (Qt) cargadas")
    await asyncio.sleep(5)
    captura("captura-1-guia")
    clip = await guardar_clip(ws)
    comprobar(clip is not None, "1: OBS guarda el clip")
    comprobar(await esperar("vertical listo", LIMITE), "1: TikTron hace solo el vertical")
    await pedir(ws, "StopReplayBuffer")
    await asyncio.sleep(2)
    await ws.close()
    cerrar(p, "1-guia")
    comprobar_video("*_vertical.mp4", "1-camara")

    # 2) panel abierto, fondo desenfocado, y el clip cambia de nombre (como hace Clipatron)
    ajustes(modo="desenfoque", estilo="bloque", tono="azul", idioma="es")
    p = abrir(TIKTRON_ABRIR_PANEL="1")
    ws = await conectar(p)
    comprobar(ws is not None, "2: OBS arranca otra vez")
    if ws:
        clip = await guardar_clip(ws)
        if clip:
            await asyncio.sleep(1.5)
            nuevo = clip.with_name("Clipatron 01 - palabra.mkv")
            try:
                clip.rename(nuevo)
            except OSError as e:
                nota(f"      no se pudo renombrar: {e}")
        await asyncio.sleep(6)
        captura("captura-2-panel")
        comprobar(await esperar("vertical listo", LIMITE), "2: convierte aunque el clip cambie de nombre")
        captura("captura-2-panel-listo")
        await pedir(ws, "StopReplayBuffer")
        await asyncio.sleep(2)
        await ws.close()
    cerrar(p, "2-panel")
    comprobar_video("Clipatron*_vertical.mp4", "2-desenfoque")

    # 3) la lista sigue ahi al volver a abrir OBS y se puede editar el clip
    p = abrir(TIKTRON_ABRIR_PANEL="2")
    ws = await conectar(p)
    comprobar(ws is not None, "3: OBS arranca otra vez")
    if ws:
        await asyncio.sleep(9)
        captura("captura-3-editar")
        await pedir(ws, "StopReplayBuffer")
        await asyncio.sleep(2)
        await ws.close()
    comprobar(estados()[-1:] == [2], "3: el clip de antes sigue en la lista como listo")
    cerrar(p, "3-lista")

    # 4) texto propio, camara abajo y subtitulo corregido, sin volver a transcribir
    cambios = SAL / "cambios.txt"
    cambios.write_text("modo\tcamara\ncam_pos\tabajo\ncam_alto\t45\ntexto\t¡Mi \"primera\" victoria del año!\n"
                       "texto_pos\tarriba\nsub\t0\testo está corregido\n", encoding="utf-8", newline="\n")
    antes = set((REC / "TikTron").glob("*.mp4"))
    p = abrir(TIKTRON_ABRIR_PANEL="1", TIKTRON_PRUEBA_EDITAR=str(cambios))
    ws = await conectar(p)
    comprobar(ws is not None, "4: OBS arranca otra vez")
    if ws:
        await parar_buffer(ws)
        comprobar(await esperar("vertical listo", LIMITE), "4: convierte el clip editado")
        comprobar("transcripcion=0.0" in registro(), "4: sin volver a transcribir")
        await ws.close()
    cerrar(p, "4-editado")
    nuevos = set((REC / "TikTron").glob("*.mp4")) - antes
    comprobar(len(nuevos) == 1 and all(a.exists() for a in antes), "4: crea otro video y no toca el de antes")
    for v in nuevos:
        comprobar_video(v.name, "4-editado")
        comprobar("ESTO ESTÁ CORREGIDO" in v.with_suffix(".srt").read_text(encoding="utf-8"),
                  "4: el subtitulo sale corregido")

    # 5) cerrar OBS a mitad de una conversion
    ajustes(modo="centro", idioma="es")
    p = abrir(TIKTRON_ABRIR_PANEL="0")
    ws = await conectar(p)
    comprobar(ws is not None, "5: OBS arranca otra vez")
    if ws:
        await asyncio.sleep(3)
        captura("captura-5-ajustes")
        await guardar_clip(ws)
        await pedir(ws, "StopReplayBuffer")
        for _ in range(60):
            if trabajadores():
                break
            await asyncio.sleep(0.25)
        comprobar(trabajadores(), "5: conversion en marcha al cerrar")
        await ws.close()
    cerrar(p, "5-cierre")
    comprobar(estados()[-1:] == [5], "5: el clip a medias queda apuntado para otro dia")
    n = len(list((REC / "TikTron").glob("*.mp4")))
    comprobar(n == 3, f"5: no queda ningun video a medias ({n} videos)")

    # 6) OBS muere de golpe a mitad de una conversion: el trabajador se quita solo
    p = abrir()
    ws = await conectar(p)
    comprobar(ws is not None, "6: OBS arranca otra vez")
    if ws:
        await guardar_clip(ws)
        for _ in range(60):
            if trabajadores():
                break
            await asyncio.sleep(0.25)
        await asyncio.sleep(1)
        comprobar(trabajadores(), "6: conversion en marcha")
        p.kill()
        p.wait()
        comprobar(sin_trabajadores(), "6: si OBS muere de golpe, el trabajador se quita solo")
        n = len(list((REC / "TikTron").glob("*.mp4")))
        comprobar(n == 3, f"6: no queda ningun video a medias ({n} videos)")


a = argparse.ArgumentParser()
for o in ("obs", "config", "clip", "salida"):
    a.add_argument("--" + o, required=True)
a.add_argument("--limite", type=int, default=420)
a.add_argument("--control", action="store_true", help="solo OBS, sin TikTron instalado")
a = a.parse_args()
OBS, CFG, CLIP, SAL = (Path(x).resolve() for x in (a.obs, a.config, a.clip, a.salida))
LIMITE = a.limite
SAL.mkdir(parents=True, exist_ok=True)
REC = Path.home() / "Vídeos de José ñ"
try:
    asyncio.run(control() if a.control else principal())
finally:
    if WIN:
        subprocess.run(["taskkill", "/F", "/IM", "obs64.exe"], capture_output=True)
nota(f"\nFallos: {len(fallos)}")
for f in fallos:
    nota("  - " + f)
sys.exit(1 if fallos else 0)
