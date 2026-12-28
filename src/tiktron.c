/* TikTron by DarthPoti - union con OBS: clips guardados, panel y menu
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <util/threading.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "tiktron.h"
#include "ajustes.h"
#include "aitum.h"
#include "cola.h"
#include "escena.h"
#include "qtbridge.h"
#include "version.h"

#define T_(k) obs_module_text(k)

/* ---------- modo Aitum: vigilar el Backtrack de Aitum ---------- */
static pthread_t hilo_aitum;
static volatile bool aitum_vivo = false, aitum_salir = false;
static os_event_t *aitum_evento = NULL;
static char ultimo_aitum[1024];
static volatile long esperando_aitum = 0; /* hemos pedido un clip vertical */

static void *vigilar_aitum(void *p)
{
	(void)p;
	os_set_thread_name("tiktron-aitum");
	bool primero = true;
	while (!aitum_salir) {
		tk_ajustes a;
		tk_ajustes_copia(&a);
		if (!strcmp(a.modo, "aitum") && tk_aitum_instalado()) {
			char ruta[1024];
			if (tk_aitum_ultimo_clip(ruta, sizeof(ruta))) {
				/* el que ya estaba al arrancar no se convierte */
				if (primero) {
					snprintf(ultimo_aitum, sizeof(ultimo_aitum), "%s", ruta);
				} else if (strcmp(ruta, ultimo_aitum) != 0) {
					snprintf(ultimo_aitum, sizeof(ultimo_aitum), "%s", ruta);
					os_atomic_set_long(&esperando_aitum, 0);
					if (a.automatico)
						tk_cola_anadir(ruta, "aitum", NULL, 1500);
					else
						tk_cola_pendiente(ruta, "aitum", NULL);
				}
			}
			primero = false;
		}
		os_event_timedwait(aitum_evento, 1000);
	}
	return NULL;
}

static bool iniciado = false, aviso_puesto = false;
static void parar(bool quitar_aviso);

/* ---------- clip guardado ---------- */
static void clip_guardado(void)
{
	char *ruta = obs_frontend_get_last_replay();
	if (!ruta)
		return;
	tk_ajustes a;
	tk_ajustes_copia(&a);
	if (!strcmp(a.modo, "aitum")) {
		if (tk_aitum_instalado() && tk_aitum_backtrack_activo()) {
			/* el vertical lo recoge vigilar_aitum cuando Aitum lo guarda */
			if (a.aitum_pedir && tk_aitum_guardar(NULL))
				os_atomic_set_long(&esperando_aitum, 1);
			bfree(ruta);
			return;
		}
		blog(LOG_WARNING, "[TikTron] modo Aitum Vertical, pero Aitum no esta instalado o su Backtrack "
				  "esta apagado: se usa «camara arriba + juego»");
		strcpy(a.modo, "camara");
	}
	float cam[4];
	bool hay_cam = !strcmp(a.modo, "camara") && tk_escena_camara(a.camara, cam);
	if (!strcmp(a.modo, "camara") && !hay_cam)
		blog(LOG_INFO, "[TikTron] no se ve ninguna webcam en la escena: recuadro por defecto");
	if (a.automatico)
		tk_cola_anadir(ruta, a.modo, hay_cam ? cam : NULL, 2500);
	else
		tk_cola_pendiente(ruta, a.modo, hay_cam ? cam : NULL);
	bfree(ruta);
}

static void evento(enum obs_frontend_event ev, void *data)
{
	(void)data;
	switch (ev) {
	case OBS_FRONTEND_EVENT_REPLAY_BUFFER_SAVED:
		clip_guardado();
		break;
	case OBS_FRONTEND_EVENT_FINISHED_LOADING: {
		/* solo para las pruebas automaticas: abre el panel al arrancar */
		const char *p = getenv("TIKTRON_ABRIR_PANEL");
		if (p && *p)
			tk_abrir_panel(atoi(p));
		/* y edita el ultimo clip con los cambios de un archivo, como «Editar clip» */
		const char *e = getenv("TIKTRON_PRUEBA_EDITAR");
		char *cambios = e && *e ? os_quick_read_utf8_file(e) : NULL;
		if (cambios)
			tk_cola_editar(tk_cola_ultimo(), cambios);
		bfree(cambios);
		break;
	}
	case OBS_FRONTEND_EVENT_STREAMING_STARTED:
		tk_cola_directo(true);
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
		tk_cola_directo(false);
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		parar(false); /* sin quitar este aviso mientras OBS lo esta recorriendo */
		break;
	default:
		break;
	}
}

/* ---------- panel ---------- */
static int get_value(const char *key, char *buf, int cap, void *d)
{
	(void)d;
	char *v;
	int id = 0, pos = 0;
	if (sscanf(key, "clip:%d:%n", &id, &pos) == 1 && pos) {
		v = tk_cola_valor(id, key + pos);
	} else if (!strcmp(key, "carpeta_efectiva")) {
		v = tk_ajustes_carpeta_salida();
		os_mkdirs(v);
	} else
		v = tk_ajustes_valor(key);
	snprintf(buf, (size_t)cap, "%s", v ? v : "");
	bfree(v);
	return (int)strlen(buf);
}

static void set_value(const char *key, const char *value, void *d)
{
	(void)d;
	tk_ajustes_poner(key, value);
}

static int get_rows(char *buf, int cap, void *d)
{
	(void)d;
	return (int)tk_cola_filas(buf, (size_t)cap);
}

static void action(const char *a, const char *arg, void *d)
{
	(void)d;
	if (!strcmp(a, "convertir") && arg && *arg) {
		/* un video cualquiera, con la disposicion elegida (en modo Aitum se
		 * trata como ya vertical: solo subtitulos) */
		tk_cola_anadir(arg, NULL, NULL, 0);
	} else if (!strcmp(a, "rehacer") && arg) {
		tk_cola_rehacer(atoi(arg));
	} else if (!strcmp(a, "editar") && arg) {
		const char *cambios = strchr(arg, '\n');
		tk_cola_editar(atoi(arg), cambios ? cambios + 1 : "");
	} else if (!strcmp(a, "cancelar") && arg) {
		tk_cola_cancelar(atoi(arg));
	}
}

static struct dstr opt_modo, opt_camaras, opt_palabras, opt_idioma, opt_fps, opt_estilo, opt_tono, opt_pos, opt_seg, opt_cam_pos,
	opt_cam_alto, aitum_info, pie;

void tk_abrir_panel(int pestana)
{
	ct_panel_qt_show_fn fn = tk_qt_panel_fn();
	void *mw = obs_frontend_get_main_window();
	if (!fn || !mw) {
		blog(LOG_WARNING, "[TikTron] el panel necesita la parte Qt");
		return;
	}
	dstr_printf(&opt_modo, "camara|%s\ncentro|%s\ndesenfoque|%s\naitum|%s", T_("Modo.Camara"), T_("Modo.Centro"),
		    T_("Modo.Desenfoque"), T_("Modo.Aitum"));
	char *cams = tk_escena_lista_camaras();
	dstr_printf(&opt_camaras, "|%s", T_("Camara.Auto"));
	char *c = cams;
	while (c && *c) {
		char *fin = strchr(c, '\n');
		if (fin)
			*fin = 0;
		dstr_catf(&opt_camaras, "\n%s|%s", c, c);
		c = fin ? fin + 1 : NULL;
	}
	bfree(cams);
	dstr_printf(&opt_palabras, "1|1\n2|%s 2\n3|%s 3\n4|%s 4\n5|%s 5", T_("Palabras.Hasta"), T_("Palabras.Hasta"),
		    T_("Palabras.Hasta"), T_("Palabras.Hasta"));
	dstr_printf(&opt_idioma, "es|Español\nen|English");
	dstr_printf(&opt_estilo, "tactico|%s\nbloque|%s\nneon|%s\nfranja|%s\nprogreso|%s", T_("Estilo.Tactico"),
		    T_("Estilo.Bloque"), T_("Estilo.Neon"), T_("Estilo.Franja"), T_("Estilo.Progreso"));
	dstr_printf(&opt_tono, "rojo|%s\nazul|%s", T_("Tono.Rojo"), T_("Tono.Azul"));
	dstr_printf(&opt_pos, "arriba|%s\ncentro|%s\nabajo|%s", T_("Pos.Arriba"), T_("Pos.Centro"), T_("Pos.Abajo"));
	dstr_printf(&opt_seg, "0|%s\n3|%s 3 s\n5|%s 5 s\n10|%s 10 s", T_("TextoSeg.Todo"), T_("TextoSeg.Primeros"),
		    T_("TextoSeg.Primeros"), T_("TextoSeg.Primeros"));
	dstr_printf(&opt_cam_pos, "arriba|%s\nabajo|%s", T_("Pos.Arriba"), T_("Pos.Abajo"));
	dstr_printf(&opt_cam_alto, "25|%s\n35|%s\n45|%s", T_("CamAlto.Peq"), T_("CamAlto.Med"), T_("CamAlto.Gra"));
	dstr_printf(&opt_fps, "0|%s\n30|30 fps", T_("Fps.Clip"));
	if (tk_aitum_instalado())
		dstr_copy(&aitum_info, T_(tk_aitum_backtrack_activo() ? "Aitum.Activo" : "Aitum.Apagado"));
	else
		dstr_copy(&aitum_info, T_("Aitum.NoInstalado"));
	dstr_printf(&pie, "TikTron %s by DarthPoti · codepoti.com", TIKTRON_VERSION);

	static struct ct_panel_field campos[28];
	int n = 0;
	campos[n++] = (struct ct_panel_field){CT_F_GROUP, "", T_("Grupo.Cuando"), NULL, NULL};
	campos[n++] = (struct ct_panel_field){CT_F_CHECK, "automatico", T_("Automatico"), T_("Automatico.Ayuda"), NULL};
	campos[n++] = (struct ct_panel_field){CT_F_CHECK, "esperar_fin", T_("EsperarFin"), T_("EsperarFin.Ayuda"), NULL};
	campos[n++] = (struct ct_panel_field){CT_F_GROUP, "", T_("Grupo.Disposicion"), NULL, NULL};
	campos[n++] = (struct ct_panel_field){CT_F_COMBO, "modo", T_("Modo"), T_("Modo.Ayuda"), opt_modo.array};
	campos[n++] = (struct ct_panel_field){CT_F_COMBO, "camara", T_("Camara"), T_("Camara.Ayuda"), opt_camaras.array};
	campos[n++] = (struct ct_panel_field){CT_F_COMBO, "cam_pos", T_("CamPos"), T_("CamPos.Ayuda"), opt_cam_pos.array};
	campos[n++] = (struct ct_panel_field){CT_F_COMBO, "cam_alto", T_("CamAlto"), NULL, opt_cam_alto.array};
	campos[n++] = (struct ct_panel_field){CT_F_CHECK, "aitum_pedir", T_("AitumPedir"), aitum_info.array, NULL};
	campos[n++] = (struct ct_panel_field){CT_F_GROUP, "", T_("Grupo.Subtitulos"), NULL, NULL};
	campos[n++] = (struct ct_panel_field){CT_F_CHECK, "subtitulos", T_("Subtitulos"), T_("Subtitulos.Ayuda"), NULL};
	campos[n++] = (struct ct_panel_field){CT_F_COMBO, "palabras", T_("Palabras"), T_("Palabras.Ayuda"), opt_palabras.array};
	campos[n++] = (struct ct_panel_field){CT_F_COMBO, "idioma", T_("Idioma"), NULL, opt_idioma.array};
	campos[n++] = (struct ct_panel_field){CT_F_COMBO, "estilo", T_("Estilo"), T_("Estilo.Ayuda"), opt_estilo.array};
	campos[n++] = (struct ct_panel_field){CT_F_COMBO, "tono", T_("Tono"), T_("Tono.Ayuda"), opt_tono.array};
	campos[n++] = (struct ct_panel_field){CT_F_GROUP, "", T_("Grupo.Texto"), NULL, NULL};
	campos[n++] = (struct ct_panel_field){CT_F_TEXT, "texto", T_("TextoFijo"), T_("TextoFijo.Ayuda"), NULL};
	campos[n++] = (struct ct_panel_field){CT_F_COMBO, "texto_pos", T_("TextoPos"), NULL, opt_pos.array};
	campos[n++] = (struct ct_panel_field){CT_F_COMBO, "texto_estilo", T_("TextoEstilo"), NULL, opt_estilo.array};
	campos[n++] = (struct ct_panel_field){CT_F_COMBO, "texto_seg", T_("TextoSeg"), NULL, opt_seg.array};
	campos[n++] = (struct ct_panel_field){CT_F_GROUP, "", T_("Grupo.Salida"), NULL, NULL};
	campos[n++] = (struct ct_panel_field){CT_F_FOLDER, "carpeta", T_("Carpeta"), T_("Carpeta.Ayuda"), NULL};
	campos[n++] = (struct ct_panel_field){CT_F_COMBO, "fps", T_("Fps"), T_("Fps.Ayuda"), opt_fps.array};
	campos[n++] = (struct ct_panel_field){CT_F_TEXT, "marca", T_("Marca"), T_("Marca.Ayuda"), NULL};

	static struct ct_panel_field editar[12];
	int ne = 0;
	editar[ne++] = (struct ct_panel_field){CT_F_GROUP, "", T_("Grupo.TextoClip"), NULL, NULL};
	editar[ne++] = (struct ct_panel_field){CT_F_TEXT, "texto", T_("Texto"), T_("Texto.Ayuda"), NULL};
	editar[ne++] = (struct ct_panel_field){CT_F_COMBO, "texto_pos", T_("TextoPos"), NULL, opt_pos.array};
	editar[ne++] = (struct ct_panel_field){CT_F_COMBO, "texto_estilo", T_("TextoEstilo"), NULL, opt_estilo.array};
	editar[ne++] = (struct ct_panel_field){CT_F_COMBO, "texto_seg", T_("TextoSeg"), NULL, opt_seg.array};
	editar[ne++] = (struct ct_panel_field){CT_F_GROUP, "", T_("Grupo.Disposicion"), NULL, NULL};
	editar[ne++] = (struct ct_panel_field){CT_F_COMBO, "modo", T_("Modo"), NULL, opt_modo.array};
	editar[ne++] = (struct ct_panel_field){CT_F_COMBO, "cam_pos", T_("CamPos"), T_("CamPos.Ayuda"), opt_cam_pos.array};
	editar[ne++] = (struct ct_panel_field){CT_F_COMBO, "cam_alto", T_("CamAlto"), NULL, opt_cam_alto.array};

	struct ct_panel_desc d = {0};
	d.btn_edit = T_("Panel.Editar");
	d.edit_title = T_("Editar.Titulo");
	d.edit_save = T_("Editar.Guardar");
	d.edit_cancel = T_("Panel.Cancelar");
	d.edit_subs = T_("Grupo.Subtitulos");
	d.edit_subs_help = T_("Editar.SubsAyuda");
	d.edit_subs_empty = T_("Editar.SubsVacio");
	d.edit_fields = editar;
	d.nedit = ne;
	d.window_title = "TikTron by DarthPoti";
	d.footer = pie.array;
	d.tab_settings = T_("Panel.Ajustes");
	d.tab_clips = T_("Panel.Clips");
	d.col_state = T_("Panel.Estado");
	d.col_clip = T_("Panel.Clip");
	d.col_progress = T_("Panel.Progreso");
	d.btn_convert_file = T_("Panel.ConvertirArchivo");
	d.btn_open_folder = T_("Panel.AbrirCarpeta");
	d.btn_open_video = T_("Panel.AbrirVideo");
	d.btn_redo = T_("Panel.Rehacer");
	d.btn_cancel = T_("Panel.Cancelar");
	d.file_dialog_title = T_("Panel.ElegirVideo");
	d.file_filter = T_("Panel.FiltroVideo");
	d.empty = T_("Panel.Vacio");
	d.fields = campos;
	d.nfields = n;
	d.get_value = get_value;
	d.set_value = set_value;
	d.get_rows = get_rows;
	d.action = action;
	d.start_tab = pestana;
	fn(CT_GUIDE_ABI, mw, &d);
}

static void menu_panel(void *d)
{
	(void)d;
	tk_abrir_panel(0);
}

static void menu_clips(void *d)
{
	(void)d;
	tk_abrir_panel(1);
}

static void menu_ultimo(void *d)
{
	(void)d;
	char *ruta = obs_frontend_get_last_replay();
	if (ruta && *ruta) {
		tk_ajustes a;
		tk_ajustes_copia(&a);
		float cam[4];
		bool hay = tk_escena_camara(a.camara, cam);
		tk_cola_anadir(ruta, !strcmp(a.modo, "aitum") ? "camara" : NULL, hay ? cam : NULL, 0);
		tk_abrir_panel(1);
	}
	bfree(ruta);
}


void tk_init(void)
{
	tk_ajustes_cargar();
	tk_cola_iniciar();
	obs_frontend_add_event_callback(evento, NULL);
	aviso_puesto = true;
	tk_menu_add(T_("Menu.Sub.Panel"), T_("Menu.Panel"), -1, menu_panel, NULL);
	tk_menu_add(T_("Menu.Sub.Clips"), T_("Menu.Clips"), -1, menu_clips, NULL);
	tk_menu_add(T_("Menu.Sub.Ultimo"), T_("Menu.Ultimo"), -1, menu_ultimo, NULL);
	aitum_salir = false;
	if (os_event_init(&aitum_evento, OS_EVENT_TYPE_AUTO) == 0 &&
	    pthread_create(&hilo_aitum, NULL, vigilar_aitum, NULL) == 0)
		aitum_vivo = true;
	iniciado = true;
}

static void parar(bool quitar_aviso)
{
	if (quitar_aviso && aviso_puesto) {
		obs_frontend_remove_event_callback(evento, NULL);
		aviso_puesto = false;
	}
	if (!iniciado)
		return;
	iniciado = false;
	if (aitum_vivo) {
		aitum_salir = true;
		os_event_signal(aitum_evento);
		pthread_join(hilo_aitum, NULL);
		aitum_vivo = false;
		os_event_destroy(aitum_evento);
		aitum_evento = NULL;
	}
	tk_cola_parar();
	dstr_free(&opt_modo);
	dstr_free(&opt_camaras);
	dstr_free(&opt_palabras);
	dstr_free(&opt_idioma);
	dstr_free(&opt_fps);
	dstr_free(&opt_estilo);
	dstr_free(&opt_tono);
	dstr_free(&opt_pos);
	dstr_free(&opt_seg);
	dstr_free(&opt_cam_pos);
	dstr_free(&opt_cam_alto);
	dstr_free(&aitum_info);
	dstr_free(&pie);
}

void tk_shutdown(void)
{
	parar(true);
}
