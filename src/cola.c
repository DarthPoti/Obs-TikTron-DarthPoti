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
			pthread_mutex_unlock(&mtx);
			return trabajos[i].id; /* ya estaba */
		}
	}
	if (num_trabajos == MAX_TRABAJOS) {
		/* se olvida el mas antiguo que ya haya terminado */
		int quitar = -1;
		for (int i = 0; i < num_trabajos && quitar < 0; i++)
			if (trabajos[i].estado >= TK_LISTO)
				quitar = i;
		if (quitar < 0) {
			pthread_mutex_unlock(&mtx);
			blog(LOG_WARNING, "[TikTron] cola llena, se ignora %s", ruta);
			return 0;
		}
		memmove(&trabajos[quitar], &trabajos[quitar + 1],
			sizeof(trabajo) * (size_t)(num_trabajos - quitar - 1));
		num_trabajos--;
	}
	t.id = siguiente_id++;
	trabajos[num_trabajos++] = t;
	pthread_mutex_unlock(&mtx);
	blog(LOG_INFO, "[TikTron] clip %s (%s): %s", pendiente ? "apuntado" : "en cola", t.modo, nombre_archivo(ruta));
	if (hay_trabajo)
		os_event_signal(hay_trabajo);
	return t.id;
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
		dstr_catf(&d, "%d\t%s%s%s\t%s\t%d\t%s\n", t->id, estado, t->mensaje[0] ? ": " : "", t->mensaje,
			  nombre_archivo(t->entrada), (int)(t->progreso * 100.0f + 0.5f),
			  t->estado == TK_LISTO ? t->salida : "");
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
}

void tk_cola_rehacer(int id)
{
	char ruta[1024] = "";
	float cam[4];
	bool hay_cam = false;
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
	char rel[96], fps[8], pal[8];
	const char *argv[40];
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
		} else if (salir || cancelado_id == copia->id) {
			trabajos[i].estado = TK_CANCELADO;
		} else {
			trabajos[i].estado = TK_ERROR;
			snprintf(trabajos[i].mensaje, sizeof(trabajos[i].mensaje), "%s",
				 error[0] ? error : obs_module_text("Error.Fallo"));
		}
	}
	cancelado_id = 0;
	pthread_mutex_unlock(&mtx);
	if (listo && code == 0)
		blog(LOG_INFO, "[TikTron] vertical listo: %s", copia->salida);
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
	}
	return NULL;
}

void tk_cola_iniciar(void)
{
	if (hilo_vivo)
		return;
	salir = false;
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
	os_event_destroy(hay_trabajo);
	hay_trabajo = NULL;
}
