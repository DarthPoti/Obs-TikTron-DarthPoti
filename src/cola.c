/* TikTron by DarthPoti - cola de clips por convertir
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Un solo hilo propio va sacando clips de la cola y lanza el trabajador
 * para cada uno (de uno en uno, con prioridad baja). El hilo nunca llama a
 * OBS con el cerrojo de la cola cogido y al cerrar OBS se mata al
 * trabajador antes de esperar al hilo: no hay forma de que OBS se cuelgue. */
#include <obs-module.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <util/threading.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include "cola.h"
#include "ajustes.h"
#include "proceso.h"
#include "rutas.h"
#include "../worker/subtitulos.h"

#define MAX_TRABAJOS 64

typedef struct {
	int id;
	enum tk_estado estado;
	char entrada[1024];
	char salida[1024];
	char modo[16];
	float cam[4];
	bool hay_cam;
	float progreso;
	char mensaje[200];
	uint64_t no_antes; /* os_gettime_ns */
	tk_ajustes aj;
	char palabras[64]; /* archivo de palabras en plugin_config/tiktron/clips */
	bool corregido;    /* ese archivo manda: no se vuelve a transcribir */
	bool editado;      /* tiene ajustes propios (Editar) */
} trabajo;

static trabajo trabajos[MAX_TRABAJOS];
static int num_trabajos = 0;
static int siguiente_id = 1;
static pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;
static os_event_t *hay_trabajo = NULL;
static pthread_t hilo;
static volatile bool hilo_vivo = false;
static volatile bool salir = false;
static volatile bool en_directo = false;
static tk_proceso *actual = NULL; /* protegido por mtx */
static int id_actual = 0;
static int cancelado_id = 0; /* protegido por mtx */

const char *tk_estado_texto(enum tk_estado e)
{
	switch (e) {
	case TK_EN_COLA:
		return obs_module_text("Estado.Cola");
	case TK_TRABAJANDO:
		return obs_module_text("Estado.Trabajando");
	case TK_LISTO:
		return obs_module_text("Estado.Listo");
	case TK_ERROR:
		return obs_module_text("Estado.Error");
	case TK_PENDIENTE:
		return obs_module_text("Estado.Pendiente");
	default:
		return obs_module_text("Estado.Cancelado");
	}
}

static const char *nombre_archivo(const char *ruta)
{
	const char *a = strrchr(ruta, '/'), *b = strrchr(ruta, '\\');
	const char *n = a > b ? a : b;
	return n ? n + 1 : ruta;
}

static void salida_para(const char *entrada, char *out, size_t cap)
{
	char *dir = tk_ajustes_carpeta_salida();
	os_mkdirs(dir);
	char base[512];
	snprintf(base, sizeof(base), "%s", nombre_archivo(entrada));
	char *punto = strrchr(base, '.');
	if (punto)
		*punto = 0;
	snprintf(out, cap, "%s/%s_vertical.mp4", dir, base);
	/* no pisar uno anterior */
	for (int i = 2; os_file_exists(out) && i < 100; i++)
		snprintf(out, cap, "%s/%s_vertical_%d.mp4", dir, base, i);
	bfree(dir);
}

/* ---------- archivos de palabras y lista guardada ---------- */
static pthread_mutex_t mtx_disco = PTHREAD_MUTEX_INITIALIZER;

static char *ruta_palabras(const char *nombre)
{
	struct dstr d = {0};
	dstr_printf(&d, "clips/%s", nombre);
	char *r = obs_module_config_path(d.array);
	dstr_free(&d);
	return r;
}

/* fopen con ruta UTF-8 (sin os_fopen: en Windows su FILE es del CRT de OBS) */
static FILE *abrir(const char *ruta, const char *modo)
{
#ifdef _WIN32
	wchar_t *w = NULL, m[8];
	FILE *f = NULL;
	if (os_utf8_to_wcs_ptr(ruta, 0, &w) && w && MultiByteToWideChar(CP_UTF8, 0, modo, -1, m, 8))
		f = _wfopen(w, m);
	bfree(w);
	return f;
#else
	return fopen(ruta, modo);
#endif
}

static void borrar_palabras(const char *nombre)
{
	if (!*nombre)
		return;
	char *r = ruta_palabras(nombre);
	if (r)
		os_unlink(r);
	bfree(r);
}

static const char *const CLAVES[] = {"esperar_fin", "camara",     "subtitulos", "palabras", "estilo",
				     "tono",        "idioma",     "fps",        "marca",    "texto",
				     "texto_pos",   "texto_estilo", "texto_seg", "cam_pos",  "cam_alto"};
#define NUM_CLAVES (sizeof(CLAVES) / sizeof(*CLAVES))

/* La lista sobrevive al cierre de OBS (para poder editar clips de otro dia).
 * Lo que estaba a medias se guarda como «Sin convertir». */
static void guardar_lista(void)
{
	pthread_mutex_lock(&mtx_disco);
	obs_data_array_t *arr = obs_data_array_create();
	pthread_mutex_lock(&mtx);
	for (int i = 0; i < num_trabajos; i++) {
		trabajo *t = &trabajos[i];
		obs_data_t *d = obs_data_create(), *aj = obs_data_create();
		int e = t->estado == TK_EN_COLA || t->estado == TK_TRABAJANDO ? TK_PENDIENTE : t->estado;
		obs_data_set_int(d, "estado", e);
		obs_data_set_string(d, "entrada", t->entrada);
		obs_data_set_string(d, "salida", e == TK_LISTO ? t->salida : "");
		obs_data_set_string(d, "modo", t->modo);
		obs_data_set_string(d, "mensaje", t->mensaje);
		obs_data_set_string(d, "palabras", t->palabras);
		obs_data_set_bool(d, "corregido", t->corregido);
		obs_data_set_bool(d, "editado", t->editado);
		if (t->hay_cam) {
			static const char *const n[] = {"x", "y", "w", "h"};
			obs_data_t *c = obs_data_create();
			for (int k = 0; k < 4; k++)
				obs_data_set_double(c, n[k], t->cam[k]);
			obs_data_set_obj(d, "cam", c);
			obs_data_release(c);
		}
		for (size_t k = 0; k < NUM_CLAVES; k++) {
			char *v = tk_ajustes_valor_de(&t->aj, CLAVES[k]);
			obs_data_set_string(aj, CLAVES[k], v);
			bfree(v);
		}
		obs_data_set_obj(d, "ajustes", aj);
		obs_data_array_push_back(arr, d);
		obs_data_release(aj);
		obs_data_release(d);
	}
	pthread_mutex_unlock(&mtx);
	obs_data_t *raiz = obs_data_create();
	obs_data_set_array(raiz, "clips", arr);
	char *ruta = obs_module_config_path("clips.json");
	if (ruta)
		obs_data_save_json_safe(raiz, ruta, "tmp", "bak");
	bfree(ruta);
	obs_data_release(raiz);
	obs_data_array_release(arr);
	pthread_mutex_unlock(&mtx_disco);
}

static void cargar_lista(void)
{
	char *dir = obs_module_config_path("clips");
	if (dir)
		os_mkdirs(dir);
	bfree(dir);
	char *ruta = obs_module_config_path("clips.json");
	obs_data_t *raiz = ruta && os_file_exists(ruta) ? obs_data_create_from_json_file(ruta) : NULL;
	bfree(ruta);
	if (!raiz)
		return;
	obs_data_array_t *arr = obs_data_get_array(raiz, "clips");
	size_t n = arr ? obs_data_array_count(arr) : 0;
	pthread_mutex_lock(&mtx);
	for (size_t i = 0; i < n && num_trabajos < MAX_TRABAJOS; i++) {
		obs_data_t *d = obs_data_array_item(arr, i);
		trabajo t = {0};
		int e = (int)obs_data_get_int(d, "estado");
		t.estado = e >= TK_LISTO && e <= TK_PENDIENTE ? (enum tk_estado)e : TK_PENDIENTE;
		t.progreso = t.estado == TK_LISTO ? 1.0f : 0.0f;
		snprintf(t.entrada, sizeof(t.entrada), "%s", obs_data_get_string(d, "entrada"));
		snprintf(t.salida, sizeof(t.salida), "%s", obs_data_get_string(d, "salida"));
		snprintf(t.mensaje, sizeof(t.mensaje), "%s", obs_data_get_string(d, "mensaje"));
		/* solo un nombre, nunca una ruta */
		const char *pal = obs_data_get_string(d, "palabras");
		if (!strpbrk(pal, "/\\"))
			snprintf(t.palabras, sizeof(t.palabras), "%s", pal);
		t.corregido = obs_data_get_bool(d, "corregido") && t.palabras[0];
		t.editado = obs_data_get_bool(d, "editado");
		obs_data_t *c = obs_data_get_obj(d, "cam");
		if (c) {
			t.cam[0] = (float)obs_data_get_double(c, "x");
			t.cam[1] = (float)obs_data_get_double(c, "y");
			t.cam[2] = (float)obs_data_get_double(c, "w");
			t.cam[3] = (float)obs_data_get_double(c, "h");
			t.hay_cam = true;
			obs_data_release(c);
		}
		tk_ajustes_copia(&t.aj);
		if (tk_ajustes_poner_en(&t.aj, "modo", obs_data_get_string(d, "modo")))
			snprintf(t.modo, sizeof(t.modo), "%s", t.aj.modo);
		else
			strcpy(t.modo, "camara");
		obs_data_t *aj = obs_data_get_obj(d, "ajustes");
		for (size_t k = 0; aj && k < NUM_CLAVES; k++)
			if (obs_data_has_user_value(aj, CLAVES[k]))
				tk_ajustes_poner_en(&t.aj, CLAVES[k], obs_data_get_string(aj, CLAVES[k]));
		obs_data_release(aj);
		obs_data_release(d);
		if (!t.entrada[0])
			continue;
		t.id = siguiente_id++;
		trabajos[num_trabajos++] = t;
	}
	pthread_mutex_unlock(&mtx);
	obs_data_array_release(arr);
	obs_data_release(raiz);
}

/* mete el trabajo en la lista. Devuelve su id (0 si no cabe) */
static int meter(trabajo *t)
{
	char olvidar[64] = "";
	pthread_mutex_lock(&mtx);
	if (num_trabajos == MAX_TRABAJOS) {
		/* se olvida el mas antiguo que ya haya terminado */
		int quitar = -1;
		for (int i = 0; i < num_trabajos && quitar < 0; i++)
			if (trabajos[i].estado >= TK_LISTO)
				quitar = i;
		if (quitar < 0) {
			pthread_mutex_unlock(&mtx);
			blog(LOG_WARNING, "[TikTron] cola llena, se ignora %s", t->entrada);
			return 0;
		}
		snprintf(olvidar, sizeof(olvidar), "%s", trabajos[quitar].palabras);
		memmove(&trabajos[quitar], &trabajos[quitar + 1],
			sizeof(trabajo) * (size_t)(num_trabajos - quitar - 1));
		num_trabajos--;
	}
	t->id = siguiente_id++;
	if (!t->palabras[0])
		snprintf(t->palabras, sizeof(t->palabras), "%lld-%d.txt", (long long)time(NULL), t->id);
	trabajos[num_trabajos++] = *t;
	pthread_mutex_unlock(&mtx);
	borrar_palabras(olvidar);
	blog(LOG_INFO, "[TikTron] clip %s (%s): %s", t->estado == TK_PENDIENTE ? "apuntado" : "en cola", t->modo,
	     nombre_archivo(t->entrada));
	guardar_lista();
	if (hay_trabajo)
		os_event_signal(hay_trabajo);
	return t->id;
}

static int anadir(const char *ruta, const char *modo, const float *cam_rel, int espera_ms, bool pendiente)
{
	if (!ruta || !*ruta)
		return 0;
	trabajo t = {0};
	snprintf(t.entrada, sizeof(t.entrada), "%s", ruta);
	tk_ajustes_copia(&t.aj);
	snprintf(t.modo, sizeof(t.modo), "%s", modo ? modo : t.aj.modo);
	if (cam_rel) {
		memcpy(t.cam, cam_rel, sizeof(t.cam));
		t.hay_cam = true;
	}
	t.no_antes = os_gettime_ns() + (uint64_t)espera_ms * 1000000ULL;
	t.estado = pendiente ? TK_PENDIENTE : TK_EN_COLA;

	pthread_mutex_lock(&mtx);
	for (int i = 0; i < num_trabajos; i++) {
		if (strcmp(trabajos[i].entrada, ruta) == 0 &&
		    (trabajos[i].estado == TK_EN_COLA || trabajos[i].estado == TK_TRABAJANDO)) {
			int id = trabajos[i].id;
			pthread_mutex_unlock(&mtx);
			return id; /* ya estaba */
		}
	}
	pthread_mutex_unlock(&mtx);
	return meter(&t);
}

/* ---------- editar un clip ---------- */
static bool copiar_trabajo(int id, trabajo *out)
{
	bool hay = false;
	pthread_mutex_lock(&mtx);
	for (int i = 0; i < num_trabajos && !hay; i++)
		if (trabajos[i].id == id) {
			*out = trabajos[i];
			hay = true;
		}
	pthread_mutex_unlock(&mtx);
	return hay;
}

int tk_cola_ultimo(void)
{
	pthread_mutex_lock(&mtx);
	int id = num_trabajos ? trabajos[num_trabajos - 1].id : 0;
	pthread_mutex_unlock(&mtx);
	return id;
}

static int leer_palabras(const trabajo *t, tt_lista *l, tt_grupo **g)
{
	*g = NULL;
	char *ruta = t->palabras[0] ? ruta_palabras(t->palabras) : NULL;
	FILE *f = ruta ? abrir(ruta, "rb") : NULL;
	bfree(ruta);
	if (!f)
		return -1;
	int n = tt_leer_palabras(f, l, g);
	fclose(f);
	return n;
}

char *tk_cola_valor(int id, const char *clave)
{
	trabajo t;
	if (!copiar_trabajo(id, &t))
		return bstrdup("");
	if (!strcmp(clave, "modo"))
		return bstrdup(t.modo);
	if (!strcmp(clave, "nombre"))
		return bstrdup(nombre_archivo(t.entrada));
	if (strcmp(clave, "subs") != 0)
		return tk_ajustes_valor_de(&t.aj, clave);
	struct dstr d = {0};
	tt_lista l = {0};
	tt_grupo *g;
	int ng = t.aj.subtitulos ? leer_palabras(&t, &l, &g) : -1;
	for (int k = 0; k < ng; k++) {
		int s = (int)g[k].ini;
		dstr_catf(&d, "%d:%02d\t", s / 60, s % 60);
		for (int j = 0; j < g[k].num; j++)
			dstr_catf(&d, "%s%s", j ? " " : "", l.p[g[k].primera + j].texto);
		dstr_cat_ch(&d, '\n');
	}
	if (ng >= 0)
		free(g);
	tt_lista_liberar(&l);
	return d.array ? d.array : bstrdup("");
}

/* escribe en t->palabras un archivo nuevo con los grupos corregidos */
static void corregir(trabajo *t, char **subs, int nsubs)
{
	tt_lista l = {0};
	tt_grupo *g = NULL;
	int ng = leer_palabras(t, &l, &g);
	t->palabras[0] = 0;
	t->corregido = false;
	if (ng >= 0) {
		static int serie = 0; /* solo desde el hilo de la interfaz */
		snprintf(t->palabras, sizeof(t->palabras), "%lld-e%d.txt", (long long)time(NULL),
			 ++serie);
		char *ruta = ruta_palabras(t->palabras);
		FILE *f = ruta ? abrir(ruta, "wb") : NULL;
		if (f) {
			for (int k = 0; k < ng; k++) {
				struct dstr igual = {0};
				for (int j = 0; j < g[k].num; j++)
					dstr_catf(&igual, "%s ", l.p[g[k].primera + j].texto);
				tt_corregir_grupo(f, &l, &g[k], k, k < nsubs && subs[k] ? subs[k] : igual.array);
				dstr_free(&igual);
			}
			t->corregido = fclose(f) == 0;
		}
		if (!t->corregido)
			t->palabras[0] = 0;
		bfree(ruta);
	}
	free(g);
	tt_lista_liberar(&l);
}

void tk_cola_editar(int id, const char *cambios)
{
	trabajo t;
	if (!cambios || !copiar_trabajo(id, &t) || t.estado == TK_EN_COLA || t.estado == TK_TRABAJANDO)
		return;
	char **subs = NULL;
	int nsubs = 0;
	char *copia = bstrdup(cambios);
	for (char *lin = copia; lin && *lin;) {
		char *sig = strchr(lin, '\n');
		if (sig)
			*sig++ = 0;
		char *v = strchr(lin, '\t');
		if (v) {
			*v++ = 0;
			if (!strcmp(lin, "sub")) {
				char *txt = strchr(v, '\t');
				int k = atoi(v);
				if (txt && k >= 0 && k < 5000) {
					if (k >= nsubs) {
						subs = brealloc(subs, sizeof(char *) * (size_t)(k + 1));
						memset(subs + nsubs, 0, sizeof(char *) * (size_t)(k + 1 - nsubs));
						nsubs = k + 1;
					}
					subs[k] = txt + 1;
				}
			} else if (tk_ajustes_poner_en(&t.aj, lin, v) && !strcmp(lin, "modo")) {
				snprintf(t.modo, sizeof(t.modo), "%s", t.aj.modo);
			}
		}
		lin = sig;
	}
	const bool quitar = t.estado == TK_PENDIENTE; /* el apuntado pasa a ser este */
	corregir(&t, subs, nsubs);
	bfree(subs);
	bfree(copia);
	t.editado = true;
	t.estado = TK_EN_COLA;
	t.aj.esperar_fin = false; /* lo pide el usuario ahora */
	t.progreso = 0;
	t.mensaje[0] = t.salida[0] = 0;
	t.no_antes = 0;
	/* el video de antes no se toca */
	if (!meter(&t) || !quitar)
		return;
	char olvidar[64] = "";
	pthread_mutex_lock(&mtx);
	for (int i = 0; i < num_trabajos; i++)
		if (trabajos[i].id == id) {
			snprintf(olvidar, sizeof(olvidar), "%s", trabajos[i].palabras);
			memmove(&trabajos[i], &trabajos[i + 1], sizeof(trabajo) * (size_t)(num_trabajos - i - 1));
			num_trabajos--;
			break;
		}
	pthread_mutex_unlock(&mtx);
	borrar_palabras(olvidar);
	guardar_lista();
}

int tk_cola_anadir(const char *ruta, const char *modo, const float *cam_rel, int espera_ms)
{
	return anadir(ruta, modo, cam_rel, espera_ms, false);
}

int tk_cola_pendiente(const char *ruta, const char *modo, const float *cam_rel)
{
	return anadir(ruta, modo, cam_rel, 0, true);
}

size_t tk_cola_filas(char *buf, size_t cap)
{
	struct dstr d = {0};
	pthread_mutex_lock(&mtx);
	for (int i = num_trabajos - 1; i >= 0; i--) {
		trabajo *t = &trabajos[i];
		const char *estado = tk_estado_texto(t->estado);
		if (t->estado == TK_EN_COLA && t->aj.esperar_fin && en_directo)
			estado = obs_module_text("Estado.EsperaDirecto");
		dstr_catf(&d, "%d\t%s%s%s\t%s\t%d\t%s\t%d\n", t->id, estado, t->mensaje[0] ? ": " : "", t->mensaje,
			  nombre_archivo(t->entrada), (int)(t->progreso * 100.0f + 0.5f),
			  t->estado == TK_LISTO ? t->salida : "",
			  t->estado != TK_EN_COLA && t->estado != TK_TRABAJANDO);
	}
	pthread_mutex_unlock(&mtx);
	size_t n = d.len < cap - 1 ? d.len : cap - 1;
	if (cap) {
		if (d.array)
			memcpy(buf, d.array, n);
		buf[n] = 0;
	}
	dstr_free(&d);
	return n;
}

void tk_cola_cancelar(int id)
{
	pthread_mutex_lock(&mtx);
	for (int i = 0; i < num_trabajos; i++) {
		if (trabajos[i].id != id)
			continue;
		if (trabajos[i].estado == TK_EN_COLA || trabajos[i].estado == TK_PENDIENTE)
			trabajos[i].estado = TK_CANCELADO;
		else if (trabajos[i].estado == TK_TRABAJANDO && id_actual == id && actual) {
			cancelado_id = id;
			tk_proceso_matar(actual); /* el hilo lo marca como cancelado */
		}
		trabajos[i].mensaje[0] = 0;
	}
	pthread_mutex_unlock(&mtx);
	guardar_lista();
}

void tk_cola_rehacer(int id)
{
	char ruta[1024] = "";
	float cam[4];
	bool hay_cam = false;
	trabajo e;
	if (copiar_trabajo(id, &e) && e.editado && e.estado >= TK_LISTO && e.estado != TK_PENDIENTE) {
		tk_cola_editar(id, ""); /* conserva sus textos y correcciones */
		return;
	}
	pthread_mutex_lock(&mtx);
	for (int i = 0; i < num_trabajos; i++) {
		if (trabajos[i].id == id && trabajos[i].estado == TK_PENDIENTE) {
			/* «solo los que yo elija»: ahora si se convierte */
			trabajos[i].estado = TK_EN_COLA;
			pthread_mutex_unlock(&mtx);
			os_event_signal(hay_trabajo);
			return;
		}
		if (trabajos[i].id == id && trabajos[i].estado >= TK_LISTO) {
			snprintf(ruta, sizeof(ruta), "%s", trabajos[i].entrada);
			memcpy(cam, trabajos[i].cam, sizeof(cam));
			hay_cam = trabajos[i].hay_cam;
		}
	}
	pthread_mutex_unlock(&mtx);
	/* con los ajustes de ahora (por si se ha cambiado la disposicion) */
	if (ruta[0])
		tk_cola_anadir(ruta, NULL, hay_cam ? cam : NULL, 0);
}

void tk_cola_directo(bool v)
{
	en_directo = v;
	if (!v && hay_trabajo)
		os_event_signal(hay_trabajo);
}

/* El buffer de OBS o Clipatron pueden renombrar el clip justo despues de
 * guardarlo: si ya no esta, se busca el video mas reciente de esa carpeta. */
static time_t hora_modificacion(const char *p);

static bool buscar_renombrado(char *ruta, size_t cap)
{
	if (os_file_exists(ruta))
		return true;
	char dir[1024];
	snprintf(dir, sizeof(dir), "%s", ruta);
	char *a = strrchr(dir, '/'), *b = strrchr(dir, '\\');
	char *barra = a > b ? a : b;
	if (!barra)
		return false;
	*barra = 0;
	/* misma ruta con .mp4 (remux de Aitum) */
	char mp4[1024];
	snprintf(mp4, sizeof(mp4), "%s", ruta);
	char *punto = strrchr(mp4, '.');
	if (punto && (size_t)(punto - mp4) + 5 < sizeof(mp4)) {
		strcpy(punto, ".mp4");
		if (os_file_exists(mp4)) {
			snprintf(ruta, cap, "%s", mp4);
			return true;
		}
	}
	os_dir_t *d = os_opendir(dir);
	if (!d)
		return false;
	struct os_dirent *e;
	time_t mejor = 0;
	char elegido[1024] = "";
	time_t ahora = time(NULL);
	while ((e = os_readdir(d)) != NULL) {
		if (e->directory)
			continue;
		const char *ext = strrchr(e->d_name, '.');
		if (!ext || (astrcmpi(ext, ".mp4") && astrcmpi(ext, ".mkv") && astrcmpi(ext, ".mov") &&
			     astrcmpi(ext, ".flv")))
			continue;
		char p[1024];
		snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
		time_t m = hora_modificacion(p);
		if (m > mejor && ahora - m < 60) {
			mejor = m;
			snprintf(elegido, sizeof(elegido), "%s", p);
		}
	}
	os_closedir(d);
	if (!elegido[0])
		return false;
	snprintf(ruta, cap, "%s", elegido);
	return true;
}

/* hora de modificacion (segundos unix). Sin os_stat: en Windows su struct stat
 * es la del CRT de OBS y no coincide con la de MinGW. */
static time_t hora_modificacion(const char *p)
{
#ifdef _WIN32
	wchar_t *w = NULL;
	time_t r = 0;
	if (os_utf8_to_wcs_ptr(p, 0, &w) && w) {
		WIN32_FILE_ATTRIBUTE_DATA a;
		if (GetFileAttributesExW(w, GetFileExInfoStandard, &a)) {
			ULONGLONG t = ((ULONGLONG)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime;
			r = (time_t)(t / 10000000ULL - 11644473600ULL);
		}
	}
	bfree(w);
	return r;
#else
	struct stat st;
	return stat(p, &st) == 0 ? st.st_mtime : 0;
#endif
}

/* espera a que el archivo deje de crecer (lo puede estar escribiendo OBS) */
static void esperar_estable(const char *ruta)
{
	int64_t ant = -1;
	for (int i = 0; i < 40 && !salir; i++) {
		int64_t t = os_get_file_size(ruta);
		if (t > 0 && t == ant)
			return;
		ant = t;
		os_sleep_ms(250);
	}
}

static void ejecutar(trabajo *copia)
{
	tk_rutas r;
	tk_rutas_obtener(&r, copia->aj.idioma);
	char rel[96], fps[8], pal[8], seg[8], alto[8];
	char *pal_ruta = copia->palabras[0] ? ruta_palabras(copia->palabras) : NULL;
	const char *argv[64];
	int n = 0;
	argv[n++] = r.trabajador;
	argv[n++] = "--entrada";
	argv[n++] = copia->entrada;
	argv[n++] = "--salida";
	argv[n++] = copia->salida;
	argv[n++] = "--modo";
	argv[n++] = copia->modo;
	if (copia->hay_cam && strcmp(copia->modo, "camara") == 0) {
		snprintf(rel, sizeof(rel), "%.5f,%.5f,%.5f,%.5f", copia->cam[0], copia->cam[1], copia->cam[2],
			 copia->cam[3]);
		argv[n++] = "--cam-rel";
		argv[n++] = rel;
	}
	if (strcmp(copia->modo, "camara") == 0) {
		snprintf(alto, sizeof(alto), "%d", copia->aj.cam_alto);
		argv[n++] = "--cam-pos";
		argv[n++] = copia->aj.cam_pos;
		argv[n++] = "--cam-alto";
		argv[n++] = alto;
	}
	if (copia->aj.texto[0]) {
		snprintf(seg, sizeof(seg), "%d", copia->aj.texto_seg);
		argv[n++] = "--texto";
		argv[n++] = copia->aj.texto;
		argv[n++] = "--texto-pos";
		argv[n++] = copia->aj.texto_pos;
		argv[n++] = "--texto-estilo";
		argv[n++] = copia->aj.texto_estilo;
		argv[n++] = "--texto-seg";
		argv[n++] = seg;
	}
	argv[n++] = "--fuente";
	argv[n++] = r.fuente;
	char srt[1040];
	if (copia->aj.subtitulos) {
		argv[n++] = "--modelo";
		argv[n++] = r.modelo;
		snprintf(pal, sizeof(pal), "%d", copia->aj.palabras);
		argv[n++] = "--palabras";
		argv[n++] = pal;
		snprintf(srt, sizeof(srt), "%s", copia->salida);
		char *pt = strrchr(srt, '.');
		if (pt)
			strcpy(pt, ".srt");
		argv[n++] = "--srt";
		argv[n++] = srt;
		if (pal_ruta) {
			argv[n++] = copia->corregido ? "--leer-palabras" : "--guardar-palabras";
			argv[n++] = pal_ruta;
		}
	} else {
		argv[n++] = "--sin-subtitulos";
	}
	argv[n++] = "--estilo";
	argv[n++] = copia->aj.estilo;
	argv[n++] = "--tono";
	argv[n++] = copia->aj.tono;
	if (copia->aj.fps) {
		snprintf(fps, sizeof(fps), "%d", copia->aj.fps);
		argv[n++] = "--fps";
		argv[n++] = fps;
	}
	if (copia->aj.marca[0]) {
		argv[n++] = "--marca";
		argv[n++] = copia->aj.marca;
	}
	argv[n] = NULL;

	tk_proceso *p = tk_proceso_lanzar(argv, r.libs);
	bfree(pal_ruta);
	if (!p) {
		pthread_mutex_lock(&mtx);
		for (int i = 0; i < num_trabajos; i++)
			if (trabajos[i].id == copia->id) {
				trabajos[i].estado = TK_ERROR;
				snprintf(trabajos[i].mensaje, sizeof(trabajos[i].mensaje), "%s",
					 obs_module_text("Error.Lanzar"));
			}
		pthread_mutex_unlock(&mtx);
		blog(LOG_ERROR, "[TikTron] no se puede lanzar %s", r.trabajador);
		return;
	}
	pthread_mutex_lock(&mtx);
	actual = p;
	id_actual = copia->id;
	pthread_mutex_unlock(&mtx);
	if (salir)
		tk_proceso_matar(p);

	char linea[512], error[200] = "";
	bool listo = false;
	while (tk_proceso_linea(p, linea, sizeof(linea))) {
		float prog;
		if (sscanf(linea, "PROGRESO %f", &prog) == 1) {
			pthread_mutex_lock(&mtx);
			for (int i = 0; i < num_trabajos; i++)
				if (trabajos[i].id == copia->id)
					trabajos[i].progreso = prog;
			pthread_mutex_unlock(&mtx);
		} else if (strncmp(linea, "LISTO ", 6) == 0) {
			listo = true;
		} else if (strncmp(linea, "ERROR ", 6) == 0) {
			snprintf(error, sizeof(error), "%s", linea + 6);
			blog(LOG_WARNING, "[TikTron] %s", linea);
		} else if (strncmp(linea, "INFO ", 5) == 0 || strncmp(linea, "AVISO ", 6) == 0) {
			blog(LOG_INFO, "[TikTron] %s", linea);
		}
	}
	pthread_mutex_lock(&mtx);
	actual = NULL;
	id_actual = 0;
	pthread_mutex_unlock(&mtx);
	int code = tk_proceso_cerrar(p);

	pthread_mutex_lock(&mtx);
	for (int i = 0; i < num_trabajos; i++) {
		if (trabajos[i].id != copia->id)
			continue;
		if (listo && code == 0) {
			trabajos[i].estado = TK_LISTO;
			trabajos[i].progreso = 1;
			trabajos[i].mensaje[0] = 0;
		} else if (cancelado_id == copia->id) {
			trabajos[i].estado = TK_CANCELADO;
		} else if (salir) {
			trabajos[i].estado = TK_PENDIENTE; /* se podra convertir otro dia */
		} else {
			trabajos[i].estado = TK_ERROR;
			snprintf(trabajos[i].mensaje, sizeof(trabajos[i].mensaje), "%s",
				 error[0] ? error : obs_module_text("Error.Fallo"));
		}
	}
	cancelado_id = 0;
	pthread_mutex_unlock(&mtx);
	if (listo && code == 0) {
		blog(LOG_INFO, "[TikTron] vertical listo: %s", copia->salida);
	} else {
		/* a medias no sirve: salida_para() eligio un nombre que no existia */
		os_unlink(copia->salida);
		if (copia->aj.subtitulos)
			os_unlink(srt);
	}
}

static void *bucle(void *param)
{
	(void)param;
	os_set_thread_name("tiktron-cola");
	while (!salir) {
		trabajo copia;
		bool hay = false;
		uint64_t ahora = os_gettime_ns();
		pthread_mutex_lock(&mtx);
		for (int i = 0; i < num_trabajos; i++) {
			trabajo *t = &trabajos[i];
			if (t->estado != TK_EN_COLA || t->no_antes > ahora)
				continue;
			if (t->aj.esperar_fin && en_directo)
				continue;
			t->estado = TK_TRABAJANDO;
			t->progreso = 0;
			copia = *t;
			hay = true;
			break;
		}
		pthread_mutex_unlock(&mtx);
		if (!hay) {
			os_event_timedwait(hay_trabajo, 500);
			continue;
		}
		esperar_estable(copia.entrada);
		if (!buscar_renombrado(copia.entrada, sizeof(copia.entrada))) {
			pthread_mutex_lock(&mtx);
			for (int i = 0; i < num_trabajos; i++)
				if (trabajos[i].id == copia.id) {
					trabajos[i].estado = TK_ERROR;
					snprintf(trabajos[i].mensaje, sizeof(trabajos[i].mensaje), "%s",
						 obs_module_text("Error.NoArchivo"));
				}
			pthread_mutex_unlock(&mtx);
			continue;
		}
		salida_para(copia.entrada, copia.salida, sizeof(copia.salida));
		pthread_mutex_lock(&mtx);
		for (int i = 0; i < num_trabajos; i++)
			if (trabajos[i].id == copia.id) {
				snprintf(trabajos[i].entrada, sizeof(trabajos[i].entrada), "%s", copia.entrada);
				snprintf(trabajos[i].salida, sizeof(trabajos[i].salida), "%s", copia.salida);
			}
		pthread_mutex_unlock(&mtx);
		ejecutar(&copia);
		guardar_lista();
	}
	return NULL;
}

void tk_cola_iniciar(void)
{
	if (hilo_vivo)
		return;
	salir = false;
	cargar_lista();
	if (os_event_init(&hay_trabajo, OS_EVENT_TYPE_AUTO) != 0)
		return;
	if (pthread_create(&hilo, NULL, bucle, NULL) == 0)
		hilo_vivo = true;
}

void tk_cola_parar(void)
{
	if (!hilo_vivo)
		return;
	salir = true;
	pthread_mutex_lock(&mtx);
	if (actual)
		tk_proceso_matar(actual);
	pthread_mutex_unlock(&mtx);
	os_event_signal(hay_trabajo);
	pthread_join(hilo, NULL);
	hilo_vivo = false;
	guardar_lista();
	os_event_destroy(hay_trabajo);
	hay_trabajo = NULL;
}
