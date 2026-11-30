/**
  export.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  A conversation as a Markdown file: the title, the date, the model and every turn under its
  own heading. Answers are already Markdown and are copied as they are, so their code blocks
  stay intact; an answer stopped in the middle of a code block gets its closing fence, so the
  next heading is not swallowed. Attachments and reasoning go in folded <details> blocks. Notes
  from the app are left out. The file is the same as the one the Windows version writes.
**/

#include "citadel.h"

/* "\n" line endings and no line breaks at the start or the end. */
static char* normalize(const char* s)
{
	GString* out = g_string_new(NULL);
	char* r;

	for (const char* p = s; *p; p++)
	{
		if (p[0] == '\r' && p[1] == '\n') continue;
		g_string_append_c(out, *p == '\r' ? '\n' : *p);
	}
	r = g_string_free(out, FALSE);
	{
		char* start = r;
		size_t n;
		while (*start == '\n') start++;
		n = strlen(start);
		while (n && g_ascii_isspace(start[n - 1])) n--;
		start = g_strndup(start, n);
		g_free(r);
		return start;
	}
}

/* Text shown folded: a <details> block with the text in a fence longer than any inside it. */
static void details(GString* md, const char* summary, const char* text)
{
	int longest = 0, run = 0;
	char* esc = g_markup_escape_text(summary, -1);
	char* body = normalize(text);
	char* fence;

	for (const char* p = text; *p; p++) { run = *p == '`' ? run + 1 : 0; if (run > longest) longest = run; }
	fence = g_strnfill(MAX(3, longest + 1), '`');
	g_string_append_printf(md, "<details>\n<summary>%s</summary>\n\n%stext\n%s\n%s\n\n</details>\n", esc, fence, body, fence);
	g_free(fence);
	g_free(body);
	g_free(esc);
}

/* The closing fence of a code block left open (an answer stopped while writing code). */
char* closeFences(const char* text)
{
	char** lines = g_strsplit(text, "\n", -1);
	char* open = NULL;
	char* out;

	for (int i = 0; lines[i]; i++)
	{
		const char* l = lines[i];
		int n = 0;
		while (*l == ' ' || *l == '\t') l++;
		while (l[n] && (l[n] == '`' || l[n] == '~') && l[n] == l[0]) n++;
		if (n < 3) continue;
		if (!open) open = g_strndup(l, n);
		else
		{
			char* rest = g_strstrip(g_strdup(l + n));
			if (l[0] == open[0] && n >= (int)strlen(open) && !*rest) g_clear_pointer(&open, g_free);
			g_free(rest);
		}
	}
	g_strfreev(lines);
	out = open ? g_strconcat(text, "\n", open, NULL) : g_strdup(text);
	g_free(open);
	return out;
}

static void dateLine(GString* md, const char* name, gint64 usec, GTimeZone* zone)
{
	GDateTime* utc = g_date_time_new_from_unix_utc_usec(usec);
	GDateTime* local = g_date_time_to_timezone(utc, zone);
	char* s = g_date_time_format(local, "%Y-%m-%d %H:%M");
	g_string_append_printf(md, "- %s: %s\n", name, s);
	g_free(s);
	g_date_time_unref(local);
	g_date_time_unref(utc);
}

static void assistant(GString* md, Message* m)
{
	GPtrArray* notes = g_ptr_array_new_with_free_func(g_free);
	char* thinking = g_strstrip(g_strdup(m->thinking->str));

	g_string_append_printf(md, "\n## %s\n\n", T(S_X_ASSISTANT));
	if (*thinking) { details(md, T(S_X_REASONING), m->thinking->str); g_string_append_c(md, '\n'); }
	if (m->content->len)
	{
		char* n = normalize(m->content->str);
		char* closed = closeFences(n);
		g_string_append_printf(md, "%s\n", closed);
		g_free(closed);
		g_free(n);
	}
	if (m->stats)
	{
		if (m->stats->model && *m->stats->model) g_ptr_array_add(notes, g_strdup(m->stats->model));
		if (m->stats->tps > 0) g_ptr_array_add(notes, g_strconcat(dtos(m->stats->tps), " tok/s", NULL));
		if (m->stats->seconds > 0) g_ptr_array_add(notes, g_strconcat(dtos(m->stats->seconds), " s", NULL));
	}
	if (m->stopped) g_ptr_array_add(notes, g_strdup(T(S_X_STOPPED)));
	if (notes->len)
	{
		g_ptr_array_add(notes, NULL);
		if (m->content->len) g_string_append_c(md, '\n');
		{
			char* j = g_strjoinv(" · ", (char**)notes->pdata);
			g_string_append_printf(md, "_%s_\n", j);
			g_free(j);
		}
	}
	g_ptr_array_unref(notes);
	g_free(thinking);
}

/* The Markdown text, in the language given, with "\n" line endings and a final line break. */
char* exportMarkdown(Conversation* c, int lang, GTimeZone* zone, const char* version)
{
	int saved = gLang;
	GString* md = g_string_new(NULL);
	GPtrArray* models = g_ptr_array_new();
	char* title;

	gLang = lang;
	title = g_strdelimit(g_strdup(conversationTitle(c)), "\n", ' ');
	g_string_append_printf(md, "# %s\n\n", g_strstrip(title));
	g_free(title);
	for (guint i = 0; i < c->messages->len; i++)
	{
		Message* m = c->messages->pdata[i];
		gboolean seen = FALSE;
		if (m->role != ROLE_ASSISTANT || !m->stats || !m->stats->model || !*m->stats->model) continue;
		for (guint k = 0; k < models->len; k++) seen |= !strcmp(models->pdata[k], m->stats->model);
		if (!seen) g_ptr_array_add(models, m->stats->model);
	}
	dateLine(md, T(S_X_DATE), c->created, zone);
	if (c->updated - c->created >= 60 * G_USEC_PER_SEC) dateLine(md, T(S_X_LAST_ACTIVITY), c->updated, zone);
	g_ptr_array_add(models, NULL);
	{
		char* list = models->len > 1 ? g_strjoinv(", ", (char**)models->pdata) : g_strdup("-");
		g_string_append_printf(md, "- %s: %s\n", T(models->len > 2 ? S_X_MODELS : S_X_MODEL), list);
		g_free(list);
	}
	g_string_append_printf(md, "- %s Citadel %s\n", T(S_X_EXPORTED_WITH), version);

	for (guint i = 0; i < c->messages->len; i++)
	{
		Message* m = c->messages->pdata[i];
		if (m->role == ROLE_USER)
		{
			g_string_append_printf(md, "\n## %s\n\n", T(S_X_USER));
			if (m->content->len) { char* n = normalize(m->content->str); g_string_append_printf(md, "%s\n", n); g_free(n); }
			for (guint k = 0; k < m->attachments->len; k++)
			{
				Attachment* a = m->attachments->pdata[k];
				char* summary = g_strconcat(T(S_X_ATTACHMENT), a->name, NULL);
				if (m->content->len || k > 0) g_string_append_c(md, '\n');
				details(md, summary, a->text);
				g_free(summary);
			}
		}
		else if (m->role == ROLE_ASSISTANT) assistant(md, m);
		else if (m->role == ROLE_MEMORY)
			g_string_append_printf(md, "\n> %s: `%s`\n", T(S_X_MEMORY_LOADED), m->memoryFile ? m->memoryFile : "memory.md");
	}
	g_ptr_array_unref(models);
	gLang = saved;
	return g_string_free(md, FALSE);
}

/* A file name made from the title: without the characters that Windows and some disks forbid
 * (so the file can be copied anywhere), at most 80 characters. */
char* exportFileName(Conversation* c)
{
	char* name = g_strdup(c->title);
	char* clean;
	char* out;
	size_t n;

	for (char* p = name; *p; p++)
		if (strchr("\\/:*?\"<>|", *p) || (unsigned char)*p < 32) *p = '-';
	clean = oneLine(name);
	g_free(name);
	name = clean;
	while (*name && strchr(". -", *name)) memmove(name, name + 1, strlen(name));
	n = strlen(name);
	while (n && strchr(". -", name[n - 1])) name[--n] = 0;
	if (g_utf8_strlen(name, -1) > 80)
	{
		char* cut = cutChars(name, 80);
		n = strlen(cut);
		while (n && strchr(". ", cut[n - 1])) cut[--n] = 0;
		g_free(name);
		name = cut;
	}
	out = g_strconcat(*name ? name : "Citadel", ".md", NULL);
	g_free(name);
	return out;
}
