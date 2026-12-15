/**
  selftest.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  citadel --selftest=LOG: checks without a window, with throw-away data in a temporary folder,
  never touching the user's settings, conversations or memories. The interface texts (every one
  in the three languages, with the same placeholders), <think> tags split across pieces of an
  answer, the encodings of attachments, conversations written and read back (also one written
  by the Windows version), the search, the Markdown export (against the expected file), the
  memory folder, what goes to the model, versions, releases, the author's signature, the private
  copy an update is installed from and the version that copy must be.
  --ollama adds end-to-end checks of the main features against Ollama: the models, an answer with Reason
  off and on, Stop, /save and /mem. The exit code is the number of failures.
**/

#include "citadel.h"

#include <glib/gstdio.h>
#include <unistd.h>

static FILE* gLog;
static int gFails, gCount;

static void check(const char* what, gboolean ok)
{
	gCount++;
	if (!ok) gFails++;
	fprintf(gLog, "%s  %s\n", ok ? "ok  " : "FAIL", what);
	fflush(gLog);
}

static void info(const char* fmt, ...)
{
	va_list ap;
	fputs("      ", gLog);
	va_start(ap, fmt);
	vfprintf(gLog, fmt, ap);
	va_end(ap);
	fputc('\n', gLog);
	fflush(gLog);
}

static gboolean same(const char* a, const char* b)
{
	return g_strcmp0(a, b) == 0;
}

static gint64 utc(int y, int mo, int d, int h, int mi)
{
	GDateTime* t = g_date_time_new_utc(y, mo, d, h, mi, 0);
	gint64 v = g_date_time_to_unix_usec(t);
	g_date_time_unref(t);
	return v;
}

static Message* msg(Role r, const char* content, gint64 date)
{
	Message* m = messageNew(r, content);
	m->date = date;
	return m;
}

static Conversation* conv(const char* title, gint64 created, gint64 updated)
{
	Conversation* c = conversationNew();
	g_free(c->title);
	c->title = g_strdup(title);
	c->created = created;
	c->updated = updated;
	return c;
}

/* ------------------------------------------------------------------ texts and small pieces */

static void texts(void)
{
	int bad = 0;
	for (int id = 0; id < S_COUNT; id++)
	{
		const char* en;
		gLang = LANG_EN;
		en = T(id);
		for (int l = 0; l < LANG_COUNT; l++)
		{
			gLang = l;
			if (!*T(id) || !placeholdersMatch(en, T(id))) { bad++; info("text %d, language %d", id, l); }
		}
	}
	gLang = LANG_EN;
	check("every text in the three languages, with the same placeholders", bad == 0);
	{
		char* t = TR(S_TOO_LARGE, "notes.txt");
		check("placeholders filled in", same(t, "notes.txt is larger than 2 MB and was not attached."));
		g_free(t);
	}
	check("numbers with a point whatever the locale", same(dtos(25.04), "25.0") && same(dtos(3.25), "3.2") && same(itos(-7), "-7"));
}

static void think(void)
{
	ThinkTags t;
	GString* th = g_string_new(NULL);
	GString* co = g_string_new(NULL);
	const char* pieces[] = { "<thi", "nk>The user", " wants 2.</th", "ink>\n\nThe answer is 2", " <", "b>" };

	thinkInit(&t);
	for (unsigned i = 0; i < G_N_ELEMENTS(pieces); i++) thinkFeed(&t, pieces[i], th, co);
	thinkFlush(&t, th, co);
	check("<think> tags split across pieces of an answer", same(th->str, "The user wants 2.") && same(co->str, "\n\nThe answer is 2 <b>"));
	g_string_truncate(th, 0);
	g_string_truncate(co, 0);
	thinkInit(&t);
	thinkFeed(&t, "<think>never closed <", th, co);
	thinkFlush(&t, th, co);
	check("a reasoning left open keeps its last piece", same(th->str, "never closed <") && same(co->str, ""));
	g_string_free(th, TRUE);
	g_string_free(co, TRUE);
}

static void encodings(void)
{
	const guint8 bom8[] = { 0xEF, 0xBB, 0xBF, 'c', 'a', 'f', 0xC3, 0xA9 };
	const guint8 le16[] = { 0xFF, 0xFE, 'c', 0, 'a', 0, 'f', 0, 0xE9, 0 };
	const guint8 be16[] = { 0xFE, 0xFF, 0, 'c', 0, 'a', 0, 'f', 0, 0xE9 };
	const guint8 plain[] = { 'c', 'a', 'f', 0xC3, 0xA9 };
	const guint8 ansi[] = { 'c', 'a', 'f', 0xE9, ' ', 0x80 };
	char *a = decodeText(bom8, sizeof bom8), *b = decodeText(le16, sizeof le16), *c = decodeText(be16, sizeof be16);
	char *d = decodeText(plain, sizeof plain), *e = decodeText(ansi, sizeof ansi);

	check("attachments: UTF-8 with and without a byte order mark, UTF-16 both ways",
	      same(a, "café") && same(b, "café") && same(c, "café") && same(d, "café"));
	check("attachments: an old Windows-1252 file", same(e, "café €"));
	check("attachments: only text files", isTextFile("notes.MD") && isTextFile("a.txt") && !isTextFile("photo.png") && !isTextFile("README"));
	g_free(a); g_free(b); g_free(c); g_free(d); g_free(e);
}

/* ------------------------------------------------------------------ conversations and search */

static GPtrArray* testConversations(void)
{
	gint64 day = utc(2026, 11, 20, 9, 0);
	gint64 D = (gint64)24 * 3600 * G_USEC_PER_SEC;
	GPtrArray* list = g_ptr_array_new_with_free_func(conversationFree);
	Conversation* older = conv("Trip", day - 2 * D, day - 2 * D);
	Conversation* newer = conv("Code", day, day);
	Conversation* echo = conv("Echo", day - 5 * D, day - 5 * D);
	Conversation* longText = conv("Long", day - 6 * D, day - 6 * D);
	GString* lt = g_string_new(NULL);

	g_ptr_array_add(older->messages, msg(ROLE_USER, "When does the truck arrive?", day - 2 * D));
	g_ptr_array_add(older->messages, msg(ROLE_ASSISTANT, "El Camión llegó a las nueve. Son dos\n  palabras juntas.", day - 2 * D));
	g_ptr_array_add(newer->messages, msg(ROLE_USER, "Show PYTHON code, and the camion word once more.", day));
	g_ptr_array_add(newer->messages, msg(ROLE_ASSISTANT, "```python\nprint('hi')\n```", day));
	g_ptr_array_add(newer->messages, msg(ROLE_NOTICE, "camion in a notice is not searched", day));
	for (int i = 0; i < 8; i++)
	{
		char t[16];
		snprintf(t, sizeof t, "eco %d", i);
		g_ptr_array_add(echo->messages, msg(ROLE_USER, t, day - 5 * D));
	}
	for (int i = 0; i < 30; i++) g_string_append(lt, "word ");
	g_string_append(lt, "needle ");
	for (int i = 0; i < 40; i++) g_string_append(lt, "tail ");
	g_ptr_array_add(longText->messages, msg(ROLE_ASSISTANT, lt->str, day - 6 * D));
	g_string_free(lt, TRUE);
	g_ptr_array_add(list, older);
	g_ptr_array_add(list, newer);
	g_ptr_array_add(list, echo);
	g_ptr_array_add(list, longText);
	return list;
}

static void conversations(void)
{
	GPtrArray* made = testConversations();
	GPtrArray* loaded;
	GPtrArray* hits;
	const char* windows =
		"{\n  \"id\": \"3f2504e0-4f89-11d3-9a0c-0305e82c3301\",\n  \"title\": \"Desde Windows\",\n"
		"  \"created\": \"2026-11-20T09:00:00.1234567Z\",\n  \"updated\": \"2026-11-20T09:05:00Z\",\n"
		"  \"messages\": [\n    { \"id\": \"a\", \"role\": \"User\", \"content\": \"Hola\", \"thinking\": \"\", \"attachments\": [ { \"name\": \"n.md\", \"text\": \"x\" } ],"
		" \"reasoned\": false, \"stopped\": false, \"date\": \"2026-11-20T09:00:01.5Z\" },\n"
		"    { \"role\": \"Assistant\", \"content\": \"Hola.\", \"thinking\": null, \"attachments\": null,"
		" \"stats\": { \"model\": \"qwen3:8b\", \"tokens\": 3, \"tokensPerSecond\": 25.5, \"seconds\": 1.25 }, \"reasoned\": true },\n"
		"    { \"role\": \"Memory\", \"content\": \"# M\", \"memoryFile\": \"m.md\" }\n  ]\n}\n";
	Conversation* w = conversationParse(windows, NULL);

	for (guint i = 0; i < made->len; i++) conversationSave(made->pdata[i]);
	loaded = conversationsLoad();
	check("conversations written and read back, newest first",
	      loaded->len == 4 && same(((Conversation*)loaded->pdata[0])->title, "Code") && same(((Conversation*)loaded->pdata[3])->title, "Long"));
	check("a conversation written by the Windows version",
	      w && same(w->title, "Desde Windows") && w->messages->len == 3 && ((Message*)w->messages->pdata[0])->role == ROLE_USER
	      && ((Message*)w->messages->pdata[0])->attachments->len == 1 && ((Message*)w->messages->pdata[1])->stats
	      && ((Message*)w->messages->pdata[1])->stats->tps == 25.5 && ((Message*)w->messages->pdata[1])->reasoned
	      && same(((Message*)w->messages->pdata[2])->memoryFile, "m.md") && ABS(w->updated - w->created - 299876543) <= 1);

	hits = searchMessages(loaded, "camion", 5, MAX_HITS);
	check("search: no case or accents, newest first",
	      hits->len == 2 && same(((Hit*)hits->pdata[0])->conv->title, "Code") && same(((Hit*)hits->pdata[1])->match, "Camión"));
	g_ptr_array_unref(hits);
	hits = searchMessages(loaded, "  DOS palabras ", 5, MAX_HITS);
	check("search: across a line break, with the text around it",
	      hits->len == 1 && same(((Hit*)hits->pdata[0])->match, "dos palabras") && g_str_has_suffix(((Hit*)hits->pdata[0])->before, "Son ")
	      && same(((Hit*)hits->pdata[0])->after, " juntas."));
	g_ptr_array_unref(hits);
	hits = searchMessages(loaded, "print('hi')", 5, MAX_HITS);
	check("search: inside an answer's code block", hits->len == 1 && ((Hit*)hits->pdata[0])->msg->role == ROLE_ASSISTANT);
	g_ptr_array_unref(hits);
	hits = searchMessages(loaded, "eco", 5, MAX_HITS);
	check("search: at most five results per conversation", hits->len == 5);
	g_ptr_array_unref(hits);
	hits = searchMessages(loaded, "eco", 5, 3);
	check("search: the total limit is exact", hits->len == 3);
	g_ptr_array_unref(hits);
	{
		GPtrArray* a = searchMessages(loaded, "zzqq", 5, MAX_HITS);
		GPtrArray* b = searchMessages(loaded, "a", 5, MAX_HITS);
		GPtrArray* c = searchMessages(loaded, "notice", 5, MAX_HITS);
		check("search: nothing for no match, a single letter or a note from the app", !a->len && !b->len && !c->len);
		g_ptr_array_unref(a); g_ptr_array_unref(b); g_ptr_array_unref(c);
	}
	hits = searchMessages(loaded, "needle", 5, MAX_HITS);
	check("search: a long message is cut around the match",
	      hits->len == 1 && g_str_has_prefix(((Hit*)hits->pdata[0])->before, "…word") && g_str_has_suffix(((Hit*)hits->pdata[0])->after, "tail…")
	      && strlen(((Hit*)hits->pdata[0])->before) < 50);
	g_ptr_array_unref(hits);
	{
		char* q = foldQuery("Camión");
		check("search: titles too", titleMatches(loaded->pdata[1], "tri") && !titleMatches(loaded->pdata[1], q));
		g_free(q);
	}
	{
		char* emoji = g_strconcat("xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", "\xF0\x9F\x98\x80 tail", NULL);
		char* t = titleFrom(emoji);
		char* bad = foldText("A\xFF");
		check("a title is cut after 60 characters, never inside one; bytes that are not UTF-8 do not break a search",
		      same(t, "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx😀…") && g_str_has_prefix(bad, "a"));
		g_free(emoji); g_free(t); g_free(bad);
	}
	if (w) conversationFree(w);
	g_ptr_array_unref(loaded);
	g_ptr_array_unref(made);
}

/* ------------------------------------------------------------------ export */

static void export(void)
{
	gint64 day = utc(2026, 11, 20, 9, 0);
	Conversation* c = conv("Sorting a list", day, day + 5 * 60 * G_USEC_PER_SEC);
	Message* q = msg(ROLE_USER, "How do I sort a list in Python?", day);
	Message* a = msg(ROLE_ASSISTANT, "Use `sorted()`:\n\n```python\nprint(sorted([3, 1, 2]))\n```", day);
	Message* mem = msg(ROLE_MEMORY, "# Python\n", day);
	Message* stopped = msg(ROLE_ASSISTANT, "```python\nprint(sorted(x, reverse=True))", day);
	GTimeZone* tz = g_time_zone_new_utc();
	const char* expected =
		"# Sorting a list\n\n"
		"- Date: 2026-11-20 09:00\n"
		"- Last activity: 2026-11-20 09:05\n"
		"- Model: qwen3:8b\n"
		"- Exported with Citadel 1.3.0\n\n"
		"## User\n\n"
		"How do I sort a list in Python?\n\n"
		"<details>\n<summary>Attachment: notes.md</summary>\n\n````text\nUse ```sorted```.\n````\n\n</details>\n\n"
		"## Assistant\n\n"
		"<details>\n<summary>Reasoning</summary>\n\n```text\nThe user wants sorting.\n```\n\n</details>\n\n"
		"Use `sorted()`:\n\n```python\nprint(sorted([3, 1, 2]))\n```\n\n"
		"_qwen3:8b · 25.0 tok/s · 3.2 s_\n\n"
		"> Memory loaded: `python.md`\n\n"
		"## User\n\n"
		"And in reverse?\n\n"
		"## Assistant\n\n"
		"```python\nprint(sorted(x, reverse=True))\n```\n\n"
		"_stopped_\n";
	char *en, *es, *ja, *file, *back = NULL;
	Conversation* named = conv("a/b: c?", day, day);
	Conversation* empty = conv("", day, day);
	char *n1 = exportFileName(named), *n2 = exportFileName(empty);
	char *f1 = closeFences("text\n```cs\nx\n```"), *f2 = closeFences("```\nx");

	g_ptr_array_add(q->attachments, attachmentNew("notes.md", "Use ```sorted```.\n"));
	g_string_assign(a->thinking, "The user wants sorting.");
	a->stats = g_new0(Stats, 1);
	a->stats->model = g_strdup("qwen3:8b");
	a->stats->tokens = 20;
	a->stats->tps = 25.04;
	a->stats->seconds = 3.21;
	mem->memoryFile = g_strdup("python.md");
	stopped->stopped = TRUE;
	g_ptr_array_add(c->messages, q);
	g_ptr_array_add(c->messages, a);
	g_ptr_array_add(c->messages, mem);
	g_ptr_array_add(c->messages, msg(ROLE_NOTICE, "Ollama is not reachable", day));
	g_ptr_array_add(c->messages, msg(ROLE_USER, "And in reverse?", day));
	g_ptr_array_add(c->messages, stopped);

	en = exportMarkdown(c, LANG_EN, tz, "1.3.0");
	file = g_build_filename(gDataDir, "export.md", NULL);
	writeText(file, en, NULL);
	g_file_get_contents(file, &back, NULL, NULL);
	check("export: the .md file is exactly the expected Markdown, UTF-8 without a byte order mark",
	      same(en, expected) && same(back, expected) && (unsigned char)back[0] != 0xEF);
	if (!same(en, expected)) info("got:\n%s", en);
	es = exportMarkdown(c, LANG_ES, tz, "1.3.0");
	ja = exportMarkdown(c, LANG_JA, tz, "1.3.0");
	check("export: Spanish headings and labels", strstr(es, "\n## Usuario\n") && strstr(es, "\n## Asistente\n")
	      && strstr(es, "- Fecha: 2026-11-20 09:00\n") && g_str_has_suffix(es, "_detenida_\n"));
	check("export: Japanese headings and labels", strstr(ja, "\n## ユーザー\n") && strstr(ja, "\n## アシスタント\n")
	      && strstr(ja, "- 日付: 2026-11-20 09:00\n") && g_str_has_suffix(ja, "_停止_\n"));
	check("export: a file name without forbidden characters", same(n1, "a-b- c.md") && same(n2, "Citadel.md"));
	check("export: a code block left open is closed, a closed one is left alone", same(f1, "text\n```cs\nx\n```") && same(f2, "```\nx\n```"));
	g_free(en); g_free(es); g_free(ja); g_free(file); g_free(back); g_free(n1); g_free(n2); g_free(f1); g_free(f2);
	conversationFree(c); conversationFree(named); conversationFree(empty);
	g_time_zone_unref(tz);
}

/* ------------------------------------------------------------------ memories and what goes to the model */

static void memories(void)
{
	char *file, *topic;
	char* s1 = sanitizeFileName("../Kyoto Trip: March.md");
	char* s2 = sanitizeFileName("  ");
	char* norm = normalizeMemory("\n_Updated: 1999-01-01 | Model: old_\n# Trip\n\nDates\n\n\n", "x", "qwen3:8b");
	MemoryDraft d = { "kyoto-trip.md", "Kyoto trip in March: dates and bookings", "# Kyoto\n\nMarch 3 to 9.\n" };
	MemoryDraft again = { "kyoto-trip.md", "Kyoto trip, with the hotels", "# Kyoto\n\nHotels.\n" };
	MemoryDraft* parsed = memoryDraftParse("Here it is:\n```json\n{\"file\": \"Python Tips\", \"index_line\": \"\", \"content\": \"# Tips\\nUse sorted.\"}\n```", "m1");
	GError* err = NULL;
	char* index;
	char* raw = NULL;
	char* path;
	MemoryEntry* best;
	MemoryEntry* none;
	GPtrArray* all;

	check("an index line, with its dash or colon", parseIndexLine("`kyoto-trip.md` — Kyoto trip", &file, &topic) && same(file, "kyoto-trip.md")
	      && same(topic, "Kyoto trip") && !parseIndexLine("`../x.md` - no", NULL, NULL) && !parseIndexLine("plain line", NULL, NULL));
	g_free(file); g_free(topic);
	check("memory names: kebab-case, no folders", same(s1, "kyoto-trip-march.md") && same(s2, "memory.md"));
	check("a memory starts with its title and the real _Updated line", g_str_has_prefix(norm, "# Trip\n_Updated: ")
	      && strstr(norm, " | Model: qwen3:8b_\n\nDates\n") && g_str_has_suffix(norm, "Dates\n") && !strstr(norm, "1999"));
	check("a draft from the model's JSON, even inside a code block",
	      parsed && same(parsed->file, "python-tips.md") && same(parsed->indexLine, "python tips") && g_str_has_prefix(parsed->content, "# Tips\n_Updated: "));

	check("a memory saved and checked on disk", memorySave(&d, &err));
	if (err) { info("%s", err->message); g_clear_error(&err); }
	path = g_build_filename(gMemoryOverride, "kyoto-trip.md", NULL);
	g_file_get_contents(path, &raw, NULL, NULL);
	index = memoryIndexText();
	check("the file without a byte order mark, and its index line", same(raw, d.content) && same(index, "`kyoto-trip.md` — Kyoto trip in March: dates and bookings\n"));
	g_free(index);
	memorySave(&again, NULL);
	index = memoryIndexText();
	check("saving the same file again replaces its index line", same(index, "`kyoto-trip.md` — Kyoto trip, with the hotels\n"));
	g_free(index);
	best = memoryBestMatch("the hotel in kyoto");
	none = memoryBestMatch("zzzz qqqq");
	check("/mem finds the memory that shares the most words", best && same(best->file, "kyoto-trip.md") && !none);
	if (best) memoryEntryFree(best);
	{
		char* extra = g_build_filename(gMemoryOverride, "unlisted.md", NULL);
		g_file_set_contents(extra, "# U\n", -1, NULL);
		all = memoryEntries(TRUE);
		check("Settings lists the memories the index misses", all->len == 2 && same(((MemoryEntry*)all->pdata[1])->file, "unlisted.md"));
		g_ptr_array_unref(all);
		g_free(extra);
	}
	check("a memory deleted with its index line", memoryDelete("kyoto-trip.md", NULL) && !memoryExists("kyoto-trip.md"));
	index = memoryIndexText();
	check("the index without the line", same(index, ""));
	g_free(index);

	{
		Conversation* c = conversationNew();
		Message* u = messageNew(ROLE_USER, "Read this");
		Message* m = messageNew(ROLE_MEMORY, "# Notes\n");
		JsonArray* wire;
		char* sys;
		char* tr;
		GString* big = g_string_new(NULL);

		memorySave(&d, NULL);
		g_ptr_array_add(u->attachments, attachmentNew("a.txt", "abc"));
		m->memoryFile = g_strdup("notes.md");
		g_ptr_array_add(c->messages, m);
		g_ptr_array_add(c->messages, u);
		g_ptr_array_add(c->messages, messageNew(ROLE_NOTICE, "not sent"));
		sys = chatSystemPrompt(c);
		wire = chatWire(c);
		check("the system message: the rules, the memory index and the loaded memory",
		      g_str_has_prefix(sys, "## How to answer (every reply)") && strstr(sys, "## Memory index\n") && strstr(sys, "`kyoto-trip.md`")
		      && strstr(sys, "## Loaded memories\n\n### notes.md\n# Notes"));
		check("what goes to the model: the attachment in the message, no notes",
		      json_array_get_length(wire) == 2
		      && same(json_object_get_string_member(json_array_get_object_element(wire, 1), "content"), "Read this\n\n--- a.txt ---\nabc\n--- end of a.txt ---"));
		for (int i = 0; i < 3000; i++) g_string_append(big, "0123456789");
		g_string_assign(u->content, big->str);
		tr = chatTranscript(c);
		check("/save sends at most the last 24,000 characters", g_str_has_prefix(tr, "…") && g_utf8_strlen(tr, -1) == 24001);
		g_free(tr);
		g_string_free(big, TRUE);
		json_array_unref(wire);
		g_free(sys);
		conversationFree(c);
	}
	memoryDraftFree(parsed);
	g_free(path); g_free(raw); g_free(s1); g_free(s2); g_free(norm);
}

/* ------------------------------------------------------------------ updates */

/* real signatures of the same bytes by the author's two keys (the PC's and the Mac's) */
static const char SIGNED[] = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789ABCDEF  Vigia-Setup-9.9.9.exe\n"
                             "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff *Vigia_Manual_EN.pdf\n";
static const char SIGNED_PC[] = "rEEKYRSXLO7VKbID/El7ZkFBh1uKIPNS38KopNSZ6DEm7knfIUjxch9kmv8xfREc6bLKka+bePFZ1BKzO+15ww==";
static const char SIGNED_MAC[] = "K8+3h6FgPjn2ZyH3HsLWof4obfKfyW00p3YKE9WQFoEF+umfN6/OMxMQNrQbc3XqkKrZSz3QexCBIZEMrdrvKg==";

static void updates(void)
{
	const char *data = SIGNED, *pc = SIGNED_PC, *mac = SIGNED_MAC;
	char* changed = g_strdup(data);
	char* pcLine = g_strconcat(pc, "\n", NULL);
	gsize n = strlen(data);
	char* deb = debAssetName("9.9.9");
	Release* r = releaseParse("{\"tag_name\":\"v9.9.9\",\"html_url\":\"https://example.invalid/r\",\"assets\":["
	                          "{\"name\":\"citadel_9.9.9_amd64.deb\",\"browser_download_url\":\"https://example.invalid/a.deb\"},"
	                          "{\"name\":\"citadel_9.9.9_amd64.deb.sig\",\"browser_download_url\":\"https://example.invalid/a.sig\"}]}", NULL);
	Release* bad = releaseParse("{\"name\":\"no tag\"}", NULL);

	changed[0] ^= 1;
	check("versions compared by number", versionNewer("v1.10.0", "1.9.9") && !versionNewer("1.4", "1.4.0") && !versionNewer("v1.4.0", CITADEL_VERSION_STR));
	check("what is not a version is never newer", !versionNewer("latest", "1.0") && !versionNewer("", "1.0") && !versionValid("7"));
	check("the author's signature: either key, exactly those bytes",
	      releaseSigned((const guint8*)data, n, pcLine) && releaseSigned((const guint8*)data, n, mac)
	      && !releaseSigned((const guint8*)changed, n, pc) && !releaseSigned((const guint8*)changed, n, mac));
	check("no signature, or nonsense, is refused", !releaseSigned((const guint8*)data, n, "") && !releaseSigned((const guint8*)data, n, NULL)
	      && !releaseSigned((const guint8*)data, n, "not base64!"));
	check("the package name of a version", g_str_has_prefix(deb, "citadel_9.9.9_") && g_str_has_suffix(deb, ".deb"));
	check("a GitHub release: tag, page and files", r && same(r->tag, "v9.9.9") && same(r->page, "https://example.invalid/r")
	      && same(releaseAsset(r, "citadel_9.9.9_amd64.deb.sig"), "https://example.invalid/a.sig") && !releaseAsset(r, "other"));
	check("an answer without a tag is not a release", bad == NULL);
	releaseFree(r);
	g_free(changed); g_free(pcLine); g_free(deb);
}

/* The folders takePackage left in "dir". */
static int updateFolders(const char* dir)
{
	GDir* d = g_dir_open(dir, 0, NULL);
	const char* name;
	int n = 0;

	while (d && (name = g_dir_read_name(d)))
		if (g_str_has_prefix(name, "citadel-update-")) n++;
	if (d) g_dir_close(d);
	return n;
}

/* What install-update does as root before apt-get, with the self-test's folder in place of
 * /var/cache: the download stays where its user (or any program of theirs) can change it while
 * the password is asked for, so what is installed has to be a private copy, checked there. */
static void privateCopy(const char* dir)
{
	char* deb = g_build_filename(dir, "citadel_9.9.9_amd64.deb", NULL);
	char* other = g_build_filename(dir, "signed.deb", NULL);
	char* link = g_build_filename(dir, "link.deb", NULL);
	char *copy, *got = NULL, *folder = NULL;
	GStatBuf st;

	g_file_set_contents(deb, SIGNED, -1, NULL);
	copy = takePackage(deb, SIGNED_PC, dir);
	g_file_set_contents(deb, "changed while the password was asked for", -1, NULL);   /* after the check */
	if (copy) folder = g_path_get_dirname(copy);
	check("the package root installs is its own copy, in a folder only root can write, still the signed bytes",
	      copy && !same(copy, deb) && g_file_get_contents(copy, &got, NULL, NULL) && same(got, SIGNED) && fileSigned(copy, SIGNED_PC)
	      && g_stat(folder, &st) == 0 && (st.st_mode & 0777) == 0700);
	if (copy) dropPackage(copy);
	check("the copy and its folder are deleted afterwards", copy && !g_file_test(folder, G_FILE_TEST_EXISTS));

	g_file_set_contents(other, SIGNED, -1, NULL);
	check("a changed package, a symbolic link or a device is refused, leaving nothing behind",
	      !takePackage(deb, SIGNED_PC, dir) && symlink(other, link) == 0 && !takePackage(link, SIGNED_PC, dir)
	      && !takePackage("/dev/zero", SIGNED_PC, dir) && updateFolders(dir) == 0);
	g_unlink(deb); g_unlink(other); g_unlink(link);
	g_free(deb); g_free(other); g_free(link); g_free(copy); g_free(got); g_free(folder);
}

/* A package of "name" at "version" made with dpkg-deb in "dir": only its fields matter. */
static char* makePackage(const char* dir, const char* name, const char* version)
{
	char* root = g_build_filename(dir, "package", NULL);
	char* control = g_build_filename(root, "DEBIAN", NULL);
	char* deb = g_strdup_printf("%s/%s_%s_all.deb", dir, name, version);
	char* fields = g_strdup_printf("Package: %s\nVersion: %s\nArchitecture: all\nMaintainer: Self-test <self-test@example.invalid>\n"
	                               "Description: a package made by the self-test\n", name, version);
	char* file = g_build_filename(control, "control", NULL);
	const char* argv[] = { "/usr/bin/dpkg-deb", "--root-owner-group", "--build", root, deb, NULL };
	int status;

	g_mkdir_with_parents(control, 0755);
	g_chmod(control, 0755);             /* dpkg-deb wants it so, whatever the umask */
	g_file_set_contents(file, fields, -1, NULL);
	if (!g_spawn_sync(NULL, (char**)argv, NULL, G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, NULL, &status, NULL)
	    || !g_spawn_check_wait_status(status, NULL))
		info("dpkg-deb could not build %s", deb);
	g_unlink(file);
	g_rmdir(control);
	g_rmdir(root);
	g_free(root); g_free(control); g_free(fields); g_free(file);
	return deb;
}

/* The version the update check offered goes to install-update, which installs the package only
 * if its own fields say Citadel of exactly that version: an older package, signed as well, put
 * on a newer release's page, is never installed. */
static void offeredVersion(const char* dir)
{
	char* deb = makePackage(dir, "citadel", "9.9.9");
	char* other = makePackage(dir, "citadel-other", "9.9.9");
	char** argv = installCommand("/tmp/x/citadel_9.9.9_amd64.deb", "9.9.9", "SIG==");

	check("install-update gets the package, the version offered and the signature, through pkexec",
	      g_strv_length(argv) == 5 && same(argv[0], "pkexec") && g_str_has_suffix(argv[1], "/libexec/citadel/install-update")
	      && same(argv[2], "/tmp/x/citadel_9.9.9_amd64.deb") && same(argv[3], "9.9.9") && same(argv[4], "SIG=="));
	check("Citadel's package of the version offered is the one accepted", isCitadel(deb, "9.9.9"));
	check("a package of another version, older or newer, is refused",
	      !isCitadel(deb, "9.9.10") && !isCitadel(deb, "9.9.8") && !isCitadel(deb, "9.9") && !isCitadel(deb, ""));
	check("a package that is not Citadel, or not a package, is refused",
	      !isCitadel(other, "9.9.9") && !isCitadel("/dev/null", "9.9.9"));
	g_unlink(deb); g_unlink(other);
	g_free(deb); g_free(other);
	g_strfreev(argv);
}

/* ------------------------------------------------------------------ against Ollama */

static GMainLoop* gLoop;
static MemoryDraft* gDraft;

static gboolean stopWaiting(gpointer d) { (void)d; g_main_loop_quit(gLoop); return G_SOURCE_REMOVE; }

/* Runs the main loop while "busy" says so, at most "seconds". */
static void waitWhile(double seconds, gboolean (*busy)(void))
{
	gint64 until = g_get_monotonic_time() + (gint64)(seconds * G_USEC_PER_SEC);
	while (busy() && g_get_monotonic_time() < until)
	{
		g_timeout_add(100, stopWaiting, NULL);
		g_main_loop_run(gLoop);
	}
}

static gboolean unknown(void)    { return gChat.reachable < 0 || (gChat.reachable && gChat.models->len && !g_hash_table_size(gChat.reasoning)); }
static gboolean answering(void)  { return gChat.generating; }
static gboolean drafting(void)   { return gChat.drafting; }
static gboolean noOutput(void)   { return gChat.generating && !((Message*)g_ptr_array_index(gChat.current->messages, gChat.current->messages->len - 1))->content->len; }

static void captureDraft(MemoryDraft* d) { gDraft = d; }

static Message* lastMessage(void)
{
	Conversation* c = gChat.current;
	return c->messages->len ? c->messages->pdata[c->messages->len - 1] : NULL;
}

static Message* ask1(const char* text, gboolean reason, double seconds)
{
	g_free(gChat.composer);
	gChat.composer = g_strdup(text);
	gSet.reason = reason;
	chatSend();
	waitWhile(seconds, answering);
	return lastMessage();
}

static void ollama(void)
{
	Message* a;

	gChat.persist = FALSE;
	uiDraftReady = captureDraft;
	chatStart(FALSE);
	waitWhile(20, unknown);
	check("Ollama reachable", gChat.reachable == 1);
	if (gChat.reachable != 1) return;
	{
		GString* s = g_string_new(NULL);
		for (guint i = 0; i < gChat.models->len; i++) g_string_append_printf(s, "%s%s", i ? ", " : "", (char*)gChat.models->pdata[i]);
		info("models: %s; using %s", s->str, chatModel());
		g_string_free(s, TRUE);
	}
	check("the model in use is installed", gChat.models->len > 0 && g_ptr_array_find_with_equal_func(gChat.models, chatModel(), g_str_equal, NULL));

	a = ask1("What is 17 times 23? Reply with only the number.", FALSE, 300);
	check("an answer streamed, with no reasoning (Reason off)", a && a->role == ROLE_ASSISTANT && a->content->len && !a->thinking->len && a->stats);
	if (a && a->stats) info("answer: %s (%s tok/s, %s s; 391 is right)", g_strstrip(g_strdup(a->content->str)), dtos(a->stats->tps), dtos(a->stats->seconds));

	if (chatCanReason())
	{
		a = ask1("How many times does the letter r appear in the word strawberry? Reply with only the number.", TRUE, 600);
		check("reasoning streamed, then the answer (Reason on)", a && a->role == ROLE_ASSISTANT && a->thinking->len && a->content->len && a->reasoned);
		if (a) info("thinking: %u characters; answer: %s", (unsigned)a->thinking->len, a->content->str);
	}
	else info("%s cannot reason: Reason on not checked", chatModel());

	g_free(gChat.composer);
	gChat.composer = g_strdup("Write a long story of about 800 words about a lighthouse keeper.");
	gSet.reason = FALSE;
	chatSend();
	waitWhile(120, noOutput);
	chatStop();
	waitWhile(30, answering);
	a = lastMessage();
	check("Stop ends the answer and keeps what was written", a && a->stopped && !gChat.generating);
	if (a) info("%u characters kept", (unsigned)a->content->len);

	chatDraftMemory();
	waitWhile(600, drafting);
	check("/save produced a draft", gDraft != NULL);
	if (gDraft)
	{
		char* err = NULL;
		char* path;
		char* raw = NULL;
		char* index;
		char* topic = g_strdup(gDraft->indexLine);
		char* file;
		char* sys;

		info("draft: %s — %s", gDraft->file, gDraft->indexLine);
		check("the draft starts with a title and the _Updated line", g_str_has_prefix(gDraft->content, "# ") && strstr(gDraft->content, "\n_Updated: "));
		check("the memory written and checked on disk", chatConfirmMemory(gDraft, &err));
		if (err) info("%s", err);
		file = sanitizeFileName(gDraft->file);
		path = g_build_filename(gMemoryOverride, file, NULL);
		index = memoryIndexText();
		check("the file without a byte order mark, and its index line", g_file_get_contents(path, &raw, NULL, NULL) && (unsigned char)raw[0] != 0xEF
		      && strstr(index, file));
		g_free(gChat.composer);
		gChat.composer = g_strconcat("/mem ", topic, NULL);
		chatSend();
		a = lastMessage();
		sys = chatSystemPrompt(gChat.current);
		check("/mem loads the memory just saved, and it goes in the system message", a && a->role == ROLE_MEMORY && same(a->memoryFile, file)
		      && strstr(sys, file));
		g_free(sys); g_free(index); g_free(raw); g_free(path); g_free(file); g_free(topic); g_free(err);
		memoryDraftFree(gDraft);
	}
	g_free(gChat.composer);
	gChat.composer = g_strdup("/mem zzzz qqqq");
	chatSend();
	check("/mem with no match says so", lastMessage() && lastMessage()->role == ROLE_NOTICE);
}

int selfTest(const char* logPath, gboolean withOllama)
{
	char* tmp = g_dir_make_tmp("citadel-selftest-XXXXXX", NULL);

	gLog = fopen(logPath, "w");
	if (!gLog || !tmp) { fprintf(stderr, "citadel: cannot write %s\n", logPath); return 1; }
	gNoSave = 1;
	setDataRoot(tmp);
	g_free(gMemoryOverride);
	gMemoryOverride = g_build_filename(tmp, "memories", NULL);
	gLoop = g_main_loop_new(NULL, FALSE);
	fprintf(gLog, "Citadel %s self-test\n", CITADEL_VERSION_STR);
	texts();
	think();
	encodings();
	conversations();
	export();
	memories();
	updates();
	privateCopy(tmp);
	offeredVersion(tmp);
	if (withOllama) ollama();
	fprintf(gLog, "%d checks, %d failed\n", gCount, gFails);
	fclose(gLog);
	{
		char* cmd[] = { (char*)"rm", (char*)"-rf", tmp, NULL };
		g_spawn_sync(NULL, cmd, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, NULL, NULL);
	}
	g_free(tmp);
	return gFails;
}
