/**
  settingswin.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Settings, in four tabs: the memory folder and its memories, the rules sent with every
  request, where Ollama runs (this computer, or another one through SSH) and the appearance
  (language, light or dark, and the colour). When the language or the look changes the window
  is built again, carrying over the rules being edited and the SSH destination not yet applied.
**/

#include "citadel.h"

static GtkWidget *gWinS, *gTabs, *gFolder, *gCount, *gMemList, *gMemMsg;
static GtkWidget *gRules, *gSaveRules, *gRevertRules, *gRulesStatus;
static GtkWidget *gLocal, *gRemote, *gHost, *gResult, *gApply;
static gboolean gRulesDirty, gRulesLoading;
static int gLastTab;

static GtkWidget* note(int text)
{
	GtkWidget* l = label(T(text), "hint small");
	gtk_label_set_wrap(GTK_LABEL(l), TRUE);
	gtk_widget_set_margin_top(l, 8);
	return l;
}

static GtkWidget* heading(const char* text, int top)
{
	GtkWidget* l = label(text, "heading");
	gtk_widget_set_margin_top(l, top);
	return l;
}

static GtkWidget* tabPage(void)
{
	GtkWidget* b = vbox(0);
	gtk_widget_set_margin_start(b, 12); gtk_widget_set_margin_end(b, 12);
	gtk_widget_set_margin_top(b, 14); gtk_widget_set_margin_bottom(b, 12);
	return b;
}

/* ------------------------------------------------------------------ Memories */

static void reloadMemories(void);

static void memoryDeleted(int choice, gpointer data)
{
	char* file = data;
	GError* err = NULL;

	if (choice == 1 && gMemMsg)
	{
		char* m = memoryDelete(file, &err) ? TR(S_DELETED, file) : g_strdup(err->message);
		gtk_label_set_text(GTK_LABEL(gMemMsg), m);
		g_free(m);
		if (err) g_error_free(err);
		reloadMemories();
	}
	g_free(file);
}

static void onDeleteMemory(GtkButton* b, gpointer d)
{
	const char* file = g_object_get_data(G_OBJECT(b), "file");
	char* text = TR(S_DELETE_MEMORY_TEXT, file);
	const char* buttons[] = { T(S_CANCEL), T(S_DELETE), NULL };
	(void)d;
	ask(T(S_DELETE_MEMORY_TITLE), text, buttons, 1, memoryDeleted, g_strdup(file));
	g_free(text);
}

static void onShowMemory(GtkButton* b, gpointer d)
{
	char* folder = memoryFolder();
	char* path = g_build_filename(folder, g_object_get_data(G_OBJECT(b), "file"), NULL);
	(void)d;
	showInFolder(path);
	g_free(path);
	g_free(folder);
}

static void reloadMemories(void)
{
	char* folder = memoryFolder();
	char* shown = shortPath(folder);
	GPtrArray* all = memoryEntries(TRUE);
	char* count = TR(S_MEMORIES_COUNT, itos(all->len));

	if (!gMemList) goto out;
	gtk_label_set_text(GTK_LABEL(gFolder), shown);
	gtk_label_set_text(GTK_LABEL(gCount), count);
	gtk_list_box_remove_all(GTK_LIST_BOX(gMemList));
	for (guint i = 0; i < all->len; i++)
	{
		MemoryEntry* e = all->pdata[i];
		GtkWidget* row = hbox(10);
		GtkWidget* text = vbox(1);
		GtkWidget* icon = gtk_image_new_from_icon_name("text-x-generic-symbolic");
		GtkWidget* topic = label(*e->topic ? e->topic : T(S_NOT_IN_INDEX), "hint small");
		GtkWidget* show = flatButton("folder-open-symbolic", NULL, T(S_SHOW_IN_FOLDER), G_CALLBACK(onShowMemory), NULL);
		GtkWidget* del = flatButton("user-trash-symbolic", NULL, T(S_DELETE), G_CALLBACK(onDeleteMemory), NULL);

		gtk_label_set_ellipsize(GTK_LABEL(topic), PANGO_ELLIPSIZE_END);
		gtk_box_append(GTK_BOX(text), label(e->file, "mono heading"));
		gtk_box_append(GTK_BOX(text), topic);
		gtk_widget_set_hexpand(text, TRUE);
		g_object_set_data_full(G_OBJECT(show), "file", g_strdup(e->file), g_free);
		g_object_set_data_full(G_OBJECT(del), "file", g_strdup(e->file), g_free);
		gtk_box_append(GTK_BOX(row), icon);
		gtk_box_append(GTK_BOX(row), text);
		gtk_box_append(GTK_BOX(row), show);
		gtk_box_append(GTK_BOX(row), del);
		gtk_widget_set_margin_start(row, 10); gtk_widget_set_margin_end(row, 6);
		gtk_widget_set_margin_top(row, 6); gtk_widget_set_margin_bottom(row, 6);
		gtk_list_box_append(GTK_LIST_BOX(gMemList), row);
	}
out:
	g_free(count);
	g_ptr_array_unref(all);
	g_free(shown);
	g_free(folder);
}

static void folderChosen(GObject* src, GAsyncResult* res, gpointer d)
{
	GFile* f = gtk_file_dialog_select_folder_finish(GTK_FILE_DIALOG(src), res, NULL);
	(void)d;
	if (!f) return;
	g_free(gSet.memoryFolder);
	gSet.memoryFolder = g_file_get_path(f);
	saveSettings();
	reloadMemories();
	g_object_unref(f);
}

static void onChoose(GtkButton* b, gpointer d)
{
	GtkFileDialog* fd = gtk_file_dialog_new();
	char* folder = memoryFolder();
	GFile* f = g_file_new_for_path(folder);
	(void)b; (void)d;
	if (g_file_test(folder, G_FILE_TEST_IS_DIR)) gtk_file_dialog_set_initial_folder(fd, f);
	gtk_file_dialog_select_folder(fd, GTK_WINDOW(gWinS), NULL, folderChosen, NULL);
	g_object_unref(f);
	g_object_unref(fd);
	g_free(folder);
}

static void onDefault(GtkButton* b, gpointer d)
{
	(void)b; (void)d;
	g_clear_pointer(&gSet.memoryFolder, g_free);
	saveSettings();
	reloadMemories();
}

static void onOpenFolder(GtkButton* b, gpointer d)
{
	char* folder = memoryFolder();
	(void)b; (void)d;
	g_mkdir_with_parents(folder, 0700);
	openPath(folder);
	g_free(folder);
}

static void onRefresh(GtkButton* b, gpointer d) { (void)b; (void)d; reloadMemories(); }

static GtkWidget* memoriesTab(void)
{
	GtkWidget* p = tabPage();
	GtkWidget* row = hbox(8);
	GtkWidget* choose = gtk_button_new_with_label(T(S_CHOOSE));
	GtkWidget* def = gtk_button_new_with_label(T(S_DEFAULT));
	GtkWidget* head = hbox(4);
	GtkWidget* open = gtk_button_new_with_label(T(S_OPEN_FOLDER));
	GtkWidget* scroll = gtk_scrolled_window_new();
	char* dflt = defaultMemoryFolder();
	char* dfltShown = shortPath(dflt);

	gtk_box_append(GTK_BOX(p), heading(T(S_MEMORY_FOLDER), 0));
	gFolder = label(NULL, "mono");
	gtk_label_set_ellipsize(GTK_LABEL(gFolder), PANGO_ELLIPSIZE_MIDDLE);
	gtk_widget_set_hexpand(gFolder, TRUE);
	g_signal_connect(choose, "clicked", G_CALLBACK(onChoose), NULL);
	g_signal_connect(def, "clicked", G_CALLBACK(onDefault), NULL);
	gtk_widget_set_tooltip_text(def, dfltShown);
	gtk_widget_set_margin_top(row, 8);
	gtk_box_append(GTK_BOX(row), gFolder);
	gtk_box_append(GTK_BOX(row), choose);
	gtk_box_append(GTK_BOX(row), def);
	gtk_box_append(GTK_BOX(p), row);
	gtk_box_append(GTK_BOX(p), note(S_MEMORY_FOLDER_NOTE));

	gCount = label(NULL, "heading");
	gtk_widget_set_hexpand(gCount, TRUE);
	gtk_widget_add_css_class(open, "flat");
	g_signal_connect(open, "clicked", G_CALLBACK(onOpenFolder), NULL);
	gtk_widget_set_margin_top(head, 16);
	gtk_widget_set_margin_bottom(head, 8);
	gtk_box_append(GTK_BOX(head), gCount);
	gtk_box_append(GTK_BOX(head), open);
	gtk_box_append(GTK_BOX(head), flatButton("view-refresh-symbolic", NULL, T(S_REFRESH), G_CALLBACK(onRefresh), NULL));
	gtk_box_append(GTK_BOX(p), head);

	gMemList = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(gMemList), GTK_SELECTION_NONE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), gMemList);
	gtk_widget_add_css_class(scroll, "frame-list");
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_box_append(GTK_BOX(p), scroll);
	gMemMsg = label(NULL, "hint small");
	gtk_widget_set_margin_top(gMemMsg, 8);
	gtk_box_append(GTK_BOX(p), gMemMsg);
	g_free(dfltShown);
	g_free(dflt);
	return p;
}

/* ------------------------------------------------------------------ Rules */

static void setDirty(gboolean dirty)
{
	gRulesDirty = dirty;
	gtk_widget_set_sensitive(gSaveRules, dirty);
	gtk_widget_set_sensitive(gRevertRules, dirty);
}

static void setRules(const char* text, gboolean dirty)
{
	gRulesLoading = TRUE;
	gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(gRules)), text, -1);
	gRulesLoading = FALSE;
	setDirty(dirty);
}

static char* rulesInBox(void)
{
	GtkTextBuffer* b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(gRules));
	GtkTextIter s, e;
	gtk_text_buffer_get_bounds(b, &s, &e);
	return gtk_text_buffer_get_text(b, &s, &e, FALSE);
}

static void doSaveRules(void)
{
	char* text = rulesInBox();
	GError* err = NULL;

	if (saveRules(text, &err)) { gtk_label_set_text(GTK_LABEL(gRulesStatus), T(S_RULES_SAVED)); setDirty(FALSE); }
	else { gtk_label_set_text(GTK_LABEL(gRulesStatus), err->message); g_error_free(err); }
	g_free(text);
}

static void onRulesChanged(GtkTextBuffer* b, gpointer d) { (void)b; (void)d; if (!gRulesLoading) setDirty(TRUE); }
static void onSaveRules(GtkButton* b, gpointer d)        { (void)b; (void)d; doSaveRules(); }
static void onRestore(GtkButton* b, gpointer d)          { (void)b; (void)d; setRules(defaultRules(), TRUE); }

static void onRevert(GtkButton* b, gpointer d)
{
	char* r = rulesText();
	(void)b; (void)d;
	setRules(r, FALSE);
	g_free(r);
}

static GtkWidget* rulesTab(void)
{
	GtkWidget* p = tabPage();
	GtkWidget* scroll = gtk_scrolled_window_new();
	GtkWidget* bottom = hbox(8);
	GtkWidget* restore = gtk_button_new_with_label(T(S_RESTORE_DEFAULTS));
	char* file = rulesFile();
	char* shown = shortPath(file);
	char* text = rulesText();
	GtkWidget* intro = label(T(S_RULES_INTRO), "hint small");

	gtk_label_set_wrap(GTK_LABEL(intro), TRUE);
	gtk_box_append(GTK_BOX(p), intro);
	gtk_box_append(GTK_BOX(p), label(shown, "hint small mono"));
	gtk_widget_set_margin_bottom(gtk_widget_get_last_child(p), 8);
	gRules = gtk_text_view_new();
	gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(gRules), GTK_WRAP_WORD_CHAR);
	gtk_text_view_set_monospace(GTK_TEXT_VIEW(gRules), TRUE);
	gtk_text_view_set_left_margin(GTK_TEXT_VIEW(gRules), 10);
	gtk_text_view_set_right_margin(GTK_TEXT_VIEW(gRules), 10);
	gtk_text_view_set_top_margin(GTK_TEXT_VIEW(gRules), 10);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), gRules);
	gtk_widget_add_css_class(scroll, "frame-list");
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_box_append(GTK_BOX(p), scroll);

	gRulesStatus = label(NULL, "hint small");
	gtk_widget_set_hexpand(gRulesStatus, TRUE);
	gRevertRules = gtk_button_new_with_label(T(S_REVERT));
	gSaveRules = gtk_button_new_with_label(T(S_SAVE));
	gtk_widget_set_tooltip_text(gSaveRules, "Ctrl+S");
	gtk_widget_add_css_class(gSaveRules, "accent-button");
	g_signal_connect(restore, "clicked", G_CALLBACK(onRestore), NULL);
	g_signal_connect(gRevertRules, "clicked", G_CALLBACK(onRevert), NULL);
	g_signal_connect(gSaveRules, "clicked", G_CALLBACK(onSaveRules), NULL);
	gtk_widget_set_margin_top(bottom, 10);
	gtk_box_append(GTK_BOX(bottom), gRulesStatus);
	gtk_box_append(GTK_BOX(bottom), restore);
	gtk_box_append(GTK_BOX(bottom), gRevertRules);
	gtk_box_append(GTK_BOX(bottom), gSaveRules);
	gtk_box_append(GTK_BOX(p), bottom);
	setRules(text, FALSE);
	g_signal_connect(gtk_text_view_get_buffer(GTK_TEXT_VIEW(gRules)), "changed", G_CALLBACK(onRulesChanged), NULL);
	g_free(text);
	g_free(shown);
	g_free(file);
	return p;
}

/* ------------------------------------------------------------------ Ollama */

static void applied(Reply* r, gpointer d)
{
	(void)d;
	if (gApply) gtk_widget_set_sensitive(gApply, TRUE);
	if (gResult)
	{
		if (r->error) gtk_label_set_text(GTK_LABEL(gResult), r->error);
		else
		{
			GPtrArray* names = modelNames(r->root, TRUE);
			char* head = TR(S_CONNECTED_MODELS, itos(names->len));
			char* list;
			char* all;
			g_ptr_array_add(names, NULL);
			list = g_strjoinv(", ", (char**)names->pdata);
			all = g_strconcat(head, list, NULL);
			gtk_label_set_text(GTK_LABEL(gResult), all);
			g_free(all); g_free(list); g_free(head);
			g_ptr_array_unref(names);
		}
	}
	chatRefreshStatus();
}

static void onApply(GtkButton* b, gpointer d)
{
	char* host = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(gHost))));
	(void)b; (void)d;
	gSet.useSsh = gtk_check_button_get_active(GTK_CHECK_BUTTON(gRemote)) && *host;
	g_free(gSet.sshHost);
	gSet.sshHost = *host ? host : NULL;
	if (!*host) g_free(host);
	saveSettings();
	connStop();
	gtk_widget_set_sensitive(gApply, FALSE);
	gtk_label_set_text(GTK_LABEL(gResult), T(S_CONNECTING));
	ollamaGet("api/tags", applied, NULL);
}

static void onWhere(GtkCheckButton* b, gpointer d)
{
	(void)b; (void)d;
	gtk_widget_set_sensitive(gHost, gtk_check_button_get_active(GTK_CHECK_BUTTON(gRemote)));
}

static GtkWidget* ollamaTab(void)
{
	GtkWidget* p = tabPage();
	GtkWidget* row = hbox(12);

	gtk_box_append(GTK_BOX(p), heading(T(S_WHERE_OLLAMA), 0));
	gLocal = gtk_check_button_new_with_label(T(S_THIS_COMPUTER));
	gRemote = gtk_check_button_new_with_label(T(S_ANOTHER_COMPUTER));
	gtk_check_button_set_group(GTK_CHECK_BUTTON(gRemote), GTK_CHECK_BUTTON(gLocal));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(gSet.useSsh ? gRemote : gLocal), TRUE);
	gtk_widget_set_margin_top(gLocal, 10);
	gtk_widget_set_margin_top(gRemote, 4);
	gtk_box_append(GTK_BOX(p), gLocal);
	gtk_box_append(GTK_BOX(p), gRemote);
	gHost = gtk_entry_new();
	gtk_editable_set_text(GTK_EDITABLE(gHost), gSet.sshHost ? gSet.sshHost : "");
	gtk_entry_set_placeholder_text(GTK_ENTRY(gHost), T(S_HOST_HINT));
	gtk_widget_set_tooltip_text(gHost, T(S_HOST_HINT));
	gtk_widget_set_halign(gHost, GTK_ALIGN_START);
	gtk_widget_set_size_request(gHost, 340, -1);
	gtk_widget_set_margin_start(gHost, 26);
	gtk_widget_set_margin_top(gHost, 8);
	gtk_widget_add_css_class(gHost, "mono");
	gtk_widget_set_sensitive(gHost, gSet.useSsh);
	g_signal_connect(gRemote, "toggled", G_CALLBACK(onWhere), NULL);
	gtk_box_append(GTK_BOX(p), gHost);
	gtk_box_append(GTK_BOX(p), note(S_SSH_NOTE));
	gApply = gtk_button_new_with_label(T(S_APPLY_TEST));
	g_signal_connect(gApply, "clicked", G_CALLBACK(onApply), NULL);
	gResult = label(NULL, "hint small");
	gtk_label_set_wrap(GTK_LABEL(gResult), TRUE);
	gtk_widget_set_hexpand(gResult, TRUE);
	gtk_widget_set_valign(gApply, GTK_ALIGN_START);
	gtk_widget_set_margin_top(row, 14);
	gtk_box_append(GTK_BOX(row), gApply);
	gtk_box_append(GTK_BOX(row), gResult);
	gtk_box_append(GTK_BOX(p), row);
	return p;
}

/* ------------------------------------------------------------------ Appearance */

static void onLanguageChoice(GtkButton* b, gpointer d)
{
	(void)b;
	if (GPOINTER_TO_INT(d) == gLang) return;
	gLang = gSet.lang = GPOINTER_TO_INT(d);
	saveSettings();
	if (themeChanged) themeChanged();
}

static void onThemeChoice(GtkButton* b, gpointer d)
{
	(void)b;
	gSet.theme = GPOINTER_TO_INT(d);
	saveSettings();
	refreshTheme();
	if (themeChanged) themeChanged();
}

static void onAccent(GtkButton* b, gpointer d)
{
	(void)b;
	gSet.accent = GPOINTER_TO_INT(d);
	saveSettings();
	refreshTheme();
	if (themeChanged) themeChanged();
}

/* A choice filled with the accent colour when it is the current one. */
static GtkWidget* choice(const char* text, gboolean on, GCallback cb, int value)
{
	GtkWidget* b = gtk_button_new_with_label(text);
	gtk_widget_add_css_class(b, "choice");
	if (on) gtk_widget_add_css_class(b, "on");
	g_signal_connect(b, "clicked", cb, GINT_TO_POINTER(value));
	return b;
}

static GtkWidget* appearanceTab(void)
{
	GtkWidget* p = tabPage();
	GtkWidget* langs = hbox(6);
	GtkWidget* looks = hbox(6);
	GtkWidget* grid = gtk_grid_new();
	GtkWidget* scroll = gtk_scrolled_window_new();
	const int NAMES[LANG_COUNT] = { S_LANG_NAME_EN, S_LANG_NAME_ES, S_LANG_NAME_JA };
	const int THEMES[3][2] = { { THEME_SYSTEM, S_AS_SYSTEM }, { THEME_LIGHT, S_LIGHT }, { THEME_DARK, S_DARK } };

	/* the heading names the setting in the three languages, so it can be found from any of them */
	gtk_box_append(GTK_BOX(p), heading(T(S_LANGUAGE_MENU), 0));
	for (int i = 0; i < LANG_COUNT; i++) gtk_box_append(GTK_BOX(langs), choice(T(NAMES[i]), gLang == i, G_CALLBACK(onLanguageChoice), i));
	gtk_widget_set_margin_top(langs, 8);
	gtk_box_append(GTK_BOX(p), langs);
	gtk_box_append(GTK_BOX(p), heading(T(S_APPEARANCE), 18));
	for (int i = 0; i < 3; i++)
		gtk_box_append(GTK_BOX(looks), choice(T(THEMES[i][1]), gSet.theme == THEMES[i][0], G_CALLBACK(onThemeChoice), THEMES[i][0]));
	gtk_widget_set_margin_top(looks, 8);
	gtk_box_append(GTK_BOX(p), looks);
	gtk_box_append(GTK_BOX(p), heading(T(S_COLOUR), 18));
	gtk_grid_set_column_spacing(GTK_GRID(grid), 6);
	gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
	gtk_widget_set_margin_top(grid, 8);
	for (int i = 0; i < ACCENT_COUNT; i++)
	{
		GtkWidget* b = gtk_button_new();
		GtkWidget* cell = vbox(4);
		GdkTexture* t = iconTexture(i, 104);
		GtkWidget* img = gtk_image_new_from_paintable(GDK_PAINTABLE(t));
		GtkWidget* name = gtk_label_new(T(ACCENTS[i].name));

		gtk_image_set_pixel_size(GTK_IMAGE(img), 52);
		gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
		gtk_label_set_max_width_chars(GTK_LABEL(name), 10);
		gtk_widget_add_css_class(name, "small");
		gtk_box_append(GTK_BOX(cell), img);
		gtk_box_append(GTK_BOX(cell), name);
		gtk_widget_set_size_request(cell, 84, -1);
		gtk_button_set_child(GTK_BUTTON(b), cell);
		gtk_widget_add_css_class(b, "swatch");
		if (i == gSet.accent) gtk_widget_add_css_class(b, "current");
		gtk_widget_set_tooltip_text(b, T(ACCENTS[i].name));
		gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_LABEL, T(ACCENTS[i].name), -1);
		g_signal_connect(b, "clicked", G_CALLBACK(onAccent), GINT_TO_POINTER(i));
		gtk_grid_attach(GTK_GRID(grid), b, i % 6, i / 6, 1, 1);
		if (t) g_object_unref(t);
	}
	gtk_box_append(GTK_BOX(p), grid);
	gtk_box_append(GTK_BOX(p), note(S_COLOUR_USE));
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), p);
	return scroll;
}

/* ------------------------------------------------------------------ the window */

static void onTab(GtkNotebook* n, GtkWidget* page, guint i, gpointer d)
{
	(void)n; (void)page; (void)d;
	gLastTab = i;
}

/* Ctrl+S saves the rules when they changed. */
static gboolean onKey(GtkEventControllerKey* k, guint key, guint code, GdkModifierType mods, gpointer d)
{
	(void)k; (void)code; (void)d;
	if ((mods & GDK_CONTROL_MASK) && (key == GDK_KEY_s || key == GDK_KEY_S) && gRulesDirty) { doSaveRules(); return TRUE; }
	return FALSE;
}

static void onGone(GtkWidget* w, gpointer d)
{
	(void)w; (void)d;
	gWinS = gTabs = gFolder = gCount = gMemList = gMemMsg = NULL;
	gRules = gSaveRules = gRevertRules = gRulesStatus = NULL;
	gLocal = gRemote = gHost = gResult = gApply = NULL;
	gRulesDirty = FALSE;
}

static void fill(void)
{
	const char* names[4] = { T(S_MEMORIES), T(S_RULES), "Ollama", T(S_APPEARANCE) };
	GtkWidget* (*pages[4])(void) = { memoriesTab, rulesTab, ollamaTab, appearanceTab };

	gtk_window_set_title(GTK_WINDOW(gWinS), T(S_SETTINGS_TITLE));
	gTabs = gtk_notebook_new();
	for (int i = 0; i < 4; i++) gtk_notebook_append_page(GTK_NOTEBOOK(gTabs), pages[i](), gtk_label_new(names[i]));
	gtk_widget_set_margin_start(gTabs, 10); gtk_widget_set_margin_end(gTabs, 10);
	gtk_widget_set_margin_top(gTabs, 8); gtk_widget_set_margin_bottom(gTabs, 10);
	gtk_window_set_child(GTK_WINDOW(gWinS), gTabs);
	gtk_notebook_set_current_page(GTK_NOTEBOOK(gTabs), gLastTab);
	g_signal_connect(gTabs, "switch-page", G_CALLBACK(onTab), NULL);
	reloadMemories();
}

/* A new language or look: the window again, with what was being edited and not yet saved. */
void refreshSettingsWindow(void)
{
	char* rules = NULL;
	char* host;
	gboolean remote;

	if (!gWinS) return;
	if (gRulesDirty) rules = rulesInBox();
	host = g_strdup(gtk_editable_get_text(GTK_EDITABLE(gHost)));
	remote = gtk_check_button_get_active(GTK_CHECK_BUTTON(gRemote));
	fill();
	if (rules) setRules(rules, TRUE);
	gtk_editable_set_text(GTK_EDITABLE(gHost), host);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(remote ? gRemote : gLocal), TRUE);
	g_free(rules);
	g_free(host);
}

/* Opens Settings at a tab (0 Memories, 1 Rules, 2 Ollama, 3 Appearance), or at the last one. */
void showSettings(int tab)
{
	GtkEventController* keys;

	if (tab >= 0 && tab < 4) gLastTab = tab;
	if (gWinS)
	{
		gtk_notebook_set_current_page(GTK_NOTEBOOK(gTabs), gLastTab);
		gtk_window_present(GTK_WINDOW(gWinS));
		return;
	}
	gWinS = dialogWindow(T(S_SETTINGS_TITLE), 720, TRUE);
	gtk_window_set_modal(GTK_WINDOW(gWinS), FALSE);
	gtk_window_set_default_size(GTK_WINDOW(gWinS), 720, 560);
	keys = gtk_event_controller_key_new();
	g_signal_connect(keys, "key-pressed", G_CALLBACK(onKey), NULL);
	gtk_widget_add_controller(gWinS, keys);
	g_signal_connect(gWinS, "destroy", G_CALLBACK(onGone), NULL);
	fill();
	gtk_window_present(GTK_WINDOW(gWinS));
}
