/* TikTron by DarthPoti - pruebas del agrupado de subtitulos
 * Copyright (C) 2026 DarthPoti - SPDX-License-Identifier: GPL-3.0-or-later */
#include "../worker/subtitulos.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
	char m[64];
	tt_mayusculas(m, sizeof(m), "increíble ñandú pingüino");
	assert(strcmp(m, "INCREÍBLE ÑANDÚ PINGÜINO") == 0);

	tt_lista l = {0};
	const char *js = "{\n  \"result\" : [{\n      \"conf\" : 1.000000,\n      \"end\" : 0.60,\n      \"start\" : 0.30,\n"
			 "      \"word\" : \"hola\"\n    }, {\n      \"conf\" : 0.9,\n      \"end\" : 0.90,\n      \"start\" : 0.62,\n"
			 "      \"word\" : \"a\"\n    }, {\n      \"conf\" : 1,\n      \"end\" : 1.40,\n      \"start\" : 0.92,\n"
			 "      \"word\" : \"todos\"\n    }, {\n      \"conf\" : 1,\n      \"end\" : 3.10,\n      \"start\" : 2.50,\n"
			 "      \"word\" : \"increíble\"\n    }],\n  \"text\" : \"hola a todos increíble\"\n}";
	assert(tt_vosk_json(&l, js, 10.0) == 4);
	assert(l.n == 4 && strcmp(l.p[0].texto, "HOLA") == 0 && l.p[3].ini > 12.4 && l.p[3].ini < 12.6);

	tt_grupo *g;
	int ng = tt_agrupar(&l, 5, 34, 0.45, &g);
	assert(ng == 2); /* la pausa de 1,1 s corta el grupo */
	assert(g[0].num == 3 && g[1].num == 1);
	free(g);
	ng = tt_agrupar(&l, 1, 16, 0.45, &g);
	assert(ng == 4);
	free(g);
	ng = tt_agrupar(&l, 2, 16, 0.45, &g);
	assert(ng == 3 && g[0].num == 2);
	FILE *f = tmpfile();
	assert(tt_escribir_srt(f, &l, g, ng) == 0);
	rewind(f);
	char buf[256] = {0};
	if (fread(buf, 1, sizeof(buf) - 1, f) == 0)
		return 1;
	assert(strstr(buf, "00:00:10,300 --> ") && strstr(buf, "HOLA A"));
	fclose(f);

	/* corregir: mismo numero de palabras = mismos tiempos; otro numero = repartidos; vacio = fuera */
	f = tmpfile();
	FILE *c = tmpfile();
	assert(tt_guardar_palabras(f, &l, g, ng) == 0);
	rewind(f);
	tt_lista l2 = {0}, l3 = {0};
	tt_grupo *g2, *g3;
	assert(tt_leer_palabras(f, &l2, &g2) == 3 && l2.n == 4 && g2[0].num == 2);
	assert(l2.p[3].ini > 12.49 && l2.p[3].ini < 12.51);
	tt_corregir_grupo(c, &l2, &g2[0], 0, "hola ñu");
	tt_corregir_grupo(c, &l2, &g2[1], 1, "  ");
	tt_corregir_grupo(c, &l2, &g2[2], 2, "es muy increíble");
	rewind(c);
	assert(tt_leer_palabras(c, &l3, &g3) == 2 && l3.n == 5 && g3[1].num == 3);
	assert(!strcmp(l3.p[1].texto, "ÑU") && l3.p[1].ini == l2.p[1].ini);
	assert(!strcmp(l3.p[4].texto, "INCREÍBLE") && l3.p[4].fin > 13.09 && l3.p[4].fin < 13.11);
	assert(l3.p[2].ini == l2.p[3].ini && l3.p[3].ini == l3.p[2].fin);
	fclose(f);
	fclose(c);
	free(g2);
	free(g3);
	tt_lista_liberar(&l2);
	tt_lista_liberar(&l3);
	free(g);
	tt_lista_liberar(&l);
	puts("test_subtitulos: OK");
	return 0;
}
