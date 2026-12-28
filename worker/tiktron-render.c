/* TikTron by DarthPoti - trabajador que convierte un clip a vertical 9:16
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Programa aparte (no corre dentro de OBS): si un clip raro o FFmpeg fallan,
 * OBS no se entera. El plugin lo lanza y lee su progreso por la salida:
 *   FASE transcribir|video   PROGRESO 0.42   LISTO <ruta>   ERROR <motivo>
 *
 * Pasos: 1) audio -> Vosk (palabras con tiempos)  2) grupos de subtitulos
 *        3) cada fotograma: disposicion 1080x1920 + subtitulos  4) H.264 + AAC
 */
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/opt.h>
#include <libavutil/imgutils.h>
#include <libavutil/audio_fifo.h>
#include <libavutil/time.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <signal.h>
#include <unistd.h>
#endif
#include "vosk_api.h"
#include "subtitulos.h"
#include "texto.h"

#ifndef VERSION_TT
#define VERSION_TT "1.0.0-beta.2"
#endif
#define OW 1080
#define OH 1920

enum modo { M_CAMARA, M_CENTRO, M_DESENFOQUE, M_AITUM };

typedef struct {
	int x, y, w, h;
} rect;

typedef struct {
	const char *entrada, *salida, *srt, *modelo, *fuente, *encoder;
	enum modo modo;
	rect cam, juego;
	int hay_cam, hay_juego;
	int palabras;
	float subs_y;
	uint8_t resalte[3];
	int resalte_propio; /* --resalte dado: manda sobre el tono */
	const char *estilo, *tono;
	double max_seg;
	int hilos;
	int sin_subs;
	int fps; /* 0 = los del clip (max 60) */
	const char *leer_pal, *guardar_pal; /* palabras ya corregidas / transcritas */
	const char *texto, *texto_pos, *texto_estilo; /* texto propio del clip */
	double texto_seg;                             /* 0 = todo el clip */
	int cam_abajo;
	int alto_cam; /* px */
	const char *marca;   /* texto pequeno arriba (marca del streamer) */
	float cam_rel[4], juego_rel[4]; /* recuadros en fracciones del clip */
	int hay_cam_rel, hay_juego_rel;
} opciones;

static double ahora(void)
{
	return av_gettime_relative() / 1e6;
}

/* lo que hay que borrar si nadie espera ya el video */
static AVFormatContext *a_medias = NULL;
static const char *borrar_video = NULL, *borrar_srt = NULL;

/* OBS se ha cerrado de golpe y ya no lee: no seguir gastando equipo ni dejar un video a medias */
static void abandonar(void)
{
	if (a_medias && a_medias->pb)
		avio_closep(&a_medias->pb);
	if (borrar_video)
		tt_borrar(borrar_video);
	if (borrar_srt)
		tt_borrar(borrar_srt);
	_Exit(3);
}

static void msg(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	putchar('\n');
	if (fflush(stdout) != 0 || ferror(stdout))
		abandonar();
}

static int fallo(const char *m)
{
	msg("ERROR %s", m);
	return 1;
}

static int leer_rect(const char *s, rect *r)
{
	return sscanf(s, "%d,%d,%d,%d", &r->x, &r->y, &r->w, &r->h) == 4 && r->w > 0 && r->h > 0;
}

static int leer_rel(const char *s, float r[4])
{
	return sscanf(s, "%f,%f,%f,%f", &r[0], &r[1], &r[2], &r[3]) == 4 && r[2] > 0.01f && r[3] > 0.01f;
}

/* recuadro en fracciones (0..1) -> pixeles del clip */
static rect de_rel(const float r[4], int w, int h)
{
	rect o = {(int)(r[0] * w), (int)(r[1] * h), (int)(r[2] * w), (int)(r[3] * h)};
	if (o.x < 0)
		o.x = 0;
	if (o.y < 0)
		o.y = 0;
	if (o.x + o.w > w)
		o.w = w - o.x;
	if (o.y + o.h > h)
		o.h = h - o.y;
	return o;
}

static int leer_color(const char *s, uint8_t c[3])
{
	unsigned v;
	if (*s == '#')
		s++;
	if (sscanf(s, "%6x", &v) != 1)
		return 0;
	c[0] = (uint8_t)(v >> 16);
	c[1] = (uint8_t)(v >> 8);
	c[2] = (uint8_t)v;
	return 1;
}

/* ------------------------------------------------------------------ */
/* 1) audio -> palabras                                                */
/* ------------------------------------------------------------------ */
static int transcribir(const opciones *o, tt_lista *lista, double *dur_audio)
{
	AVFormatContext *fmt = NULL;
	if (avformat_open_input(&fmt, o->entrada, NULL, NULL) < 0)
		return fallo("no se puede abrir el clip");
	avformat_find_stream_info(fmt, NULL);
	int ia = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
	if (ia < 0) {
		avformat_close_input(&fmt);
		msg("AVISO el clip no tiene audio: sin subtitulos");
		return 0;
	}
	AVStream *st = fmt->streams[ia];
	const AVCodec *dec = avcodec_find_decoder(st->codecpar->codec_id);
	AVCodecContext *dc = avcodec_alloc_context3(dec);
	avcodec_parameters_to_context(dc, st->codecpar);
	if (!dec || avcodec_open2(dc, dec, NULL) < 0) {
		avcodec_free_context(&dc);
		avformat_close_input(&fmt);
		return fallo("no se puede leer el audio");
	}
	SwrContext *swr = NULL;
	AVChannelLayout mono = AV_CHANNEL_LAYOUT_MONO;
	swr_alloc_set_opts2(&swr, &mono, AV_SAMPLE_FMT_S16, 16000, &dc->ch_layout, dc->sample_fmt, dc->sample_rate, 0,
			    NULL);
	if (!swr || swr_init(swr) < 0) {
		avcodec_free_context(&dc);
		avformat_close_input(&fmt);
		return fallo("no se puede convertir el audio");
	}

	vosk_set_log_level(-1);
	VoskModel *modelo = vosk_model_new(o->modelo);
	if (!modelo) {
		swr_free(&swr);
		avcodec_free_context(&dc);
		avformat_close_input(&fmt);
		return fallo("no se encuentra el modelo de voz");
	}
	VoskRecognizer *rec = vosk_recognizer_new(modelo, 16000.0f);
	vosk_recognizer_set_words(rec, 1);

	/* tiempos del audio relativos al principio del clip */
	int64_t inicio = fmt->start_time != AV_NOPTS_VALUE ? fmt->start_time : 0;
	double desfase = 0;
	int primero = 1;
	double dur = fmt->duration > 0 ? fmt->duration / (double)AV_TIME_BASE : 0;

	AVPacket *pkt = av_packet_alloc();
	AVFrame *fr = av_frame_alloc();
	int16_t buf[16000];
	double hecho = 0;
	while (av_read_frame(fmt, pkt) >= 0) {
		if (pkt->stream_index == ia && avcodec_send_packet(dc, pkt) >= 0) {
			while (avcodec_receive_frame(dc, fr) >= 0) {
				if (primero && fr->pts != AV_NOPTS_VALUE) {
					desfase = (fr->pts * av_q2d(st->time_base)) - inicio / (double)AV_TIME_BASE;
					primero = 0;
				}
				uint8_t *out[1] = {(uint8_t *)buf};
				int n = swr_convert(swr, out, 16000, (const uint8_t **)fr->extended_data, fr->nb_samples);
				if (n > 0 && vosk_recognizer_accept_waveform_s(rec, buf, n))
					tt_vosk_json(lista, vosk_recognizer_result(rec), desfase);
				hecho += fr->nb_samples / (double)dc->sample_rate;
				if (o->max_seg > 0 && hecho > o->max_seg)
					break;
			}
			if (dur > 0)
				msg("PROGRESO %.3f", 0.30 * fmin(1.0, hecho / dur));
		}
		av_packet_unref(pkt);
		if (o->max_seg > 0 && hecho > o->max_seg)
			break;
	}
	tt_vosk_json(lista, vosk_recognizer_final_result(rec), desfase);
	*dur_audio = hecho;

	vosk_recognizer_free(rec);
	vosk_model_free(modelo);
	av_frame_free(&fr);
	av_packet_free(&pkt);
	swr_free(&swr);
	avcodec_free_context(&dc);
	avformat_close_input(&fmt);
	return 0;
}

/* ------------------------------------------------------------------ */
/* 2) composicion                                                      */
/* ------------------------------------------------------------------ */
typedef struct {
	struct SwsContext *sws[4];
	uint8_t *peq;  /* fondo pequeno para desenfocar */
	uint8_t *peq2;
	int pw, ph;
} compositor;

/* recorta src (yuv420p) al rect r y lo escala a dst (RGB24) en (dx,dy,dw,dh) */
static void escalar_region(struct SwsContext **ctx, const AVFrame *src, rect r, uint8_t *dst, int dlinea, int dx,
			   int dy, int dw, int dh)
{
	r.x &= ~1;
	r.y &= ~1;
	r.w &= ~1;
	r.h &= ~1;
	if (r.x < 0)
		r.x = 0;
	if (r.y < 0)
		r.y = 0;
	if (r.x + r.w > src->width)
		r.w = (src->width - r.x) & ~1;
	if (r.y + r.h > src->height)
		r.h = (src->height - r.y) & ~1;
	if (r.w <= 0 || r.h <= 0 || dw <= 0 || dh <= 0)
		return;
	*ctx = sws_getCachedContext(*ctx, r.w, r.h, AV_PIX_FMT_YUV420P, dw, dh, AV_PIX_FMT_RGB24, SWS_BILINEAR, NULL,
				    NULL, NULL);
	if (!*ctx)
		return;
	const uint8_t *planos[4] = {src->data[0] + r.y * src->linesize[0] + r.x,
				    src->data[1] + (r.y / 2) * src->linesize[1] + r.x / 2,
				    src->data[2] + (r.y / 2) * src->linesize[2] + r.x / 2, NULL};
	uint8_t *d[4] = {dst + dy * dlinea + dx * 3, NULL, NULL, NULL};
	int dl[4] = {dlinea, 0, 0, 0};
	sws_scale(*ctx, planos, src->linesize, 0, r.h, d, dl);
}

/* el rect mas grande dentro de r con proporcion aw:ah, centrado */
static rect ajustar_proporcion(rect r, double aspecto)
{
	rect o = r;
	if ((double)r.w / r.h > aspecto) {
		o.w = (int)(r.h * aspecto);
		o.x = r.x + (r.w - o.w) / 2;
	} else {
		o.h = (int)(r.w / aspecto);
		o.y = r.y + (r.h - o.h) / 2;
	}
	return o;
}

static void caja_blur(uint8_t *a, uint8_t *tmp, int w, int h, int rad)
{
	/* horizontal a -> tmp, vertical tmp -> a (RGB24) */
	for (int y = 0; y < h; y++) {
		for (int c = 0; c < 3; c++) {
			int suma = 0, n = 0;
			for (int x = -rad; x <= rad; x++) {
				int xx = x < 0 ? 0 : (x >= w ? w - 1 : x);
				suma += a[(y * w + xx) * 3 + c];
				n++;
			}
			for (int x = 0; x < w; x++) {
				tmp[(y * w + x) * 3 + c] = (uint8_t)(suma / n);
				int sal = x - rad < 0 ? 0 : x - rad;
				int ent = x + rad + 1 >= w ? w - 1 : x + rad + 1;
				suma += a[(y * w + ent) * 3 + c] - a[(y * w + sal) * 3 + c];
			}
		}
	}
	for (int x = 0; x < w; x++) {
		for (int c = 0; c < 3; c++) {
			int suma = 0, n = 0;
			for (int y = -rad; y <= rad; y++) {
				int yy = y < 0 ? 0 : (y >= h ? h - 1 : y);
				suma += tmp[(yy * w + x) * 3 + c];
				n++;
			}
			for (int y = 0; y < h; y++) {
				a[(y * w + x) * 3 + c] = (uint8_t)(suma / n);
				int sal = y - rad < 0 ? 0 : y - rad;
				int ent = y + rad + 1 >= h ? h - 1 : y + rad + 1;
				suma += tmp[(ent * w + x) * 3 + c] - tmp[(sal * w + x) * 3 + c];
			}
		}
	}
}

static void fondo_desenfocado(compositor *c, const AVFrame *src, rect r, uint8_t *rgb)
{
	if (!c->peq) {
		c->pw = 108;
		c->ph = 192;
		c->peq = malloc((size_t)c->pw * c->ph * 3);
		c->peq2 = malloc((size_t)c->pw * c->ph * 3);
	}
	rect cub = ajustar_proporcion(r, (double)OW / OH);
	escalar_region(&c->sws[2], src, cub, c->peq, c->pw * 3, 0, 0, c->pw, c->ph);
	for (int k = 0; k < 3; k++)
		caja_blur(c->peq, c->peq2, c->pw, c->ph, 4);
	for (int i = 0; i < c->pw * c->ph * 3; i++)
		c->peq[i] = (uint8_t)(c->peq[i] * 0.55f);
	c->sws[3] = sws_getCachedContext(c->sws[3], c->pw, c->ph, AV_PIX_FMT_RGB24, OW, OH, AV_PIX_FMT_RGB24,
					 SWS_BILINEAR, NULL, NULL, NULL);
	const uint8_t *s[4] = {c->peq, NULL, NULL, NULL};
	int sl[4] = {c->pw * 3, 0, 0, 0};
	uint8_t *d[4] = {rgb, NULL, NULL, NULL};
	int dl[4] = {OW * 3, 0, 0, 0};
	sws_scale(c->sws[3], s, sl, 0, c->ph, d, dl);
}

static void componer(compositor *c, const opciones *o, const AVFrame *f, uint8_t *rgb)
{
	rect todo = {0, 0, f->width, f->height};
	rect juego = o->hay_juego ? o->juego : todo;
	switch (o->modo) {
	case M_CAMARA: {
		rect cam = o->hay_cam ? o->cam : (rect){0, f->height / 2, f->width / 4, f->height / 2};
		const int ac = o->alto_cam, aj = OH - ac;
		const int y_cam = o->cam_abajo ? aj : 0, y_juego = o->cam_abajo ? 0 : ac, corte = o->cam_abajo ? aj : ac;
		escalar_region(&c->sws[0], f, ajustar_proporcion(cam, (double)OW / ac), rgb, OW * 3, 0, y_cam, OW, ac);
		escalar_region(&c->sws[1], f, ajustar_proporcion(juego, (double)OW / aj), rgb, OW * 3, 0, y_juego, OW,
			       aj);
		/* linea de separacion gama Tron */
		for (int y = corte - 3; y < corte + 3; y++)
			for (int x = 0; x < OW; x++) {
				uint8_t *p = rgb + (y * OW + x) * 3;
				p[0] = o->resalte[0];
				p[1] = o->resalte[1];
				p[2] = o->resalte[2];
			}
		break;
	}
	case M_CENTRO:
		escalar_region(&c->sws[0], f, ajustar_proporcion(juego, (double)OW / OH), rgb, OW * 3, 0, 0, OW, OH);
		break;
	case M_DESENFOQUE:
	case M_AITUM: {
		double esc = fmin((double)OW / juego.w, (double)OH / juego.h);
		int dw = ((int)(juego.w * esc)) & ~1, dh = ((int)(juego.h * esc)) & ~1;
		/* si ya es vertical 9:16 (lienzo de Aitum) no hace falta fondo */
		if (dw < OW - 8 || dh < OH - 8)
			fondo_desenfocado(c, f, juego, rgb);
		else
			dw = OW, dh = OH;
		escalar_region(&c->sws[1], f, juego, rgb, OW * 3, (OW - dw) / 2, (OH - dh) / 2, dw, dh);
		break;
	}
	}
}

/* ------------------------------------------------------------------ */
/* 3) codificacion                                                     */
/* ------------------------------------------------------------------ */
static const char *lista_auto[] = {"h264_nvenc", "h264_amf", "h264_qsv", "h264_videotoolbox", "h264_mf",
				   "libx264", "libopenh264", NULL};

static AVCodecContext *abrir_encoder(const opciones *o, AVRational fps, const AVCodec **usado, char *nombre,
				     size_t cap)
{
	const char *una[] = {o->encoder, NULL};
	const char **lista = (o->encoder && strcmp(o->encoder, "auto") != 0) ? una : lista_auto;
	for (int i = 0; lista[i]; i++) {
		const AVCodec *c = avcodec_find_encoder_by_name(lista[i]);
		if (!c)
			continue;
		AVCodecContext *cc = avcodec_alloc_context3(c);
		cc->width = OW;
		cc->height = OH;
		cc->time_base = av_inv_q(fps);
		cc->framerate = fps;
		cc->pix_fmt = AV_PIX_FMT_YUV420P;
		if (strcmp(lista[i], "h264_qsv") == 0 || strcmp(lista[i], "h264_videotoolbox") == 0 ||
		    strcmp(lista[i], "h264_mf") == 0 || strcmp(lista[i], "h264_amf") == 0)
			cc->pix_fmt = AV_PIX_FMT_NV12;
		cc->gop_size = (int)(av_q2d(fps) * 2);
		cc->max_b_frames = 0;
		cc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
		cc->bit_rate = 10000000;
		cc->color_range = AVCOL_RANGE_MPEG;
		cc->colorspace = AVCOL_SPC_BT709;
		cc->color_primaries = AVCOL_PRI_BT709;
		cc->color_trc = AVCOL_TRC_BT709;
		AVDictionary *d = NULL;
		if (strcmp(lista[i], "libx264") == 0) {
			av_dict_set(&d, "preset", "veryfast", 0);
			av_dict_set(&d, "crf", "20", 0);
			cc->bit_rate = 0;
			cc->thread_count = o->hilos;
		} else if (strcmp(lista[i], "h264_nvenc") == 0) {
			av_dict_set(&d, "preset", "p4", 0);
		}
		/* los de hardware que no hay en este equipo fallan: sin ruido en el registro */
		int nivel = av_log_get_level();
		av_log_set_level(AV_LOG_QUIET);
		int ok = avcodec_open2(cc, c, &d) == 0;
		av_log_set_level(nivel);
		if (ok) {
			av_dict_free(&d);
			*usado = c;
			snprintf(nombre, cap, "%s", lista[i]);
			return cc;
		}
		av_dict_free(&d);
		avcodec_free_context(&cc);
	}
	return NULL;
}

typedef struct {
	AVFormatContext *ofmt;
	AVStream *vs, *as;
	AVCodecContext *venc, *aenc, *adec;
	SwrContext *aswr;
	AVAudioFifo *fifo;
	int64_t apts;
	int copiar_audio;
} salida;

static int escribir_paquetes(salida *s, AVCodecContext *enc, AVStream *st, AVFrame *fr)
{
	int r = avcodec_send_frame(enc, fr);
	if (r < 0 && r != AVERROR_EOF)
		return r;
	AVPacket *p = av_packet_alloc();
	while (avcodec_receive_packet(enc, p) >= 0) {
		av_packet_rescale_ts(p, enc->time_base, st->time_base);
		p->stream_index = st->index;
		av_interleaved_write_frame(s->ofmt, p);
	}
	av_packet_free(&p);
	return 0;
}

static void audio_a_aac(salida *s, AVFrame *in, int fin)
{
	if (in) {
		int max = swr_get_out_samples(s->aswr, in->nb_samples);
		uint8_t **datos = NULL;
		av_samples_alloc_array_and_samples(&datos, NULL, s->aenc->ch_layout.nb_channels, max,
						   s->aenc->sample_fmt, 0);
		int n = swr_convert(s->aswr, datos, max, (const uint8_t **)in->extended_data, in->nb_samples);
		if (n > 0)
			av_audio_fifo_write(s->fifo, (void **)datos, n);
		av_freep(&datos[0]);
		av_freep(&datos);
	}
	int fs = s->aenc->frame_size > 0 ? s->aenc->frame_size : 1024;
	while (av_audio_fifo_size(s->fifo) >= fs || (fin && av_audio_fifo_size(s->fifo) > 0)) {
		int n = FFMIN(fs, av_audio_fifo_size(s->fifo));
		AVFrame *f = av_frame_alloc();
		f->nb_samples = n;
		av_channel_layout_copy(&f->ch_layout, &s->aenc->ch_layout);
		f->format = s->aenc->sample_fmt;
		f->sample_rate = s->aenc->sample_rate;
		av_frame_get_buffer(f, 0);
		av_audio_fifo_read(s->fifo, (void **)f->data, n);
		f->pts = s->apts;
		s->apts += n;
		escribir_paquetes(s, s->aenc, s->as, f);
		av_frame_free(&f);
	}
	if (fin)
		escribir_paquetes(s, s->aenc, s->as, NULL);
}

/* ------------------------------------------------------------------ */
static void uso(void)
{
	puts("TikTron by DarthPoti - tiktron-render " VERSION_TT "\n"
	     "uso: tiktron-render --entrada clip.mp4 --salida vertical.mp4 [opciones]\n"
	     "  --modo camara|centro|desenfoque|aitum   disposicion (camara)\n"
	     "  --cam x,y,w,h      recuadro de la webcam en el clip (px)\n"
	     "  --juego x,y,w,h    recuadro del juego (todo el clip)\n"
	     "  --cam-rel / --juego-rel fx,fy,fw,fh  lo mismo en fracciones (0..1)\n"
	     "  --marca texto      marca pequena arriba (p. ej. tu canal)\n"
	     "  --modelo carpeta   modelo Vosk pequeno\n"
	     "  --fuente archivo   fuente .ttf de los subtitulos\n"
	     "  --palabras 1-5     maximo de palabras por pantalla (5)\n"
	     "  --subs-y 0..1      altura de los subtitulos\n"
	     "  --estilo nombre    tactico (de serie), bloque, neon, franja, progreso\n"
	     "  --tono rojo|azul   color del resaltado (rojo)\n"
	     "  --resalte RRGGBB   color propio de la palabra que suena\n"
	     "  --srt archivo      guarda tambien los subtitulos .srt\n"
	     "  --sin-subtitulos   no transcribe\n"
	     "  --encoder nombre   auto (por defecto) o h264_nvenc, libx264...\n"
	     "  --max-seg N        duracion maxima (180)\n"
	     "  --fps N            fotogramas por segundo (los del clip, max 60)\n"
	     "  --hilos N          hilos para x264 (2)\n"
	     "  --probar-encoders  lista los codificadores H.264 que funcionan");
}

#ifdef _WIN32
/* Windows da los argumentos de main() en la pagina de codigos del equipo y
 * FFmpeg espera UTF-8: sin esto, una carpeta como C:\Users\Jose con tilde no
 * se encuentra. */
static char *a_utf8(const wchar_t *w)
{
	int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
	char *s = malloc(n > 0 ? (size_t)n : 1);
	if (s && (n <= 0 || !WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL)))
		s[0] = 0;
	return s;
}

static void argumentos_utf8(int *argc, char ***argv)
{
	int n = 0;
	wchar_t **w = CommandLineToArgvW(GetCommandLineW(), &n);
	char **v = w ? calloc((size_t)n + 1, sizeof(char *)) : NULL;
	if (v) {
		for (int i = 0; i < n; i++)
			v[i] = a_utf8(w[i]);
		*argc = n;
		*argv = v;
	}
	if (w)
		LocalFree(w);
}

/* Vosk abre el modelo con la pagina de codigos del equipo: con tildes en la
 * ruta (OBS portatil) se le da el nombre corto 8.3, que es ASCII */
static const char *ruta_para_vosk(const char *ruta)
{
	int ascii = 1;
	for (const char *c = ruta; *c; c++)
		if ((unsigned char)*c >= 0x80)
			ascii = 0;
	if (ascii)
		return ruta;
	wchar_t w[1024], corta[1024];
	if (!MultiByteToWideChar(CP_UTF8, 0, ruta, -1, w, 1024))
		return ruta;
	DWORD n = GetShortPathNameW(w, corta, 1024);
	return n > 0 && n < 1024 ? a_utf8(corta) : ruta;
}
#endif

int main(int argc, char **argv)
{
#ifdef _WIN32
	argumentos_utf8(&argc, &argv);
#else
	signal(SIGPIPE, SIG_IGN); /* lo trata msg() */
#endif
	opciones o = {0};
	o.modo = M_CAMARA;
	o.palabras = 5;
	o.subs_y = -1;
	o.alto_cam = 672; /* 35 % de 1920 */
	o.max_seg = 180;
	o.hilos = 2;
	o.encoder = "auto";
	leer_color("E5484D", o.resalte);
	for (int i = 1; i < argc; i++) {
		const char *a = argv[i];
		const char *v = i + 1 < argc ? argv[i + 1] : NULL;
#define ARG(n) (strcmp(a, n) == 0 && v && ++i)
		if (ARG("--entrada"))
			o.entrada = v;
		else if (ARG("--salida"))
			o.salida = v;
		else if (ARG("--srt"))
			o.srt = v;
		else if (ARG("--modelo"))
			o.modelo = v;
		else if (ARG("--fuente"))
			o.fuente = v;
		else if (ARG("--encoder"))
			o.encoder = v;
		else if (ARG("--palabras"))
			o.palabras = atoi(v);
		else if (ARG("--subs-y"))
			o.subs_y = (float)atof(v);
		else if (ARG("--max-seg"))
			o.max_seg = atof(v);
		else if (ARG("--fps"))
			o.fps = atoi(v);
		else if (ARG("--hilos"))
			o.hilos = atoi(v);
		else if (ARG("--resalte")) {
			leer_color(v, o.resalte);
			o.resalte_propio = 1;
		} else if (ARG("--estilo"))
			o.estilo = v;
		else if (ARG("--tono"))
			o.tono = v;
		else if (ARG("--cam-rel"))
			o.hay_cam_rel = leer_rel(v, o.cam_rel);
		else if (ARG("--juego-rel"))
			o.hay_juego_rel = leer_rel(v, o.juego_rel);
		else if (ARG("--leer-palabras"))
			o.leer_pal = v;
		else if (ARG("--guardar-palabras"))
			o.guardar_pal = v;
		else if (ARG("--texto"))
			o.texto = v;
		else if (ARG("--texto-pos"))
			o.texto_pos = v;
		else if (ARG("--texto-estilo"))
			o.texto_estilo = v;
		else if (ARG("--texto-seg"))
			o.texto_seg = atof(v);
		else if (ARG("--cam-pos"))
			o.cam_abajo = !strcmp(v, "abajo");
		else if (ARG("--cam-alto")) { /* en tanto por ciento del alto */
			int pc = atoi(v);
			o.alto_cam = OH * (pc < 15 ? 15 : pc > 60 ? 60 : pc) / 100 / 2 * 2;
		} else if (ARG("--marca"))
			o.marca = v;
		else if (ARG("--cam"))
			o.hay_cam = leer_rect(v, &o.cam);
		else if (ARG("--juego"))
			o.hay_juego = leer_rect(v, &o.juego);
		else if (ARG("--modo")) {
			if (!strcmp(v, "centro"))
				o.modo = M_CENTRO;
			else if (!strcmp(v, "desenfoque"))
				o.modo = M_DESENFOQUE;
			else if (!strcmp(v, "aitum"))
				o.modo = M_AITUM;
			else
				o.modo = M_CAMARA;
		} else if (!strcmp(a, "--sin-subtitulos"))
			o.sin_subs = 1;
		else if (!strcmp(a, "--probar-encoders")) {
			/* fase 0: que codificadores H.264 hay y cuales abren de verdad */
			av_log_set_level(AV_LOG_QUIET);
			for (int k = 0; lista_auto[k]; k++) {
				opciones p = o;
				p.encoder = lista_auto[k];
				const AVCodec *c = NULL;
				char nom[32];
				AVCodecContext *cc = abrir_encoder(&p, (AVRational){60, 1}, &c, nom, sizeof(nom));
				msg("ENCODER %s %s", lista_auto[k],
				    cc ? "funciona" : (avcodec_find_encoder_by_name(lista_auto[k]) ? "incluido, no abre aqui" : "no incluido"));
				avcodec_free_context(&cc);
			}
			return 0;
		} else if (!strcmp(a, "--version")) {
			puts(VERSION_TT);
			return 0;
		} else {
			uso();
			return 2;
		}
	}
	if (!o.entrada || !o.salida) {
		uso();
		return 2;
	}
#ifdef _WIN32
	if (o.modelo)
		o.modelo = ruta_para_vosk(o.modelo);
#endif
	if (!o.sin_subs && ((!o.modelo && !o.leer_pal) || !o.fuente))
		return fallo("faltan --modelo y --fuente (o usa --sin-subtitulos)");
	if (o.subs_y < 0) {
		/* con camara: en el juego, pegados al corte */
		float corte = (float)o.alto_cam / OH;
		o.subs_y = o.modo != M_CAMARA ? 0.66f : (o.cam_abajo ? 1 - corte - 0.06f : corte + 0.05f);
	}

	/* prioridad baja: el directo va primero */
#ifdef _WIN32
	SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
#else
	if (nice(10) == -1) { /* sin importancia */
	}
#endif
	av_log_set_level(AV_LOG_ERROR);
	double t0 = ahora();

	/* 1-2) subtitulos */
	tt_lista lista = {0};
	tt_grupo *grupos = NULL;
	int ng = 0;
	double dur_audio = 0;
	if (!o.sin_subs) {
		msg("FASE transcribir");
		FILE *fp = o.leer_pal ? tt_abrir(o.leer_pal, "rb") : NULL;
		if (o.leer_pal && !fp)
			return fallo("no se encuentran los subtitulos corregidos");
		if (fp) {
			ng = tt_leer_palabras(fp, &lista, &grupos);
			fclose(fp);
			if (ng < 0)
				return fallo("no se pueden leer los subtitulos corregidos");
		} else if (transcribir(&o, &lista, &dur_audio))
			return 1;
		else
			ng = tt_agrupar(&lista, o.palabras, o.palabras <= 2 ? 16 : (o.palabras == 3 ? 26 : 40), 0.45, &grupos);
		if (o.guardar_pal && (fp = tt_abrir(o.guardar_pal, "wb")) != NULL) {
			tt_guardar_palabras(fp, &lista, grupos, ng);
			fclose(fp);
		}
		if (o.srt) {
			FILE *f = tt_abrir(o.srt, "wb");
			if (f) {
				borrar_srt = o.srt;
				tt_escribir_srt(f, &lista, grupos, ng);
				fclose(f);
			}
		}
	}
	double t1 = ahora();
	msg("INFO palabras=%d grupos=%d transcripcion=%.2fs", lista.n, ng, t1 - t0);

	tt_fuente *fuente = NULL;
	if (o.marca && !*o.marca)
		o.marca = NULL;
	if (o.texto && !*o.texto)
		o.texto = NULL;
	if ((ng || o.marca || o.texto) && o.fuente) {
		fuente = tt_fuente_abrir(o.fuente);
		if (!fuente)
			return fallo("no se puede abrir la fuente");
	}
	tt_estilo est = {.tam = 112, .centro_y = o.subs_y, .ancho_max = 960};
	if (!tt_estilo_por_nombre(&est, o.estilo, o.tono))
		msg("AVISO estilo desconocido, uso tactico");
	if (o.resalte_propio)
		memcpy(est.resalte, o.resalte, 3);
	else
		memcpy(o.resalte, est.resalte, 3); /* linea de separacion del mismo color */
	/* texto propio: donde lo ha puesto el usuario, dentro de la zona que no tapan
	 * TikTok, Reels ni Shorts. Si pisa los subtitulos, se apartan ellos. */
	tt_estilo est_txt = {.tam = 92, .ancho_max = 860, .max_filas = 3};
	tt_estilo_por_nombre(&est_txt, o.texto_estilo ? o.texto_estilo : "franja", o.tono);
	char txt_buf[600];
	const char *txt_pal[TT_MAX_PAL];
	int txt_n = tt_partir_texto(fuente, o.texto, txt_buf, sizeof(txt_buf), txt_pal);
	if (o.texto && !txt_n)
		msg("AVISO el texto no tiene letras que se puedan dibujar");
	/* bloque y tactico resaltan la ultima palabra; progreso sale entero */
	const int activa_txt = est_txt.tipo == TT_PROGRESO ? txt_n
			       : est_txt.tipo == TT_BLOQUE || est_txt.tipo == TT_TACTICO ? txt_n - 1 : -1;
	if (txt_n) {
		float alto = tt_alto_bloque(fuente, &est_txt, txt_pal, txt_n), cy = OH * 0.5f;
		const float arriba = o.marca ? 226 : 200, abajo = 1590;
		if (!o.texto_pos || !strcmp(o.texto_pos, "arriba"))
			cy = arriba + alto * 0.5f;
		else if (!strcmp(o.texto_pos, "abajo"))
			cy = abajo - alto * 0.5f;
		est_txt.centro_y = cy / OH;
		const float medio = 125 + 14; /* medio bloque de subtitulos de 2 filas */
		float ys = est.centro_y * OH;
		if (ng && fabsf(ys - cy) < alto * 0.5f + medio) {
			ys = cy + alto * 0.5f + medio;
			if (ys + medio > abajo)
				ys = cy - alto * 0.5f - medio;
			est.centro_y = ys / OH;
		}
	}
	/* marca: arriba a la izquierda, bajo las pestanas de TikTok/Shorts (diseno de Patricia) */
	const float esc_marca = (float)OH / 1920.0f;

	/* 3) video */
	msg("FASE video");
	AVFormatContext *in = NULL;
	if (avformat_open_input(&in, o.entrada, NULL, NULL) < 0)
		return fallo("no se puede abrir el clip");
	avformat_find_stream_info(in, NULL);
	int iv = av_find_best_stream(in, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
	int ia = av_find_best_stream(in, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
	if (iv < 0)
		return fallo("el clip no tiene video");
	AVStream *vst = in->streams[iv];
	const AVCodec *vdec = avcodec_find_decoder(vst->codecpar->codec_id);
	AVCodecContext *vdc = avcodec_alloc_context3(vdec);
	avcodec_parameters_to_context(vdc, vst->codecpar);
	vdc->thread_count = 2;
	if (!vdec || avcodec_open2(vdc, vdec, NULL) < 0)
		return fallo("no se puede leer el video");
	if (o.hay_cam_rel) {
		o.cam = de_rel(o.cam_rel, vdc->width, vdc->height);
		o.hay_cam = o.cam.w > 8 && o.cam.h > 8;
	}
	if (o.hay_juego_rel) {
		o.juego = de_rel(o.juego_rel, vdc->width, vdc->height);
		o.hay_juego = o.juego.w > 8 && o.juego.h > 8;
	}
	AVRational fps = av_guess_frame_rate(in, vst, NULL);
	if (fps.num <= 0 || fps.den <= 0)
		fps = (AVRational){30, 1};
	if (av_q2d(fps) > 60.5)
		fps = (AVRational){60, 1};
	if (o.fps > 0 && o.fps < av_q2d(fps))
		fps = (AVRational){o.fps, 1};

	salida s = {0};
	if (avformat_alloc_output_context2(&s.ofmt, NULL, NULL, o.salida) < 0 || !s.ofmt)
		return fallo("no se puede crear el archivo de salida");
	const AVCodec *venc_c = NULL;
	char enc_nombre[32] = "";
	s.venc = abrir_encoder(&o, fps, &venc_c, enc_nombre, sizeof(enc_nombre));
	if (!s.venc)
		return fallo("no hay codificador H.264 disponible");
	s.vs = avformat_new_stream(s.ofmt, NULL);
	avcodec_parameters_from_context(s.vs->codecpar, s.venc);
	s.vs->time_base = s.venc->time_base;

	if (ia >= 0) {
		AVStream *ast = in->streams[ia];
		s.as = avformat_new_stream(s.ofmt, NULL);
		if (ast->codecpar->codec_id == AV_CODEC_ID_AAC) {
			s.copiar_audio = 1;
			avcodec_parameters_copy(s.as->codecpar, ast->codecpar);
			s.as->codecpar->codec_tag = 0;
			s.as->time_base = ast->time_base;
		} else {
			const AVCodec *ad = avcodec_find_decoder(ast->codecpar->codec_id);
			const AVCodec *ae = avcodec_find_encoder(AV_CODEC_ID_AAC);
			s.adec = avcodec_alloc_context3(ad);
			avcodec_parameters_to_context(s.adec, ast->codecpar);
			if (!ad || !ae || avcodec_open2(s.adec, ad, NULL) < 0)
				return fallo("no se puede leer el audio");
			s.aenc = avcodec_alloc_context3(ae);
			s.aenc->sample_rate = s.adec->sample_rate;
			s.aenc->sample_fmt = AV_SAMPLE_FMT_FLTP;
			s.aenc->bit_rate = 160000;
			av_channel_layout_default(&s.aenc->ch_layout, s.adec->ch_layout.nb_channels >= 2 ? 2 : 1);
			s.aenc->time_base = (AVRational){1, s.aenc->sample_rate};
			s.aenc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
			if (avcodec_open2(s.aenc, ae, NULL) < 0)
				return fallo("no se puede codificar el audio");
			swr_alloc_set_opts2(&s.aswr, &s.aenc->ch_layout, s.aenc->sample_fmt, s.aenc->sample_rate,
					    &s.adec->ch_layout, s.adec->sample_fmt, s.adec->sample_rate, 0, NULL);
			swr_init(s.aswr);
			s.fifo = av_audio_fifo_alloc(s.aenc->sample_fmt, s.aenc->ch_layout.nb_channels, 4096);
			avcodec_parameters_from_context(s.as->codecpar, s.aenc);
			s.as->time_base = s.aenc->time_base;
		}
	}
	av_dict_set(&s.ofmt->metadata, "artist", "TikTron by DarthPoti", 0);
	av_dict_set(&s.ofmt->metadata, "encoder", "TikTron by DarthPoti " VERSION_TT, 0);
	if (!(s.ofmt->oformat->flags & AVFMT_NOFILE) && avio_open(&s.ofmt->pb, o.salida, AVIO_FLAG_WRITE) < 0)
		return fallo("no se puede escribir el archivo de salida");
	a_medias = s.ofmt;
	borrar_video = o.salida;
	AVDictionary *mux = NULL;
	av_dict_set(&mux, "movflags", "+faststart", 0);
	if (avformat_write_header(s.ofmt, &mux) < 0)
		return fallo("no se puede escribir la cabecera");
	av_dict_free(&mux);

	int64_t inicio = in->start_time != AV_NOPTS_VALUE ? in->start_time : 0;
	double dur = in->duration > 0 ? in->duration / (double)AV_TIME_BASE : 0;
	if (o.max_seg > 0 && (dur <= 0 || dur > o.max_seg))
		dur = o.max_seg;

	compositor comp = {0};
	uint8_t *rgb = malloc(OW * OH * 3);
	AVFrame *yuv = av_frame_alloc(), *conv = av_frame_alloc(), *fr = av_frame_alloc(), *afr = av_frame_alloc();
	AVFrame *salida_f = av_frame_alloc();
	salida_f->format = s.venc->pix_fmt;
	salida_f->width = OW;
	salida_f->height = OH;
	av_frame_get_buffer(salida_f, 32);
	struct SwsContext *a_yuv = NULL, *a_salida = NULL;
	AVPacket *pkt = av_packet_alloc();
	int64_t ultimo = -1;
	int fotos = 0, g = 0;
	int terminado = 0;
	double t_comp = 0, t_texto = 0;

	while (!terminado) {
		int r = av_read_frame(in, pkt);
		int vaciar = r < 0;
		if (!vaciar && pkt->stream_index == ia && s.as) {
			double t = (pkt->pts - av_rescale_q(inicio, AV_TIME_BASE_Q, in->streams[ia]->time_base)) *
				   av_q2d(in->streams[ia]->time_base);
			if (t >= 0 && (o.max_seg <= 0 || t < o.max_seg)) {
				if (s.copiar_audio) {
					int64_t off = av_rescale_q(inicio, AV_TIME_BASE_Q, in->streams[ia]->time_base);
					pkt->pts -= off;
					if (pkt->dts != AV_NOPTS_VALUE)
						pkt->dts -= off;
					av_packet_rescale_ts(pkt, in->streams[ia]->time_base, s.as->time_base);
					pkt->stream_index = s.as->index;
					pkt->pos = -1;
					av_interleaved_write_frame(s.ofmt, pkt);
				} else if (avcodec_send_packet(s.adec, pkt) >= 0) {
					while (avcodec_receive_frame(s.adec, afr) >= 0)
						audio_a_aac(&s, afr, 0);
				}
			}
			av_packet_unref(pkt);
			continue;
		}
		if (!vaciar && pkt->stream_index != iv) {
			av_packet_unref(pkt);
			continue;
		}
		avcodec_send_packet(vdc, vaciar ? NULL : pkt);
		av_packet_unref(pkt);
		while (avcodec_receive_frame(vdc, fr) >= 0) {
			int64_t ts = fr->best_effort_timestamp;
			double t = (ts == AV_NOPTS_VALUE) ? fotos / av_q2d(fps)
							  : ts * av_q2d(vst->time_base) - inicio / (double)AV_TIME_BASE;
			if (t < 0)
				continue;
			if (o.max_seg > 0 && t >= o.max_seg) {
				terminado = 1;
				break;
			}
			int64_t idx = llround(t * av_q2d(fps));
			if (idx <= ultimo)
				continue;
			const AVFrame *src = fr;
			if (fr->format != AV_PIX_FMT_YUV420P) {
				if (!yuv->data[0]) {
					yuv->format = AV_PIX_FMT_YUV420P;
					yuv->width = fr->width;
					yuv->height = fr->height;
					av_frame_get_buffer(yuv, 32);
				}
				a_yuv = sws_getCachedContext(a_yuv, fr->width, fr->height, fr->format, fr->width,
							     fr->height, AV_PIX_FMT_YUV420P, SWS_POINT, NULL, NULL,
							     NULL);
				sws_scale(a_yuv, (const uint8_t *const *)fr->data, fr->linesize, 0, fr->height,
					  yuv->data, yuv->linesize);
				yuv->width = fr->width;
				yuv->height = fr->height;
				src = yuv;
			}
			/* rellena huecos repitiendo fotograma (salida a fps constantes) */
			while (ultimo < idx) {
				ultimo++;
				double tf = ultimo / av_q2d(fps);
				double c0 = ahora();
				componer(&comp, &o, src, rgb);
				double c1 = ahora();
				t_comp += c1 - c0;
				while (g < ng && grupos[g].fin <= tf)
					g++;
				if (g < ng && grupos[g].ini <= tf) {
					const char *pal[TT_MAX_PAL];
					int n = grupos[g].num > TT_MAX_PAL ? TT_MAX_PAL : grupos[g].num;
					int activa = -1;
					double t_act = 0;
					for (int k = 0; k < n; k++) {
						const tt_palabra *p = &lista.p[grupos[g].primera + k];
						pal[k] = p->texto;
						if (p->ini <= tf) {
							activa = k;
							t_act = tf - p->ini;
						}
					}
					tt_dibujar(fuente, &est, rgb, OW, OH, OW * 3, pal, n, activa,
						   tf - grupos[g].ini, t_act);
				}
				if (txt_n && (o.texto_seg <= 0 || tf < o.texto_seg))
					tt_dibujar(fuente, &est_txt, rgb, OW, OH, OW * 3, txt_pal, txt_n,
						   activa_txt, tf, 1);
				if (o.marca && fuente)
					tt_dibujar_marca(fuente, rgb, OW, OH, OW * 3, o.marca, 56 * esc_marca,
							 196 * esc_marca, 40 * esc_marca, 0.85f);
				t_texto += ahora() - c1;
				av_frame_make_writable(salida_f);
				a_salida = sws_getCachedContext(a_salida, OW, OH, AV_PIX_FMT_RGB24, OW, OH,
								s.venc->pix_fmt, SWS_BILINEAR, NULL, NULL, NULL);
				{
					const int *coef = sws_getCoefficients(SWS_CS_ITU709);
					sws_setColorspaceDetails(a_salida, coef, 1, coef, 0, 0, 1 << 16, 1 << 16);
				}
				const uint8_t *sp[4] = {rgb, NULL, NULL, NULL};
				int sl[4] = {OW * 3, 0, 0, 0};
				sws_scale(a_salida, sp, sl, 0, OH, salida_f->data, salida_f->linesize);
				salida_f->pts = ultimo;
				escribir_paquetes(&s, s.venc, s.vs, salida_f);
				fotos++;
				if (fotos % 15 == 0 && dur > 0)
					msg("PROGRESO %.3f", (o.sin_subs ? 0 : 0.30) +
								     (o.sin_subs ? 1.0 : 0.70) * fmin(1.0, tf / dur));
			}
		}
		if (vaciar)
			break;
	}
	escribir_paquetes(&s, s.venc, s.vs, NULL);
	if (s.aenc)
		audio_a_aac(&s, NULL, 1);
	av_write_trailer(s.ofmt);
	double t2 = ahora();
	msg("INFO encoder=%s fotogramas=%d video=%.2fs (componer %.2fs, texto %.2fs) total=%.2fs", enc_nombre, fotos,
	    t2 - t1, t_comp, t_texto, t2 - t0);
	msg("PROGRESO 1.000");
	msg("LISTO %s", o.salida);
	a_medias = NULL;

	if (!(s.ofmt->oformat->flags & AVFMT_NOFILE))
		avio_closep(&s.ofmt->pb);
	avformat_free_context(s.ofmt);
	avcodec_free_context(&s.venc);
	avcodec_free_context(&s.aenc);
	avcodec_free_context(&s.adec);
	swr_free(&s.aswr);
	if (s.fifo)
		av_audio_fifo_free(s.fifo);
	avcodec_free_context(&vdc);
	avformat_close_input(&in);
	for (int i = 0; i < 4; i++)
		sws_freeContext(comp.sws[i]);
	sws_freeContext(a_yuv);
	sws_freeContext(a_salida);
	free(comp.peq);
	free(comp.peq2);
	free(rgb);
	av_frame_free(&yuv);
	av_frame_free(&conv);
	av_frame_free(&fr);
	av_frame_free(&afr);
	av_frame_free(&salida_f);
	av_packet_free(&pkt);
	tt_fuente_cerrar(fuente);
	free(grupos);
	tt_lista_liberar(&lista);
	return 0;
}
