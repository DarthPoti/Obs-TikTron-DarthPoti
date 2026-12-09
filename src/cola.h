/* TikTron by DarthPoti - cola de clips por convertir
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>

enum tk_estado { TK_EN_COLA, TK_TRABAJANDO, TK_LISTO, TK_ERROR, TK_CANCELADO, TK_PENDIENTE };

void tk_cola_iniciar(void);
void tk_cola_parar(void); /* al cerrar OBS: mata el trabajador y espera al hilo */

/* Pone un clip en la cola con los ajustes de ahora.
 * modo: NULL = el de los ajustes. cam_rel: recuadro de la webcam (o NULL).
 * espera_ms: retraso antes de empezar (el archivo puede estar renombrandose).
 * Devuelve el id del trabajo (0 si no). */
int tk_cola_anadir(const char *ruta, const char *modo, const float *cam_rel, int espera_ms);
/* Lo apunta sin convertir (opcion «solo los que yo elija»): se convierte con «Rehacer». */
int tk_cola_pendiente(const char *ruta, const char *modo, const float *cam_rel);

/* Filas para el panel: "id\testado\tnombre\tprogreso\tsalida\n"... */
size_t tk_cola_filas(char *buf, size_t cap);
void tk_cola_cancelar(int id);
void tk_cola_rehacer(int id);
const char *tk_estado_texto(enum tk_estado e);

/* El directo ha empezado o acabado (para «esperar a que acabe»). */
void tk_cola_directo(bool en_directo);
