/* TikTron by DarthPoti - dibujo de subtitulos (estilo gama Tron)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb_truetype.h"
#include "texto.h"
#include "subtitulos.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

#define PAD 32      /* margen del SDF alrededor de cada letra (px): da para el halo neon */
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

FILE *tt_abrir(const char *ruta, const char *modo)
{
#ifdef _WIN32
	wchar_t w[1024], m[8];
	if (MultiByteToWideChar(CP_UTF8, 0, ruta, -1, w, 1024) && MultiByteToWideChar(CP_UTF8, 0, modo, -1, m, 8))
		return _wfopen(w, m);
#endif
	return fopen(ruta, modo);
}

void tt_borrar(const char *ruta)
{
#ifdef _WIN32
	wchar_t w[2048];
	if (MultiByteToWideChar(CP_UTF8, 0, ruta, -1, w, 2048) > 0)
		DeleteFileW(w);
#else
	remove(ruta);
#endif
}

tt_fuente *tt_fuente_abrir(const char *ruta)
{
	FILE *fp = tt_abrir(ruta, "rb");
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
	float esc = stbtt_ScaleForMappingEmToPixels(&f->info, (float)tam);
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
	float esc = stbtt_ScaleForMappingEmToPixels(&f->info, tam);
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

static const uint8_t ROJO_CAJA[3] = {0xCF, 0x46, 0x55}, AZUL_CAJA[3] = {0x3E, 0x8F, 0xD6};
static const uint8_t FONDO[3] = {0x11, 0x16, 0x1D}, NEGRO[3] = {0, 0, 0};

int tt_estilo_por_nombre(tt_estilo *e, const char *nombre, const char *tono)
{
	int azul = tono && !strcmp(tono, "azul");
	static const uint8_t texto_r[3] = {0xE5, 0x48, 0x4D}, texto_a[3] = {0x4A, 0x9B, 0xE8};
	static const uint8_t claro_r[3] = {0xFF, 0x9A, 0xA4}, claro_a[3] = {0x8C, 0xBF, 0xFF};
	memcpy(e->resalte, azul ? texto_a : texto_r, 3);
	memcpy(e->caja, azul ? AZUL_CAJA : ROJO_CAJA, 3);
	memcpy(e->halo, azul ? AZUL_CAJA : ROJO_CAJA, 3);
	memcpy(e->claro, azul ? claro_a : claro_r, 3);
	static const uint8_t blanco[3] = {255, 255, 255}, tinta[3] = {0x0B, 0x0F, 0x14}, gris[3] = {0x9A, 0xA4, 0xB2};
	memcpy(e->relleno, blanco, 3);
	memcpy(e->borde, tinta, 3);
	memcpy(e->futuras, gris, 3);
	e->tipo = TT_TACTICO;
	e->grosor_borde = 7;
	e->sombra = 6;
	if (!nombre || !strcmp(nombre, "tactico"))
		return 1;
	if (!strcmp(nombre, "bloque")) {
		e->tipo = TT_BLOQUE;
		e->grosor_borde = 6;
		e->sombra = 5;
	} else if (!strcmp(nombre, "neon")) {
		static const uint8_t casi[3] = {0xF2, 0xF7, 0xFF};
		e->tipo = TT_NEON;
		memcpy(e->relleno, casi, 3);
		e->grosor_borde = 4;
		e->sombra = 0;
	} else if (!strcmp(nombre, "franja")) {
		e->tipo = TT_FRANJA;
		e->grosor_borde = 0;
		e->sombra = 0;
	} else if (!strcmp(nombre, "progreso")) {
		e->tipo = TT_PROGRESO;
	} else
		return 0;
	return 1;
}

/* rectangulo redondeado con borde suave, mezclado con opacidad a */
static void rect_redondo(uint8_t *rgb, int w, int h, int linea, float x, float y, float rw, float rh, float r,
			 const uint8_t c[3], float a)
{
	if (rw <= 0 || rh <= 0 || a <= 0)
		return;
	if (r > rw * 0.5f)
		r = rw * 0.5f;
	if (r > rh * 0.5f)
		r = rh * 0.5f;
	int x0 = (int)floorf(x), y0 = (int)floorf(y), x1 = (int)ceilf(x + rw), y1 = (int)ceilf(y + rh);
	if (x0 < 0)
		x0 = 0;
	if (y0 < 0)
		y0 = 0;
	if (x1 > w)
		x1 = w;
	if (y1 > h)
		y1 = h;
	float cx = x + rw * 0.5f, cy = y + rh * 0.5f, hx = rw * 0.5f - r, hy = rh * 0.5f - r;
	for (int py = y0; py < y1; py++) {
		uint8_t *fila = rgb + (size_t)py * linea;
		for (int px = x0; px < x1; px++) {
			float qx = fabsf(px + 0.5f - cx) - hx, qy = fabsf(py + 0.5f - cy) - hy;
			float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
			float d = sqrtf(ox * ox + oy * oy) + (qx > qy ? (qx < 0 ? qx : 0) : (qy < 0 ? qy : 0)) - r;
			float cov = clampf(0.5f - d);
			if (cov > 0)
				mezclar(fila + px * 3, c, cov * a);
		}
	}
}

/* pasadas: 0 sombra, 1 borde, 2 relleno, 3 halo neon, 4 sombra suave (franja) */
static void pintar_palabra(tt_fuente *f, const tt_estilo *e, uint8_t *rgb, int w, int h, int linea, const char *t,
			   float x0, float base, float tam, const uint8_t col[3], int pasada, float opac)
{
	float esc = stbtt_ScaleForMappingEmToPixels(&f->info, tam);
	int itam = (int)lroundf(tam);
	float x = x0;
	int prev = 0;
	float dx = 0, dy = 0;
	if (pasada == 0)
		dx = dy = e->sombra;
	const float radio_halo = 26.0f * tam / 112.0f;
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
					else if (pasada == 0)
						a = clampf(d + e->grosor_borde + 0.5f) * 0.55f;
					else if (pasada == 3) {
						float fuera = d >= 0 ? 0 : -d;
						float s = radio_halo * 0.5f;
						a = expf(-(fuera * fuera) / (2 * s * s)) * 0.9f;
					} else {
						float fuera = d >= 0 ? 0 : -d;
						a = expf(-(fuera * fuera) / 32.0f) * 0.6f;
					}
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

void tt_dibujar_marca(tt_fuente *f, uint8_t *rgb, int w, int h, int linea, const char *texto, float x, float base,
		      float tam, float opacidad)
{
	if (!f || !texto || !*texto)
		return;
	static const uint8_t blanco[3] = {255, 255, 255}, tinta[3] = {0x0B, 0x0F, 0x14};
	tt_estilo e = {0};
	e.grosor_borde = 4.0f * tam / 40.0f;
	pintar_palabra(f, &e, rgb, w, h, linea, texto, x, base, tam, tinta, 1, opacidad);
	pintar_palabra(f, &e, rgb, w, h, linea, texto, x, base, tam, blanco, 2, opacidad);
}

static inline float rebote(double t_activa)
{
	float s = (float)(t_activa / 0.07);
	return s < 1 ? 1.0f + 0.14f * s : 1.0f + 0.14f - 0.06f * clampf((s - 1) * 0.6f);
}

#define MAX_FILAS 4

typedef struct {
	float tam, esp;
	float anchos[TT_MAX_PAL], ancho_fila[MAX_FILAS];
	int fila_de[TT_MAX_PAL], nfilas;
} reparto;

/* reparte las palabras en filas; si no caben, letra mas pequena */
static void repartir(tt_fuente *f, const tt_estilo *e, const char *const *palabras, int n, reparto *r)
{
	int max_filas = e->max_filas > 0 ? e->max_filas : 2;
	if (max_filas > MAX_FILAS)
		max_filas = MAX_FILAS;
	r->tam = e->tam;
	for (int intento = 0; intento < 24; intento++) {
		r->esp = r->tam * 0.28f;
		for (int i = 0; i < n; i++)
			r->anchos[i] = ancho_palabra(f, palabras[i], r->tam);
		r->nfilas = 1;
		r->ancho_fila[0] = 0;
		int ok = 1;
		for (int i = 0; i < n; i++) {
			float *af = &r->ancho_fila[r->nfilas - 1];
			float extra = (*af > 0 ? r->esp : 0) + r->anchos[i];
			if (*af > 0 && *af + extra > e->ancho_max) {
				if (r->nfilas == max_filas) {
					ok = 0; /* se queda en la ultima fila */
				} else {
					r->nfilas++;
					af = &r->ancho_fila[r->nfilas - 1];
					*af = 0;
					extra = r->anchos[i];
				}
			}
			if (r->anchos[i] > e->ancho_max)
				ok = 0;
			*af += extra;
			r->fila_de[i] = r->nfilas - 1;
		}
		if (ok)
			break;
		r->tam *= 0.9f;
	}
}

float tt_alto_bloque(tt_fuente *f, const tt_estilo *e, const char *const *palabras, int n)
{
	if (!f || n <= 0)
		return 0;
	reparto r;
	repartir(f, e, palabras, n > TT_MAX_PAL ? TT_MAX_PAL : n, &r);
	return (float)(r.nfilas - 1) * r.tam * 1.12f + r.tam + 36; /* 36: margenes de la franja */
}

int tt_partir_texto(tt_fuente *f, const char *texto, char *buf, size_t cap, const char *pal[TT_MAX_PAL])
{
	if (!f || !texto || cap < 8)
		return 0;
	char *may = malloc(strlen(texto) + 8);
	if (!may)
		return 0;
	tt_mayusculas(may, strlen(texto) + 8, texto);
	size_t k = 0;
	int n = 0, dentro = 0;
	const char *s = may;
	while (*s && k + 6 < cap) {
		const char *ini = s;
		int cp = utf8(&s);
		if (cp <= ' ' || cp == 0xA0) {
			if (dentro)
				buf[k++] = 0;
			dentro = 0;
			continue;
		}
		if (!stbtt_FindGlyphIndex(&f->info, cp))
			continue; /* emoji u otro signo que la letra no tiene */
		if (!dentro) {
			if (n == TT_MAX_PAL)
				break;
			pal[n++] = buf + k;
			dentro = 1;
		}
		memcpy(buf + k, ini, (size_t)(s - ini));
		k += (size_t)(s - ini);
	}
	buf[k] = 0;
	free(may);
	return n;
}

void tt_dibujar(tt_fuente *f, const tt_estilo *e, uint8_t *rgb, int w, int h, int linea,
		const char *const *palabras, int n, int activa, double t_grupo, double t_activa)
{
	if (!f || n <= 0)
		return;
	if (n > TT_MAX_PAL)
		n = TT_MAX_PAL;
	reparto r;
	repartir(f, e, palabras, n, &r);
	const float tam = r.tam, esp = r.esp;
	const float *anchos = r.anchos, *ancho_fila = r.ancho_fila;
	const int *fila_de = r.fila_de, nfilas = r.nfilas;
	float alto_fila = tam * 1.12f;
	float ent = (float)(t_grupo / 0.09);
	if (ent > 1)
		ent = 1;
	float g = 0.82f + 0.18f * (1 - (1 - ent) * (1 - ent)); /* escala del grupo al aparecer */
	float opac = 0.35f + 0.65f * ent;
	float W2 = (float)w * 0.5f;
	float cy = e->centro_y * (float)h;
	float y_primera = cy - (nfilas - 1) * alto_fila * 0.5f + tam * 0.36f; /* linea base */
#define GX(v) (W2 + ((v)-W2) * g)
#define GY(v) (cy + ((v)-cy) * g)

	/* posicion de cada palabra (sin escalar) */
	float izq[TT_MAX_PAL], base[TT_MAX_PAL];
	{
		float x_fila[MAX_FILAS];
		for (int k = 0; k < nfilas; k++)
			x_fila[k] = (w - ancho_fila[k]) * 0.5f;
		for (int i = 0; i < n; i++) {
			int k = fila_de[i];
			izq[i] = x_fila[k];
			x_fila[k] += anchos[i] + esp;
			base[i] = y_primera + k * alto_fila;
		}
	}

	/* franja: banda oscura detras del bloque con linea rojo/azul abajo */
	if (e->tipo == TT_FRANJA) {
		float wmax = 0;
		for (int k = 0; k < nfilas; k++)
			if (ancho_fila[k] > wmax)
				wmax = ancho_fila[k];
		const float mX = 34, mY = 18, rad = 12, lin = 6;
		float bx = (w - wmax) * 0.5f - mX, by = y_primera - tam * 0.86f - mY;
		float bw = wmax + mX * 2, bh = (nfilas - 1) * alto_fila + tam * 0.98f + mY * 2;
		float X = GX(bx), Y = GY(by), BW = bw * g, BH = bh * g, R = rad * g, L = lin * g;
		rect_redondo(rgb, w, h, linea, X, Y, BW, BH, R, FONDO, opac * 0.8f);
		float mitad = (BW - 2 * R) * 0.5f;
		rect_redondo(rgb, w, h, linea, X + R, Y + BH - L, mitad, L, 0, ROJO_CAJA, opac);
		rect_redondo(rgb, w, h, linea, X + BW * 0.5f, Y + BH - L, mitad, L, 0, AZUL_CAJA, opac);
	}

	for (int i = 0; i < n; i++) {
		int act = i == activa;
		float s = g * (act ? rebote(t_activa) : 1.0f); /* escala total de la palabra */
		float centro = GX(izq[i] + anchos[i] * 0.5f);
		float x0 = centro - anchos[i] * s * 0.5f;
		float b = GY(base[i]);
		float ts = tam * s;

		const uint8_t *relleno = e->relleno;
		if (e->tipo == TT_PROGRESO && (activa < 0 || i > activa))
			relleno = e->futuras;
		if (act && (e->tipo == TT_TACTICO || e->tipo == TT_FRANJA || e->tipo == TT_PROGRESO))
			relleno = e->resalte;

		int con_borde = e->grosor_borde > 0 && !(e->tipo == TT_BLOQUE && act) && e->tipo != TT_FRANJA;
		if (e->tipo == TT_BLOQUE && act) {
			const float mX = 18, mY = 6, rad = 14, som = 6;
			float bx = x0 - mX * s, by = b - (tam * 0.86f + mY) * s;
			float bw = (anchos[i] + mX * 2) * s, bh = (tam * 0.98f + mY * 2) * s;
			rect_redondo(rgb, w, h, linea, bx + som * s, by + som * s, bw, bh, rad * s, NEGRO, opac * 0.45f);
			rect_redondo(rgb, w, h, linea, bx, by, bw, bh, rad * s, e->caja, opac);
		}
		if (e->tipo == TT_NEON) {
			pintar_palabra(f, e, rgb, w, h, linea, palabras[i], x0, b, ts, act ? e->claro : e->halo, 3,
				       opac);
			if (act) {
				static const uint8_t blanco[3] = {255, 255, 255};
				relleno = blanco;
			}
		}
		if (con_borde && e->sombra > 0)
			pintar_palabra(f, e, rgb, w, h, linea, palabras[i], x0, b, ts, e->borde, 0, opac);
		if (con_borde)
			pintar_palabra(f, e, rgb, w, h, linea, palabras[i], x0, b, ts, e->borde, 1, opac);
		if (e->tipo == TT_FRANJA)
			pintar_palabra(f, e, rgb, w, h, linea, palabras[i], x0, b, ts, NEGRO, 4, opac);
		pintar_palabra(f, e, rgb, w, h, linea, palabras[i], x0, b, ts, relleno, 2, opac);
	}
#undef GX
#undef GY
}
