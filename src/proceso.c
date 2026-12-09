/* TikTron by DarthPoti - lanzar el trabajador tiktron-render
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "proceso.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define BUF 4096

#ifdef _WIN32
#include <windows.h>

struct tk_proceso {
	HANDLE proc, leer;
	char buf[BUF];
	size_t n, pos;
};

static wchar_t *a_wide(const char *s)
{
	int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
	wchar_t *w = malloc(sizeof(wchar_t) * (size_t)(n > 0 ? n : 1));
	if (!w)
		return NULL;
	if (n <= 0 || !MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n))
		w[0] = 0;
	return w;
}

/* comillas segun las reglas de CommandLineToArgvW */
static void anadir_arg(wchar_t **cmd, size_t *len, size_t *cap, const wchar_t *a)
{
	size_t need = *len + wcslen(a) * 2 + 4;
	if (need > *cap) {
		*cap = need * 2;
		*cmd = realloc(*cmd, *cap * sizeof(wchar_t));
	}
	wchar_t *c = *cmd;
	if (*len)
		c[(*len)++] = L' ';
	c[(*len)++] = L'"';
	for (const wchar_t *p = a;; p++) {
		size_t barras = 0;
		while (*p == L'\\') {
			barras++;
			p++;
		}
		if (!*p) {
			for (size_t k = 0; k < barras * 2; k++)
				c[(*len)++] = L'\\';
			break;
		}
		if (*p == L'"') {
			for (size_t k = 0; k < barras * 2 + 1; k++)
				c[(*len)++] = L'\\';
		} else {
			for (size_t k = 0; k < barras; k++)
				c[(*len)++] = L'\\';
		}
		c[(*len)++] = *p;
	}
	c[(*len)++] = L'"';
	c[*len] = 0;
}

/* entorno actual con rutas delante del PATH */
static wchar_t *entorno_con_path(const char *rutas)
{
	wchar_t *wr = a_wide(rutas);
	wchar_t *env = GetEnvironmentStringsW();
	size_t total = 0;
	for (wchar_t *e = env; *e; e += wcslen(e) + 1)
		total += wcslen(e) + 1;
	size_t cap = total + wcslen(wr) + 16;
	wchar_t *out = malloc(cap * sizeof(wchar_t)), *o = out;
	int hecho = 0;
	for (wchar_t *e = env; *e; e += wcslen(e) + 1) {
		if (_wcsnicmp(e, L"PATH=", 5) == 0) {
			o += swprintf(o, cap - (size_t)(o - out), L"PATH=%ls;%ls", wr, e + 5) + 1;
			hecho = 1;
		} else {
			size_t l = wcslen(e) + 1;
			memcpy(o, e, l * sizeof(wchar_t));
			o += l;
		}
	}
	if (!hecho)
		o += swprintf(o, cap - (size_t)(o - out), L"PATH=%ls", wr) + 1;
	*o = 0;
	FreeEnvironmentStringsW(env);
	free(wr);
	return out;
}

tk_proceso *tk_proceso_lanzar(const char *const *argv, const char *rutas_libs)
{
	wchar_t *cmd = NULL;
	size_t len = 0, cap = 0;
	for (int i = 0; argv[i]; i++) {
		wchar_t *w = a_wide(argv[i]);
		anadir_arg(&cmd, &len, &cap, w);
		free(w);
	}
	SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE};
	HANDLE rd = NULL, wr = NULL;
	if (!CreatePipe(&rd, &wr, &sa, 0)) {
		free(cmd);
		return NULL;
	}
	SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
	HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ, &sa, OPEN_EXISTING, 0, NULL);
	STARTUPINFOW si = {0};
	si.cb = sizeof(si);
	si.dwFlags = STARTF_USESTDHANDLES;
	si.hStdInput = nul;
	si.hStdOutput = wr;
	si.hStdError = wr;
	PROCESS_INFORMATION pi = {0};
	wchar_t *env = rutas_libs ? entorno_con_path(rutas_libs) : NULL;
	BOOL ok = CreateProcessW(NULL, cmd, NULL, NULL, TRUE,
				 CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS | CREATE_UNICODE_ENVIRONMENT, env,
				 NULL, &si, &pi);
	free(env);
	free(cmd);
	CloseHandle(wr);
	if (nul != INVALID_HANDLE_VALUE)
		CloseHandle(nul);
	if (!ok) {
		CloseHandle(rd);
		return NULL;
	}
	CloseHandle(pi.hThread);
	tk_proceso *p = calloc(1, sizeof(*p));
	p->proc = pi.hProcess;
	p->leer = rd;
	return p;
}

static int leer_mas(tk_proceso *p)
{
	DWORD n = 0;
	if (!ReadFile(p->leer, p->buf, BUF, &n, NULL) || n == 0)
		return 0;
	p->n = n;
	p->pos = 0;
	return 1;
}

void tk_proceso_matar(tk_proceso *p)
{
	if (p)
		TerminateProcess(p->proc, 9);
}

int tk_proceso_cerrar(tk_proceso *p)
{
	if (!p)
		return -1;
	CloseHandle(p->leer);
	if (WaitForSingleObject(p->proc, 5000) == WAIT_TIMEOUT) {
		TerminateProcess(p->proc, 9);
		WaitForSingleObject(p->proc, 2000);
	}
	DWORD code = 1;
	GetExitCodeProcess(p->proc, &code);
	CloseHandle(p->proc);
	free(p);
	return (int)code;
}

#else /* macOS y Linux */
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <errno.h>
extern char **environ;

struct tk_proceso {
	pid_t pid;
	int fd;
	char buf[BUF];
	size_t n, pos;
};

#ifdef __APPLE__
#define VAR_LIBS "DYLD_FALLBACK_LIBRARY_PATH"
#else
#define VAR_LIBS "LD_LIBRARY_PATH"
#endif

tk_proceso *tk_proceso_lanzar(const char *const *argv, const char *rutas_libs)
{
	int fd[2];
	if (pipe(fd) != 0)
		return NULL;
	/* entorno preparado ANTES de lanzar (OBS tiene muchos hilos) */
	size_t n = 0;
	while (environ[n])
		n++;
	char **env = calloc(n + 2, sizeof(char *));
	char *extra = NULL;
	size_t k = 0;
	size_t lv = strlen(VAR_LIBS);
	const char *previo = NULL;
	for (size_t i = 0; i < n; i++) {
		if (rutas_libs && strncmp(environ[i], VAR_LIBS "=", lv + 1) == 0) {
			previo = environ[i] + lv + 1;
			continue;
		}
		env[k++] = environ[i];
	}
	if (rutas_libs) {
		size_t l = lv + strlen(rutas_libs) + (previo ? strlen(previo) : 0) + 4;
		extra = malloc(l);
		snprintf(extra, l, "%s=%s%s%s", VAR_LIBS, rutas_libs, previo ? ":" : "", previo ? previo : "");
		env[k++] = extra;
	}
	env[k] = NULL;

	posix_spawn_file_actions_t fa;
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
	posix_spawn_file_actions_adddup2(&fa, fd[1], 2);
	posix_spawn_file_actions_addclose(&fa, fd[0]);
	posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", 0, 0);
	pid_t pid = 0;
	int r = posix_spawn(&pid, argv[0], &fa, NULL, (char *const *)argv, env);
	posix_spawn_file_actions_destroy(&fa);
	close(fd[1]);
	free(env);
	free(extra);
	if (r != 0) {
		close(fd[0]);
		return NULL;
	}
	tk_proceso *p = calloc(1, sizeof(*p));
	p->pid = pid;
	p->fd = fd[0];
	return p;
}

static int leer_mas(tk_proceso *p)
{
	for (;;) {
		ssize_t n = read(p->fd, p->buf, BUF);
		if (n < 0 && errno == EINTR)
			continue;
		if (n <= 0)
			return 0;
		p->n = (size_t)n;
		p->pos = 0;
		return 1;
	}
}

void tk_proceso_matar(tk_proceso *p)
{
	if (p && p->pid > 0)
		kill(p->pid, SIGKILL);
}

int tk_proceso_cerrar(tk_proceso *p)
{
	if (!p)
		return -1;
	close(p->fd);
	int st = 0;
	/* no esperar para siempre: si no ha terminado en ~5 s, se mata */
	for (int i = 0; i < 50; i++) {
		pid_t r = waitpid(p->pid, &st, WNOHANG);
		if (r == p->pid)
			break;
		if (r < 0) {
			st = 1 << 8;
			break;
		}
		if (i == 49) {
			kill(p->pid, SIGKILL);
			waitpid(p->pid, &st, 0);
		}
		usleep(100000);
	}
	free(p);
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
#endif

int tk_proceso_linea(tk_proceso *p, char *buf, size_t cap)
{
	size_t n = 0;
	int algo = 0;
	for (;;) {
		if (p->pos >= p->n && !leer_mas(p))
			break;
		algo = 1;
		char c = p->buf[p->pos++];
		if (c == '\n')
			break;
		if (c != '\r' && n + 1 < cap)
			buf[n++] = c;
	}
	buf[n] = 0;
	return algo;
}
