/**
  dialogs.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The windows that open over the main one: About Citadel, the review of a memory drafted by
  /save, the question about a new version, and a one-line prompt (Rename).
**/

#include "citadel.h"

#define LICENSE_FILE "/usr/share/common-licenses/GPL-2"
#define LICENSE_URL  "https://www.gnu.org/licenses/old-licenses/gpl-2.0.html"

static gboolean gPreview;

static void onDialogGone(GtkWidget* w, gpointer d)
{
	(void)d;
	if (gDialog == w) gDialog = NULL;
}

/* A window of Citadel's over the main one; Esc closes it. */
GtkWidget* dialogWindow(const char* title, int width, gboolean resizable)
{
	GtkWidget* w = gtk_window_new();
	GtkEventController* keys = gtk_shortcut_controller_new();

	gtk_window_set_title(GTK_WINDOW(w), title);
	gtk_window_set_transient_for(GTK_WINDOW(w), gWin);
	gtk_window_set_modal(GTK_WINDOW(w), TRUE);
	gtk_window_set_resizable(GTK_WINDOW(w), resizable);
	gtk_window_set_default_size(GTK_WINDOW(w), width, -1);
	gtk_widget_add_css_class(w, "citadel-dialog");
	gtk_shortcut_controller_add_shortcut(GTK_SHORTCUT_CONTROLLER(keys),
		gtk_shortcut_new(gtk_keyval_trigger_new(GDK_KEY_Escape, 0), gtk_named_action_new("window.close")));
	gtk_widget_add_controller(w, keys);
	g_signal_connect(w, "destroy", G_CALLBACK(onDialogGone), NULL);
	gDialog = w;
	return w;
}

static GtkWidget* page(GtkWidget* w, int spacing)
{
	GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, spacing);
	gtk_widget_set_margin_start(box, 24); gtk_widget_set_margin_end(box, 24);
	gtk_widget_set_margin_top(box, 20); gtk_widget_set_margin_bottom(box, 18);
	gtk_window_set_child(GTK_WINDOW(w), box);
	return box;
}

static GtkWidget* centred(const char* text, const char* css)
{
	GtkWidget* l = label(text, css);
	gtk_label_set_wrap(GTK_LABEL(l), TRUE);
	gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
	gtk_label_set_xalign(GTK_LABEL(l), 0.5);
	gtk_label_set_max_width_chars(GTK_LABEL(l), 52);
	return l;
}

static GtkWidget* buttonRow(void)
{
	GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_halign(row, GTK_ALIGN_END);
	gtk_widget_set_margin_top(row, 14);
	return row;
}

static GtkWidget* closeOn(const char* text, GtkWidget* w)
{
	GtkWidget* b = gtk_button_new_with_label(text);
	g_signal_connect_swapped(b, "clicked", G_CALLBACK(gtk_window_destroy), w);
	return b;
}

/* The icon on a tile of the accent's colour. */
GtkWidget* accentImage(int size)
{
	GdkTexture* t = iconTexture(gSet.accent, size * 2);
	GtkWidget* i = gtk_image_new_from_paintable(GDK_PAINTABLE(t));
	gtk_image_set_pixel_size(GTK_IMAGE(i), size);
	if (t) g_object_unref(t);
	return i;
}

/* ------------------------------------------------------------------ About */

static void onLicense(GtkButton* b, gpointer d)
{
	(void)b; (void)d;
	if (g_file_test(LICENSE_FILE, G_FILE_TEST_EXISTS)) openPath(LICENSE_FILE);
	else openUri(LICENSE_URL);
}

/* The check runs once this window has closed, so its questions belong to the main window. */
static void onCheckUpdates(GtkButton* b, gpointer d)
{
	gtk_window_destroy(GTK_WINDOW(d));
	(void)b;
	updateCheck(TRUE);
}

static GtkWidget* linkTo(const char* address)
{
	char* uri = g_strconcat("https://", address, NULL);
	GtkWidget* b = gtk_link_button_new_with_label(uri, address);
	gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
	g_free(uri);
	return b;
}

void showAbout(void)
{
	GtkWidget* w = dialogWindow(T(S_ABOUT), 460, FALSE);
	GtkWidget* box = page(w, 2);
	GtkWidget* buttons = buttonRow();
	GtkWidget* name = centred(APP_NAME, "title-big");
	GtkWidget* updates = gtk_button_new_with_label(T(S_CHECK_UPDATES));
	GtkWidget* license = gtk_button_new_with_label(T(S_VIEW_LICENSE));
	GtkWidget* close = closeOn(T(S_CLOSE), w);
	char* version = g_strconcat(T(S_VERSION), CITADEL_VERSION_STR, NULL);
	char* author = g_strconcat(T(S_AUTHOR), APP_AUTHOR, NULL);

	gtk_box_append(GTK_BOX(box), accentImage(96));
	gtk_widget_set_margin_top(name, 12);
	gtk_box_append(GTK_BOX(box), name);
	gtk_box_append(GTK_BOX(box), centred(version, "hint"));
	gtk_widget_set_margin_top(gtk_widget_get_last_child(box), 2);
	gtk_box_append(GTK_BOX(box), centred(T(S_ABOUT_LINE), NULL));
	gtk_widget_set_margin_top(gtk_widget_get_last_child(box), 8);
	gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
	gtk_widget_set_margin_top(gtk_widget_get_last_child(box), 14);
	gtk_widget_set_margin_bottom(gtk_widget_get_last_child(box), 12);
	gtk_box_append(GTK_BOX(box), centred(author, NULL));
	gtk_box_append(GTK_BOX(box), centred("Copyright © 2026 " APP_AUTHOR, "hint"));
	gtk_box_append(GTK_BOX(box), centred(T(S_LICENSE_LINE), "hint"));
	gtk_box_append(GTK_BOX(box), linkTo(CITADEL_REPO_STR));
	gtk_box_append(GTK_BOX(box), centred(T(S_OTHER_VERSIONS), "hint small"));
	gtk_box_append(GTK_BOX(box), linkTo(WINDOWS_REPO));
	gtk_box_append(GTK_BOX(box), linkTo(MAC_REPO));
	gtk_box_append(GTK_BOX(box), centred(T(S_NO_WARRANTY), "faint small"));
	gtk_widget_set_margin_top(gtk_widget_get_last_child(box), 10);
	gtk_widget_set_halign(buttons, GTK_ALIGN_CENTER);
	g_signal_connect(license, "clicked", G_CALLBACK(onLicense), NULL);
	g_signal_connect(updates, "clicked", G_CALLBACK(onCheckUpdates), w);
	gtk_widget_add_css_class(close, "accent-button");
	gtk_box_append(GTK_BOX(buttons), license);
	gtk_box_append(GTK_BOX(buttons), updates);
	gtk_box_append(GTK_BOX(buttons), close);
	gtk_box_append(GTK_BOX(box), buttons);
	gtk_window_set_default_widget(GTK_WINDOW(w), close);
	gtk_window_present(GTK_WINDOW(w));
	g_free(version);
	g_free(author);
}

/* ------------------------------------------------------------------ the memory preview */

typedef struct {
	MemoryDraft* draft;
	GtkWidget *win, *file, *index, *content, *warning, *warningText, *lines, *error;
} Preview;

static char* bufferText(GtkWidget* view)
{
	GtkTextBuffer* b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view));
	GtkTextIter s, e;
	gtk_text_buffer_get_bounds(b, &s, &e);
	return gtk_text_buffer_get_text(b, &s, &e, FALSE);
}

static void previewRefresh(Preview* p)
{
	char* name = sanitizeFileName(gtk_editable_get_text(GTK_EDITABLE(p->file)));
	char* warn = TR(S_WILL_REPLACE, name);
	GtkTextBuffer* b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(p->content));
	char* lines = g_strdup_printf("%d %s", gtk_text_buffer_get_line_count(b), T(S_LINES));

	gtk_widget_set_visible(p->warning, memoryExists(name));
	gtk_label_set_text(GTK_LABEL(p->warningText), warn);
	gtk_label_set_text(GTK_LABEL(p->lines), lines);
	g_free(lines);
	g_free(warn);
	g_free(name);
}

static void onPreviewEdited(gpointer src, gpointer d) { (void)src; previewRefresh(d); }

static void onPreviewSave(GtkButton* b, gpointer d)
{
	Preview* p = d;
	MemoryDraft draft = { (char*)gtk_editable_get_text(GTK_EDITABLE(p->file)), (char*)gtk_editable_get_text(GTK_EDITABLE(p->index)),
	                      bufferText(p->content) };
	char* error = NULL;
	MemoryDraft* copy = g_new0(MemoryDraft, 1);

	(void)b;
	copy->file = g_strdup(draft.file);
	copy->indexLine = g_strdup(draft.indexLine);
	copy->content = draft.content;
	if (chatConfirmMemory(copy, &error)) gtk_window_destroy(GTK_WINDOW(p->win));
	else { gtk_label_set_text(GTK_LABEL(p->error), error); gtk_widget_set_visible(p->error, TRUE); }
	memoryDraftFree(copy);
	g_free(error);
}

/* However the window closes (Save, Cancel, Esc or its close button), the draft is done with. */
static void onPreviewGone(GtkWidget* w, gpointer d)
{
	Preview* p = d;
	(void)w;
	memoryDraftFree(p->draft);
	g_free(p);
	gPreview = FALSE;
}

static GtkWidget* field(GtkWidget* grid, int row, int name, const char* value)
{
	GtkWidget* l = label(T(name), "hint");
	GtkWidget* e = gtk_entry_new();
	gtk_editable_set_text(GTK_EDITABLE(e), value);
	gtk_widget_set_hexpand(e, TRUE);
	gtk_grid_attach(GTK_GRID(grid), l, 0, row, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), e, 1, row, 1, 1);
	return e;
}

gboolean previewOpen(void)
{
	return gPreview;
}

/* The draft of /save: file name, index line and text, all editable before anything is written. */
void showMemoryPreview(MemoryDraft* d)
{
	Preview* p = g_new0(Preview, 1);
	GtkWidget* box;
	GtkWidget* grid = gtk_grid_new();
	GtkWidget* scroll = gtk_scrolled_window_new();
	GtkWidget* bottom = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget* save = gtk_button_new_with_label(T(S_SAVE));
	GtkWidget* cancel;
	char* folder = memoryFolder();
	char* shown = shortPath(folder);

	p->draft = d;
	p->win = dialogWindow(T(S_SAVE_MEMORY), 700, TRUE);
	gtk_window_set_default_size(GTK_WINDOW(p->win), 700, 620);
	gPreview = TRUE;
	box = page(p->win, 4);
	gtk_box_append(GTK_BOX(box), label(T(S_SAVE_MEMORY), "title-big"));
	gtk_box_append(GTK_BOX(box), label(shown, "hint small"));
	gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
	gtk_widget_set_margin_top(grid, 12);
	p->file = field(grid, 0, S_FILE, d->file);
	p->index = field(grid, 1, S_INDEX, d->indexLine);
	gtk_box_append(GTK_BOX(box), grid);

	p->warning = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	p->warningText = label(NULL, "warning heading");
	gtk_box_append(GTK_BOX(p->warning), gtk_image_new_from_icon_name("dialog-warning-symbolic"));
	gtk_widget_add_css_class(gtk_widget_get_first_child(p->warning), "warning");
	gtk_box_append(GTK_BOX(p->warning), p->warningText);
	gtk_widget_set_margin_top(p->warning, 8);
	gtk_box_append(GTK_BOX(box), p->warning);
	p->error = label(NULL, "warning");
	gtk_label_set_wrap(GTK_LABEL(p->error), TRUE);
	gtk_widget_set_visible(p->error, FALSE);
	gtk_box_append(GTK_BOX(box), p->error);

	p->content = gtk_text_view_new();
	gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(p->content)), d->content, -1);
	gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(p->content), GTK_WRAP_WORD_CHAR);
	gtk_text_view_set_monospace(GTK_TEXT_VIEW(p->content), TRUE);
	gtk_text_view_set_left_margin(GTK_TEXT_VIEW(p->content), 10);
	gtk_text_view_set_right_margin(GTK_TEXT_VIEW(p->content), 10);
	gtk_text_view_set_top_margin(GTK_TEXT_VIEW(p->content), 10);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), p->content);
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_widget_add_css_class(scroll, "frame-list");
	gtk_widget_set_margin_top(scroll, 10);
	gtk_box_append(GTK_BOX(box), scroll);

	p->lines = label(NULL, "hint small");
	gtk_widget_set_hexpand(p->lines, TRUE);
	cancel = closeOn(T(S_CANCEL), p->win);
	gtk_widget_add_css_class(save, "accent-button");
	g_signal_connect(save, "clicked", G_CALLBACK(onPreviewSave), p);
	gtk_widget_set_margin_top(bottom, 12);
	gtk_box_append(GTK_BOX(bottom), p->lines);
	gtk_box_append(GTK_BOX(bottom), cancel);
	gtk_box_append(GTK_BOX(bottom), save);
	gtk_box_append(GTK_BOX(box), bottom);

	g_signal_connect(p->file, "changed", G_CALLBACK(onPreviewEdited), p);
	g_signal_connect(gtk_text_view_get_buffer(GTK_TEXT_VIEW(p->content)), "changed", G_CALLBACK(onPreviewEdited), p);
	g_signal_connect(p->win, "destroy", G_CALLBACK(onPreviewGone), p);
	previewRefresh(p);
	gtk_window_present(GTK_WINDOW(p->win));
	g_free(shown);
	g_free(folder);
}

/* ------------------------------------------------------------------ a one-line prompt */

typedef struct { void (*answer)(const char*, gpointer); gpointer data; GtkWidget* entry; gboolean answered; } Prompt;

static void onPromptOk(GtkWidget* w, gpointer d)
{
	Prompt* p = d;
	char* text = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(p->entry))));
	(void)w;
	if (*text)
	{
		p->answered = TRUE;
		p->answer(text, p->data);
		gtk_window_destroy(GTK_WINDOW(gtk_widget_get_root(p->entry)));
	}
	g_free(text);
}

static void onPromptGone(GtkWidget* w, gpointer d)
{
	Prompt* p = d;
	(void)w;
	if (!p->answered) p->answer(NULL, p->data);
	g_free(p);
}

/* One line of text; "answer" gets it, or NULL when cancelled. */
void prompt(const char* title, const char* text, const char* initial, const char* ok,
            void (*answer)(const char*, gpointer), gpointer data)
{
	GtkWidget* w = dialogWindow(title, 420, FALSE);
	GtkWidget* box = page(w, 6);
	GtkWidget* buttons = buttonRow();
	GtkWidget* okBtn = gtk_button_new_with_label(ok);
	Prompt* p = g_new0(Prompt, 1);

	p->answer = answer;
	p->data = data;
	p->entry = gtk_entry_new();
	gtk_editable_set_text(GTK_EDITABLE(p->entry), initial);
	gtk_box_append(GTK_BOX(box), label(title, "heading"));
	gtk_box_append(GTK_BOX(box), label(text, "hint"));
	gtk_box_append(GTK_BOX(box), p->entry);
	gtk_widget_add_css_class(okBtn, "accent-button");
	g_signal_connect(okBtn, "clicked", G_CALLBACK(onPromptOk), p);
	g_signal_connect(p->entry, "activate", G_CALLBACK(onPromptOk), p);
	gtk_box_append(GTK_BOX(buttons), closeOn(T(S_CANCEL), w));
	gtk_box_append(GTK_BOX(buttons), okBtn);
	gtk_box_append(GTK_BOX(box), buttons);
	g_signal_connect(w, "destroy", G_CALLBACK(onPromptGone), p);
	gtk_window_present(GTK_WINDOW(w));
	gtk_widget_grab_focus(p->entry);
}

/* ------------------------------------------------------------------ a new version */

typedef struct { void (*answer)(int, gpointer); gpointer data; gboolean answered; } NewVersion;

static void onChoice(GtkButton* b, gpointer d)
{
	NewVersion* nv = d;
	GtkWidget* w = GTK_WIDGET(gtk_widget_get_root(GTK_WIDGET(b)));
	nv->answered = TRUE;
	nv->answer(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "choice")), nv->data);
	gtk_window_destroy(GTK_WINDOW(w));
}

static void onNewVersionGone(GtkWidget* w, gpointer d)
{
	NewVersion* nv = d;
	(void)w;
	if (!nv->answered) nv->answer(0, nv->data);   /* closed: the same as Later */
	g_free(nv);
}

/* Asked once: 0 Later, 1 What's new (the release page), 2 Update now (only when the release
 * carries a signed package for this computer). */
void showNewVersion(const char* version, gboolean installable, void (*answer)(int, gpointer), gpointer data)
{
	GtkWidget* w = dialogWindow(APP_NAME, 480, FALSE);
	GtkWidget* box = page(w, 8);
	GtkWidget* head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
	GtkWidget* buttons = buttonRow();
	NewVersion* nv = g_new0(NewVersion, 1);
	char* title = TR(S_NEW_VERSION_TITLE, version);
	char* body = TR(installable ? S_NEW_VERSION_INSTALLABLE : S_NEW_VERSION_PAGE, CITADEL_VERSION_STR);
	GtkWidget* t = label(title, "heading");
	GtkWidget* text = label(body, NULL);
	const int LABELS[3] = { S_LATER, installable ? S_WHATS_NEW : S_OPEN_PAGE, S_UPDATE_NOW };

	nv->answer = answer;
	nv->data = data;
	gtk_label_set_wrap(GTK_LABEL(t), TRUE);
	gtk_widget_set_hexpand(t, TRUE);
	gtk_widget_set_valign(t, GTK_ALIGN_CENTER);
	gtk_box_append(GTK_BOX(head), accentImage(64));
	gtk_box_append(GTK_BOX(head), t);
	gtk_box_append(GTK_BOX(box), head);
	gtk_label_set_wrap(GTK_LABEL(text), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(text), 56);
	gtk_box_append(GTK_BOX(box), text);
	for (int i = 0; i < (installable ? 3 : 2); i++)
	{
		GtkWidget* b = gtk_button_new_with_label(T(LABELS[i]));
		g_object_set_data(G_OBJECT(b), "choice", GINT_TO_POINTER(i));
		if (i == (installable ? 2 : 1)) gtk_widget_add_css_class(b, "accent-button");
		g_signal_connect(b, "clicked", G_CALLBACK(onChoice), nv);
		gtk_box_append(GTK_BOX(buttons), b);
	}
	gtk_box_append(GTK_BOX(box), buttons);
	g_signal_connect(w, "destroy", G_CALLBACK(onNewVersionGone), nv);
	gtk_window_present(GTK_WINDOW(w));
	g_free(title);
	g_free(body);
}
