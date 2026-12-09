/* TikTron by DarthPoti - palabras con tiempos y grupos de subtitulos
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Parte "pura" (sin FFmpeg ni Vosk) para poder probarla sola:
 *  - lee el JSON que devuelve Vosk con tiempos por palabra
 *  - agrupa las palabras en golpes de 1 a N palabras
 *  - pasa el texto a MAYUSCULAS (con tildes y enie)
 *  - escribe el .srt */
#pragma once
#include <stddef.h>
#include <stdio.h>

typedef struct {
	char texto[48]; /* UTF-8, ya en mayusculas */
	double ini, fin; /* segundos desde el principio del clip */
	float conf;
} tt_palabra;

typedef struct {
	int primera; /* indice de la primera palabra del grupo */
	int num;     /* palabras en el grupo */
	double ini, fin;
} tt_grupo;

typedef struct {
	tt_palabra *p;
	int n, cap;
} tt_lista;

/* Anade las palabras de un resultado JSON de Vosk ("result":[{...}]).
 * desfase se suma a los tiempos. Devuelve cuantas palabras ha anadido. */
int tt_vosk_json(tt_lista *l, const char *json, double desfase);

/* Mayusculas UTF-8 (ASCII + letras latinas con tilde). dst >= strlen(src)+1 */
void tt_mayusculas(char *dst, size_t cap, const char *src);

/* Agrupa: como mucho max_palabras (1..5) y max_letras por grupo; corta en
 * pausas de mas de pausa_s segundos. Devuelve el numero de grupos (en *g,
 * que hay que liberar con free). */
int tt_agrupar(const tt_lista *l, int max_palabras, int max_letras, double pausa_s, tt_grupo **g);

/* Escribe el .srt (un bloque por grupo). Devuelve 0 si va bien. */
int tt_escribir_srt(FILE *f, const tt_lista *l, const tt_grupo *g, int ng);

void tt_lista_liberar(tt_lista *l);
