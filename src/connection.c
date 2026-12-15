/**
  connection.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Where Ollama runs: on this computer, or on another one reached through an SSH tunnel. The
  tunnel is the system's ssh forwarding a free local port to 127.0.0.1:11434 on the other
  computer, in batch mode (it uses the user's key and never asks for a password). It is ready
  when its local end accepts connections; if it drops, the next request opens it again. The
  kernel ends ssh when Citadel ends, even if Citadel is killed.
**/

#include "citadel.h"

#include <signal.h>
#include <sys/prctl.h>

#define READY_TICKS 80                  /* 20 s, in quarters of a second */

typedef struct { BaseFn fn; gpointer data; } Waiter;

typedef struct {
	int refs;
	GSubprocess* proc;
	char* host;
	int port;
	int ticks;
	gboolean exited;
	char* lastLine;                     /* ssh's last word on stderr */
} Tunnel;

static Tunnel* gTunnel;                 /* open, or being opened */
static gboolean gReady;
static GPtrArray* gWaiters;
static char* gError;

const char* remoteHost(void)
{
	return gSet.useSsh && gSet.sshHost && *gSet.sshHost ? gSet.sshHost : NULL;
}

const char* connError(void)
{
	return gError;
}

static Tunnel* tunnelRef(Tunnel* t) { t->refs++; return t; }

static void tunnelUnref(Tunnel* t)
{
	if (--t->refs) return;
	g_clear_object(&t->proc);
	g_free(t->host);
	g_free(t->lastLine);
	g_free(t);
}

static char* baseFor(int port)
{
	return g_strdup_printf("http://127.0.0.1:%d/", port);
}

/* Everyone waiting for the tunnel gets the same answer. */
static void answerWaiters(const char* base, const char* error)
{
	GPtrArray* w = gWaiters;
	gWaiters = NULL;
	for (guint i = 0; w && i < w->len; i++)
	{
		Waiter* x = w->pdata[i];
		x->fn(base, error, x->data);
	}
	if (w) g_ptr_array_unref(w);
}

void connStop(void)
{
	if (gTunnel)
	{
		if (gTunnel->proc && !gTunnel->exited) g_subprocess_force_exit(gTunnel->proc);
		tunnelUnref(gTunnel);
		gTunnel = NULL;
	}
	gReady = FALSE;
}

static void failed(char* error)
{
	g_free(gError);
	gError = error;
	connStop();
	answerWaiters(NULL, gError);
}

static int freePort(void)
{
	GSocket* s = g_socket_new(G_SOCKET_FAMILY_IPV4, G_SOCKET_TYPE_STREAM, G_SOCKET_PROTOCOL_TCP, NULL);
	GInetAddress* lo = g_inet_address_new_loopback(G_SOCKET_FAMILY_IPV4);
	GSocketAddress* any = g_inet_socket_address_new(lo, 0);
	GSocketAddress* got = NULL;
	int port = 0;

	if (s && g_socket_bind(s, any, FALSE, NULL) && (got = g_socket_get_local_address(s, NULL)))
		port = g_inet_socket_address_get_port(G_INET_SOCKET_ADDRESS(got));
	if (got) g_object_unref(got);
	g_object_unref(any);
	g_object_unref(lo);
	if (s) { g_socket_close(s, NULL); g_object_unref(s); }
	return port;
}

static gboolean accepts(int port)
{
	GSocketClient* c = g_socket_client_new();
	GSocketConnection* conn;

	g_socket_client_set_timeout(c, 1);
	conn = g_socket_client_connect_to_host(c, "127.0.0.1", port, NULL, NULL);
	if (conn) { g_io_stream_close(G_IO_STREAM(conn), NULL, NULL); g_object_unref(conn); }
	g_object_unref(c);
	return conn != NULL;
}

static void readError(GObject* src, GAsyncResult* res, gpointer data)
{
	Tunnel* t = data;
	char* line = g_data_input_stream_read_line_finish_utf8(G_DATA_INPUT_STREAM(src), res, NULL, NULL);

	if (line)
	{
		if (*g_strstrip(line)) { g_free(t->lastLine); t->lastLine = g_strdup(line); }
		g_free(line);
		g_data_input_stream_read_line_async(G_DATA_INPUT_STREAM(src), G_PRIORITY_DEFAULT, NULL, readError, data);
		return;
	}
	g_object_unref(src);
	tunnelUnref(t);
}

static void exited(GObject* src, GAsyncResult* res, gpointer data)
{
	Tunnel* t = data;
	g_subprocess_wait_finish(G_SUBPROCESS(src), res, NULL);
	t->exited = TRUE;
	/* a tunnel that was working and dropped: the next request opens a new one */
	if (t == gTunnel && gReady) connStop();
	tunnelUnref(t);
}

static gboolean pollTunnel(gpointer data)
{
	Tunnel* t = data;

	if (t != gTunnel) { tunnelUnref(t); return G_SOURCE_REMOVE; }   /* stopped meanwhile */
	if (t->exited)
	{
		char* code = g_strdup_printf("%d", g_subprocess_get_exit_status(t->proc));
		char* why = t->lastLine ? g_strdup(t->lastLine) : TR(S_EXIT_CODE, code);
		failed(TR(S_SSH_FAILED, t->host, why));
		g_free(why);
		g_free(code);
	}
	else if (accepts(t->port))
	{
		char* base = baseFor(t->port);
		gReady = TRUE;
		g_clear_pointer(&gError, g_free);
		answerWaiters(base, NULL);
		g_free(base);
	}
	else if (++t->ticks < READY_TICKS) return G_SOURCE_CONTINUE;
	else failed(TR(S_SSH_NO_ANSWER, t->host));
	tunnelUnref(t);
	return G_SOURCE_REMOVE;
}

/* ssh ends with Citadel: the kernel sends it SIGTERM when its parent goes. */
static void childSetup(gpointer data)
{
	(void)data;
	prctl(PR_SET_PDEATHSIG, SIGTERM);
}

static void openTunnel(const char* host)
{
	GSubprocessLauncher* l = g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_PIPE);
	GError* err = NULL;
	Tunnel* t = g_new0(Tunnel, 1);
	char* forward;

	t->refs = 1;
	t->host = g_strdup(host);
	t->port = freePort();
	forward = g_strdup_printf("127.0.0.1:%d:127.0.0.1:%d", t->port, OLLAMA_PORT);
	g_subprocess_launcher_set_child_setup(l, childSetup, NULL, NULL);
	t->proc = g_subprocess_launcher_spawn(l, &err, "ssh", "-N", "-T", "-L", forward,
	                                      "-o", "BatchMode=yes", "-o", "ExitOnForwardFailure=yes", "-o", "ConnectTimeout=10",
	                                      "-o", "ServerAliveInterval=15", "-o", "ServerAliveCountMax=3",
	                                      "-o", "StrictHostKeyChecking=accept-new", "--", host, NULL);
	g_object_unref(l);
	g_free(forward);
	gTunnel = t;
	if (!t->proc)
	{
		char* msg = TR(S_SSH_NOT_RUN, err->message);
		g_error_free(err);
		failed(msg);
		return;
	}
	g_data_input_stream_read_line_async(g_data_input_stream_new(g_subprocess_get_stderr_pipe(t->proc)), G_PRIORITY_DEFAULT, NULL,
	                                    readError, tunnelRef(t));
	g_subprocess_wait_async(t->proc, NULL, exited, tunnelRef(t));
	g_timeout_add(250, pollTunnel, tunnelRef(t));
}

/* The base address of the Ollama API, opening or reopening the tunnel when needed. */
void connBase(BaseFn done, gpointer data)
{
	const char* host = remoteHost();
	Waiter* w;

	if (!host)
	{
		char* base = baseFor(OLLAMA_PORT);
		connStop();
		answerWaiters(base, NULL);      /* those still waiting for a tunnel no longer wanted */
		done(base, NULL, data);
		g_free(base);
		return;
	}
	if (gTunnel && gReady && !strcmp(gTunnel->host, host))
	{
		char* base = baseFor(gTunnel->port);
		done(base, NULL, data);
		g_free(base);
		return;
	}
	w = g_new0(Waiter, 1);
	w->fn = done;
	w->data = data;
	if (!gWaiters) gWaiters = g_ptr_array_new_with_free_func(g_free);
	g_ptr_array_add(gWaiters, w);
	if (gTunnel && !gReady && !strcmp(gTunnel->host, host)) return;   /* already being opened */
	connStop();
	openTunnel(host);
}
