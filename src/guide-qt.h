/*
 * TikTron by DarthPoti - ventana de la guia (Qt)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Interfaz en C para la ventana de la guia. En macOS y Linux se compila
 * dentro del plugin; en Windows va en tiktron-guia.dll (compilada con
 * MSVC, como el Qt de OBS) y el plugin la carga al abrir la guia.
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) && defined(CT_GUIDE_DLL)
#define CT_GUIDE_API __declspec(dllexport)
#else
#define CT_GUIDE_API
#endif

struct ct_guide_page {
	const char *chip;  /* "Paso 2 de 7", "Novedades"... */
	const char *title; /* titulo grande */
	const char *text;  /* texto (\n = salto de linea) */
	const char *image; /* ruta a un .png (puede ser NULL) */
};

struct ct_guide_labels {
	const char *window_title;
	const char *prev;   /* "Atras" */
	const char *next;   /* "Siguiente" */
	const char *close;  /* "Cerrar guia" */
	const char *done;   /* "Entendido" (ultimo paso) */
	const char *footer; /* "TikTron 1.0.1 by DarthPoti" */
};

#define CT_GUIDE_ABI 2

/* Abre (o trae al frente) la ventana de la guia. parent = ventana principal
 * de OBS (obs_frontend_get_main_window). Llamar desde el hilo de la
 * interfaz. Copia todos los textos. Devuelve 1 si la ha mostrado. */
CT_GUIDE_API int ct_guide_qt_show(int abi, void *parent, const struct ct_guide_labels *labels,
				  const struct ct_guide_page *pages, int count, int start);
typedef int (*ct_guide_qt_show_fn)(int abi, void *parent, const struct ct_guide_labels *labels,
				   const struct ct_guide_page *pages, int count, int start);

/* Submenu compartido «CodePoti» en Herramientas (norma de todos los plugins
 * by DarthPoti). El primer plugin que llega crea Herramientas › CodePoti
 * (QMenu con objectName "CodePotiMenu", al principio de Herramientas y con
 * un separador); los demas lo encuentran por ese nombre. Dentro, cada plugin
 * tiene su submenu (objectName "CodePoti.<Plugin>", p. ej.
 * "CodePoti.TikTron"), en orden alfabetico. Llamar desde el hilo de
 * la interfaz. checked: -1 = accion normal; 0/1 = casilla. Devuelve un
 * identificador de la accion (para ct_codepoti_menu_check) o NULL. */
typedef void (*ct_menu_cb)(void *data);
CT_GUIDE_API void *ct_codepoti_menu_add(int abi, void *main_window, const char *plugin_id,
					const char *plugin_title, const char *text, int checked,
					ct_menu_cb cb, void *data);
typedef void *(*ct_codepoti_menu_add_fn)(int abi, void *main_window, const char *plugin_id,
					 const char *plugin_title, const char *text, int checked,
					 ct_menu_cb cb, void *data);
CT_GUIDE_API void ct_codepoti_menu_check(void *action, int checked);
typedef void (*ct_codepoti_menu_check_fn)(void *action, int checked);
/* Al cerrar OBS (OBS_FRONTEND_EVENT_EXIT): quita el submenu del plugin y
 * CodePoti si se queda vacio. */
CT_GUIDE_API void ct_codepoti_menu_remove(int abi, void *main_window, const char *plugin_title);
typedef void (*ct_codepoti_menu_remove_fn)(int abi, void *main_window, const char *plugin_title);

/* ---- Panel del plugin: pestanas «Ajustes» y «Clips» (TikTron) ---- */
enum ct_field_type { CT_F_INFO, CT_F_CHECK, CT_F_COMBO, CT_F_TEXT, CT_F_COLOR, CT_F_FOLDER, CT_F_GROUP };

struct ct_panel_field {
	int type;            /* ct_field_type */
	const char *key;     /* clave del ajuste */
	const char *label;
	const char *help;    /* texto pequeno debajo (o NULL) */
	const char *options; /* COMBO: "valor|Texto\nvalor|Texto" */
};

struct ct_panel_desc {
	const char *window_title, *footer, *tab_settings, *tab_clips;
	const char *col_state, *col_clip, *col_progress;
	const char *btn_convert_file, *btn_open_folder, *btn_open_video, *btn_redo, *btn_cancel, *btn_edit;
	const char *file_dialog_title, *file_filter, *empty;
	const struct ct_panel_field *fields;
	int nfields;
	/* ventana «Editar clip»: valores con get_value("clip:<id>:<clave>"), y
	 * "clip:<id>:subs" = lineas "m:ss\ttexto\n". Al guardar: accion "editar"
	 * con "<id>\n" + "clave\tvalor\n"... + "sub\tN\ttexto\n"... */
	const char *edit_title, *edit_save, *edit_cancel, *edit_subs, *edit_subs_help, *edit_subs_empty;
	const struct ct_panel_field *edit_fields;
	int nedit;
	/* llamadas al plugin, siempre desde el hilo de la interfaz */
	int (*get_value)(const char *key, char *buf, int cap, void *data);
	void (*set_value)(const char *key, const char *value, void *data);
	/* filas: "id\testado\tnombre\tprogreso\tsalida\teditable\n" */
	int (*get_rows)(char *buf, int cap, void *data);
	/* "convertir" (ruta), "carpeta", "abrir" (ruta), "rehacer" (id), "cancelar" (id) */
	void (*action)(const char *action, const char *arg, void *data);
	void *data;
	int start_tab; /* 0 ajustes, 1 clips, 2 clips y editar el mas reciente */
};

CT_GUIDE_API int ct_panel_qt_show(int abi, void *parent, const struct ct_panel_desc *d);
typedef int (*ct_panel_qt_show_fn)(int abi, void *parent, const struct ct_panel_desc *d);

#ifdef __cplusplus
}
#endif
