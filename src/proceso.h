/* TikTron by DarthPoti - lanzar el trabajador tiktron-render
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * El video se procesa en un programa aparte, con prioridad baja. Si se
 * cuelga o falla, OBS sigue como si nada: aqui solo se lanza, se lee su
 * salida linea a linea y se puede matar en cualquier momento. */
#pragma once
#include <stddef.h>

typedef struct tk_proceso tk_proceso;

/* argv[0] = ruta del ejecutable; argv termina en NULL.
 * rutas_libs: carpetas para buscar bibliotecas (PATH en Windows,
 * LD_LIBRARY_PATH en Linux, DYLD_FALLBACK_LIBRARY_PATH en macOS); puede ser NULL.
 * Devuelve NULL si no se ha podido lanzar. */
tk_proceso *tk_proceso_lanzar(const char *const *argv, const char *rutas_libs);

/* Lee una linea de la salida (sin el salto). Bloquea hasta que llega.
 * Devuelve 0 cuando el programa ha cerrado la salida. */
int tk_proceso_linea(tk_proceso *p, char *buf, size_t cap);

/* Termina el programa ya (no espera). Se puede llamar desde otro hilo. */
void tk_proceso_matar(tk_proceso *p);

/* Espera a que termine, libera todo y devuelve su codigo de salida. */
int tk_proceso_cerrar(tk_proceso *p);
