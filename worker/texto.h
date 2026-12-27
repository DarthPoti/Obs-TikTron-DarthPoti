/* TikTron by DarthPoti - dibujo de subtitulos (estilo gama Tron)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Texto con contorno y sombra a partir de campos de distancia (SDF) de
 * stb_truetype: el contorno sale gratis y es barato por fotograma. */
#pragma once
#include <stdint.h>
#include <stdio.h>

/* fopen con rutas UTF-8 tambien en Windows */
FILE *tt_abrir(const char *ruta, const char *modo);

typedef struct tt_fuente tt_fuente;

/* estilos de Patricia (diseno V1.0, tiktron/diseno/v1.0/subtitulos/estilos.json) */
enum { TT_TACTICO = 0, TT_BLOQUE, TT_NEON, TT_FRANJA, TT_PROGRESO };

typedef struct {
	int tipo;           /* TT_TACTICO ... */
	float tam;          /* tamano de letra (em) en px; lienzo 1080x1920: 112 */
	float centro_y;     /* 0..1, centro vertical del bloque de texto */
	float ancho_max;    /* px */
	uint8_t relleno[3]; /* texto normal (RGB) */
	uint8_t resalte[3]; /* palabra que suena */
	uint8_t borde[3];   /* contorno */
	float grosor_borde; /* px */
	float sombra;       /* desplazamiento de la sombra en px (0 = sin) */
	uint8_t caja[3];    /* bloque: caja de la palabra; franja: no se usa */
	uint8_t claro[3];   /* neon: halo de la palabra que suena */
	uint8_t halo[3];    /* neon: halo del resto */
	uint8_t futuras[3]; /* progreso: palabras aun no dichas */
} tt_estilo;

/* rellena tipo/colores/grosores de un estilo por nombre y tono ("rojo" o "azul").
 * Devuelve 0 si el nombre no existe (queda el tactico). */
int tt_estilo_por_nombre(tt_estilo *e, const char *nombre, const char *tono);

tt_fuente *tt_fuente_abrir(const char *ruta);
void tt_fuente_cerrar(tt_fuente *f);

/* Dibuja un grupo de palabras sobre una imagen RGB24.
 * activa: indice de la palabra que suena (-1 ninguna)
 * t_grupo: segundos desde que aparecio el grupo (animacion de entrada)
 * t_activa: segundos desde que empezo la palabra activa (salto) */
void tt_dibujar(tt_fuente *f, const tt_estilo *e, uint8_t *rgb, int w, int h, int linea,
		const char *const *palabras, int n, int activa, double t_grupo, double t_activa);

/* marca del canal: alineada a la izquierda en (x, base), con contorno */
void tt_dibujar_marca(tt_fuente *f, uint8_t *rgb, int w, int h, int linea, const char *texto, float x, float base,
		      float tam, float opacidad);
