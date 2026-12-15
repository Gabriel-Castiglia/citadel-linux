/**
  conversation.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The conversations and their messages, and how they are kept: one JSON file each in the
  conversations folder, in the same format as the Windows and Mac versions (camelCase names,
  ISO 8601 dates in UTC, the role as "User", "Assistant", "Memory" or "Notice"), so the files can
  be copied between the three. A field that is missing, or null in a file edited by hand, takes
  its default when the file is read.
**/

#include "citadel.h"

#include <glib/gstdio.h>

/* ------------------------------------------------------------------ objects */

Attachment* attachmentNew(const char* name, const char* text)
{
	Attachment* a = g_new0(Attachment, 1);
	a->name = g_strdup(name ? name : "");
	a->text = g_strdup(text ? text : "");
	return a;
}

void attachmentFree(gpointer p)
{
	Attachment* a = p;
	g_free(a->name);
	g_free(a->text);
	g_free(a);
}

char* newId(void)
{
	return g_uuid_string_random();
}

Message* messageNew(Role role, const char* content)
{
	Message* m = g_new0(Message, 1);
	m->id = newId();
	m->role = role;
	m->content = g_string_new(content);
	m->thinking = g_string_new(NULL);
	m->attachments = g_ptr_array_new_with_free_func(attachmentFree);
	m->date = g_get_real_time();
	return m;
}

static void statsFree(Stats* s)
{
	if (!s) return;
	g_free(s->model);
	g_free(s);
}

void messageFree(gpointer p)
{
	Message* m = p;
	g_free(m->id);
	g_string_free(m->content, TRUE);
	g_string_free(m->thinking, TRUE);
	g_ptr_array_unref(m->attachments);
	g_free(m->memoryFile);
	statsFree(m->stats);
	g_free(m);
}

Conversation* conversationNew(void)
{
	Conversation* c = g_new0(Conversation, 1);
	c->id = newId();
	c->title = g_strdup("");
	c->created = c->updated = g_get_real_time();
	c->messages = g_ptr_array_new_with_free_func(messageFree);
	return c;
}

void conversationFree(gpointer p)
{
	Conversation* c = p;
	g_free(c->id);
	g_free(c->title);
	g_ptr_array_unref(c->messages);
	g_free(c);
}

const char* conversationTitle(Conversation* c)
{
	return c->title && *c->title ? c->title : T(S_NEW_CONVERSATION);
}

/* The first line of the first message, its spaces collapsed, at most 60 characters. */
char* titleFrom(const char* text)
{
	char* trimmed = g_strstrip(g_strdup(text));
	char* nl = strchr(trimmed, '\n');
	char* line;
	char* out;

	if (nl) *nl = 0;
	line = oneLine(trimmed);
	g_free(trimmed);
	if (g_utf8_strlen(line, -1) <= 60) return line;
	{
		char* cut = cutChars(line, 60);
		out = g_strconcat(g_strchomp(cut), "…", NULL);
		g_free(cut);
	}
	g_free(line);
	return out;
}

/* ------------------------------------------------------------------ JSON */

static char* isoDate(gint64 usec)
{
	GDateTime* d = g_date_time_new_from_unix_utc_usec(usec);
	char* s = g_date_time_format_iso8601(d);
	g_date_time_unref(d);
	return s;
}

static const char* ROLES[] = { "User", "Assistant", "Memory", "Notice" };

static void addString(JsonBuilder* b, const char* key, const char* value)
{
	json_builder_set_member_name(b, key);
	json_builder_add_string_value(b, value);
}

static void addDate(JsonBuilder* b, const char* key, gint64 usec)
{
	char* s = isoDate(usec);
	addString(b, key, s);
	g_free(s);
}

static void addMessage(JsonBuilder* b, Message* m)
{
	json_builder_begin_object(b);
	addString(b, "id", m->id);
	addString(b, "role", ROLES[m->role]);
	addString(b, "content", m->content->str);
	addString(b, "thinking", m->thinking->str);
	json_builder_set_member_name(b, "attachments");
	json_builder_begin_array(b);
	for (guint i = 0; i < m->attachments->len; i++)
	{
		Attachment* a = m->attachments->pdata[i];
		json_builder_begin_object(b);
		addString(b, "name", a->name);
		addString(b, "text", a->text);
		json_builder_end_object(b);
	}
	json_builder_end_array(b);
	if (m->memoryFile) addString(b, "memoryFile", m->memoryFile);
	if (m->stats)
	{
		json_builder_set_member_name(b, "stats");
		json_builder_begin_object(b);
		addString(b, "model", m->stats->model ? m->stats->model : "");
		json_builder_set_member_name(b, "tokens");
		json_builder_add_int_value(b, m->stats->tokens);
		json_builder_set_member_name(b, "tokensPerSecond");
		json_builder_add_double_value(b, m->stats->tps);
		json_builder_set_member_name(b, "seconds");
		json_builder_add_double_value(b, m->stats->seconds);
		json_builder_end_object(b);
	}
	json_builder_set_member_name(b, "reasoned");
	json_builder_add_boolean_value(b, m->reasoned);
	json_builder_set_member_name(b, "stopped");
	json_builder_add_boolean_value(b, m->stopped);
	addDate(b, "date", m->date);
	json_builder_end_object(b);
}

char* conversationJson(Conversation* c)
{
	JsonBuilder* b = json_builder_new();
	JsonGenerator* g = json_generator_new();
	JsonNode* root;
	char* out;

	json_builder_begin_object(b);
	addString(b, "id", c->id);
	addString(b, "title", c->title);
	addDate(b, "created", c->created);
	addDate(b, "updated", c->updated);
	json_builder_set_member_name(b, "messages");
	json_builder_begin_array(b);
	for (guint i = 0; i < c->messages->len; i++) addMessage(b, c->messages->pdata[i]);
	json_builder_end_array(b);
	json_builder_end_object(b);
	root = json_builder_get_root(b);
	json_generator_set_root(g, root);
	json_generator_set_pretty(g, TRUE);
	json_generator_set_indent(g, 2);
	out = json_generator_to_data(g, NULL);
	json_node_unref(root);
	g_object_unref(g);
	g_object_unref(b);
	return out;
}

static const char* str(JsonObject* o, const char* k)
{
	JsonNode* n = o ? json_object_get_member(o, k) : NULL;
	return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_STRING ? json_node_get_string(n) : NULL;
}

static double num(JsonObject* o, const char* k)
{
	JsonNode* n = o ? json_object_get_member(o, k) : NULL;
	if (!n || !JSON_NODE_HOLDS_VALUE(n)) return 0;
	switch (json_node_get_value_type(n))
	{
	case G_TYPE_INT64: return (double)json_node_get_int(n);
	case G_TYPE_DOUBLE: return json_node_get_double(n);
	default: return 0;
	}
}

static gboolean flag(JsonObject* o, const char* k)
{
	JsonNode* n = json_object_get_member(o, k);
	return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_BOOLEAN && json_node_get_boolean(n);
}

static JsonArray* array(JsonObject* o, const char* k)
{
	JsonNode* n = json_object_get_member(o, k);
	return n && JSON_NODE_HOLDS_ARRAY(n) ? json_node_get_array(n) : NULL;
}

static gint64 date(JsonObject* o, const char* k, gint64 def)
{
	const char* s = str(o, k);
	GTimeZone* utc = g_time_zone_new_utc();
	GDateTime* d = s ? g_date_time_new_from_iso8601(s, utc) : NULL;
	gint64 v = d ? g_date_time_to_unix_usec(d) : def;

	if (d) g_date_time_unref(d);
	g_time_zone_unref(utc);
	return v;
}

static Role roleFrom(JsonObject* o)
{
	JsonNode* n = json_object_get_member(o, "role");
	const char* s = str(o, "role");

	for (int i = 0; s && i < 4; i++)
		if (!g_ascii_strcasecmp(s, ROLES[i])) return i;
	/* an enum written as its number */
	if (n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_INT64)
	{
		gint64 v = json_node_get_int(n);
		if (v >= 0 && v < 4) return v;
	}
	return ROLE_NOTICE;
}

static Message* parseMessage(JsonObject* o)
{
	Message* m = messageNew(roleFrom(o), str(o, "content"));
	JsonArray* at = array(o, "attachments");
	JsonNode* sn = json_object_get_member(o, "stats");

	if (str(o, "id")) { g_free(m->id); m->id = g_strdup(str(o, "id")); }
	g_string_assign(m->thinking, str(o, "thinking") ? str(o, "thinking") : "");
	for (guint i = 0; at && i < json_array_get_length(at); i++)
	{
		JsonNode* x = json_array_get_element(at, i);
		if (JSON_NODE_HOLDS_OBJECT(x))
			g_ptr_array_add(m->attachments, attachmentNew(str(json_node_get_object(x), "name"), str(json_node_get_object(x), "text")));
	}
	m->memoryFile = g_strdup(str(o, "memoryFile"));
	if (sn && JSON_NODE_HOLDS_OBJECT(sn))
	{
		JsonObject* so = json_node_get_object(sn);
		m->stats = g_new0(Stats, 1);
		m->stats->model = g_strdup(str(so, "model") ? str(so, "model") : "");
		m->stats->tokens = (int)num(so, "tokens");
		m->stats->tps = num(so, "tokensPerSecond");
		m->stats->seconds = num(so, "seconds");
	}
	m->reasoned = flag(o, "reasoned");
	m->stopped = flag(o, "stopped");
	m->date = date(o, "date", m->date);
	return m;
}

Conversation* conversationParse(const char* json, GError** error)
{
	JsonParser* p = json_parser_new();
	Conversation* c = NULL;
	JsonNode* root;

	if (json_parser_load_from_data(p, json, -1, error) && (root = json_parser_get_root(p)) && JSON_NODE_HOLDS_OBJECT(root))
	{
		JsonObject* o = json_node_get_object(root);
		JsonArray* ms = array(o, "messages");

		c = conversationNew();
		if (str(o, "id")) { g_free(c->id); c->id = g_strdup(str(o, "id")); }
		g_free(c->title);
		c->title = g_strdup(str(o, "title") ? str(o, "title") : "");
		c->created = date(o, "created", c->created);
		c->updated = date(o, "updated", c->created);
		for (guint i = 0; ms && i < json_array_get_length(ms); i++)
		{
			JsonNode* x = json_array_get_element(ms, i);
			if (JSON_NODE_HOLDS_OBJECT(x)) g_ptr_array_add(c->messages, parseMessage(json_node_get_object(x)));
		}
	}
	else if (error && !*error) g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "not a conversation");
	g_object_unref(p);
	return c;
}

/* ------------------------------------------------------------------ the folder */

static char* fileFor(Conversation* c)
{
	char* dir = conversationsDir();
	char* up = g_ascii_strup(c->id, -1);
	char* name = g_strconcat(up, ".json", NULL);
	char* path = g_build_filename(dir, name, NULL);
	g_free(dir); g_free(up); g_free(name);
	return path;
}

static gint newestFirst(gconstpointer a, gconstpointer b)
{
	const Conversation* x = *(Conversation* const*)a;
	const Conversation* y = *(Conversation* const*)b;
	return x->updated < y->updated ? 1 : x->updated > y->updated ? -1 : 0;
}

GPtrArray* conversationsLoad(void)
{
	GPtrArray* list = g_ptr_array_new_with_free_func(conversationFree);
	char* dir = conversationsDir();
	GDir* d = g_dir_open(dir, 0, NULL);
	const char* name;

	while (d && (name = g_dir_read_name(d)))
	{
		char* path;
		char* text = NULL;
		GError* err = NULL;
		Conversation* c = NULL;

		if (!g_str_has_suffix(name, ".json")) continue;
		path = g_build_filename(dir, name, NULL);
		if (g_file_get_contents(path, &text, NULL, &err)) c = conversationParse(text, &err);
		if (c) g_ptr_array_add(list, c);
		else logLine("Skipped %s: %s", name, err ? err->message : "?");
		if (err) g_error_free(err);
		g_free(text);
		g_free(path);
	}
	if (d) g_dir_close(d);
	g_free(dir);
	g_ptr_array_sort(list, newestFirst);
	return list;
}

void conversationSave(Conversation* c)
{
	char* path = fileFor(c);
	char* json = conversationJson(c);
	GError* err = NULL;

	if (!writeText(path, json, &err)) { logLine("Could not save a conversation: %s", err->message); g_error_free(err); }
	g_free(json);
	g_free(path);
}

void conversationDelete(Conversation* c)
{
	char* path = fileFor(c);
	g_unlink(path);
	g_free(path);
}
