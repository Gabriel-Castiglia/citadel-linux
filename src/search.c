/**
  search.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Search in the text of every saved conversation (what the user wrote and the answers). Case,
  accents and runs of spaces or line breaks do not matter: "camion" finds "Camion" with an accent, "dos
  palabras" finds "dos\npalabras". The fragment keeps the original text, so the match is shown
  as it was written.
**/

#include "citadel.h"

/* The folded text, and for each of its bytes where the original character it came from starts
 * and ends. */
typedef struct { GString* folded; GArray* from; GArray* to; } Folded;

static GHashTable* gFoldCache;          /* a character that is not ASCII -> its folded form */

static const char* foldChar(gunichar c)
{
	char* f;
	if (!gFoldCache) gFoldCache = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, g_free);
	if (!(f = g_hash_table_lookup(gFoldCache, GUINT_TO_POINTER(c))))
	{
		char one[8] = { 0 };
		g_unichar_to_utf8(c, one);
		f = foldText(one);
		g_hash_table_insert(gFoldCache, GUINT_TO_POINTER(c), f);
	}
	return f;
}

static void foldWithMap(const char* text, Folded* out)
{
	gboolean space = FALSE;

	out->folded = g_string_new(NULL);
	out->from = g_array_new(FALSE, FALSE, sizeof(gint));
	out->to = g_array_new(FALSE, FALSE, sizeof(gint));
	for (const char* p = text; *p; p = g_utf8_next_char(p))
	{
		gunichar c = g_utf8_get_char(p);
		gint i = p - text, j = g_utf8_next_char(p) - text;
		char low[2] = { 0, 0 };
		const char* f;

		if (g_unichar_isspace(c))
		{
			if (space) continue;
			space = TRUE;
			f = " ";
		}
		else
		{
			space = FALSE;
			if (c < 128) { low[0] = g_ascii_tolower((char)c); f = low; }
			else f = foldChar(c);
		}
		g_string_append(out->folded, f);
		for (size_t k = 0; f[k]; k++) { g_array_append_val(out->from, i); g_array_append_val(out->to, j); }
	}
}

static void foldedFree(Folded* f)
{
	g_string_free(f->folded, TRUE);
	g_array_unref(f->from);
	g_array_unref(f->to);
}

char* foldQuery(const char* q)
{
	char* t = g_strstrip(g_utf8_make_valid(q ? q : "", -1));
	Folded f;
	char* out;

	foldWithMap(t, &f);
	out = g_strdup(f.folded->str);
	foldedFree(&f);
	g_free(t);
	return out;
}

gboolean titleMatches(Conversation* c, const char* foldedQuery)
{
	char* t = foldQuery(conversationTitle(c));
	gboolean ok = strstr(t, foldedQuery) != NULL;
	g_free(t);
	return ok;
}

static gboolean isBlank(char c) { return c == ' ' || c == '\n' || c == '\t'; }

/* The match with some words before and after it, on one line, cut at spaces. */
static Hit* fragment(Conversation* c, Message* m, int start, int end)
{
	const char* text = m->content->str;
	int len = m->content->len;
	const char* p = text + start;
	int from, to;
	char *pre, *mid, *post;
	Hit* h = g_new0(Hit, 1);

	for (int n = 0; n < 40 && p > text; n++) p = g_utf8_prev_char(p);
	from = p - text;
	if (from > 0)
		for (int k = from; k < start; k++)
			if (isBlank(text[k])) { from = k + 1; break; }
	p = text + end;
	for (int n = 0; n < 90 && *p; n++) p = g_utf8_next_char(p);
	to = p - text;
	if (to < len)
		for (int k = to - 1; k > end; k--)
			if (isBlank(text[k])) { to = k; break; }

	pre = g_strndup(text + from, start - from);
	mid = g_strndup(text + start, end - start);
	post = g_strndup(text + end, to - end);
	{
		char *a = oneLine(pre), *b = oneLine(mid), *d = oneLine(post);
		h->before = g_strconcat(from > 0 ? "…" : "", a, *a && g_ascii_isspace(text[start - 1]) ? " " : "", NULL);
		h->match = b;
		h->after = g_strconcat(*d && g_ascii_isspace(text[end]) ? " " : "", d, to < len ? "…" : "", NULL);
		g_free(a); g_free(d);
	}
	h->conv = c;
	h->msg = m;
	g_free(pre); g_free(mid); g_free(post);
	return h;
}

static void hitFree(gpointer p)
{
	Hit* h = p;
	g_free(h->before);
	g_free(h->match);
	g_free(h->after);
	g_free(h);
}

/* Every message (of the user or an answer) that contains the query, in the order of the list
 * (newest conversation first) and, inside a conversation, in the order of the messages; at most
 * "perConversation" per conversation and "max" in all. */
GPtrArray* searchMessages(GPtrArray* convs, const char* query, int perConversation, int max)
{
	GPtrArray* hits = g_ptr_array_new_with_free_func(hitFree);
	char* q = foldQuery(query);
	size_t ql = strlen(q);

	if (g_utf8_strlen(q, -1) < SEARCH_MIN) { g_free(q); return hits; }
	for (guint i = 0; i < convs->len && (int)hits->len < max; i++)
	{
		Conversation* c = convs->pdata[i];
		int inThis = 0;
		for (guint j = 0; j < c->messages->len && inThis < perConversation && (int)hits->len < max; j++)
		{
			Message* m = c->messages->pdata[j];
			Folded f;
			const char* at;

			if ((m->role != ROLE_USER && m->role != ROLE_ASSISTANT) || !m->content->len) continue;
			foldWithMap(m->content->str, &f);
			if ((at = strstr(f.folded->str, q)))
			{
				int k = at - f.folded->str;
				g_ptr_array_add(hits, fragment(c, m, g_array_index(f.from, gint, k), g_array_index(f.to, gint, k + ql - 1)));
				inThis++;
			}
			foldedFree(&f);
		}
	}
	g_free(q);
	return hits;
}
