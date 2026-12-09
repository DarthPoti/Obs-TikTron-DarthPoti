/* TikTron by DarthPoti - ajustes del usuario
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>

typedef struct {
	bool automatico;     /* convertir cada clip al guardarse */
	bool esperar_fin;    /* dejar la cola para cuando acabe el directo */
	char modo[16];       /* camara | centro | desenfoque | aitum */
	char camara[128];    /* fuente de la webcam ("" = buscar sola) */
	bool aitum_pedir;    /* modo aitum: pedir el clip vertical al guardar el buffer */
	bool subtitulos;
	int palabras;        /* 1..5 */
	char estilo[12];     /* tactico | bloque | neon | franja | progreso */
	char tono[8];        /* rojo | azul */
	char idioma[4];      /* es | en */
	int fps;             /* 0 = los del clip, 30 */
	char carpeta[512];   /* "" = <grabaciones>/TikTron */
	char marca[64];      /* texto pequeno arriba ("" = sin marca) */
	int version_guia;    /* para la guia de novedades */
} tk_ajustes;

void tk_ajustes_cargar(void);
void tk_ajustes_guardar(void);
/* copia segura (los ajustes se cambian desde la ventana) */
void tk_ajustes_copia(tk_ajustes *out);
/* cambia un ajuste por su clave; devuelve true si existe */
bool tk_ajustes_poner(const char *clave, const char *valor);
/* valor actual como texto (bfree) */
char *tk_ajustes_valor(const char *clave);
/* carpeta de salida efectiva (bfree) */
char *tk_ajustes_carpeta_salida(void);
