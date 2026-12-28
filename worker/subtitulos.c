/* TikTron by DarthPoti - palabras con tiempos y grupos de subtitulos
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "subtitulos.h"
#include <stdlib.h>
#include <string.h>

static int anadir(tt_lista *l, const tt_palabra *p)
{
	if (l->n == l->cap) {
		int cap = l->cap ? l->cap * 2 : 256;
		tt_palabra *np = realloc(l->p, (size_t)cap * sizeof(*np));
		if (!np)
			return -1;
		l->p = np;
		l->cap = cap;
	}
	l->p[l->n++] = *p;
	return 0;
}

void tt_lista_liberar(tt_lista *l)
{
	free(l->p);
	l->p = NULL;
	l->n = l->cap = 0;
}

/* valor numerico tras "clave" : dentro de [a, b) */
static int numero(const char *a, const char *b, const char *clave, double *v)
{
	size_t k = strlen(clave);
	for (const char *s = a; s + k < b; s++) {
		if (*s == '"' && strncmp(s + 1, clave, k) == 0 && s[k + 1] == '"') {
			const char *c = s + k + 2;
			while (c < b && (*c == ' ' || *c == ':' || *c == '\t'))
				c++;
			char *fin;
			*v = strtod(c, &fin);
			return fin != c;
		}
	}
	return 0;
}

static int cadena(const char *a, const char *b, const char *clave, char *dst, size_t cap)
{
	size_t k = strlen(clave);
	for (const char *s = a; s + k < b; s++) {
		if (*s == '"' && strncmp(s + 1, clave, k) == 0 && s[k + 1] == '"') {
			const char *c = s + k + 2;
			while (c < b && *c != '"')
				c++;
			if (c >= b)
				return 0;
			c++;
			size_t n = 0;
			while (c < b && *c != '"' && n + 1 < cap) {
				if (*c == '\\' && c + 1 < b)
					c++;
				dst[n++] = *c++;
			}
			dst[n] = 0;
			return n > 0;
		}
	}
	return 0;
}

int tt_vosk_json(tt_lista *l, const char *json, double desfase)
{
	if (!json)
		return 0;
	const char *r = strstr(json, "\"result\"");
	if (!r)
		return 0;
	r = strchr(r, '[');
	if (!r)
		return 0;
	int n = 0;
	const char *s = r + 1;
	for (;;) {
		const char *a = strchr(s, '{');
		const char *cierre = strchr(s, ']');
		if (!a || (cierre && cierre < a))
			break;
		const char *b = strchr(a, '}');
		if (!b)
			break;
		tt_palabra p;
		double ini = 0, fin = 0, conf = 1;
		char w[64];
		if (numero(a, b, "start", &ini) && numero(a, b, "end", &fin) &&
		    cadena(a, b, "word", w, sizeof(w))) {
			numero(a, b, "conf", &conf);
			tt_mayusculas(p.texto, sizeof(p.texto), w);
			p.ini = ini + desfase;
			p.fin = fin + desfase;
			p.conf = (float)conf;
			if (anadir(l, &p) == 0)
				n++;
		}
		s = b + 1;
	}
	return n;
}

void tt_mayusculas(char *dst, size_t cap, const char *src)
{
	size_t n = 0;
	const unsigned char *s = (const unsigned char *)src;
	while (*s && n + 3 < cap) {
		if (*s >= 'a' && *s <= 'z') {
			dst[n++] = (char)(*s - 32);
			s++;
		} else if (*s == 0xC3 && s[1]) {
			unsigned char c = s[1];
			/* a0..be minusculas latin-1 (salvo f7 division) -> restar 0x20 */
			if (c >= 0xA0 && c <= 0xBE && c != 0xB7)
				c = (unsigned char)(c - 0x20);
			dst[n++] = (char)0xC3;
			dst[n++] = (char)c;
			s += 2;
		} else {
			dst[n++] = (char)*s++;
		}
	}
	dst[n] = 0;
}

/* letras visibles (cuenta caracteres UTF-8, no bytes) */
static int letras(const char *t)
{
	int n = 0;
	for (const unsigned char *s = (const unsigned char *)t; *s; s++)
		if ((*s & 0xC0) != 0x80)
			n++;
	return n;
}

/* cada grupo se queda en pantalla hasta que empieza el siguiente si la
 * pausa es corta, para que el texto no parpadee */
static void estirar(tt_grupo *g, int ng)
{
	for (int k = 0; k + 1 < ng; k++) {
		if (g[k + 1].ini - g[k].fin < 0.6)
			g[k].fin = g[k + 1].ini;
		else
			g[k].fin += 0.3;
	}
	if (ng)
		g[ng - 1].fin += 0.4;
}

int tt_agrupar(const tt_lista *l, int max_palabras, int max_letras, double pausa_s, tt_grupo **out)
{
	*out = NULL;
	if (max_palabras < 1)
		max_palabras = 1;
	if (max_palabras > 5)
		max_palabras = 5;
	if (!l->n)
		return 0;
	tt_grupo *g = calloc((size_t)l->n, sizeof(*g));
	if (!g)
		return 0;
	int ng = 0;
	int i = 0;
	while (i < l->n) {
		tt_grupo cur = {i, 1, l->p[i].ini, l->p[i].fin};
		int len = letras(l->p[i].texto);
		while (cur.primera + cur.num < l->n && cur.num < max_palabras) {
			const tt_palabra *sig = &l->p[cur.primera + cur.num];
			int nl = letras(sig->texto);
			if (sig->ini - cur.fin > pausa_s)
				break;
			if (len + 1 + nl > max_letras)
				break;
			len += 1 + nl;
			cur.fin = sig->fin;
			cur.num++;
		}
		g[ng++] = cur;
		i = cur.primera + cur.num;
	}
	estirar(g, ng);
	*out = g;
	return ng;
}

static void tiempo_srt(FILE *f, double t)
{
	if (t < 0)
		t = 0;
	long ms = (long)(t * 1000.0 + 0.5);
	fprintf(f, "%02ld:%02ld:%02ld,%03ld", ms / 3600000, (ms / 60000) % 60, (ms / 1000) % 60, ms % 1000);
}

int tt_escribir_srt(FILE *f, const tt_lista *l, const tt_grupo *g, int ng)
{
	for (int k = 0; k < ng; k++) {
		fprintf(f, "%d\n", k + 1);
		tiempo_srt(f, g[k].ini);
		fputs(" --> ", f);
		tiempo_srt(f, g[k].fin);
		fputc('\n', f);
		for (int j = 0; j < g[k].num; j++)
			fprintf(f, "%s%s", j ? " " : "", l->p[g[k].primera + j].texto);
		fputs("\n\n", f);
	}
	return ferror(f) ? -1 : 0;
}

/* los numeros van en milisegundos: printf con decimales depende del idioma del equipo */
static void linea_palabra(FILE *f, double ini, double fin, int grupo, const char *t)
{
	fprintf(f, "%ld\t%ld\t%d\t%s\n", (long)(ini * 1000 + 0.5), (long)(fin * 1000 + 0.5), grupo, t);
}

int tt_guardar_palabras(FILE *f, const tt_lista *l, const tt_grupo *g, int ng)
{
	for (int k = 0; k < ng; k++)
		for (int j = 0; j < g[k].num; j++) {
			const tt_palabra *p = &l->p[g[k].primera + j];
			linea_palabra(f, p->ini, p->fin, k, p->texto);
		}
	return ferror(f) ? -1 : 0;
}

int tt_leer_palabras(FILE *f, tt_lista *l, tt_grupo **out)
{
	char linea[256];
	int cap = 0, ng = 0, ultimo = -1;
	tt_grupo *g = NULL;
	*out = NULL;
	while (fgets(linea, sizeof(linea), f)) {
		long ini, fin;
		int grupo, pos = 0;
		if (sscanf(linea, "%ld\t%ld\t%d\t%n", &ini, &fin, &grupo, &pos) < 3 || !pos)
			continue;
		char *t = linea + pos;
		t[strcspn(t, "\r\n")] = 0;
		if (!*t)
			continue;
		tt_palabra p = {0};
		tt_mayusculas(p.texto, sizeof(p.texto), t);
		p.ini = ini / 1000.0;
		p.fin = fin / 1000.0;
		p.conf = 1;
		if (anadir(l, &p))
			break;
		if (grupo != ultimo || !ng) {
			if (ng == cap) {
				cap = cap ? cap * 2 : 64;
				tt_grupo *ngp = realloc(g, (size_t)cap * sizeof(*g));
				if (!ngp)
					break;
				g = ngp;
			}
			g[ng++] = (tt_grupo){l->n - 1, 0, p.ini, p.fin};
			ultimo = grupo;
		}
		g[ng - 1].num++;
		g[ng - 1].fin = p.fin;
	}
	if (ferror(f)) {
		free(g);
		return -1;
	}
	estirar(g, ng);
	*out = g;
	return ng;
}

void tt_corregir_grupo(FILE *f, const tt_lista *l, const tt_grupo *g, int num_grupo, const char *texto)
{
	char pal[24][48];
	int n = 0, total = 0;
	const char *s = texto;
	while (*s && n < 24) {
		while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')
			s++;
		size_t k = strcspn(s, " \t\r\n");
		if (!k)
			break;
		char tmp[96];
		size_t c = k < sizeof(tmp) - 1 ? k : sizeof(tmp) - 1;
		while (c && ((unsigned char)s[c] & 0xC0) == 0x80 && c < k)
			c--; /* no partir una letra con tilde */
		memcpy(tmp, s, c);
		tmp[c] = 0;
		tt_mayusculas(pal[n], sizeof(pal[n]), tmp);
		total += letras(pal[n]) + 1;
		n++;
		s += k;
	}
	if (n == g->num) {
		for (int j = 0; j < n; j++)
			linea_palabra(f, l->p[g->primera + j].ini, l->p[g->primera + j].fin, num_grupo, pal[j]);
		return;
	}
	double ini = l->p[g->primera].ini, dur = l->p[g->primera + g->num - 1].fin - ini;
	for (int j = 0; j < n; j++) {
		double d = dur * (letras(pal[j]) + 1) / total;
		linea_palabra(f, ini, ini + d, num_grupo, pal[j]);
		ini += d;
	}
}
