/* TikTron by DarthPoti - ajustes del usuario
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Se guardan en la carpeta de configuracion de OBS
 * (plugin_config/tiktron/ajustes.json). */
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/config-file.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <util/threading.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "ajustes.h"

static tk_ajustes aj;
static pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;

static void por_defecto(tk_ajustes *a)
{
	memset(a, 0, sizeof(*a));
	a->automatico = true;
	a->esperar_fin = false;
	strcpy(a->modo, "camara");
	a->aitum_pedir = true;
	a->subtitulos = true;
	a->palabras = 5;
	strcpy(a->estilo, "tactico");
	strcpy(a->tono, "rojo");
	const char *loc = obs_get_locale();
	strcpy(a->idioma, loc && strncmp(loc, "es", 2) == 0 ? "es" : "en");
	a->fps = 0;
	strcpy(a->texto_pos, "arriba");
	strcpy(a->texto_estilo, "franja");
	strcpy(a->cam_pos, "arriba");
	a->cam_alto = 35;
}

static void copiar(char *dst, size_t cap, const char *src)
{
	size_t n = src ? strlen(src) : 0;
	if (n >= cap) {
		n = cap - 1;
		while (n && ((unsigned char)src[n] & 0xC0) == 0x80)
			n--; /* no partir una letra con tilde */
	}
	if (n)
		memcpy(dst, src, n);
	dst[n] = 0;
}

static bool estilo_valido(const char *e)
{
	return e && (!strcmp(e, "tactico") || !strcmp(e, "bloque") || !strcmp(e, "neon") || !strcmp(e, "franja") ||
		     !strcmp(e, "progreso"));
}

static bool modo_valido(const char *m)
{
	return m && (!strcmp(m, "camara") || !strcmp(m, "centro") || !strcmp(m, "desenfoque") || !strcmp(m, "aitum"));
}

static bool pos_valida(const char *p)
{
	return p && (!strcmp(p, "arriba") || !strcmp(p, "centro") || !strcmp(p, "abajo"));
}

void tk_ajustes_cargar(void)
{
	tk_ajustes a;
	por_defecto(&a);
	char *ruta = obs_module_config_path("ajustes.json");
	obs_data_t *d = ruta ? obs_data_create_from_json_file(ruta) : NULL;
	bfree(ruta);
	if (d) {
		if (obs_data_has_user_value(d, "automatico"))
			a.automatico = obs_data_get_bool(d, "automatico");
		if (obs_data_has_user_value(d, "esperar_fin"))
			a.esperar_fin = obs_data_get_bool(d, "esperar_fin");
		if (modo_valido(obs_data_get_string(d, "modo")))
			copiar(a.modo, sizeof(a.modo), obs_data_get_string(d, "modo"));
		copiar(a.camara, sizeof(a.camara), obs_data_get_string(d, "camara"));
		if (obs_data_has_user_value(d, "aitum_pedir"))
			a.aitum_pedir = obs_data_get_bool(d, "aitum_pedir");
		if (obs_data_has_user_value(d, "subtitulos"))
			a.subtitulos = obs_data_get_bool(d, "subtitulos");
		int p = (int)obs_data_get_int(d, "palabras");
		if (p >= 1 && p <= 5)
			a.palabras = p;
		const char *es = obs_data_get_string(d, "estilo");
		if (estilo_valido(es))
			copiar(a.estilo, sizeof(a.estilo), es);
		const char *to = obs_data_get_string(d, "tono");
		if (to && (!strcmp(to, "rojo") || !strcmp(to, "azul")))
			copiar(a.tono, sizeof(a.tono), to);
		const char *i = obs_data_get_string(d, "idioma");
		if (i && (!strcmp(i, "es") || !strcmp(i, "en")))
			copiar(a.idioma, sizeof(a.idioma), i);
		int f = (int)obs_data_get_int(d, "fps");
		a.fps = f == 30 ? 30 : 0;
		copiar(a.carpeta, sizeof(a.carpeta), obs_data_get_string(d, "carpeta"));
		copiar(a.marca, sizeof(a.marca), obs_data_get_string(d, "marca"));
		static const char *const nuevas[] = {"texto", "texto_pos", "texto_estilo", "texto_seg", "cam_pos", "cam_alto"};
		for (size_t k = 0; k < sizeof(nuevas) / sizeof(*nuevas); k++)
			if (obs_data_has_user_value(d, nuevas[k]))
				tk_ajustes_poner_en(&a, nuevas[k], obs_data_get_string(d, nuevas[k]));
		a.version_guia = (int)obs_data_get_int(d, "version_guia");
		obs_data_release(d);
	}
	pthread_mutex_lock(&mtx);
	aj = a;
	pthread_mutex_unlock(&mtx);
}

void tk_ajustes_guardar(void)
{
	tk_ajustes a;
	tk_ajustes_copia(&a);
	obs_data_t *d = obs_data_create();
	obs_data_set_bool(d, "automatico", a.automatico);
	obs_data_set_bool(d, "esperar_fin", a.esperar_fin);
	obs_data_set_string(d, "modo", a.modo);
	obs_data_set_string(d, "camara", a.camara);
	obs_data_set_bool(d, "aitum_pedir", a.aitum_pedir);
	obs_data_set_bool(d, "subtitulos", a.subtitulos);
	obs_data_set_int(d, "palabras", a.palabras);
	obs_data_set_string(d, "estilo", a.estilo);
	obs_data_set_string(d, "tono", a.tono);
	obs_data_set_string(d, "idioma", a.idioma);
	obs_data_set_int(d, "fps", a.fps);
	obs_data_set_string(d, "carpeta", a.carpeta);
	obs_data_set_string(d, "marca", a.marca);
	char num[16];
	obs_data_set_string(d, "texto", a.texto);
	obs_data_set_string(d, "texto_pos", a.texto_pos);
	obs_data_set_string(d, "texto_estilo", a.texto_estilo);
	snprintf(num, sizeof(num), "%d", a.texto_seg);
	obs_data_set_string(d, "texto_seg", num);
	obs_data_set_string(d, "cam_pos", a.cam_pos);
	snprintf(num, sizeof(num), "%d", a.cam_alto);
	obs_data_set_string(d, "cam_alto", num);
	obs_data_set_int(d, "version_guia", a.version_guia);
	char *dir = obs_module_config_path("");
	if (dir) {
		os_mkdirs(dir);
		bfree(dir);
	}
	char *ruta = obs_module_config_path("ajustes.json");
	if (ruta)
		obs_data_save_json_safe(d, ruta, "tmp", "bak");
	bfree(ruta);
	obs_data_release(d);
}

void tk_ajustes_copia(tk_ajustes *out)
{
	pthread_mutex_lock(&mtx);
	*out = aj;
	pthread_mutex_unlock(&mtx);
}

static bool si(const char *v)
{
	return v && (!strcmp(v, "1") || !strcmp(v, "true"));
}

bool tk_ajustes_poner_en(tk_ajustes *a, const char *clave, const char *v)
{
	bool ok = true;
	if (!clave || !v)
		return false;
	if (!strcmp(clave, "automatico"))
		a->automatico = si(v);
	else if (!strcmp(clave, "esperar_fin"))
		a->esperar_fin = si(v);
	else if (!strcmp(clave, "modo") && modo_valido(v))
		copiar(a->modo, sizeof(a->modo), v);
	else if (!strcmp(clave, "camara"))
		copiar(a->camara, sizeof(a->camara), v);
	else if (!strcmp(clave, "aitum_pedir"))
		a->aitum_pedir = si(v);
	else if (!strcmp(clave, "subtitulos"))
		a->subtitulos = si(v);
	else if (!strcmp(clave, "palabras") && atoi(v) >= 1 && atoi(v) <= 5)
		a->palabras = atoi(v);
	else if (!strcmp(clave, "estilo") && estilo_valido(v))
		copiar(a->estilo, sizeof(a->estilo), v);
	else if (!strcmp(clave, "tono") && (!strcmp(v, "rojo") || !strcmp(v, "azul")))
		copiar(a->tono, sizeof(a->tono), v);
	else if (!strcmp(clave, "idioma") && (!strcmp(v, "es") || !strcmp(v, "en")))
		copiar(a->idioma, sizeof(a->idioma), v);
	else if (!strcmp(clave, "fps"))
		a->fps = atoi(v) == 30 ? 30 : 0;
	else if (!strcmp(clave, "carpeta"))
		copiar(a->carpeta, sizeof(a->carpeta), v);
	else if (!strcmp(clave, "marca"))
		copiar(a->marca, sizeof(a->marca), v);
	else if (!strcmp(clave, "texto"))
		copiar(a->texto, sizeof(a->texto), v);
	else if (!strcmp(clave, "texto_pos") && pos_valida(v))
		copiar(a->texto_pos, sizeof(a->texto_pos), v);
	else if (!strcmp(clave, "texto_estilo") && estilo_valido(v))
		copiar(a->texto_estilo, sizeof(a->texto_estilo), v);
	else if (!strcmp(clave, "texto_seg") && atoi(v) >= 0 && atoi(v) <= 180)
		a->texto_seg = atoi(v);
	else if (!strcmp(clave, "cam_pos") && (!strcmp(v, "arriba") || !strcmp(v, "abajo")))
		copiar(a->cam_pos, sizeof(a->cam_pos), v);
	else if (!strcmp(clave, "cam_alto") && atoi(v) >= 15 && atoi(v) <= 60)
		a->cam_alto = atoi(v);
	else
		ok = false;
	return ok;
}

bool tk_ajustes_poner(const char *clave, const char *v)
{
	pthread_mutex_lock(&mtx);
	bool ok = tk_ajustes_poner_en(&aj, clave, v);
	pthread_mutex_unlock(&mtx);
	if (ok)
		tk_ajustes_guardar();
	return ok;
}

char *tk_ajustes_valor_de(const tk_ajustes *a, const char *clave)
{
	struct dstr s = {0};
	if (!strcmp(clave, "automatico"))
		dstr_copy(&s, a->automatico ? "1" : "0");
	else if (!strcmp(clave, "esperar_fin"))
		dstr_copy(&s, a->esperar_fin ? "1" : "0");
	else if (!strcmp(clave, "modo"))
		dstr_copy(&s, a->modo);
	else if (!strcmp(clave, "camara"))
		dstr_copy(&s, a->camara);
	else if (!strcmp(clave, "aitum_pedir"))
		dstr_copy(&s, a->aitum_pedir ? "1" : "0");
	else if (!strcmp(clave, "subtitulos"))
		dstr_copy(&s, a->subtitulos ? "1" : "0");
	else if (!strcmp(clave, "palabras"))
		dstr_printf(&s, "%d", a->palabras);
	else if (!strcmp(clave, "estilo"))
		dstr_copy(&s, a->estilo);
	else if (!strcmp(clave, "tono"))
		dstr_copy(&s, a->tono);
	else if (!strcmp(clave, "idioma"))
		dstr_copy(&s, a->idioma);
	else if (!strcmp(clave, "fps"))
		dstr_printf(&s, "%d", a->fps);
	else if (!strcmp(clave, "carpeta"))
		dstr_copy(&s, a->carpeta);
	else if (!strcmp(clave, "marca"))
		dstr_copy(&s, a->marca);
	else if (!strcmp(clave, "texto"))
		dstr_copy(&s, a->texto);
	else if (!strcmp(clave, "texto_pos"))
		dstr_copy(&s, a->texto_pos);
	else if (!strcmp(clave, "texto_estilo"))
		dstr_copy(&s, a->texto_estilo);
	else if (!strcmp(clave, "texto_seg"))
		dstr_printf(&s, "%d", a->texto_seg);
	else if (!strcmp(clave, "cam_pos"))
		dstr_copy(&s, a->cam_pos);
	else if (!strcmp(clave, "cam_alto"))
		dstr_printf(&s, "%d", a->cam_alto);
	return s.array ? s.array : bstrdup("");
}

char *tk_ajustes_valor(const char *clave)
{
	tk_ajustes a;
	tk_ajustes_copia(&a);
	return tk_ajustes_valor_de(&a, clave);
}

static bool modo_avanzado(config_t *c)
{
	const char *m = config_get_string(c, "Output", "Mode");
	return m && astrcmpi(m, "Advanced") == 0;
}

char *tk_ajustes_carpeta_salida(void)
{
	tk_ajustes a;
	tk_ajustes_copia(&a);
	if (a.carpeta[0])
		return bstrdup(a.carpeta);
	/* por defecto: <carpeta de grabaciones>/TikTron */
	struct dstr d = {0};
	config_t *c = obs_frontend_get_profile_config();
	const char *rec = NULL;
	if (c) {
		if (modo_avanzado(c)) {
			const char *tipo = config_get_string(c, "AdvOut", "RecType");
			rec = (tipo && !strcmp(tipo, "FFmpeg")) ? config_get_string(c, "AdvOut", "FFFilePath")
								  : config_get_string(c, "AdvOut", "RecFilePath");
		} else {
			rec = config_get_string(c, "SimpleOutput", "FilePath");
		}
	}
	if (rec && *rec)
		dstr_printf(&d, "%s/TikTron", rec);
	else {
		char *cfg = obs_module_config_path("clips");
		dstr_copy(&d, cfg ? cfg : "TikTron");
		bfree(cfg);
	}
	return d.array;
}
