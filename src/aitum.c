/* TikTron by DarthPoti - modo Aitum Vertical
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Aitum Vertical (plugin aparte, de Aitum) tiene un lienzo vertical con su
 * propio buffer («Backtrack»). TikTron le pide que guarde su clip a la vez
 * que el normal, con la orden «save_backtrack» que Aitum ofrece a otros
 * plugins por la API interna de obs-websocket (sin red), y despues solo le
 * pone los subtitulos. No se usa codigo de Aitum: solo su API publica. */
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <util/threading.h>
#include <string.h>
#include <stdio.h>
#include "aitum.h"

#define VENDOR "aitum-vertical-canvas"

/* respuesta de obs-websocket (obs-websocket-api.h, API v2) */
struct ws_respuesta {
	unsigned int status_code;
	char *comment;
	char *response_data;
};

static proc_handler_t *ws_ph(void)
{
	static proc_handler_t *ph = NULL;
	if (ph)
		return ph;
	calldata_t cd = {0};
	if (proc_handler_call(obs_get_proc_handler(), "obs_websocket_api_get_ph", &cd))
		ph = calldata_ptr(&cd, "ph");
	calldata_free(&cd);
	return ph;
}

bool tk_aitum_instalado(void)
{
	return obs_get_module("vertical-canvas") != NULL;
}

/* CallVendorRequest a Aitum; devuelve responseData (obs_data_release) o NULL */
static obs_data_t *pedir(const char *orden, obs_data_t *datos)
{
	proc_handler_t *ph = ws_ph();
	if (!ph)
		return NULL;
	obs_data_t *req = obs_data_create();
	obs_data_set_string(req, "vendorName", VENDOR);
	obs_data_set_string(req, "requestType", orden);
	if (datos)
		obs_data_set_obj(req, "requestData", datos);
	calldata_t cd = {0};
	calldata_set_string(&cd, "request_type", "CallVendorRequest");
	calldata_set_string(&cd, "request_data", obs_data_get_json(req));
	proc_handler_call(ph, "call_request", &cd);
	struct ws_respuesta *r = calldata_ptr(&cd, "response");
	calldata_free(&cd);
	obs_data_release(req);
	if (!r)
		return NULL;
	obs_data_t *out = NULL;
	if (r->status_code == 100 && r->response_data) {
		obs_data_t *todo = obs_data_create_from_json(r->response_data);
		if (todo) {
			out = obs_data_get_obj(todo, "responseData");
			obs_data_release(todo);
		}
	} else {
		blog(LOG_WARNING, "[TikTron] Aitum Vertical no responde a %s (%u %s)", orden, r->status_code,
		     r->comment ? r->comment : "");
	}
	bfree(r->comment);
	bfree(r->response_data);
	bfree(r);
	return out;
}

bool tk_aitum_backtrack_activo(void)
{
	if (!tk_aitum_instalado())
		return false;
	obs_data_t *r = pedir("status", NULL);
	bool activo = r && obs_data_get_bool(r, "success") && obs_data_get_bool(r, "backtrack");
	obs_data_release(r);
	return activo;
}

bool tk_aitum_guardar(const char *nombre)
{
	obs_data_t *d = obs_data_create();
	if (nombre && *nombre)
		obs_data_set_string(d, "filename", nombre);
	obs_data_t *r = pedir("save_backtrack", d);
	obs_data_release(d);
	bool ok = r && obs_data_get_bool(r, "success");
	obs_data_release(r);
	if (ok)
		blog(LOG_INFO, "[TikTron] pedido el clip vertical a Aitum Vertical");
	return ok;
}

/* ---- ultimo clip guardado por el Backtrack de Aitum ---- */

struct busca_salida {
	obs_output_t *principal;
	char ruta[1024];
};

static bool mirar_salida(void *param, obs_output_t *out)
{
	struct busca_salida *b = param;
	const char *id = obs_output_get_id(out);
	if (!id || strcmp(id, "replay_buffer") != 0 || out == b->principal)
		return true;
	/* el buffer de repeticion de OBS es el de la interfaz; cualquier otro
	 * replay_buffer es el Backtrack de Aitum (o de otro lienzo vertical) */
	proc_handler_t *ph = obs_output_get_proc_handler(out);
	calldata_t cd = {0};
	if (ph && proc_handler_call(ph, "get_last_replay", &cd)) {
		const char *p = calldata_string(&cd, "path");
		if (p && *p)
			snprintf(b->ruta, sizeof(b->ruta), "%s", p);
	}
	calldata_free(&cd);
	return b->ruta[0] == 0;
}

bool tk_aitum_ultimo_clip(char *ruta, size_t cap)
{
	struct busca_salida b = {0};
	b.principal = obs_frontend_get_replay_buffer_output();
	obs_enum_outputs(mirar_salida, &b);
	obs_output_release(b.principal);
	if (!b.ruta[0])
		return false;
	snprintf(ruta, cap, "%s", b.ruta);
	return true;
}
