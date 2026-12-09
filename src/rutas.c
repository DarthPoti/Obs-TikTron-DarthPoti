/* TikTron by DarthPoti - donde estan el trabajador, el modelo y la fuente
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <obs-module.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <string.h>
#include <stdio.h>
#include "rutas.h"
#ifdef _WIN32
#include <windows.h>
#endif

static void dirname_de(const char *ruta, char *out, size_t cap)
{
	snprintf(out, cap, "%s", ruta ? ruta : "");
	char *a = strrchr(out, '/'), *b = strrchr(out, '\\');
	char *barra = a > b ? a : b;
	if (barra)
		*barra = 0;
}

static void absoluta(const char *rel, char *out, size_t cap)
{
	char *f = obs_module_file(rel);
	char *abs = f ? os_get_abs_path_ptr(f) : NULL;
	snprintf(out, cap, "%s", abs ? abs : (f ? f : ""));
	bfree(abs);
	bfree(f);
}

void tk_rutas_obtener(tk_rutas *r, const char *idioma)
{
	memset(r, 0, sizeof(*r));
	char modulo[1024];
	const char *bin = obs_get_module_binary_path(obs_current_module());
	char *bin_abs = bin ? os_get_abs_path_ptr(bin) : NULL;
	dirname_de(bin_abs ? bin_abs : bin, modulo, sizeof(modulo));
	bfree(bin_abs);
#ifdef _WIN32
	snprintf(r->trabajador, sizeof(r->trabajador), "%s/tiktron-render.exe", modulo);
	/* FFmpeg de OBS (bin/64bit, junto a obs64.exe) y libvosk.dll (junto al plugin) */
	wchar_t w[MAX_PATH];
	char exe[MAX_PATH * 3] = "";
	if (GetModuleFileNameW(NULL, w, MAX_PATH))
		WideCharToMultiByte(CP_UTF8, 0, w, -1, exe, sizeof(exe), NULL, NULL);
	char obsdir[1024];
	dirname_de(exe, obsdir, sizeof(obsdir));
	snprintf(r->libs, sizeof(r->libs), "%s;%s", obsdir, modulo);
	for (char *c = r->libs; *c; c++)
		if (*c == '/')
			*c = '\\';
	for (char *c = r->trabajador; *c; c++)
		if (*c == '/')
			*c = '\\';
#elif defined(__APPLE__)
	/* .../tiktron.plugin/Contents/MacOS/tiktron -> trabajador al lado */
	snprintf(r->trabajador, sizeof(r->trabajador), "%s/tiktron-render", modulo);
	/* FFmpeg de OBS: OBS.app/Contents/Frameworks */
	char *exe = os_get_executable_path_ptr("");
	snprintf(r->libs, sizeof(r->libs), "%s../Frameworks:%s:/Applications/OBS.app/Contents/Frameworks", exe ? exe : "",
		 modulo);
	bfree(exe);
#else
	snprintf(r->trabajador, sizeof(r->trabajador), "%s/tiktron-render", modulo);
	snprintf(r->libs, sizeof(r->libs), "%s", modulo);
#endif
	char rel[64];
	snprintf(rel, sizeof(rel), "modelos/%s", idioma && !strcmp(idioma, "en") ? "en" : "es");
	absoluta(rel, r->modelo, sizeof(r->modelo));
	absoluta("fuentes/Oswald-Bold.ttf", r->fuente, sizeof(r->fuente));
}
