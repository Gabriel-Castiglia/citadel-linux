/**
  citadel.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The start: the command line, the texts in the language chosen, the folders Citadel writes to,
  the log, and the single running copy (starting Citadel again brings its window to the front).
**/

#define UI_STRINGS_TABLE
#include "citadel.h"

#include <errno.h>
#include <glib/gstdio.h>

int gLang = LANG_EN;
char* gConfigDir;
char* gDataDir;
char* gStateDir;
GtkApplication* gApp;

#define MAX_LOG (512 * 1024)            /* past this, citadel.log becomes citadel.old.log */

/* ------------------------------------------------------------------ texts */

const char* T(int id)
{
	if (id < 0 || id >= S_COUNT) return "";
	return STRINGS[gLang][id] ? STRINGS[gLang][id] : STRINGS[LANG_EN][id];
}

char* trv(int id, const char* const* args)
{
	const char* t = T(id);
	GString* s = g_string_new(NULL);
	int count = 0;

	while (args[count]) count++;
	for (const char* p = t; *p; p++)
	{
		if (p[0] == '{' && g_ascii_isdigit(p[1]) && p[2] == '}')
		{
			int n = p[1] - '0';
			g_string_append(s, n < count ? args[n] : "");
			p += 2;
		}
		else g_string_append_c(s, *p);
	}
	return g_string_free(s, FALSE);
}

static char* rotating(void)
{
	static char buf[8][32];
	static int next;
	return buf[next++ & 7];
}

const char* itos(long v)
{
	char* b = rotating();
	snprintf(b, 32, "%ld", v);
	return b;
}

/* One decimal and a point whatever the locale, as the Windows and Mac versions show it. */
const char* dtos(double v)
{
	char* b = rotating();
	g_ascii_formatd(b, 32, "%.1f", v);
	return b;
}

/* The set of "{n}" a text uses, as a bit mask, so two languages can be compared. */
static unsigned placeholders(const char* t)
{
	unsigned m = 0;
	for (const char* p = t; *p; p++)
		if (p[0] == '{' && g_ascii_isdigit(p[1]) && p[2] == '}') m |= 1u << (p[1] - '0');
	return m;
}

int placeholdersMatch(const char* a, const char* b)
{
	return placeholders(a) == placeholders(b);
}

/* ------------------------------------------------------------------ folders */

static char* gShotRoot;                 /* --data of a screenshot: shown as the default folders */

void setDataRoot(const char* dir)
{
	char* abs = g_canonicalize_filename(dir, NULL);

	g_free(gConfigDir); g_free(gDataDir); g_free(gStateDir);
	gConfigDir = g_build_filename(abs, "config", NULL);
	gDataDir = g_build_filename(abs, "data", NULL);
	gStateDir = g_build_filename(abs, "state", NULL);
	g_free(abs);
}

static void defaultFolders(void)
{
	gConfigDir = g_build_filename(g_get_user_config_dir(), "citadel", NULL);
	gDataDir = g_build_filename(g_get_user_data_dir(), "citadel", NULL);
	gStateDir = g_build_filename(g_get_user_state_dir(), "citadel", NULL);
}

char* conversationsDir(void)   { return g_build_filename(gDataDir, "conversations", NULL); }
char* rulesFile(void)          { return g_build_filename(gConfigDir, "rules.md", NULL); }
char* defaultMemoryFolder(void){ return g_build_filename(gDataDir, "memories", NULL); }

static char* replacePrefix(const char* path, const char* prefix, const char* with)
{
	size_t n = strlen(prefix);
	if (n && !strncmp(path, prefix, n) && (path[n] == '/' || !path[n])) return g_strconcat(with, path + n, NULL);
	return NULL;
}

/* The path as the user knows it: the home folder as "~". In a screenshot the throw-away folders
 * given with --data are shown as the real ones, so the pictures show the paths of a real
 * installation and nothing of the computer they were taken on. */
char* shortPath(const char* path)
{
	char* out = NULL;

	if (gShotRoot)
	{
		const char* names[3][2] = { { "config", "~/.config/citadel" }, { "data", "~/.local/share/citadel" }, { "state", "~/.local/state/citadel" } };
		for (int i = 0; i < 3 && !out; i++)
		{
			char* root = g_build_filename(gShotRoot, names[i][0], NULL);
			out = replacePrefix(path, root, names[i][1]);
			g_free(root);
		}
	}
	if (!out) out = replacePrefix(path, g_get_home_dir(), "~");
	return out ? out : g_strdup(path);
}

/* Written to a temporary file that is flushed to the disk before it takes the place of the old
 * one, so a crash or a power cut leaves the old file or the new one, never half of one. */
gboolean writeText(const char* path, const char* text, GError** error)
{
	char* dir = g_path_get_dirname(path);
	gboolean ok = g_mkdir_with_parents(dir, 0700) == 0
	              && g_file_set_contents_full(path, text, -1, G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, error);
	if (!ok && error && !*error) g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(errno), "%s: %s", dir, g_strerror(errno));
	g_free(dir);
	return ok;
}

/* What went wrong, with the time, for the Troubleshooting table of the README. */
void logLine(const char* fmt, ...)
{
	char* file = g_build_filename(gStateDir, "citadel.log", NULL);
	GStatBuf st;
	FILE* f;
	va_list ap;

	if (g_mkdir_with_parents(gStateDir, 0700) == 0)
	{
		if (g_stat(file, &st) == 0 && st.st_size > MAX_LOG)
		{
			char* old = g_build_filename(gStateDir, "citadel.old.log", NULL);
			g_rename(file, old);
			g_free(old);
		}
		if ((f = g_fopen(file, "a")))
		{
			GDateTime* now = g_date_time_new_now_local();
			char* stamp = g_date_time_format(now, "%Y-%m-%dT%H:%M:%S");
			fprintf(f, "%s  ", stamp);
			va_start(ap, fmt);
			vfprintf(f, fmt, ap);
			va_end(ap);
			fputc('\n', f);
			fclose(f);
			g_free(stamp);
			g_date_time_unref(now);
		}
	}
	g_free(file);
}

/* ------------------------------------------------------------------ the command line */

typedef struct {
	const char* selftest;
	gboolean ollama;
	const char* data;
	const char* memory;
	const char* model;
	const char* shot;
	const char* window;                 /* main, settings, about, save or update */
	const char* tab;
	const char* lang;
	const char* theme;
	const char* accent;
	const char* size;
	const char* search;
	gboolean help, version;
	const char* bad;
} Args;

static Args gArgs;

static void usage(FILE* f)
{
	fprintf(f,
		"Usage: citadel [OPTION]\n"
		"Chat with local language models served by Ollama.\n\n"
		"  --data DIR            keep the settings, conversations, memories and log in DIR\n"
		"  --selftest=LOG        check the texts, conversations, search, export, memories and\n"
		"                        updates without a window; the exit code is the number of failures\n"
		"  --ollama              with --selftest: also chat with Ollama end to end, with\n"
		"                        --model=NAME (a model Ollama has) and the memories in a\n"
		"                        temporary folder\n"
		"  --memory-folder DIR   use DIR as the memory folder for this run, whatever the\n"
		"                        settings say\n"
		"  --shot=FILE.png       draw a window into a picture and exit; with\n"
		"                        --window=main|settings|about|save|update, --tab=0..3,\n"
		"                        --lang=en|es|ja, --theme=system|light|dark, --accent=NAME,\n"
		"                        --size=WxH, --search=TEXT and --model=NAME; a shot.json in\n"
		"                        the folder of --data gives the state of Ollama shown\n"
		"  --version             print the version\n"
		"  --help                print this help\n");
}

static const char* value(const char* arg, const char* name)
{
	size_t n = strlen(name);
	return !strncmp(arg, name, n) && arg[n] == '=' ? arg + n + 1 : NULL;
}

static void parseArgs(int argc, char** argv)
{
	for (int i = 1; i < argc; i++)
	{
		const char* a = argv[i];
		const char* v;

		if (!strcmp(a, "--help") || !strcmp(a, "-h")) gArgs.help = TRUE;
		else if (!strcmp(a, "--version")) gArgs.version = TRUE;
		else if (!strcmp(a, "--ollama")) gArgs.ollama = TRUE;
		else if (!strcmp(a, "--data") && i + 1 < argc) gArgs.data = argv[++i];
		else if ((v = value(a, "--data"))) gArgs.data = v;
		else if (!strcmp(a, "--memory-folder") && i + 1 < argc) gArgs.memory = argv[++i];
		else if ((v = value(a, "--memory-folder"))) gArgs.memory = v;
		else if ((v = value(a, "--model"))) gArgs.model = v;
		else if ((v = value(a, "--selftest"))) gArgs.selftest = v;
		else if ((v = value(a, "--shot"))) gArgs.shot = v;
		else if ((v = value(a, "--window"))) gArgs.window = v;
		else if ((v = value(a, "--tab"))) gArgs.tab = v;
		else if ((v = value(a, "--lang"))) gArgs.lang = v;
		else if ((v = value(a, "--theme"))) gArgs.theme = v;
		else if ((v = value(a, "--accent"))) gArgs.accent = v;
		else if ((v = value(a, "--size"))) gArgs.size = v;
		else if ((v = value(a, "--search"))) gArgs.search = v;
		else if (!gArgs.bad) gArgs.bad = a;
	}
}

static int langFromCode(const char* c)
{
	if (!g_ascii_strcasecmp(c, "es")) return LANG_ES;
	if (!g_ascii_strcasecmp(c, "ja")) return LANG_JA;
	return LANG_EN;
}

/* ------------------------------------------------------------------ screenshots */

GtkWidget* gDialog;

static gboolean takeShot(gpointer data)
{
	GtkWidget* w = gDialog ? gDialog : GTK_WIDGET(gWin);
	int width = gtk_widget_get_width(w), height = gtk_widget_get_height(w);
	int scale = gtk_widget_get_scale_factor(w);     /* GDK_SCALE=2 gives a picture twice as big */
	GdkPaintable* p = gtk_widget_paintable_new(w);
	GtkSnapshot* s = gtk_snapshot_new();
	GskRenderNode* node;
	GdkTexture* tex = NULL;
	int ok = 0;

	(void)data;
	gtk_snapshot_scale(s, scale, scale);
	gdk_paintable_snapshot(p, s, width, height);
	node = gtk_snapshot_free_to_node(s);
	if (node)
	{
		GskRenderer* r = gtk_native_get_renderer(GTK_NATIVE(w));
		tex = gsk_renderer_render_texture(r, node, &GRAPHENE_RECT_INIT(0, 0, width * scale, height * scale));
		gsk_render_node_unref(node);
	}
	if (tex) { ok = gdk_texture_save_to_png(tex, gArgs.shot); g_object_unref(tex); }
	g_object_unref(p);
	if (!ok) fprintf(stderr, "citadel: could not write %s\n", gArgs.shot);
	g_application_quit(G_APPLICATION(gApp));
	return G_SOURCE_REMOVE;
}

static void answerNothing(int choice, gpointer data) { (void)choice; (void)data; }

static MemoryDraft* gShotDraft;         /* the memory preview of the pictures, from shot.json */

static char* member(JsonObject* o, const char* k)
{
	return o && json_object_has_member(o, k) ? g_strdup(json_object_get_string_member(o, k)) : NULL;
}

/* The state the pictures show, from shot.json in the folder of --data (tools/make_demo.py writes
 * it): the models Ollama has, the one loaded and the memory the model drafts after /save. With it
 * the pictures need no Ollama and do not depend on what a model happens to write. */
static void loadShotState(void)
{
	char* file = gShotRoot ? g_build_filename(gShotRoot, "shot.json", NULL) : NULL;
	JsonParser* p = json_parser_new();

	if (file && json_parser_load_from_file(p, file, NULL) && JSON_NODE_HOLDS_OBJECT(json_parser_get_root(p)))
	{
		JsonObject* o = json_node_get_object(json_parser_get_root(p));
		JsonArray* a = json_object_has_member(o, "models") ? json_object_get_array_member(o, "models") : NULL;
		JsonObject* d = json_object_has_member(o, "draft") ? json_object_get_object_member(o, "draft") : NULL;
		GPtrArray* models = g_ptr_array_new_with_free_func(g_free);
		char* loaded = member(o, "loaded");

		for (guint i = 0; a && i < json_array_get_length(a); i++) g_ptr_array_add(models, g_strdup(json_array_get_string_element(a, i)));
		g_ptr_array_add(models, NULL);
		chatFixState((char**)models->pdata, loaded);
		g_ptr_array_unref(models);
		g_free(loaded);
		if (d)
		{
			gShotDraft = g_new0(MemoryDraft, 1);
			gShotDraft->file = member(d, "file");
			gShotDraft->indexLine = member(d, "index");
			gShotDraft->content = member(d, "content");
		}
	}
	g_object_unref(p);
	g_free(file);
}

/* The memory preview waits for the model's draft; the picture is taken once it is open. */
static gboolean shotWhenReady(gpointer data)
{
	static int waited;
	(void)data;
	if (gDialog) { g_timeout_add(900, takeShot, NULL); return G_SOURCE_REMOVE; }
	if (++waited > 1200 || (!gChat.drafting && waited > 20))
	{
		fprintf(stderr, "citadel: no memory preview opened\n");
		g_application_quit(G_APPLICATION(gApp));
		return G_SOURCE_REMOVE;
	}
	return G_SOURCE_CONTINUE;
}

static gboolean openForShot(gpointer data)
{
	const char* w = gArgs.window ? gArgs.window : "main";

	(void)data;
	if (gArgs.search) showSearch(gArgs.search);
	if (!strcmp(w, "settings")) showSettings(gArgs.tab ? atoi(gArgs.tab) : 0);
	else if (!strcmp(w, "about")) showAbout();
	else if (!strcmp(w, "update"))
	{
		char* next = g_strdup_printf("%d.%d.0", CITADEL_VER_MAJOR, CITADEL_VER_MINOR + 1);
		showNewVersion(next, TRUE, answerNothing, NULL);
		g_free(next);
	}
	else if (!strcmp(w, "save"))
	{
		if (gShotDraft && uiDraftReady) { uiDraftReady(gShotDraft); gShotDraft = NULL; }
		else chatDraftMemory();
		g_timeout_add(250, shotWhenReady, NULL);
		return G_SOURCE_REMOVE;
	}
	g_timeout_add(900, takeShot, NULL);
	return G_SOURCE_REMOVE;
}

/* ------------------------------------------------------------------ the application */

static void onActivate(GApplication* app, gpointer data)
{
	(void)app; (void)data;
	if (gWin)
	{
		/* Citadel started again: the open window comes to the front, restored if minimised */
		gtk_window_unminimize(gWin);
		gtk_window_present(gWin);
		return;
	}
	themeInit();
	refreshTheme();
	chatStart(TRUE);
	if (gArgs.shot) loadShotState();
	else restoreDraft();
	buildWindow();
	if (gArgs.shot)
	{
		int w, h;
		if (gArgs.size && sscanf(gArgs.size, "%dx%d", &w, &h) == 2) gtk_window_set_default_size(gWin, w, h);
		gtk_window_present(gWin);
		/* time for the first look at Ollama (or the state of shot.json) to reach the status line */
		g_timeout_add(1500, openForShot, NULL);
		return;
	}
	gtk_window_present(gWin);
	updateInit();
}

int main(int argc, char** argv)
{
	GApplicationFlags flags = G_APPLICATION_DEFAULT_FLAGS;
	int rc;

	parseArgs(argc, argv);
	if (gArgs.help) { usage(stdout); return 0; }
	if (gArgs.version) { printf("citadel %s\n", CITADEL_VERSION_STR); return 0; }
	if (gArgs.bad) { fprintf(stderr, "citadel: unknown option %s\n", gArgs.bad); usage(stderr); return 2; }

	defaultFolders();
	if (gArgs.data) setDataRoot(gArgs.data);
	if (gArgs.memory) gMemoryOverride = g_canonicalize_filename(gArgs.memory, NULL);
	if (gArgs.selftest)
	{
		gLang = LANG_EN;
		if (gArgs.model) { gSet.model = g_strdup(gArgs.model); }
		return selfTest(gArgs.selftest, gArgs.ollama);
	}

	loadSettings();
	if (gArgs.shot)
	{
		/* the pictures use the default settings and the folders of --data: nothing of this computer */
		gNoSave = 1;
		gShotRoot = gArgs.data ? g_canonicalize_filename(gArgs.data, NULL) : NULL;
		gSet.theme = THEME_SYSTEM;
		if (gArgs.lang) gSet.lang = langFromCode(gArgs.lang);
		if (gArgs.theme) gSet.theme = !strcmp(gArgs.theme, "dark") ? THEME_DARK : !strcmp(gArgs.theme, "light") ? THEME_LIGHT : THEME_SYSTEM;
		if (gArgs.accent) gSet.accent = accentFromKey(gArgs.accent);
		if (gArgs.model) { g_free(gSet.model); gSet.model = g_strdup(gArgs.model); }
	}
	gLang = gSet.lang;
	/* a test copy (pictures, throw-away data) never takes over the user's running Citadel */
	if (gArgs.shot || gArgs.data) flags |= G_APPLICATION_NON_UNIQUE;

	netSetAgent();
	gChat.persist = !gArgs.shot;
	gApp = gtk_application_new(APP_ID, flags);
	g_signal_connect(gApp, "activate", G_CALLBACK(onActivate), NULL);
	rc = g_application_run(G_APPLICATION(gApp), 1, argv);
	connStop();
	g_object_unref(gApp);
	if (rc == 0 && updateRelaunch()) return 1;   /* reached only when starting the new Citadel failed */
	return rc;
}
