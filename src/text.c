/**
  text.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Small text helpers shared by the memory search, the conversation search, the titles and the
  attachments: folding (no case, no accents), words, cutting without splitting a character, and
  reading a text file in whatever encoding it was saved.
**/

#include "citadel.h"

/* Lowercase and without accents ("Camion" with an accent on the o becomes "camion"). Bytes that
 * are not UTF-8 become U+FFFD first, so a damaged file never stops a search. */
char* foldText(const char* s)
{
	char* valid = g_utf8_make_valid(s ? s : "", -1);
	char* nfd = g_utf8_normalize(valid, -1, G_NORMALIZE_NFD);
	GString* out = g_string_new(NULL);
	char* nfc;

	for (const char* p = nfd ? nfd : valid; *p; p = g_utf8_next_char(p))
	{
		gunichar c = g_utf8_get_char(p);
		if (g_unichar_type(c) != G_UNICODE_NON_SPACING_MARK) g_string_append_unichar(out, g_unichar_tolower(c));
	}
	nfc = g_utf8_normalize(out->str, -1, G_NORMALIZE_NFC);
	g_string_free(out, TRUE);
	g_free(nfd);
	g_free(valid);
	return nfc ? nfc : g_strdup("");
}

GPtrArray* words(const char* s)
{
	char* f = foldText(s);
	GPtrArray* list = g_ptr_array_new_with_free_func(g_free);
	const char* start = NULL;

	for (const char* p = f;; p = g_utf8_next_char(p))
	{
		gboolean in = *p && g_unichar_isalnum(g_utf8_get_char(p));
		if (in && !start) start = p;
		else if (!in && start) { g_ptr_array_add(list, g_strndup(start, p - start)); start = NULL; }
		if (!*p) break;
	}
	g_free(f);
	return list;
}

char* cutChars(const char* s, long n)
{
	const char* end = s;
	while (n-- > 0 && *end) end = g_utf8_next_char(end);
	return g_strndup(s, end - s);
}

char* oneLine(const char* s)
{
	char** parts = g_strsplit_set(s, " \t\r\n", -1);
	GString* out = g_string_new(NULL);

	for (int i = 0; parts[i]; i++)
		if (*parts[i]) { if (out->len) g_string_append_c(out, ' '); g_string_append(out, parts[i]); }
	g_strfreev(parts);
	return g_string_free(out, FALSE);
}

gboolean isTextFile(const char* name)
{
	const char* dot = strrchr(name, '.');
	const char* ok[] = { ".txt", ".md", ".markdown", ".text" };

	for (unsigned i = 0; dot && i < G_N_ELEMENTS(ok); i++)
		if (!g_ascii_strcasecmp(dot, ok[i])) return TRUE;
	return FALSE;
}

static gboolean desktopJapanese(void)
{
	const char* const* names = g_get_language_names();
	return names[0] && !strncmp(names[0], "ja", 2);
}

static char* convert(const guint8* data, gsize len, const char* from)
{
	return g_convert((const char*)data, len, "UTF-8", from, NULL, NULL, NULL);
}

/* The text of an attached file in whatever encoding it was saved: the one its byte order mark
 * names (UTF-8, UTF-16 or UTF-32); otherwise UTF-8 when the bytes are valid UTF-8; otherwise the
 * encoding of the desktop when it is not UTF-8, Shift_JIS on a Japanese desktop, and Windows-1252
 * (the code page of old Notepad files), or Latin-1, which accepts any byte. */
char* decodeText(const guint8* d, gsize n)
{
	const char* charset;
	char* out = NULL;

	if (n >= 3 && d[0] == 0xEF && d[1] == 0xBB && d[2] == 0xBF) out = convert(d + 3, n - 3, "UTF-8");
	else if (n >= 4 && d[0] == 0xFF && d[1] == 0xFE && !d[2] && !d[3]) out = convert(d + 4, n - 4, "UTF-32LE");
	else if (n >= 4 && !d[0] && !d[1] && d[2] == 0xFE && d[3] == 0xFF) out = convert(d + 4, n - 4, "UTF-32BE");
	else if (n >= 2 && d[0] == 0xFF && d[1] == 0xFE) out = convert(d + 2, n - 2, "UTF-16LE");
	else if (n >= 2 && d[0] == 0xFE && d[1] == 0xFF) out = convert(d + 2, n - 2, "UTF-16BE");
	if (out) return out;
	if (g_utf8_validate((const char*)d, n, NULL)) return g_strndup((const char*)d, n);
	if (!g_get_charset(&charset) && (out = convert(d, n, charset))) return out;
	if (desktopJapanese() && (out = convert(d, n, "CP932"))) return out;
	if ((out = convert(d, n, "WINDOWS-1252"))) return out;
	return convert(d, n, "ISO-8859-1");
}
