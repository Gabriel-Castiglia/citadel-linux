/**
  chat.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The state behind the main window: the conversations, the text being typed and its
  attachments, the models and Ollama's status, the answer being written, /mem and /save, and the
  rules sent with every request. Everything runs on the main loop, so nothing needs a lock. The
  window learns what changed through the ui* hooks.
**/

#include "citadel.h"

#include <glib/gstdio.h>

Chat gChat;
void (*uiChanged)(void);
void (*uiStatusChanged)(void);
void (*uiMessageChanged)(Message* m);
void (*uiDraftReady)(MemoryDraft* d);
void (*uiToast)(const char* text);

static GCancellable* gStreamCancel;
static GCancellable* gDraftCancel;
static Conversation* gAnswering;        /* the conversation whose answer is being written */
static gboolean gAnsweringDeleted;      /* deleted meanwhile: freed when its answer ends */
static gboolean gRefreshing;
static gboolean gFixed;                 /* screenshots: the state is given and Ollama is never asked */
static int gPendingShows;
static GTimer* gWatch;
static guint gTicker;

static const char* const DEFAULT_RULES =
	"## How to answer (every reply)\n"
	"1. Answer in the user's language. Answer exactly what was asked. If the user asks for only the result, give only the result: no preamble, no explanation, no closing offer.\n"
	"2. Do not invent. If you do not know, if it happened after your training data, if it is private data you cannot access, or if a book, person or event may not exist, say that you do not know (\"No lo s\xC3\xA9\" in Spanish) and why, in one sentence. Never make up details.\n"
	"3. Check the premise. If the question assumes something false, say it is false first.\n"
	"4. Exact formats: when asked for only JSON, only a list, or exactly N items, output exactly that and nothing else.\n"
	"5. Code: put it in one fenced Markdown code block (```python ... ```) with the complete function; no input() and no example calls unless asked.\n"
	"6. Translation: copy text between backticks, paths, commands, numbers and names unchanged; reply only with the translation.\n"
	"7. You run locally on this computer through Ollama; nothing the user writes leaves the computer.\n";

static void changed(void)
{
	if (uiChanged) uiChanged();
}

/* ------------------------------------------------------------------ rules */

const char* defaultRules(void)
{
	return DEFAULT_RULES;
}

gboolean saveRules(const char* text, GError** error)
{
	char* f = rulesFile();
	gboolean ok = writeText(f, text, error);
	g_free(f);
	return ok;
}

/* The rules file, created with the default rules the first time; the default rules when it
 * cannot be read. The self-test and the screenshots never create it. */
char* rulesText(void)
{
	char* f = rulesFile();
	char* text = NULL;

	if (!g_file_get_contents(f, &text, NULL, NULL))
	{
		text = g_strdup(DEFAULT_RULES);
		if (gChat.persist && !g_file_test(f, G_FILE_TEST_EXISTS)) saveRules(text, NULL);
	}
	g_free(f);
	return text;
}

/* ------------------------------------------------------------------ <think> tags */

void thinkInit(ThinkTags* t)
{
	t->inside = FALSE;
	t->pending = g_string_new(NULL);
}

/* The length of the longest end of "text" that is the start of "tag". */
static size_t partialTagAtEnd(const char* text, size_t len, const char* tag)
{
	size_t tl = strlen(tag);
	for (size_t n = MIN(len, tl - 1); n > 0; n--)
		if (!strncmp(text + len - n, tag, n)) return n;
	return 0;
}

/* Some models write their reasoning between <think> and </think> in the text of the answer. A
 * tag can arrive split between two pieces ("<thi" and "nk>"): an end that could be the start of
 * a tag is kept back until the next piece shows whether it is one. */
void thinkFeed(ThinkTags* t, const char* piece, GString* thinking, GString* content)
{
	char* text = g_strconcat(t->pending->str, piece, NULL);
	const char* p = text;

	g_string_truncate(t->pending, 0);
	while (*p)
	{
		const char* tag = t->inside ? "</think>" : "<think>";
		GString* target = t->inside ? thinking : content;
		const char* at = strstr(p, tag);
		size_t keep;

		if (at)
		{
			g_string_append_len(target, p, at - p);
			p = at + strlen(tag);
			t->inside = !t->inside;
			continue;
		}
		keep = partialTagAtEnd(p, strlen(p), tag);
		g_string_append_len(target, p, strlen(p) - keep);
		g_string_append(t->pending, p + strlen(p) - keep);
		break;
	}
	g_free(text);
}

/* What was kept back when the stream ends, which was not a tag after all. */
void thinkFlush(ThinkTags* t, GString* thinking, GString* content)
{
	g_string_append(t->inside ? thinking : content, t->pending->str);
	g_string_free(t->pending, TRUE);
	t->pending = NULL;
}

/* ------------------------------------------------------------------ models and status */

const char* chatModel(void)
{
	return gSet.model ? gSet.model : DEFAULT_MODEL;
}

void chatSetModel(const char* name)
{
	g_free(gSet.model);
	gSet.model = g_strdup(name);
	saveSettings();
	changed();
}

void chatSetReason(gboolean on)
{
	gSet.reason = on;
	saveSettings();
	changed();
}

static gboolean listHas(GPtrArray* a, const char* s)
{
	for (guint i = 0; a && i < a->len; i++)
		if (!strcmp(a->pdata[i], s)) return TRUE;
	return FALSE;
}

/* Reason applies only to models that can reason; a model not asked about yet gets the benefit of
 * the doubt. */
gboolean chatCanReason(void)
{
	return GPOINTER_TO_INT(g_hash_table_lookup(gChat.reasoning, chatModel())) != 1;
}

gboolean chatModelLoaded(void)
{
	return listHas(gChat.loaded, chatModel());
}

static void refreshed(void)
{
	gRefreshing = FALSE;
	changed();
}

static void gotPs(Reply* r, gpointer d)
{
	(void)d;
	g_ptr_array_unref(gChat.loaded);
	gChat.loaded = r->error ? g_ptr_array_new_with_free_func(g_free) : modelNames(r->root, FALSE);
	refreshed();
}

static void gotShow(Reply* r, gpointer d)
{
	char* name = d;
	if (!r->error) g_hash_table_insert(gChat.reasoning, name, GINT_TO_POINTER(hasCapability(r->root, "thinking") ? 2 : 1));
	else g_free(name);
	if (--gPendingShows == 0) ollamaGet("api/ps", gotPs, NULL);
}

static void gotTags(Reply* r, gpointer d)
{
	(void)d;
	if (gFixed) { gRefreshing = FALSE; return; }
	if (r->error)
	{
		gChat.reachable = 0;
		g_ptr_array_set_size(gChat.loaded, 0);
		refreshed();
		return;
	}
	g_ptr_array_unref(gChat.models);
	gChat.models = modelNames(r->root, TRUE);
	gChat.reachable = 1;
	if (gChat.models->len && !listHas(gChat.models, chatModel()))
	{
		g_free(gSet.model);
		gSet.model = g_strdup(listHas(gChat.models, DEFAULT_MODEL) ? DEFAULT_MODEL : gChat.models->pdata[0]);
	}
	/* each new model is asked once whether it can reason */
	gPendingShows = 1;
	for (guint i = 0; i < gChat.models->len; i++)
	{
		const char* name = gChat.models->pdata[i];
		if (!g_hash_table_contains(gChat.reasoning, name))
		{
			JsonObject* o = json_object_new();
			JsonNode* body = json_node_new(JSON_NODE_OBJECT);
			json_object_set_string_member(o, "model", name);
			json_node_take_object(body, o);
			gPendingShows++;
			ollamaPost("api/show", body, NULL, gotShow, g_strdup(name));
			json_node_unref(body);
		}
	}
	if (--gPendingShows == 0) ollamaGet("api/ps", gotPs, NULL);
}

/* The models and their state. A look already under way is not repeated, so a slow or absent
 * Ollama (or SSH computer) does not pile up a request every time the timer ticks. */
void chatRefreshStatus(void)
{
	if (gRefreshing || gFixed) return;
	gRefreshing = TRUE;
	ollamaGet("api/tags", gotTags, NULL);
}

/* Screenshots: the models Ollama has, the one loaded and all able to reason, given instead of
 * asked, so the pictures show a connected Ollama without one running. */
void chatFixState(char** models, const char* loaded)
{
	gFixed = TRUE;
	gChat.reachable = 1;
	g_ptr_array_set_size(gChat.models, 0);
	for (int i = 0; models && models[i]; i++)
	{
		g_ptr_array_add(gChat.models, g_strdup(models[i]));
		g_hash_table_replace(gChat.reasoning, g_strdup(models[i]), GINT_TO_POINTER(2));
	}
	g_ptr_array_set_size(gChat.loaded, 0);
	if (loaded) g_ptr_array_add(gChat.loaded, g_strdup(loaded));
	changed();
}

static gboolean poller(gpointer d)
{
	(void)d;
	chatRefreshStatus();
	return G_SOURCE_CONTINUE;
}

static gboolean tick(gpointer d)
{
	(void)d;
	gChat.elapsed = g_timer_elapsed(gWatch, NULL);
	if (uiStatusChanged) uiStatusChanged();
	return G_SOURCE_CONTINUE;
}

/* The seconds shown while the model works, ten times a second. */
static void startClock(void)
{
	g_timer_start(gWatch);
	gChat.elapsed = 0;
	if (!gTicker) gTicker = g_timeout_add(100, tick, NULL);
}

static double stopClock(void)
{
	if (gTicker) g_source_remove(gTicker);
	gTicker = 0;
	return g_timer_elapsed(gWatch, NULL);
}

void chatStart(gboolean loadSaved)
{
	gWatch = g_timer_new();
	gChat.reachable = -1;
	gChat.composer = g_strdup("");
	gChat.attachments = g_ptr_array_new_with_free_func(attachmentFree);
	gChat.models = g_ptr_array_new_with_free_func(g_free);
	gChat.loaded = g_ptr_array_new_with_free_func(g_free);
	gChat.reasoning = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
	if (gChat.persist) g_free(rulesText());
	gChat.convs = loadSaved ? conversationsLoad() : g_ptr_array_new_with_free_func(conversationFree);
	gChat.current = gChat.convs->len ? gChat.convs->pdata[0] : NULL;
	if (!gChat.current) chatNew();
	g_timeout_add_seconds(4, poller, NULL);
	chatRefreshStatus();
}

/* ------------------------------------------------------------------ conversations */

Conversation* chatFind(const char* id)
{
	for (guint i = 0; id && i < gChat.convs->len; i++)
		if (!g_ascii_strcasecmp(((Conversation*)gChat.convs->pdata[i])->id, id)) return gChat.convs->pdata[i];
	return NULL;
}

static gboolean inList(Conversation* c)
{
	for (guint i = 0; i < gChat.convs->len; i++)
		if (gChat.convs->pdata[i] == c) return TRUE;
	return FALSE;
}

/* A conversation that is still in the list: a deleted one must not come back when its answer ends. */
static void save(Conversation* c)
{
	if (gChat.persist && c && c->messages->len && inList(c)) conversationSave(c);
}

static void append(Conversation* c, Message* m)
{
	g_ptr_array_add(c->messages, m);
	c->updated = g_get_real_time();
}

static void notice(const char* text)
{
	Conversation* c = gChat.current;
	if (!c) return;
	append(c, messageNew(ROLE_NOTICE, text));
	save(c);
	changed();
}

void chatNew(void)
{
	Conversation* empty = NULL;

	if (gChat.current && !gChat.current->messages->len) return;
	for (guint i = 0; i < gChat.convs->len && !empty; i++)
		if (!((Conversation*)gChat.convs->pdata[i])->messages->len) empty = gChat.convs->pdata[i];
	if (!empty)
	{
		empty = conversationNew();
		g_ptr_array_insert(gChat.convs, 0, empty);
	}
	gChat.current = empty;
	changed();
}

/* An untouched empty conversation is dropped when it is left. */
void chatSelect(Conversation* c)
{
	if (c == gChat.current) return;
	gChat.current = c;
	for (guint i = gChat.convs->len; i-- > 0;)
	{
		Conversation* x = gChat.convs->pdata[i];
		if (x != c && !x->messages->len) g_ptr_array_remove_index(gChat.convs, i);
	}
	changed();
}

void chatRename(Conversation* c, const char* title)
{
	g_free(c->title);
	c->title = g_strstrip(g_strdup(title));
	save(c);
	changed();
}

void chatDelete(Conversation* c)
{
	guint at;

	if (c == gChat.current || c == gAnswering) chatStop();
	conversationDelete(c);
	if (!g_ptr_array_find(gChat.convs, c, &at)) return;
	if (c == gAnswering)
	{
		g_ptr_array_steal_index(gChat.convs, at);
		gAnsweringDeleted = TRUE;
	}
	else g_ptr_array_remove_index(gChat.convs, at);
	if (gChat.current == c)
	{
		gChat.current = gChat.convs->len ? gChat.convs->pdata[0] : NULL;
		if (!gChat.current) chatNew();
	}
	changed();
}

/* ------------------------------------------------------------------ the text box */

gboolean chatCanSend(void)
{
	char* t;
	gboolean ok;

	if (gChat.generating || gChat.drafting) return FALSE;
	if (gChat.attachments->len) return TRUE;
	t = g_strstrip(g_strdup(gChat.composer));
	ok = *t != 0;
	g_free(t);
	return ok;
}

void chatAttach(const char* path)
{
	char* name = g_path_get_basename(path);
	char* data = NULL;
	gsize len = 0;
	GStatBuf st;

	if (!isTextFile(name)) { if (uiToast) uiToast(T(S_ONLY_TEXT_FILES)); }
	else if (g_stat(path, &st) == 0 && st.st_size > MAX_ATTACHMENT)
	{
		char* m = TR(S_TOO_LARGE, name);
		if (uiToast) uiToast(m);
		g_free(m);
	}
	else if (g_file_get_contents(path, &data, &len, NULL))
	{
		char* text = decodeText((guint8*)data, len);
		g_ptr_array_add(gChat.attachments, attachmentNew(name, text));
		g_free(text);
	}
	else if (uiToast) uiToast(T(S_CANNOT_READ_FILE));
	g_free(data);
	g_free(name);
	changed();
}

static void runAnswer(Conversation* c);

void chatSend(void)
{
	char* text;
	Conversation* c = gChat.current;
	Message* m;

	if (!chatCanSend() || !c) return;
	text = g_strstrip(g_strdup(gChat.composer));
	if (!strcmp(text, "/save") || g_str_has_prefix(text, "/save "))
	{
		g_free(gChat.composer);
		gChat.composer = g_strdup("");
		chatDraftMemory();
	}
	else if (!strcmp(text, "/mem") || g_str_has_prefix(text, "/mem "))
	{
		char* topic = g_strstrip(g_strdup(text + 4));
		g_free(gChat.composer);
		gChat.composer = g_strdup("");
		chatLoadMemory(topic);
		g_free(topic);
	}
	else
	{
		m = messageNew(ROLE_USER, text);
		while (gChat.attachments->len) g_ptr_array_add(m->attachments, g_ptr_array_steal_index(gChat.attachments, 0));
		g_free(gChat.composer);
		gChat.composer = g_strdup("");
		if (!*c->title)
		{
			g_free(c->title);
			c->title = titleFrom(*text || !m->attachments->len ? text : ((Attachment*)m->attachments->pdata[0])->name);
		}
		append(c, m);
		save(c);
		runAnswer(c);
	}
	g_free(text);
}

/* ------------------------------------------------------------------ answers */

/* The system message: the rules file, the memory index and any memory loaded with /mem. */
char* chatSystemPrompt(Conversation* c)
{
	GString* s = g_string_new(NULL);
	char* rules = g_strstrip(rulesText());
	char* index = g_strstrip(memoryIndexText());
	gboolean first = TRUE;

	g_string_append(s, rules);
	if (*index)
		g_string_append_printf(s, "\n\n## Memory index\nThese memories exist in the user's memory folder. You cannot open them yourself: "
		                          "the app loads one when the user types /mem <topic>.\n\n%s", index);
	for (guint i = 0; i < c->messages->len; i++)
	{
		Message* m = c->messages->pdata[i];
		char* body;
		if (m->role != ROLE_MEMORY) continue;
		if (first) g_string_append(s, "\n\n## Loaded memories");
		first = FALSE;
		body = g_strstrip(g_strdup(m->content->str));
		g_string_append_printf(s, "\n\n### %s\n%s", m->memoryFile ? m->memoryFile : "memory.md", body);
		g_free(body);
	}
	g_free(rules);
	g_free(index);
	return g_string_free(s, FALSE);
}

static void wireAdd(JsonArray* a, const char* role, const char* content)
{
	JsonObject* o = json_object_new();
	json_object_set_string_member(o, "role", role);
	json_object_set_string_member(o, "content", content);
	json_array_add_object_element(a, o);
}

/* What goes to the model: the system message, what the user wrote with the text of its
 * attachments, and the answers. Memories go in the system message, notes from the app nowhere. */
JsonArray* chatWire(Conversation* c)
{
	JsonArray* a = json_array_new();
	char* sys = chatSystemPrompt(c);

	wireAdd(a, "system", sys);
	g_free(sys);
	for (guint i = 0; i < c->messages->len; i++)
	{
		Message* m = c->messages->pdata[i];
		if (m->role == ROLE_USER)
		{
			GString* s = g_string_new(m->content->str);
			for (guint k = 0; k < m->attachments->len; k++)
			{
				Attachment* x = m->attachments->pdata[k];
				g_string_append_printf(s, "\n\n--- %s ---\n%s\n--- end of %s ---", x->name, x->text, x->name);
			}
			wireAdd(a, "user", g_strstrip(s->str));
			g_string_free(s, TRUE);
		}
		else if (m->role == ROLE_ASSISTANT && m->content->len) wireAdd(a, "assistant", m->content->str);
	}
	return a;
}

typedef struct {
	Conversation* conv;
	Message* answer;
	char* model;
	ThinkTags tags;
} Answer;

static void addToAnswer(Message* answer, const char* thinking, const char* content)
{
	if (!*thinking && !*content) return;
	gChat.firstToken = TRUE;
	gChat.receivingThinking = *thinking && !*content;
	g_string_append(answer->thinking, thinking);
	if (!answer->content->len) while (*content == '\n') content++;
	g_string_append(answer->content, content);
	if (uiMessageChanged) uiMessageChanged(answer);
}

static void onChunk(const char* content, const char* thinking, gpointer data)
{
	Answer* a = data;
	GString* th = g_string_new(thinking);
	GString* co = g_string_new(NULL);

	thinkFeed(&a->tags, content, th, co);
	addToAnswer(a->answer, th->str, co->str);
	g_string_free(th, TRUE);
	g_string_free(co, TRUE);
}

static void answerDone(Reply* r, gpointer data)
{
	Answer* a = data;
	Conversation* c = a->conv;
	Message* answer = a->answer;
	GString* th = g_string_new(NULL);
	GString* co = g_string_new(NULL);
	double seconds;

	if (r->cancelled || (r->error && g_cancellable_is_cancelled(gStreamCancel))) answer->stopped = TRUE;
	else if (r->error)
	{
		append(c, messageNew(ROLE_NOTICE, r->error));
		if (r->unreachable) gChat.reachable = 0;
	}
	thinkFlush(&a->tags, th, co);
	addToAnswer(answer, th->str, co->str);
	g_string_free(th, TRUE);
	g_string_free(co, TRUE);
	seconds = stopClock();
	g_free(gChat.last.model);
	gChat.last = (Stats){ g_strdup(a->model), 0, 0, seconds };
	if (r->evalCount > 0)
	{
		double evalSeconds = r->evalDuration / 1e9;
		answer->stats = g_new0(Stats, 1);
		answer->stats->model = g_strdup(a->model);
		answer->stats->tokens = r->evalCount;
		answer->stats->seconds = seconds;
		answer->stats->tps = gChat.last.tps = evalSeconds > 0 ? r->evalCount / evalSeconds : 0;
		gChat.last.tokens = r->evalCount;
	}
	/* an answer that produced nothing at all is not kept */
	if (!answer->content->len && !answer->thinking->len && !answer->stopped) g_ptr_array_remove(c->messages, answer);
	gChat.elapsed = seconds;
	gChat.generating = gChat.receivingThinking = FALSE;
	g_clear_object(&gStreamCancel);
	gAnswering = NULL;
	if (gAnsweringDeleted) conversationFree(c);
	else save(c);
	gAnsweringDeleted = FALSE;
	g_free(a->model);
	g_free(a);
	changed();
	chatRefreshStatus();
}

static void runAnswer(Conversation* c)
{
	gboolean think = gSet.reason && chatCanReason();
	Answer* a = g_new0(Answer, 1);
	JsonNode* body;

	a->conv = c;
	a->model = g_strdup(chatModel());
	thinkInit(&a->tags);
	body = chatBody(a->model, chatWire(c), think, TRUE, think ? 8000 : 3000, FALSE);
	a->answer = messageNew(ROLE_ASSISTANT, "");
	a->answer->reasoned = think;
	append(c, a->answer);
	gChat.generating = TRUE;
	gChat.firstToken = gChat.receivingThinking = FALSE;
	startClock();
	gStreamCancel = g_cancellable_new();
	gAnswering = c;
	changed();
	ollamaStream(body, gStreamCancel, onChunk, answerDone, a);
	json_node_unref(body);
}

/* Stops the answer or the memory draft in progress by closing the connection. */
void chatStop(void)
{
	if (gStreamCancel) g_cancellable_cancel(gStreamCancel);
	if (gDraftCancel) g_cancellable_cancel(gDraftCancel);
}

/* ------------------------------------------------------------------ memories */

void chatLoadMemory(const char* topic)
{
	Conversation* c = gChat.current;
	MemoryEntry* e;
	char* text;
	char* m;
	Message* msg;

	if (!c) return;
	if (!*topic) { notice(T(S_MEM_USAGE)); return; }
	if (!(e = memoryBestMatch(topic))) { m = TR(S_NO_MEMORY_MATCHES, topic); notice(m); g_free(m); return; }
	if (!(text = memoryRead(e->file)))
	{
		m = TR(S_MEMORY_FILE_MISSING, e->file);
		notice(m);
		g_free(m);
		memoryEntryFree(e);
		return;
	}
	if (!*c->title) { g_free(c->title); c->title = g_strconcat("/mem ", topic, NULL); }
	msg = messageNew(ROLE_MEMORY, text);
	msg->memoryFile = g_strdup(e->file);
	append(c, msg);
	save(c);
	changed();
	g_free(text);
	memoryEntryFree(e);
}

/* The conversation as plain text for /save: the last 24,000 characters at most. */
char* chatTranscript(Conversation* c)
{
	GString* s = g_string_new(NULL);
	char* out;
	long n;

	for (guint i = 0; i < c->messages->len; i++)
	{
		Message* m = c->messages->pdata[i];
		const char* sep = s->len ? "\n\n" : "";
		if (m->role == ROLE_USER)
		{
			g_string_append_printf(s, "%sUser: %s", sep, m->content->str);
			for (guint k = 0; k < m->attachments->len; k++)
			{
				Attachment* a = m->attachments->pdata[k];
				g_string_append_printf(s, "\n[attached %s]\n%s", a->name, a->text);
			}
		}
		else if (m->role == ROLE_ASSISTANT && m->content->len) g_string_append_printf(s, "%sAssistant: %s", sep, m->content->str);
		else if (m->role == ROLE_MEMORY) g_string_append_printf(s, "%s[Memory %s loaded]\n%s", sep, m->memoryFile, m->content->str);
	}
	n = g_utf8_strlen(s->str, -1);
	if (n <= 24000) return g_string_free(s, FALSE);
	out = g_strconcat("…", g_utf8_offset_to_pointer(s->str, n - 24000), NULL);
	g_string_free(s, TRUE);
	return out;
}

static void draftDone(Reply* r, gpointer data)
{
	char* model = data;
	MemoryDraft* d = NULL;

	if (!r->cancelled)
	{
		const char* text = NULL;
		if (!r->error)
		{
			JsonObject* o = json_node_get_object(r->root);
			JsonNode* m = json_object_get_member(o, "message");
			if (m && JSON_NODE_HOLDS_OBJECT(m)) text = json_object_get_string_member_with_default(json_node_get_object(m), "content", "");
			d = text ? memoryDraftParse(text, model) : NULL;
		}
		if (!d)
		{
			char* msg = g_strconcat(T(S_MEMORY_NOT_PREPARED), r->error ? r->error : T(S_NOT_JSON), NULL);
			notice(msg);
			g_free(msg);
		}
	}
	stopClock();
	gChat.drafting = FALSE;
	g_clear_object(&gDraftCancel);
	g_free(model);
	changed();
	if (d && uiDraftReady) uiDraftReady(d);
	else memoryDraftFree(d);
}

/* /save: the model drafts a memory of the conversation (without reasoning, as JSON); the window
 * shows it for review. */
void chatDraftMemory(void)
{
	Conversation* c = gChat.current;
	gboolean any = FALSE;
	JsonArray* msgs;
	JsonNode* body;
	char *sys, *transcript, *user;

	for (guint i = 0; c && i < c->messages->len && !any; i++)
	{
		Role r = ((Message*)c->messages->pdata[i])->role;
		any = r == ROLE_USER || r == ROLE_ASSISTANT;
	}
	if (!any) { notice(T(S_NOTHING_TO_SAVE)); return; }
	gChat.drafting = TRUE;
	startClock();
	gDraftCancel = g_cancellable_new();
	changed();
	msgs = json_array_new();
	sys = memoryDraftPrompt(chatModel());
	transcript = chatTranscript(c);
	user = g_strconcat("Conversation:\n\n", transcript, NULL);
	wireAdd(msgs, "system", sys);
	wireAdd(msgs, "user", user);
	body = chatBody(chatModel(), msgs, FALSE, FALSE, 3000, TRUE);
	ollamaPost("api/chat", body, gDraftCancel, draftDone, g_strdup(chatModel()));
	json_node_unref(body);
	g_free(sys); g_free(transcript); g_free(user);
}

/* Writes the reviewed memory and says so in the conversation, only after checking it on disk. */
gboolean chatConfirmMemory(MemoryDraft* d, char** error)
{
	GError* err = NULL;
	char* file;
	char* m;

	if (!memorySave(d, &err))
	{
		*error = g_strdup(err->message);
		g_error_free(err);
		return FALSE;
	}
	file = sanitizeFileName(d->file);
	m = TR(S_MEMORY_SAVED, file);
	notice(m);
	g_free(m);
	g_free(file);
	return TRUE;
}
