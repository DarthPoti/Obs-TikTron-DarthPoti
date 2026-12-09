/* TikTron by DarthPoti - modo Aitum Vertical
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>

bool tk_aitum_instalado(void);
bool tk_aitum_backtrack_activo(void);
/* pide a Aitum que guarde su clip vertical (nombre sin extension, o NULL) */
bool tk_aitum_guardar(const char *nombre);
/* ruta del ultimo clip del Backtrack de Aitum */
bool tk_aitum_ultimo_clip(char *ruta, size_t cap);
