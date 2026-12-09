/*
 * TikTron by DarthPoti - plugin de OBS que convierte tus clips en videos
 * verticales 9:16 con subtitulos automaticos para TikTok, Shorts y Reels
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <obs-module.h>
#include "version.h"
#include "updater.h"
#include "guide.h"
#include "tiktron.h"
#include "qtbridge.h"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("tiktron", "es-ES")
OBS_MODULE_AUTHOR("DarthPoti")

const char *obs_module_name(void)
{
	return "TikTron";
}

const char *obs_module_description(void)
{
	return "TikTron by DarthPoti: convierte tus clips en videos verticales con subtitulos para TikTok, Shorts y Reels";
}

bool obs_module_load(void)
{
	tk_pin_module();
	blog(LOG_INFO, "[TikTron] by DarthPoti, version %s cargado", TIKTRON_VERSION);
	return true;
}

void obs_module_post_load(void)
{
	tk_init();
	tiktron_guide_init();
	tiktron_updater_init();
}

void obs_module_unload(void)
{
	tk_shutdown();
	tiktron_guide_shutdown();
	tk_menu_shutdown();
	tiktron_updater_shutdown();
}
