/**
  memory.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The memory folder: short Markdown files listed in its _index.md, one line each
  ("`file.md` — topic"). The app writes the memories, never the model: /save asks the model only
  for a draft (as JSON), the user reviews it, and the file and its index line are written and
  read back from the disk before anything is confirmed.
**/

#include "citadel.h"

#include <errno.h>
#include <glib/gstdio.h>

#define INDEX_NAME "_index.md"

char* gMemoryOverride;

/* --memory-folder, then the setting ("~" stands for the home folder), then the default. */
char* memoryFolder(void)
{
	if (gMemoryOverride) return g_strdup(gMemoryOverride);
	if (!gSet.memoryFolder) return defaultMemoryFolder();
	if (gSet.memoryFolder[0] == '~') return g_build_filename(g_get_home_dir(), gSet.memoryFolder + 1, NULL);
	return g_strdup(gSet.memoryFolder);
}

static char* inFolder(const char* file)
{
	char* dir = memoryFolder();
	char* p = g_build_filename(dir, file, NULL);
	g_free(dir);
	return p;
}

char* memoryIndexText(void)
{
	char* p = inFolder(INDEX_NAME);
	char* text = NULL;
	if (!g_file_get_contents(p, &text, NULL, NULL)) text = g_strdup("");
	g_free(p);
	return text;
}

/* "`file.md` — topic" (or with "–", "-" or ":"); FALSE for any other line. */
gboolean parseIndexLine(const char* line, char** file, char** topic)
{
	const char* open = strchr(line, '`');
	const char* close = open ? strchr(open + 1, '`') : NULL;
	char* f;
	char* t;
	const char* seps[] = { "—", "–", "-", ":" };

	if (!close) return FALSE;
	f = g_strstrip(g_strndup(open + 1, close - open - 1));
	if (!g_str_has_suffix(f, ".md") || strchr(f, '/') || strchr(f, '\\')) { g_free(f); return FALSE; }
	t = g_strstrip(g_strdup(close + 1));
	for (unsigned i = 0; i < G_N_ELEMENTS(seps); i++)
		if (g_str_has_prefix(t, seps[i]))
		{
			char* rest = g_strstrip(g_strdup(t + strlen(seps[i])));
			g_free(t);
			t = rest;
			break;
		}
	if (file) *file = f; else g_free(f);
	if (topic) *topic = t; else g_free(t);
	return TRUE;
}

void memoryEntryFree(gpointer p)
{
	MemoryEntry* e = p;
	g_free(e->file);
	g_free(e->topic);
	g_free(e);
}

static gboolean listed(GPtrArray* list, const char* file)
{
	for (guint i = 0; i < list->len; i++)
		if (!strcmp(((MemoryEntry*)list->pdata[i])->file, file)) return TRUE;
	return FALSE;
}

static gint byName(gconstpointer a, gconstpointer b)
{
	return strcmp(*(char* const*)a, *(char* const*)b);
}

/* Every index line that names a file between backticks, and, "withUnlisted", the .md files in
 * the folder that the index misses (with an empty topic). */
GPtrArray* memoryEntries(gboolean withUnlisted)
{
	GPtrArray* list = g_ptr_array_new_with_free_func(memoryEntryFree);
	char* text = memoryIndexText();
	char** lines = g_strsplit(text, "\n", -1);

	for (int i = 0; lines[i]; i++)
	{
		char *file, *topic;
		g_strchomp(lines[i]);
		if (!parseIndexLine(lines[i], &file, &topic)) continue;
		if (listed(list, file)) { g_free(file); g_free(topic); continue; }
		MemoryEntry* e = g_new0(MemoryEntry, 1);
		e->file = file;
		e->topic = topic;
		g_ptr_array_add(list, e);
	}
	g_strfreev(lines);
	g_free(text);
	if (withUnlisted)
	{
		char* dir = memoryFolder();
		GDir* d = g_dir_open(dir, 0, NULL);
		GPtrArray* names = g_ptr_array_new_with_free_func(g_free);
		const char* name;

		while (d && (name = g_dir_read_name(d)))
			if (g_str_has_suffix(name, ".md") && strcmp(name, INDEX_NAME) && !listed(list, name)) g_ptr_array_add(names, g_strdup(name));
		if (d) g_dir_close(d);
		g_ptr_array_sort(names, byName);
		for (guint i = 0; i < names->len; i++)
		{
			MemoryEntry* e = g_new0(MemoryEntry, 1);
			e->file = g_strdup(names->pdata[i]);
			e->topic = g_strdup("");
			g_ptr_array_add(list, e);
		}
		g_ptr_array_unref(names);
		g_free(dir);
	}
	return list;
}

static gboolean contains(GPtrArray* a, const char* w)
{
	for (guint i = 0; i < a->len; i++)
		if (!strcmp(a->pdata[i], w)) return TRUE;
	return FALSE;
}

static gboolean stopWord(const char* w)
{
	static const char* const STOP[] = {
		"the", "and", "for", "with", "about", "from", "that", "this", "what", "las", "los", "del",
		"que", "con", "por", "para", "una", "uno", "sobre", "como", "mem", "md",
	};
	for (unsigned i = 0; i < G_N_ELEMENTS(STOP); i++)
		if (!strcmp(w, STOP[i])) return TRUE;
	return FALSE;
}

/* The index entry that shares the most words with the topic (accents and case ignored): two
 * points a word in its topic or file name, one more for a word that starts the other (plural
 * and singular, short forms). */
MemoryEntry* memoryBestMatch(const char* topic)
{
	GPtrArray* all = words(topic);
	GPtrArray* query = g_ptr_array_new();
	GPtrArray* entries;
	MemoryEntry* best = NULL;
	int bestScore = 0;

	for (guint i = 0; i < all->len; i++)
		if (g_utf8_strlen(all->pdata[i], -1) >= 2 && !stopWord(all->pdata[i]) && !contains(query, all->pdata[i])) g_ptr_array_add(query, all->pdata[i]);
	if (!query->len) { g_ptr_array_unref(query); g_ptr_array_unref(all); return NULL; }
	entries = memoryEntries(FALSE);
	for (guint i = 0; i < entries->len; i++)
	{
		MemoryEntry* e = entries->pdata[i];
		char* stem = g_strndup(e->file, strlen(e->file) - 3);
		GPtrArray* fw = words(stem);
		GPtrArray* tw = words(e->topic);
		int score = 0;

		for (guint q = 0; q < query->len; q++)
		{
			const char* w = query->pdata[q];
			if (contains(tw, w)) score += 2;
			if (contains(fw, w)) score += 2;
			if (g_utf8_strlen(w, -1) >= 4)
			{
				gboolean partial = FALSE;
				GPtrArray* sets[2] = { tw, fw };
				for (int s = 0; s < 2 && !partial; s++)
					for (guint k = 0; k < sets[s]->len && !partial; k++)
					{
						const char* x = sets[s]->pdata[k];
						partial = strcmp(x, w) && g_utf8_strlen(x, -1) >= 4 && (g_str_has_prefix(x, w) || g_str_has_prefix(w, x));
					}
				if (partial) score++;
			}
		}
		if (score > bestScore)
		{
			if (best) memoryEntryFree(best);
			best = g_new0(MemoryEntry, 1);
			best->file = g_strdup(e->file);
			best->topic = g_strdup(e->topic);
			bestScore = score;
		}
		g_ptr_array_unref(fw);
		g_ptr_array_unref(tw);
		g_free(stem);
	}
	g_ptr_array_unref(entries);
	g_ptr_array_unref(query);
	g_ptr_array_unref(all);
	return best;
}

char* memoryRead(const char* file)
{
	char* p = inFolder(file);
	char* text = NULL;
	if (!g_file_get_contents(p, &text, NULL, NULL)) text = NULL;
	g_free(p);
	return text;
}

gboolean memoryExists(const char* file)
{
	char* p = inFolder(file);
	gboolean ok = g_file_test(p, G_FILE_TEST_IS_REGULAR);
	g_free(p);
	return ok;
}

/* A lowercase kebab-case name ending in .md, without folders. */
char* sanitizeFileName(const char* raw)
{
	char* name = g_strstrip(g_strdup(raw ? raw : ""));
	char* base;
	GPtrArray* w;
	char* slug;
	char* out;
	size_t n;

	if (g_str_has_suffix(name, ".md")) name[strlen(name) - 3] = 0;
	g_strdelimit(name, "\\", '/');
	base = strrchr(name, '/') ? g_strdup(strrchr(name, '/') + 1) : g_strdup(name);
	w = words(base);
	g_ptr_array_add(w, NULL);
	slug = g_strjoinv("-", (char**)w->pdata);
	if (g_utf8_strlen(slug, -1) > 60)
	{
		char* cut = cutChars(slug, 60);
		g_free(slug);
		slug = cut;
	}
	n = strlen(slug);
	while (n && slug[n - 1] == '-') slug[--n] = 0;
	out = g_strconcat(*slug ? slug : "memory", ".md", NULL);
	g_free(slug);
	g_ptr_array_unref(w);
	g_free(base);
	g_free(name);
	return out;
}

static gboolean blank(const char* s)
{
	while (*s && g_ascii_isspace(*s)) s++;
	return !*s;
}

/* A "# " title, then "_Updated: YYYY-MM-DD | Model: <model>_" with the real date and model,
 * then the text; any other _Updated line the model wrote is dropped. */
char* normalizeMemory(const char* raw, const char* title, const char* model)
{
	GDateTime* now = g_date_time_new_now_local();
	char* day = g_date_time_format(now, "%Y-%m-%d");
	char* text = g_strdup(raw ? raw : "");
	char** lines;
	GPtrArray* keep = g_ptr_array_new();
	GString* out = g_string_new(NULL);
	char* titleLine = NULL;
	guint i = 0;

	g_strdelimit(text, "\r", '\n');
	lines = g_strsplit(text, "\n", -1);
	for (int k = 0; lines[k]; k++)
	{
		char* t = g_strstrip(g_strdup(lines[k]));
		if (!g_str_has_prefix(t, "_Updated:")) g_ptr_array_add(keep, lines[k]);
		g_free(t);
	}
	while (i < keep->len && blank(keep->pdata[i])) i++;
	if (i < keep->len && g_str_has_prefix(keep->pdata[i], "# ")) titleLine = g_strstrip(g_strdup(keep->pdata[i++]));
	else titleLine = g_strconcat("# ", title, NULL);
	while (i < keep->len && blank(keep->pdata[i])) i++;
	g_string_append_printf(out, "%s\n_Updated: %s | Model: %s_\n\n", titleLine, day, model);
	for (; i < keep->len; i++) g_string_append_printf(out, "%s\n", (char*)keep->pdata[i]);
	while (out->len && g_ascii_isspace(out->str[out->len - 1])) g_string_truncate(out, out->len - 1);
	g_string_append_c(out, '\n');
	g_free(titleLine);
	g_ptr_array_unref(keep);
	g_strfreev(lines);
	g_free(text);
	g_free(day);
	g_date_time_unref(now);
	return g_string_free(out, FALSE);
}

/* The index with the line of "file" replaced (or added at the end) or, with no line, removed. */
static gboolean writeIndex(const char* file, const char* line, GError** error)
{
	char* text = memoryIndexText();
	char** lines = g_strsplit(text, "\n", -1);
	GString* out = g_string_new(NULL);
	gboolean found = FALSE, ok;
	char* path = inFolder(INDEX_NAME);
	int n = g_strv_length(lines);

	if (n > 0 && !*lines[n - 1]) n--;   /* the final line break */
	for (int i = 0; i < n; i++)
	{
		char* f = NULL;
		char* l = g_strdup(lines[i]);
		g_strchomp(l);
		if (parseIndexLine(l, &f, NULL) && !strcmp(f, file))
		{
			if (line && !found) g_string_append_printf(out, "%s\n", line);
			found = TRUE;
		}
		else
		{
			/* LF line ends, as a memory is saved, also in an index edited by hand with CRLF */
			gsize len = strlen(lines[i]);
			g_string_append_len(out, lines[i], len && lines[i][len - 1] == '\r' ? len - 1 : len);
			g_string_append_c(out, '\n');
		}
		g_free(f);
		g_free(l);
	}
	if (line && !found) g_string_append_printf(out, "%s\n", line);
	ok = (!line && !found) || writeText(path, out->str, error);
	g_string_free(out, TRUE);
	g_free(path);
	g_strfreev(lines);
	g_free(text);
	return ok;
}

/* The memory file and its index line, then both read back: only what is really on the disk is
 * confirmed. */
gboolean memorySave(MemoryDraft* d, GError** error)
{
	char* file = sanitizeFileName(d->file);
	char* path = inFolder(file);
	char* tick = g_strdup_printf("`%s`", file);
	char* topic = g_strdup(d->indexLine ? d->indexLine : "");
	char* line;
	char* back = NULL;
	gboolean ok = FALSE;

	g_strdelimit(topic, "\r\n", ' ');
	{
		/* the file name, if the user typed it into the index line, is not written twice */
		char** parts = g_strsplit(topic, tick, -1);
		char* joined = g_strjoinv("", parts);
		g_free(topic);
		topic = g_strstrip(joined);
		g_strfreev(parts);
	}
	line = g_strdup_printf("`%s` — %s", file, topic);
	if (writeText(path, d->content, error) && writeIndex(file, line, error))
	{
		GPtrArray* e = memoryEntries(FALSE);
		ok = g_file_get_contents(path, &back, NULL, NULL) && !strcmp(back, d->content) && listed(e, file);
		g_ptr_array_unref(e);
		if (!ok) g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED, T(S_MEMORY_NOT_VERIFIED));
	}
	g_free(back); g_free(line); g_free(topic); g_free(tick); g_free(path); g_free(file);
	return ok;
}

gboolean memoryDelete(const char* file, GError** error)
{
	char* path = inFolder(file);
	gboolean ok = (g_unlink(path) == 0 || errno == ENOENT) && writeIndex(file, NULL, error);
	if (!ok && error && !*error) g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(errno), "%s: %s", file, g_strerror(errno));
	g_free(path);
	return ok;
}

/* The instructions for a draft: written by the model, in the language of the conversation, as
 * JSON with three keys, reusing the name of an existing memory on the same topic. */
char* memoryDraftPrompt(const char* model)
{
	GDateTime* now = g_date_time_new_now_local();
	char* day = g_date_time_format(now, "%Y-%m-%d");
	GPtrArray* e = memoryEntries(FALSE);
	GString* s = g_string_new(NULL);

	g_string_append_printf(s,
		"You write one memory file for a local memory folder, from the conversation the user gives you.\n"
		"Write it in the same language the user writes in. Keep only facts worth remembering in future conversations: "
		"decisions, preferences, data, results and open items. Never invent anything that is not in the conversation.\n"
		"The memory is Markdown: line 1 is a \"# \" title; line 2 is exactly `_Updated: %s | Model: %s_`; then the content, "
		"at most about 50 lines.\n"
		"Reply with ONLY a JSON object with three string keys:\n"
		"\"file\": a short kebab-case file name ending in .md,\n"
		"\"index_line\": one line that describes the topic in the user's words (without the file name),\n"
		"\"content\": the full Markdown of the memory.\n", day, model);
	if (e->len) g_string_append(s, "If one of these existing memories covers the same topic, reuse its file name:\n");
	for (guint i = 0; i < e->len; i++)
	{
		MemoryEntry* m = e->pdata[i];
		g_string_append_printf(s, "%s- `%s` — %s", i ? "\n" : "", m->file, m->topic);
	}
	g_ptr_array_unref(e);
	g_free(day);
	g_date_time_unref(now);
	return g_string_free(s, FALSE);
}

static JsonObject* objectIn(JsonParser* p, const char* text)
{
	const char* a = strchr(text, '{');
	const char* b = strrchr(text, '}');
	JsonNode* r;

	if (json_parser_load_from_data(p, text, -1, NULL) && (r = json_parser_get_root(p)) && JSON_NODE_HOLDS_OBJECT(r))
		return json_node_get_object(r);
	/* the object inside a sentence or a code block */
	if (a && b > a && json_parser_load_from_data(p, a, b - a + 1, NULL) && (r = json_parser_get_root(p)) && JSON_NODE_HOLDS_OBJECT(r))
		return json_node_get_object(r);
	return NULL;
}

static const char* member(JsonObject* o, const char* k)
{
	JsonNode* n = json_object_get_member(o, k);
	return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_STRING ? json_node_get_string(n) : NULL;
}

/* The model's answer as a draft; NULL when it is not the JSON asked for. */
MemoryDraft* memoryDraftParse(const char* answer, const char* model)
{
	JsonParser* p = json_parser_new();
	JsonObject* o = objectIn(p, answer);
	MemoryDraft* d = NULL;

	if (o)
	{
		d = g_new0(MemoryDraft, 1);
		d->file = sanitizeFileName(member(o, "file") ? member(o, "file") : "memory");
		d->indexLine = g_strstrip(g_strdup(member(o, "index_line") ? member(o, "index_line") : ""));
		if (!*d->indexLine)
		{
			g_free(d->indexLine);
			d->indexLine = g_strndup(d->file, strlen(d->file) - 3);
			g_strdelimit(d->indexLine, "-", ' ');
		}
		d->content = normalizeMemory(member(o, "content") ? member(o, "content") : "", d->indexLine, model);
	}
	g_object_unref(p);
	return d;
}

void memoryDraftFree(MemoryDraft* d)
{
	if (!d) return;
	g_free(d->file);
	g_free(d->indexLine);
	g_free(d->content);
	g_free(d);
}
