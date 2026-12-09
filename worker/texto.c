/* TikTron by DarthPoti - dibujo de subtitulos (estilo gama Tron)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb_truetype.h"
#include "texto.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAD 16      /* margen del SDF alrededor de cada letra (px) */
#define FILO 128    /* valor del SDF justo en el borde de la letra */
#define CACHE 1024

typedef struct {
	int cp, tam;
	int w, h, xoff, yoff;
	unsigned char *sdf;
	int usado;
} glifo;

struct tt_fuente {
	stbtt_fontinfo info;
	unsigned char *datos;
	glifo cache[CACHE];
	int reloj;
};

tt_fuente *tt_fuente_abrir(const char *ruta)
{
	FILE *fp = fopen(ruta, "rb");
	if (!fp)
		return NULL;
	fseek(fp, 0, SEEK_END);
	long n = ftell(fp);
	fseek(fp, 0, SEEK_SET);
	tt_fuente *f = calloc(1, sizeof(*f));
	if (!f || n <= 0) {
		fclose(fp);
		free(f);
		return NULL;
	}
	f->datos = malloc((size_t)n);
	if (!f->datos || fread(f->datos, 1, (size_t)n, fp) != (size_t)n ||
	    !stbtt_InitFont(&f->info, f->datos, stbtt_GetFontOffsetForIndex(f->datos, 0))) {
		fclose(fp);
		free(f->datos);
		free(f);
		return NULL;
	}
	fclose(fp);
	return f;
}

void tt_fuente_cerrar(tt_fuente *f)
{
	if (!f)
		return;
	for (int i = 0; i < CACHE; i++)
		if (f->cache[i].sdf)
			stbtt_FreeSDF(f->cache[i].sdf, NULL);
	free(f->datos);
	free(f);
}

static const glifo *dame_glifo(tt_fuente *f, int cp, int tam)
{
	unsigned hsh = ((unsigned)cp * 2654435761u ^ (unsigned)tam * 40503u) % CACHE;
	for (int k = 0; k < 8; k++) {
		glifo *g = &f->cache[(hsh + (unsigned)k) % CACHE];
		if (g->usado && g->cp == cp && g->tam == tam)
			return g;
	}
	/* hueco libre o el mas antiguo de los 8 */
	glifo *dst = NULL;
	for (int k = 0; k < 8; k++) {
		glifo *g = &f->cache[(hsh + (unsigned)k) % CACHE];
		if (!g->usado) {
			dst = g;
			break;
		}
		if (!dst || g->usado < dst->usado)
			dst = g;
	}
	if (dst->sdf)
		stbtt_FreeSDF(dst->sdf, NULL);
	memset(dst, 0, sizeof(*dst));
	float esc = stbtt_ScaleForPixelHeight(&f->info, (float)tam);
	dst->sdf = stbtt_GetCodepointSDF(&f->info, esc, cp, PAD, FILO, (float)FILO / PAD, &dst->w, &dst->h,
					 &dst->xoff, &dst->yoff);
	dst->cp = cp;
	dst->tam = tam;
	dst->usado = ++f->reloj;
	return dst;
}

static int utf8(const char **s)
{
	const unsigned char *p = (const unsigned char *)*s;
	int c = *p++;
	if (c >= 0xF0 && p[0] && p[1] && p[2]) {
		c = ((c & 7) << 18) | ((p[0] & 63) << 12) | ((p[1] & 63) << 6) | (p[2] & 63);
		p += 3;
	} else if (c >= 0xE0 && p[0] && p[1]) {
		c = ((c & 15) << 12) | ((p[0] & 63) << 6) | (p[1] & 63);
		p += 2;
	} else if (c >= 0xC0 && p[0]) {
		c = ((c & 31) << 6) | (p[0] & 63);
		p += 1;
	}
	*s = (const char *)p;
	return c;
}

static float ancho_palabra(tt_fuente *f, const char *t, float tam)
{
	float esc = stbtt_ScaleForPixelHeight(&f->info, tam);
	float x = 0;
	int prev = 0;
	while (*t) {
		int cp = utf8(&t);
		int adv, lsb;
		stbtt_GetCodepointHMetrics(&f->info, cp, &adv, &lsb);
		if (prev)
			x += esc * (float)stbtt_GetCodepointKernAdvance(&f->info, prev, cp);
		x += esc * (float)adv;
		prev = cp;
	}
	return x;
}

static inline float clampf(float v)
{
	return v < 0 ? 0 : (v > 1 ? 1 : v);
}

static inline void mezclar(uint8_t *px, const uint8_t c[3], float a)
{
	if (a <= 0.004f)
		return;
	for (int k = 0; k < 3; k++)
		px[k] = (uint8_t)(px[k] + (c[k] - px[k]) * a + 0.5f);
}

/* pasada: 0 sombra, 1 borde, 2 relleno */
static void pintar_palabra(tt_fuente *f, const tt_estilo *e, uint8_t *rgb, int w, int h, int linea, const char *t,
			   float x0, float base, float tam, const uint8_t col[3], int pasada, float opac)
{
	float esc = stbtt_ScaleForPixelHeight(&f->info, tam);
	int itam = (int)lroundf(tam);
	float x = x0;
	int prev = 0;
	float dx = 0, dy = 0;
	if (pasada == 0)
		dx = dy = e->sombra;
	while (*t) {
		int cp = utf8(&t);
		if (prev)
			x += esc * (float)stbtt_GetCodepointKernAdvance(&f->info, prev, cp);
		const glifo *g = dame_glifo(f, cp, itam);
		if (g->sdf) {
			int gx = (int)lroundf(x + dx) + g->xoff;
			int gy = (int)lroundf(base + dy) + g->yoff;
			for (int yy = 0; yy < g->h; yy++) {
				int py = gy + yy;
				if (py < 0 || py >= h)
					continue;
				const unsigned char *fila = g->sdf + yy * g->w;
				uint8_t *dst = rgb + (size_t)py * linea;
				for (int xx = 0; xx < g->w; xx++) {
					int px = gx + xx;
					if (px < 0 || px >= w)
						continue;
					float d = ((float)fila[xx] - FILO) * PAD / FILO; /* px dentro (+) */
					float a;
					if (pasada == 2)
						a = clampf(d + 0.5f);
					else if (pasada == 1)
						a = clampf(d + e->grosor_borde + 0.5f);
					else
						a = clampf(d + e->grosor_borde + 0.5f) * 0.55f;
					if (a > 0)
						mezclar(dst + px * 3, col, a * opac);
				}
			}
		}
		int adv, lsb;
		stbtt_GetCodepointHMetrics(&f->info, cp, &adv, &lsb);
		x += esc * (float)adv;
		prev = cp;
	}
}

void tt_dibujar(tt_fuente *f, const tt_estilo *e, uint8_t *rgb, int w, int h, int linea,
		const char *const *palabras, int n, int activa, double t_grupo, double t_activa)
{
	if (!f || n <= 0)
		return;
	if (n > 8)
		n = 8;
	float tam = e->tam;
	float anchos[8], esp;
	int fila_de[8], nfilas;
	float ancho_fila[3];
	/* reparte en 1-2 filas; si no cabe, letra mas pequena */
	for (int intento = 0; intento < 12; intento++) {
		esp = tam * 0.28f;
		for (int i = 0; i < n; i++)
			anchos[i] = ancho_palabra(f, palabras[i], tam);
		nfilas = 1;
		ancho_fila[0] = 0;
		int ok = 1;
		for (int i = 0; i < n; i++) {
			float extra = (ancho_fila[nfilas - 1] > 0 ? esp : 0) + anchos[i];
			if (ancho_fila[nfilas - 1] > 0 && ancho_fila[nfilas - 1] + extra > e->ancho_max) {
				if (nfilas == 2) {
					ok = 0;
					break;
				}
				nfilas++;
				ancho_fila[nfilas - 1] = 0;
				extra = anchos[i];
			}
			if (anchos[i] > e->ancho_max)
				ok = 0;
			ancho_fila[nfilas - 1] += extra;
			fila_de[i] = nfilas - 1;
		}
		if (ok)
			break;
		tam *= 0.9f;
	}
	float alto_fila = tam * 1.12f;
	float ent = (float)(t_grupo / 0.09);
	if (ent > 1)
		ent = 1;
	float esc_grupo = 0.82f + 0.18f * (1 - (1 - ent) * (1 - ent));
	float opac = 0.35f + 0.65f * ent;
	float cy = e->centro_y * (float)h;
	float y_primera = cy - (nfilas - 1) * alto_fila * 0.5f + tam * 0.36f; /* linea base */

	for (int pasada = 0; pasada < 3; pasada++) {
		if (pasada == 0 && e->sombra <= 0)
			continue;
		float x_fila[2];
		for (int r = 0; r < nfilas; r++)
			x_fila[r] = (w - ancho_fila[r]) * 0.5f;
		for (int i = 0; i < n; i++) {
			int r = fila_de[i];
			float base = y_primera + r * alto_fila;
			float esc = esc_grupo;
			if (i == activa) {
				float s = (float)(t_activa / 0.07);
				esc *= s < 1 ? 1.0f + 0.14f * s : 1.0f + 0.14f - 0.06f * clampf((s - 1) * 0.6f);
			}
			float izq = x_fila[r];
			x_fila[r] += anchos[i] + esp;
			float centro = (float)w * 0.5f + (izq + anchos[i] * 0.5f - (float)w * 0.5f) * esc_grupo;
			float x0 = centro - anchos[i] * esc * 0.5f;
			float base_e = cy + (base - cy) * esc_grupo;
			const uint8_t *col = pasada == 2 ? (i == activa ? e->resalte : e->relleno) : e->borde;
			pintar_palabra(f, e, rgb, w, h, linea, palabras[i], x0, base_e, tam * esc, col, pasada, opac);
		}
	}
}
