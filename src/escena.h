/* TikTron by DarthPoti - donde esta la webcam en la escena
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <util/dstr.h>

/* Recuadro de la webcam en la escena en directo, en fracciones del lienzo
 * (x, y, ancho, alto). nombre_fuente: la elegida por el usuario o NULL/""
 * para buscar sola una camara. Llamar desde el hilo de la interfaz. */
bool tk_escena_camara(const char *nombre_fuente, float rel[4]);

/* Nombres de las fuentes de camara, separados por '\n' (bfree). */
char *tk_escena_lista_camaras(void);
