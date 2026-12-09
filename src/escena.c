/* TikTron by DarthPoti - donde esta la webcam en la escena
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Al guardarse un clip, TikTron mira la escena que sale en directo y busca
 * la fuente de la webcam: asi sabe que trozo del clip va arriba en la
 * version vertical, sin IA y sin que nadie lo marque a mano. */
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <graphics/matrix4.h>
#include <graphics/vec3.h>
#include <string.h>
#include "escena.h"

static const char *ids_camara[] = {"dshow_input",          /* Windows */
				   "av_capture_input",     /* macOS */
				   "av_capture_input_v2",  /* macOS */
				   "macos-avcapture",      /* macOS 30+ */
				   "macos-avcapture-fast", /* macOS 30+ */
				   "v4l2_input",           /* Linux */
				   NULL};

struct busqueda {
	const char *nombre; /* fuente elegida por el usuario (o NULL = automatico) */
	struct matrix4 padre;
	float mejor[4];  /* x0 y0 x1 y1 en pixeles del lienzo */
	float area;
	int profundidad;
};

static bool es_camara(obs_source_t *s, const char *nombre)
{
	if (nombre && *nombre)
		return strcmp(obs_source_get_name(s), nombre) == 0;
	const char *id = obs_source_get_unversioned_id(s);
	for (int i = 0; id && ids_camara[i]; i++)
		if (strcmp(id, ids_camara[i]) == 0)
			return true;
	return false;
}

static void caja(const struct matrix4 *m, float out[4])
{
	struct vec3 esq[4], t;
	vec3_set(&esq[0], 0, 0, 0);
	vec3_set(&esq[1], 1, 0, 0);
	vec3_set(&esq[2], 0, 1, 0);
	vec3_set(&esq[3], 1, 1, 0);
	out[0] = out[1] = 1e9f;
	out[2] = out[3] = -1e9f;
	for (int i = 0; i < 4; i++) {
		vec3_transform(&t, &esq[i], m);
		if (t.x < out[0])
			out[0] = t.x;
		if (t.y < out[1])
			out[1] = t.y;
		if (t.x > out[2])
			out[2] = t.x;
		if (t.y > out[3])
			out[3] = t.y;
	}
}

static bool recorrer(obs_scene_t *scene, obs_sceneitem_t *item, void *param);

static void recorrer_escena(obs_scene_t *scene, struct busqueda *b, const struct matrix4 *padre)
{
	struct busqueda sub = *b;
	sub.padre = *padre;
	sub.profundidad++;
	obs_scene_enum_items(scene, recorrer, &sub);
	if (sub.area > b->area) {
		memcpy(b->mejor, sub.mejor, sizeof(b->mejor));
		b->area = sub.area;
	}
}

static bool recorrer(obs_scene_t *scene, obs_sceneitem_t *item, void *param)
{
	(void)scene;
	struct busqueda *b = param;
	if (!obs_sceneitem_visible(item) || b->profundidad > 6)
		return true;
	obs_source_t *src = obs_sceneitem_get_source(item);
	struct matrix4 m;
	if (obs_sceneitem_is_group(item)) {
		/* hijos del grupo: su caja * transformacion del grupo */
		obs_sceneitem_get_draw_transform(item, &m);
		struct matrix4 total;
		matrix4_mul(&total, &m, &b->padre);
		obs_scene_t *g = obs_sceneitem_group_get_scene(item);
		if (g)
			recorrer_escena(g, b, &total);
		return true;
	}
	if (es_camara(src, b->nombre)) {
		obs_sceneitem_get_box_transform(item, &m);
		struct matrix4 total;
		matrix4_mul(&total, &m, &b->padre);
		float c[4];
		caja(&total, c);
		float area = (c[2] - c[0]) * (c[3] - c[1]);
		if (area > b->area) {
			memcpy(b->mejor, c, sizeof(c));
			b->area = area;
		}
		return true;
	}
	/* escena dentro de escena */
	obs_scene_t *anidada = obs_scene_from_source(src);
	if (anidada) {
		obs_sceneitem_get_draw_transform(item, &m);
		struct matrix4 total;
		matrix4_mul(&total, &m, &b->padre);
		recorrer_escena(anidada, b, &total);
	}
	return true;
}

bool tk_escena_camara(const char *nombre_fuente, float rel[4])
{
	struct obs_video_info ovi;
	if (!obs_get_video_info(&ovi) || !ovi.base_width || !ovi.base_height)
		return false;
	obs_source_t *actual = obs_frontend_get_current_scene();
	if (!actual)
		return false;
	struct busqueda b = {0};
	b.nombre = nombre_fuente;
	matrix4_identity(&b.padre);
	obs_scene_t *scene = obs_scene_from_source(actual);
	if (scene)
		obs_scene_enum_items(scene, recorrer, &b);
	obs_source_release(actual);
	if (b.area <= 0)
		return false;
	float W = (float)ovi.base_width, H = (float)ovi.base_height;
	float x0 = b.mejor[0] < 0 ? 0 : b.mejor[0], y0 = b.mejor[1] < 0 ? 0 : b.mejor[1];
	float x1 = b.mejor[2] > W ? W : b.mejor[2], y1 = b.mejor[3] > H ? H : b.mejor[3];
	if (x1 - x0 < 16 || y1 - y0 < 16)
		return false; /* fuera de pantalla o diminuta */
	rel[0] = x0 / W;
	rel[1] = y0 / H;
	rel[2] = (x1 - x0) / W;
	rel[3] = (y1 - y0) / H;
	return true;
}

/* nombres de las fuentes de camara que hay (para el desplegable del panel) */
static bool anadir_nombre(void *param, obs_source_t *s)
{
	struct dstr *d = param;
	if (es_camara(s, NULL)) {
		if (d->len)
			dstr_cat(d, "\n");
		dstr_cat(d, obs_source_get_name(s));
	}
	return true;
}

char *tk_escena_lista_camaras(void)
{
	struct dstr d = {0};
	obs_enum_sources(anadir_nombre, &d);
	return d.array ? d.array : bstrdup("");
}
