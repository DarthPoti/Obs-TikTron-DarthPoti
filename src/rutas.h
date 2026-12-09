/* TikTron by DarthPoti - donde estan el trabajador, el modelo y la fuente
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

typedef struct {
	char trabajador[1024]; /* tiktron-render(.exe) */
	char modelo[1024];     /* modelo Vosk pequeno del idioma */
	char fuente[1024];     /* Oswald-Bold.ttf */
	char libs[2048];       /* carpetas con FFmpeg de OBS y libvosk */
} tk_rutas;

void tk_rutas_obtener(tk_rutas *r, const char *idioma);
