/**
  ollama.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  A small client for Ollama's HTTP API, on this computer or through the SSH tunnel
  (connection.c): the models (/api/tags), what one can do (/api/show), the ones in memory
  (/api/ps) and the chat (/api/chat), whole or streamed one JSON object per line. Everything
  runs on the main loop; cancelling a stream closes the connection, and Ollama then stops
  generating.
**/

#include "citadel.h"

#include <libsoup/soup.h>

typedef struct {
	char* path;
	GBytes* body;                       /* NULL for a GET */
	gboolean stream;
	GCancellable* cancel;
	ChunkFn chunk;
	ReplyFn done;
	gpointer data;
	SoupMessage* msg;
	Reply r;
} Req;

static SoupSession* gQuick;             /* a few seconds: the status checks */
static SoupSession* gPatient;           /* no limit: an answer may take minutes to start */

static SoupSession* session(gboolean patient)
{
	if (!gQuick)
	{
		gQuick = soup_session_new_with_options("timeout", 4, NULL);
		gPatient = soup_session_new_with_options("timeout", 0, NULL);
	}
	return patient ? gPatient : gQuick;
}

char* notReachable(void)
{
	const char* host = remoteHost();
	if (host) return connError() ? g_strdup(connError()) : TR(S_REMOTE_UNREACHABLE, host);
	return g_strdup(T(S_CANNOT_REACH));
}

static void finish(Req* q)
{
	q->done(&q->r, q->data);
	g_free(q->r.error);
	if (q->r.root) json_node_unref(q->r.root);
	g_free(q->path);
	if (q->body) g_bytes_unref(q->body);
	if (q->cancel) g_object_unref(q->cancel);
	if (q->msg) g_object_unref(q->msg);
	g_free(q);
}

/* The error of a request that did not get an answer: stopped by the user, or no Ollama. */
static void lost(Req* q, GError* err)
{
	if (g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED)) q->r.cancelled = TRUE;
	else
	{
		q->r.unreachable = TRUE;
		q->r.error = notReachable();
	}
	g_error_free(err);
}

static const char* ollamaError(JsonNode* n)
{
	JsonObject* o = n && JSON_NODE_HOLDS_OBJECT(n) ? json_node_get_object(n) : NULL;
	JsonNode* e = o ? json_object_get_member(o, "error") : NULL;
	return e && JSON_NODE_HOLDS_VALUE(e) && json_node_get_value_type(e) == G_TYPE_STRING ? json_node_get_string(e) : NULL;
}

static JsonNode* parse(const char* text, gsize len)
{
	JsonParser* p = json_parser_new();
	JsonNode* n = json_parser_load_from_data(p, text, len, NULL) && json_parser_get_root(p) ? json_node_copy(json_parser_get_root(p)) : NULL;
	g_object_unref(p);
	return n;
}

static void wholeRead(GObject* src, GAsyncResult* res, gpointer data)
{
	Req* q = data;
	GError* err = NULL;
	GBytes* b = soup_session_send_and_read_finish(SOUP_SESSION(src), res, &err);

	if (!b) lost(q, err);
	else
	{
		q->r.root = parse(g_bytes_get_data(b, NULL), g_bytes_get_size(b));
		if (!q->r.root || !JSON_NODE_HOLDS_OBJECT(q->r.root)) q->r.error = g_strdup(T(S_UNREADABLE_ANSWER));
		else if (ollamaError(q->r.root)) q->r.error = g_strconcat("Ollama: ", ollamaError(q->r.root), NULL);
		g_bytes_unref(b);
	}
	finish(q);
}

/* ------------------------------------------------------------------ a streamed answer */

static void readLine(GObject* src, GAsyncResult* res, gpointer data);

static void nextLine(GDataInputStream* in, Req* q)
{
	g_data_input_stream_read_line_async(in, G_PRIORITY_DEFAULT, q->cancel, readLine, q);
}

static const char* field(JsonObject* o, const char* k)
{
	JsonNode* n = o ? json_object_get_member(o, k) : NULL;
	return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_STRING ? json_node_get_string(n) : "";
}

static void readLine(GObject* src, GAsyncResult* res, gpointer data)
{
	Req* q = data;
	GDataInputStream* in = G_DATA_INPUT_STREAM(src);
	GError* err = NULL;
	gsize len = 0;
	char* line = g_data_input_stream_read_line_finish(in, res, &len, &err);
	JsonNode* n;

	if (!line)
	{
		guint st = soup_message_get_status(q->msg);
		if (err) lost(q, err);
		else if (!SOUP_STATUS_IS_SUCCESSFUL(st)) q->r.error = g_strdup_printf("Ollama: HTTP %u", st);
		g_object_unref(in);
		finish(q);
		return;
	}
	n = len ? parse(line, len) : NULL;
	g_free(line);
	if (n && JSON_NODE_HOLDS_OBJECT(n))
	{
		JsonObject* o = json_node_get_object(n);
		JsonNode* m = json_object_get_member(o, "message");
		JsonObject* mo = m && JSON_NODE_HOLDS_OBJECT(m) ? json_node_get_object(m) : NULL;

		if (ollamaError(n))
		{
			q->r.error = g_strconcat("Ollama: ", ollamaError(n), NULL);
			json_node_unref(n);
			g_object_unref(in);
			finish(q);
			return;
		}
		q->chunk(field(mo, "content"), field(mo, "thinking"), q->data);
		if (json_object_get_boolean_member_with_default(o, "done", FALSE))
		{
			q->r.evalCount = json_object_get_int_member_with_default(o, "eval_count", 0);
			q->r.evalDuration = json_object_get_int_member_with_default(o, "eval_duration", 0);
			json_node_unref(n);
			g_object_unref(in);
			finish(q);
			return;
		}
	}
	if (n) json_node_unref(n);
	nextLine(in, q);
}

static void streamOpened(GObject* src, GAsyncResult* res, gpointer data)
{
	Req* q = data;
	GError* err = NULL;
	GInputStream* s = soup_session_send_finish(SOUP_SESSION(src), res, &err);

	if (!s) { lost(q, err); finish(q); return; }
	nextLine(g_data_input_stream_new(s), q);
	g_object_unref(s);
}

/* ------------------------------------------------------------------ requests */

static void gotBase(const char* base, const char* error, gpointer data)
{
	Req* q = data;
	char* url;

	if (!base)
	{
		q->r.unreachable = TRUE;
		q->r.error = g_strdup(error);
		finish(q);
		return;
	}
	url = g_strconcat(base, q->path, NULL);
	q->msg = soup_message_new(q->body ? "POST" : "GET", url);
	g_free(url);
	if (q->body) soup_message_set_request_body_from_bytes(q->msg, "application/json", q->body);
	/* only a chat may take long; the rest answers at once or Ollama is not there */
	if (q->stream) soup_session_send_async(session(TRUE), q->msg, G_PRIORITY_DEFAULT, q->cancel, streamOpened, q);
	else soup_session_send_and_read_async(session(!strcmp(q->path, "api/chat")), q->msg, G_PRIORITY_DEFAULT, q->cancel, wholeRead, q);
}

static void request(const char* path, JsonNode* body, gboolean stream, GCancellable* c, ChunkFn chunk, ReplyFn done, gpointer data)
{
	Req* q = g_new0(Req, 1);

	q->path = g_strdup(path);
	if (body)
	{
		gsize len;
		char* text = json_to_string(body, FALSE);
		len = strlen(text);
		q->body = g_bytes_new_take(text, len);
	}
	q->stream = stream;
	q->cancel = c ? g_object_ref(c) : NULL;
	q->chunk = chunk;
	q->done = done;
	q->data = data;
	connBase(gotBase, q);
}

void ollamaGet(const char* path, ReplyFn done, gpointer data)
{
	request(path, NULL, FALSE, NULL, NULL, done, data);
}

void ollamaPost(const char* path, JsonNode* body, GCancellable* c, ReplyFn done, gpointer data)
{
	request(path, body, FALSE, c, NULL, done, data);
}

void ollamaStream(JsonNode* body, GCancellable* c, ChunkFn chunk, ReplyFn done, gpointer data)
{
	request("api/chat", body, TRUE, c, chunk, done, data);
}

/* The body of /api/chat: the messages, whether to reason, the token limit and, for /save, JSON. */
JsonNode* chatBody(const char* model, JsonArray* messages, gboolean think, gboolean stream, int numPredict, gboolean json)
{
	JsonObject* o = json_object_new();
	JsonObject* opt = json_object_new();
	JsonNode* n = json_node_new(JSON_NODE_OBJECT);

	json_object_set_string_member(o, "model", model);
	json_object_set_array_member(o, "messages", messages);
	json_object_set_boolean_member(o, "stream", stream);
	json_object_set_boolean_member(o, "think", think);
	json_object_set_int_member(opt, "num_predict", numPredict);
	json_object_set_object_member(o, "options", opt);
	if (json) json_object_set_string_member(o, "format", "json");
	json_node_take_object(n, o);
	return n;
}

static gint byNameNoCase(gconstpointer a, gconstpointer b)
{
	return g_ascii_strcasecmp(*(char* const*)a, *(char* const*)b);
}

/* The "name" of each entry of "models" (/api/tags and /api/ps). */
GPtrArray* modelNames(JsonNode* root, gboolean sorted)
{
	GPtrArray* list = g_ptr_array_new_with_free_func(g_free);
	JsonObject* o = root && JSON_NODE_HOLDS_OBJECT(root) ? json_node_get_object(root) : NULL;
	JsonNode* m = o ? json_object_get_member(o, "models") : NULL;
	JsonArray* a = m && JSON_NODE_HOLDS_ARRAY(m) ? json_node_get_array(m) : NULL;

	for (guint i = 0; a && i < json_array_get_length(a); i++)
	{
		JsonNode* x = json_array_get_element(a, i);
		const char* name = JSON_NODE_HOLDS_OBJECT(x) ? field(json_node_get_object(x), "name") : "";
		if (*name) g_ptr_array_add(list, g_strdup(name));
	}
	if (sorted) g_ptr_array_sort(list, byNameNoCase);
	return list;
}

/* Whether /api/show lists a capability, such as "thinking". */
gboolean hasCapability(JsonNode* root, const char* what)
{
	JsonObject* o = root && JSON_NODE_HOLDS_OBJECT(root) ? json_node_get_object(root) : NULL;
	JsonNode* c = o ? json_object_get_member(o, "capabilities") : NULL;
	JsonArray* a = c && JSON_NODE_HOLDS_ARRAY(c) ? json_node_get_array(c) : NULL;

	for (guint i = 0; a && i < json_array_get_length(a); i++)
	{
		JsonNode* x = json_array_get_element(a, i);
		if (JSON_NODE_HOLDS_VALUE(x) && json_node_get_value_type(x) == G_TYPE_STRING && !strcmp(json_node_get_string(x), what)) return TRUE;
	}
	return FALSE;
}
