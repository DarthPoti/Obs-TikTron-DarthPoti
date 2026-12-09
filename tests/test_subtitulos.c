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
	free(g);
	tt_lista_liberar(&l);
	puts("test_subtitulos: OK");
	return 0;
}
