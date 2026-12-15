/**
  window.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The main window: the conversations and the search on the left; on the right the title, export,
  language and model, the messages, the text box with Reason and Send, and the status line. The
  window is built again when the language or the look changes; what is being typed lives in the
  chat state (chat.c), so nothing is lost.
**/

#include "citadel.h"

#define MAX_WIDTH 860                   /* the messages and the text box, centred */

GtkWindow* gWin;

typedef struct {
	Message* msg;
	GtkWidget* root;
	GtkWidget* thinking;                /* the block, with its head, last line and text */
	GtkWidget* thinkTitle;
	GtkWidget* chevron;
	GtkWidget* thinkLast;
	GtkWidget* thinkBody;
	GtkWidget* thinkText;
	GtkWidget* waiting;
	GtkWidget* body;                    /* holds the Markdown view */
	GtkWidget* footer;
	gboolean expanded;
	char* rendered;
} AnswerView;

static GtkWidget *gConvList, *gSearchEntry, *gTitle, *gExportBtn, *gModelBtn, *gModelList, *gScroll, *gMessages;
static GtkWidget *gToast, *gToastLabel, *gComposerArea, *gAttachBox, *gComposer, *gPlaceholder, *gReasonBtn, *gReasonHint;
static GtkWidget *gSendBtn, *gDot, *gStatus;
static GHashTable* gViews;              /* message id -> AnswerView, for the conversation shown */
static GHashTable* gMessageWidgets;     /* message id -> widget, to scroll to a search result */
static GHashTable* gDirty;              /* ids of answers that changed since the last redraw */
static Conversation* gShown;
static int gShownCount = -1;
static gboolean gWelcome, gSyncing, gFollow = TRUE, gGoingTo;
static guint gStreamTimer, gToastTimer, gSearchTimer;
static char* gHitsKey;
static GPtrArray* gHits;
static char** gModelNames;              /* the models in the model menu, in its order */

static void refreshAll(void);

/* ------------------------------------------------------------------ small parts */

GtkWidget* label(const char* text, const char* css)
{
	GtkWidget* l = gtk_label_new(text);
	gtk_label_set_xalign(GTK_LABEL(l), 0);
	if (css)
	{
		char** classes = g_strsplit(css, " ", -1);
		for (int i = 0; classes[i]; i++) gtk_widget_add_css_class(l, classes[i]);
		g_strfreev(classes);
	}
	return l;
}

static GtkWidget* wrapped(const char* text, const char* css)
{
	GtkWidget* l = label(text, css);
	gtk_label_set_wrap(GTK_LABEL(l), TRUE);
	gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
	return l;
}

GtkWidget* hbox(int spacing) { return gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing); }
GtkWidget* vbox(int spacing) { return gtk_box_new(GTK_ORIENTATION_VERTICAL, spacing); }

static void margins(GtkWidget* w, int top, int end, int bottom, int start)
{
	gtk_widget_set_margin_top(w, top);
	gtk_widget_set_margin_end(w, end);
	gtk_widget_set_margin_bottom(w, bottom);
	gtk_widget_set_margin_start(w, start);
}

/* A flat button with an icon and, optionally, a label; screen readers say the label or the tip. */
GtkWidget* flatButton(const char* icon, const char* text, const char* tip, GCallback cb, gpointer data)
{
	GtkWidget* b = gtk_button_new();
	GtkWidget* box = hbox(8);

	if (icon) gtk_box_append(GTK_BOX(box), gtk_image_new_from_icon_name(icon));
	if (text) gtk_box_append(GTK_BOX(box), gtk_label_new(text));
	gtk_button_set_child(GTK_BUTTON(b), box);
	gtk_widget_add_css_class(b, "flat-icon");
	if (tip) gtk_widget_set_tooltip_text(b, tip);
	gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_LABEL, text ? text : tip, -1);
	if (cb) g_signal_connect(b, "clicked", cb, data);
	return b;
}

static GtkWidget* chip(const char* icon, const char* text)
{
	GtkWidget* c = hbox(6);
	gtk_widget_add_css_class(c, "chip");
	gtk_box_append(GTK_BOX(c), gtk_image_new_from_icon_name(icon));
	gtk_box_append(GTK_BOX(c), gtk_label_new(text));
	gtk_widget_set_halign(c, GTK_ALIGN_START);
	return c;
}

static void clearBox(GtkWidget* box)
{
	GtkWidget* c;
	while ((c = gtk_widget_get_first_child(box))) gtk_box_remove(GTK_BOX(box), c);
}

/* ------------------------------------------------------------------ messages to the user */

void showMessage(const char* text)
{
	GtkAlertDialog* d = gtk_alert_dialog_new("%s", APP_NAME);
	gtk_alert_dialog_set_detail(d, text);
	gtk_alert_dialog_set_buttons(d, (const char* const[]){ T(S_OK), NULL });
	gtk_alert_dialog_show(d, gWin);
	g_object_unref(d);
}

typedef struct { void (*answer)(int, gpointer); gpointer data; } Asked;

static void asked(GObject* src, GAsyncResult* res, gpointer data)
{
	Asked* a = data;
	int choice = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(src), res, NULL);
	a->answer(choice, a->data);
	g_free(a);
}

/* A question with buttons; "answer" gets the index of the one pressed (-1 when closed). The first
 * button is the Esc answer. */
void ask(const char* title, const char* text, const char* const* buttons, int def, void (*answer)(int, gpointer), gpointer data)
{
	GtkAlertDialog* d = gtk_alert_dialog_new("%s", title);
	Asked* a = g_new0(Asked, 1);

	a->answer = answer;
	a->data = data;
	gtk_alert_dialog_set_detail(d, text);
	gtk_alert_dialog_set_buttons(d, buttons);
	gtk_alert_dialog_set_default_button(d, def);
	gtk_alert_dialog_set_cancel_button(d, 0);
	gtk_alert_dialog_choose(d, gWin, NULL, asked, a);
	g_object_unref(d);
}

static gboolean hideToast(gpointer d)
{
	(void)d;
	gToastTimer = 0;
	if (gToast) gtk_revealer_set_reveal_child(GTK_REVEALER(gToast), FALSE);
	return G_SOURCE_REMOVE;
}

/* A short message over the top of the conversation, for three seconds. */
void showToast(const char* text)
{
	if (!gToast) return;
	gtk_label_set_text(GTK_LABEL(gToastLabel), text);
	gtk_revealer_set_reveal_child(GTK_REVEALER(gToast), TRUE);
	if (gToastTimer) g_source_remove(gToastTimer);
	gToastTimer = g_timeout_add_seconds(3, hideToast, NULL);
}

void openUri(const char* uri)
{
	GtkUriLauncher* l = gtk_uri_launcher_new(uri);
	gtk_uri_launcher_launch(l, gWin, NULL, NULL, NULL);
	g_object_unref(l);
}

void openPath(const char* path)
{
	GFile* f = g_file_new_for_path(path);
	GtkFileLauncher* l = gtk_file_launcher_new(f);
	gtk_file_launcher_launch(l, gWin, NULL, NULL, NULL);
	g_object_unref(l);
	g_object_unref(f);
}

/* The file manager with the file selected (org.freedesktop.FileManager1, which Nemo, Nautilus,
 * Dolphin and the others provide); GTK falls back to opening the folder. */
void showInFolder(const char* file)
{
	GFile* f = g_file_new_for_path(file);
	GtkFileLauncher* l = gtk_file_launcher_new(f);
	gtk_file_launcher_open_containing_folder(l, gWin, NULL, NULL, NULL);
	g_object_unref(l);
	g_object_unref(f);
}

/* ------------------------------------------------------------------ dates */

/* "Nov 20, 14:05" in the order and with the month names of the language, with the year when "year". */
static char* shortDate(gint64 usec, gboolean year)
{
	GDateTime* utc = g_date_time_new_from_unix_utc_usec(usec);
	GDateTime* d = g_date_time_to_local(utc);
	char** months = g_strsplit(T(S_MONTHS), "|", 12);
	char* time = g_date_time_format(d, "%H:%M");
	char* out = TR(year ? S_DATE_YEAR : S_DATE, months[g_date_time_get_month(d) - 1] ? months[g_date_time_get_month(d) - 1] : "",
	               itos(g_date_time_get_day_of_month(d)), time, itos(g_date_time_get_year(d)));
	g_free(time);
	g_strfreev(months);
	g_date_time_unref(d);
	g_date_time_unref(utc);
	return out;
}

/* ------------------------------------------------------------------ export, rename, delete */

static void exported(GObject* src, GAsyncResult* res, gpointer data)
{
	char* id = data;
	GFile* f = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, NULL);
	Conversation* c = chatFind(id);

	if (f && c)
	{
		char* path = g_file_get_path(f);
		GTimeZone* tz = g_time_zone_new_local();
		char* md = exportMarkdown(c, gLang, tz, CITADEL_VERSION_STR);
		GError* err = NULL;
		char* msg;

		if (writeText(path, md, &err))
		{
			char* base = g_path_get_basename(path);
			msg = g_strconcat(T(S_SAVED), base, NULL);
			g_free(base);
			if (gSet.openAfterExport) openPath(path);
		}
		else { msg = g_strconcat(T(S_NOT_SAVED), err->message, NULL); g_error_free(err); }
		showToast(msg);
		g_free(msg);
		g_free(md);
		g_time_zone_unref(tz);
		g_free(path);
	}
	if (f) g_object_unref(f);
	g_free(id);
}

static void exportConversation(Conversation* c)
{
	GtkFileDialog* d;
	GtkFileFilter* md;
	GListStore* filters;
	char* name;
	const char* docs = g_get_user_special_dir(G_USER_DIRECTORY_DOCUMENTS);

	if (!c || !c->messages->len) { showToast(T(S_STILL_EMPTY)); return; }
	d = gtk_file_dialog_new();
	md = gtk_file_filter_new();
	filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
	name = exportFileName(c);
	gtk_file_dialog_set_title(d, T(S_EXPORT_TITLE));
	gtk_file_dialog_set_initial_name(d, name);
	if (docs)
	{
		GFile* f = g_file_new_for_path(docs);
		gtk_file_dialog_set_initial_folder(d, f);
		g_object_unref(f);
	}
	gtk_file_filter_set_name(md, "Markdown (*.md)");
	gtk_file_filter_add_pattern(md, "*.md");
	g_list_store_append(filters, md);
	gtk_file_dialog_set_filters(d, G_LIST_MODEL(filters));
	gtk_file_dialog_save(d, gWin, NULL, exported, g_strdup(c->id));
	g_object_unref(filters);
	g_object_unref(md);
	g_object_unref(d);
	g_free(name);
}

static void renamed(const char* title, gpointer data)
{
	Conversation* c = chatFind(data);
	if (title && c) chatRename(c, title);
	g_free(data);
}

static void deleteAnswered(int choice, gpointer data)
{
	Conversation* c = chatFind(data);
	if (choice == 1 && c) chatDelete(c);
	g_free(data);
}

static void onOpenAfter(GtkCheckButton* b, gpointer d)
{
	(void)d;
	gSet.openAfterExport = gtk_check_button_get_active(b);
	saveSettings();
}

typedef enum { ACT_RENAME, ACT_EXPORT, ACT_DELETE } Action;

static void onRowAction(GtkButton* b, gpointer d)
{
	/* the export button of the header acts on the conversation shown */
	Conversation* c = g_object_get_data(G_OBJECT(b), "current") ? gChat.current : chatFind(g_object_get_data(G_OBJECT(b), "conv"));
	Action a = GPOINTER_TO_INT(d);
	GtkWidget* pop = gtk_widget_get_ancestor(GTK_WIDGET(b), GTK_TYPE_POPOVER);

	if (pop) gtk_popover_popdown(GTK_POPOVER(pop));
	if (!c) return;
	if (a == ACT_RENAME) prompt(T(S_RENAME_TITLE), T(S_TITLE), conversationTitle(c), T(S_RENAME), renamed, g_strdup(c->id));
	else if (a == ACT_EXPORT) exportConversation(c);
	else
	{
		char* text = TR(S_DELETE_TEXT, conversationTitle(c));
		const char* buttons[] = { T(S_CANCEL), T(S_DELETE), NULL };
		ask(T(S_DELETE_TITLE), text, buttons, 1, deleteAnswered, g_strdup(c->id));
		g_free(text);
	}
}

static GtkWidget* menuItem(const char* text, Action a, Conversation* c)
{
	GtkWidget* b = gtk_button_new_with_label(text);
	gtk_widget_add_css_class(b, "flat");
	gtk_label_set_xalign(GTK_LABEL(gtk_button_get_child(GTK_BUTTON(b))), 0);
	g_object_set_data_full(G_OBJECT(b), "conv", g_strdup(c ? c->id : ""), g_free);
	g_signal_connect(b, "clicked", G_CALLBACK(onRowAction), GINT_TO_POINTER(a));
	return b;
}

static GtkWidget* openAfterCheck(void)
{
	GtkWidget* k = gtk_check_button_new_with_label(T(S_OPEN_AFTER_EXPORT));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(k), gSet.openAfterExport);
	g_signal_connect(k, "toggled", G_CALLBACK(onOpenAfter), NULL);
	return k;
}

/* Right-click on a conversation: Rename…, Export to Markdown… with its option, and Delete…. */
static void onRowMenu(GtkGestureClick* g, int n, double x, double y, gpointer d)
{
	GtkWidget* row = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g));
	Conversation* c = chatFind(d);
	GtkWidget* pop = gtk_popover_new();
	GtkWidget* box = vbox(2);

	(void)n;
	if (!c) return;
	gtk_box_append(GTK_BOX(box), menuItem(T(S_RENAME_MENU), ACT_RENAME, c));
	if (c->messages->len)
	{
		gtk_box_append(GTK_BOX(box), menuItem(T(S_EXPORT_MENU), ACT_EXPORT, c));
		gtk_box_append(GTK_BOX(box), openAfterCheck());
	}
	gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
	gtk_box_append(GTK_BOX(box), menuItem(T(S_DELETE_MENU), ACT_DELETE, c));
	gtk_popover_set_child(GTK_POPOVER(pop), box);
	gtk_widget_set_parent(pop, row);
	gtk_popover_set_pointing_to(GTK_POPOVER(pop), &(GdkRectangle){ (int)x, (int)y, 1, 1 });
	g_signal_connect(pop, "closed", G_CALLBACK(gtk_widget_unparent), NULL);
	gtk_popover_popup(GTK_POPOVER(pop));
}

/* ------------------------------------------------------------------ the sidebar */

static GPtrArray* searchHits(const char* q)
{
	char* folded = foldQuery(q);
	GString* key;
	gsize total = 0, count = 0;

	if (g_utf8_strlen(folded, -1) < SEARCH_MIN)
	{
		g_free(folded);
		g_clear_pointer(&gHitsKey, g_free);
		g_clear_pointer(&gHits, g_ptr_array_unref);
		return NULL;
	}
	g_free(folded);
	/* searched again only when the query or the conversations change */
	for (guint i = 0; i < gChat.convs->len; i++)
	{
		Conversation* c = gChat.convs->pdata[i];
		count += c->messages->len;
		for (guint k = 0; k < c->messages->len; k++) total += ((Message*)c->messages->pdata[k])->content->len;
	}
	key = g_string_new(NULL);
	g_string_printf(key, "%s\n%u\n%" G_GSIZE_FORMAT "\n%" G_GSIZE_FORMAT, q, gChat.convs->len, count, total);
	if (g_strcmp0(key->str, gHitsKey))
	{
		g_free(gHitsKey);
		gHitsKey = g_strdup(key->str);
		if (gHits) g_ptr_array_unref(gHits);
		gHits = searchMessages(gChat.convs, q, 5, MAX_HITS);
	}
	g_string_free(key, TRUE);
	return gHits;
}

/* A label of the sidebar: ellipsized, and asking for no width of its own, so the sidebar keeps
 * its width whatever the titles. */
static GtkWidget* sideLabel(const char* text, const char* css)
{
	GtkWidget* l = label(text, css);
	gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
	gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
	return l;
}

static GtkWidget* convRow(Conversation* c)
{
	GtkWidget* row = gtk_list_box_row_new();
	GtkWidget* box = vbox(2);
	GtkWidget* title = sideLabel(conversationTitle(c), c == gChat.current ? "heading" : NULL);
	char* when = shortDate(c->updated, FALSE);
	GtkGesture* right = gtk_gesture_click_new();

	gtk_box_append(GTK_BOX(box), title);
	gtk_box_append(GTK_BOX(box), sideLabel(when, "hint small"));
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
	if (c == gChat.current) gtk_widget_add_css_class(row, "current");
	g_object_set_data_full(G_OBJECT(row), "conv", g_strdup(c->id), g_free);
	gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(right), GDK_BUTTON_SECONDARY);
	g_signal_connect_data(right, "pressed", G_CALLBACK(onRowMenu), g_strdup(c->id), (GClosureNotify)(void (*)(void))g_free, 0);
	gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(right));
	g_free(when);
	return row;
}

static GtkWidget* hitRow(Hit* h)
{
	GtkWidget* row = gtk_list_box_row_new();
	GtkWidget* box = vbox(1);
	GtkWidget* title = sideLabel(conversationTitle(h->conv), "heading");
	char* when = shortDate(h->msg->date, TRUE);
	char* who = g_strconcat(T(h->msg->role == ROLE_USER ? S_YOU : S_ANSWER), " · ", when, NULL);
	GtkWidget* frag = wrapped(NULL, "hint small");
	char *b = g_markup_escape_text(h->before, -1), *m = g_markup_escape_text(h->match, -1), *a = g_markup_escape_text(h->after, -1);
	char* markup = g_strdup_printf("%s<span weight=\"bold\" foreground=\"%s\" background=\"%s\">%s</span>%s", b, themeColor(C_TEXT),
	                               themeColor(C_SOFT), m, a);

	gtk_label_set_markup(GTK_LABEL(frag), markup);
	gtk_label_set_max_width_chars(GTK_LABEL(frag), 1);
	gtk_label_set_lines(GTK_LABEL(frag), 3);
	gtk_label_set_ellipsize(GTK_LABEL(frag), PANGO_ELLIPSIZE_END);
	gtk_box_append(GTK_BOX(box), title);
	gtk_box_append(GTK_BOX(box), sideLabel(who, "hint small"));
	gtk_box_append(GTK_BOX(box), frag);
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
	gtk_widget_set_tooltip_text(row, T(S_OPEN_AT_MESSAGE));
	g_object_set_data_full(G_OBJECT(row), "conv", g_strdup(h->conv->id), g_free);
	g_object_set_data_full(G_OBJECT(row), "msg", g_strdup(h->msg->id), g_free);
	g_free(markup); g_free(b); g_free(m); g_free(a); g_free(who); g_free(when);
	return row;
}

static GtkWidget* sectionRow(const char* text)
{
	GtkWidget* row = gtk_list_box_row_new();
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), sideLabel(text, "hint small heading"));
	gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
	gtk_widget_set_focusable(row, FALSE);
	gtk_widget_add_css_class(row, "section");
	return row;
}

static void refreshSidebar(void)
{
	const char* q = gSearchEntry ? gtk_editable_get_text(GTK_EDITABLE(gSearchEntry)) : "";
	char* folded = foldQuery(q);
	GPtrArray* hits;
	int shown = 0;

	gtk_list_box_remove_all(GTK_LIST_BOX(gConvList));
	for (guint i = 0; i < gChat.convs->len; i++)
	{
		Conversation* c = gChat.convs->pdata[i];
		if (!c->messages->len && c != gChat.current) continue;
		if (*folded && !titleMatches(c, folded)) continue;
		gtk_list_box_append(GTK_LIST_BOX(gConvList), convRow(c));
		shown++;
	}
	/* the text of every saved conversation: one row per message that contains the search */
	hits = searchHits(q);
	if (hits && hits->len)
	{
		char* head = g_strdup_printf("%s (%u%s)", T(S_IN_MESSAGES), hits->len, hits->len >= MAX_HITS ? "+" : "");
		gtk_list_box_append(GTK_LIST_BOX(gConvList), sectionRow(head));
		for (guint i = 0; i < hits->len; i++) gtk_list_box_append(GTK_LIST_BOX(gConvList), hitRow(hits->pdata[i]));
		g_free(head);
	}
	else if (!shown && *folded) gtk_list_box_append(GTK_LIST_BOX(gConvList), sectionRow(T(S_NO_RESULTS)));
	g_free(folded);
}

static gboolean blink(GtkWidget* w, GdkFrameClock* clock, gpointer d)
{
	gint64* start = d;
	double t = (gdk_frame_clock_get_frame_time(clock) - *start) / 900000.0;
	gtk_widget_set_opacity(w, t >= 1 ? 1 : 0.25 + 0.75 * t);
	return t < 1 ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
}

/* After the messages are laid out: scroll to one of them, which then blinks once. */
static gboolean scrollToMessage(gpointer data)
{
	GtkWidget* w = gMessageWidgets ? g_hash_table_lookup(gMessageWidgets, data) : NULL;
	graphene_point_t p;

	if (w && gtk_widget_compute_point(w, gMessages, &GRAPHENE_POINT_INIT(0, 0), &p))
	{
		GtkAdjustment* adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gScroll));
		gint64* start = g_new(gint64, 1);
		gtk_adjustment_set_value(adj, MAX(0, p.y - 16));
		*start = g_get_monotonic_time();
		gtk_widget_add_tick_callback(w, blink, start, g_free);
	}
	gGoingTo = FALSE;
	g_free(data);
	return G_SOURCE_REMOVE;
}

static void onRowActivated(GtkListBox* list, GtkListBoxRow* row, gpointer d)
{
	Conversation* c = chatFind(g_object_get_data(G_OBJECT(row), "conv"));
	const char* msg = g_object_get_data(G_OBJECT(row), "msg");

	(void)list; (void)d;
	if (!c) return;
	if (msg)
	{
		char* id = g_strdup(msg);
		gFollow = FALSE;
		gGoingTo = TRUE;
		if (c == gChat.current) refreshAll();
		else chatSelect(c);
		g_timeout_add(120, scrollToMessage, id);
	}
	else chatSelect(c);
}

static gboolean searchNow(gpointer d)
{
	(void)d;
	gSearchTimer = 0;
	refreshSidebar();
	return G_SOURCE_REMOVE;
}

/* The titles and the text of every conversation are searched once typing pauses. */
static void onSearchChanged(GtkEditable* e, gpointer d)
{
	(void)e; (void)d;
	if (gSearchTimer) g_source_remove(gSearchTimer);
	gSearchTimer = g_timeout_add(220, searchNow, NULL);
}

/* Puts a search in the sidebar and shows its results at once (screenshots). */
void showSearch(const char* text)
{
	gtk_editable_set_text(GTK_EDITABLE(gSearchEntry), text);
	if (gSearchTimer) g_source_remove(gSearchTimer);
	gSearchTimer = 0;
	refreshSidebar();
}

/* ------------------------------------------------------------------ answers */

static void answerUpdate(AnswerView* v, gboolean streaming);

static void onThinkHead(GtkButton* b, gpointer d)
{
	AnswerView* v = d;
	(void)b;
	v->expanded = !v->expanded;
	answerUpdate(v, gChat.generating && gChat.current && gChat.current->messages->len
	                && g_ptr_array_index(gChat.current->messages, gChat.current->messages->len - 1) == v->msg);
}

static void viewFree(gpointer p)
{
	AnswerView* v = p;
	g_free(v->rendered);
	g_free(v);
}

static GtkWidget* small(const char* text)
{
	GtkWidget* l = label(text, "hint small");
	gtk_widget_set_margin_start(l, 12);
	gtk_widget_set_valign(l, GTK_ALIGN_CENTER);
	return l;
}

static void answerUpdate(AnswerView* v, gboolean streaming)
{
	Message* m = v->msg;
	gboolean live = streaming && !m->content->len;
	char* thinking = g_strstrip(g_strdup(m->thinking->str));
	char* last = strrchr(thinking, '\n');

	gtk_widget_set_visible(v->thinking, m->thinking->len || (streaming && m->reasoned && !m->content->len));
	gtk_label_set_text(GTK_LABEL(v->thinkTitle), T(live ? S_REASONING_LIVE : S_REASONING));
	gtk_image_set_from_icon_name(GTK_IMAGE(v->chevron), v->expanded ? "pan-down-symbolic" : "pan-end-symbolic");
	gtk_widget_set_visible(v->thinkBody, v->expanded);
	if (v->expanded && strcmp(gtk_label_get_text(GTK_LABEL(v->thinkText)), thinking)) gtk_label_set_text(GTK_LABEL(v->thinkText), thinking);
	gtk_label_set_text(GTK_LABEL(v->thinkLast), last ? last + 1 : thinking);
	gtk_widget_set_visible(v->thinkLast, live && !v->expanded && *thinking);

	gtk_widget_set_visible(v->waiting, streaming && !m->content->len && !m->thinking->len && !m->reasoned);
	gtk_label_set_text(GTK_LABEL(v->waiting), T(chatModelLoaded() ? S_WORKING : S_LOADING_MODEL));

	gtk_widget_set_visible(v->body, m->content->len > 0);
	if (g_strcmp0(m->content->str, v->rendered))
	{
		clearBox(v->body);
		gtk_box_append(GTK_BOX(v->body), markdownView(m->content->str));
		g_free(v->rendered);
		v->rendered = g_strdup(m->content->str);
	}

	clearBox(v->footer);
	gtk_widget_set_visible(v->footer, !streaming);
	if (!streaming)
	{
		if (m->content->len) gtk_box_append(GTK_BOX(v->footer), copyButton(m->content->str));
		if (m->stopped) gtk_box_append(GTK_BOX(v->footer), small(T(S_STOPPED)));
		if (m->stats)
		{
			GString* s = g_string_new(m->stats->model);
			char* t;
			if (m->stats->tps > 0) g_string_append_printf(s, " · %s tok/s", dtos(m->stats->tps));
			g_string_append_printf(s, " · %s s", dtos(m->stats->seconds));
			if (m->reasoned) g_string_append_printf(s, " · %s", T(S_REASONED));
			t = g_string_free(s, FALSE);
			gtk_box_append(GTK_BOX(v->footer), small(t));
			g_free(t);
		}
	}
	g_free(thinking);
}

/* One answer: the folded reasoning, the Markdown text and a footer with Copy and the stats. */
static GtkWidget* answerView(Message* m, gboolean streaming)
{
	AnswerView* v = g_new0(AnswerView, 1);
	GtkWidget* head = gtk_button_new();
	GtkWidget* headBox = hbox(6);

	v->msg = m;
	v->root = vbox(0);
	v->thinking = vbox(4);
	v->chevron = gtk_image_new_from_icon_name("pan-end-symbolic");
	v->thinkTitle = label(NULL, "hint heading");
	v->thinkLast = label(NULL, "faint small");
	v->thinkBody = vbox(0);
	v->thinkText = wrapped(NULL, "hint");
	v->waiting = label(NULL, "hint");
	v->body = vbox(0);
	v->footer = hbox(0);

	gtk_box_append(GTK_BOX(headBox), v->chevron);
	gtk_box_append(GTK_BOX(headBox), gtk_image_new_from_icon_name("emoji-objects-symbolic"));
	gtk_box_append(GTK_BOX(headBox), v->thinkTitle);
	gtk_button_set_child(GTK_BUTTON(head), headBox);
	gtk_widget_add_css_class(head, "small-flat");
	gtk_widget_set_halign(head, GTK_ALIGN_START);
	gtk_accessible_update_property(GTK_ACCESSIBLE(head), GTK_ACCESSIBLE_PROPERTY_LABEL, T(S_REASONING), -1);
	g_signal_connect(head, "clicked", G_CALLBACK(onThinkHead), v);
	gtk_label_set_ellipsize(GTK_LABEL(v->thinkLast), PANGO_ELLIPSIZE_END);
	gtk_widget_set_margin_start(v->thinkLast, 14);
	gtk_label_set_selectable(GTK_LABEL(v->thinkText), TRUE);
	gtk_widget_add_css_class(v->thinkBody, "think-body");
	gtk_widget_set_margin_start(v->thinkBody, 8);
	gtk_box_append(GTK_BOX(v->thinkBody), v->thinkText);
	gtk_box_append(GTK_BOX(v->thinking), head);
	gtk_box_append(GTK_BOX(v->thinking), v->thinkLast);
	gtk_box_append(GTK_BOX(v->thinking), v->thinkBody);
	gtk_widget_set_margin_bottom(v->thinking, 10);
	gtk_box_append(GTK_BOX(v->root), v->thinking);
	gtk_box_append(GTK_BOX(v->root), v->waiting);
	gtk_box_append(GTK_BOX(v->root), v->body);
	gtk_box_append(GTK_BOX(v->root), v->footer);
	gtk_widget_set_margin_bottom(v->root, 22);
	g_hash_table_insert(gViews, m->id, v);
	answerUpdate(v, streaming);
	return v->root;
}

static GtkWidget* messageView(Message* m, gboolean streaming)
{
	GtkWidget* w;

	if (m->role == ROLE_ASSISTANT) return answerView(m, streaming);
	if (m->role == ROLE_USER)
	{
		w = vbox(6);
		gtk_widget_set_halign(w, GTK_ALIGN_END);
		gtk_widget_set_margin_start(w, 80);
		for (guint i = 0; i < m->attachments->len; i++)
		{
			GtkWidget* c = chip("text-x-generic-symbolic", ((Attachment*)m->attachments->pdata[i])->name);
			gtk_widget_set_halign(c, GTK_ALIGN_END);
			gtk_box_append(GTK_BOX(w), c);
		}
		if (m->content->len)
		{
			GtkWidget* bubble = vbox(0);
			GtkWidget* l = wrapped(m->content->str, NULL);
			gtk_label_set_selectable(GTK_LABEL(l), TRUE);
			gtk_widget_add_css_class(bubble, "bubble");
			gtk_widget_set_halign(bubble, GTK_ALIGN_END);
			gtk_box_append(GTK_BOX(bubble), l);
			gtk_box_append(GTK_BOX(w), bubble);
		}
	}
	else if (m->role == ROLE_MEMORY)
	{
		char* t = g_strconcat(T(S_MEMORY_LOADED), m->memoryFile ? m->memoryFile : "", NULL);
		w = chip("bookmark-new-symbolic", t);
		g_free(t);
	}
	else
	{
		GtkWidget* l = wrapped(m->content->str, "hint");
		gtk_label_set_selectable(GTK_LABEL(l), TRUE);
		gtk_widget_set_hexpand(l, TRUE);
		w = hbox(8);
		gtk_box_append(GTK_BOX(w), gtk_image_new_from_icon_name("dialog-information-symbolic"));
		gtk_box_append(GTK_BOX(w), l);
	}
	gtk_widget_set_margin_bottom(w, 22);
	return w;
}

static void hint(GtkWidget* box, const char* icon, int text)
{
	GtkWidget* row = hbox(10);
	GtkWidget* l = wrapped(T(text), "hint");
	gtk_box_append(GTK_BOX(row), gtk_image_new_from_icon_name(icon));
	gtk_box_append(GTK_BOX(row), l);
	gtk_widget_set_margin_top(row, 4);
	gtk_widget_set_margin_bottom(row, 4);
	gtk_box_append(GTK_BOX(box), row);
}

static GtkWidget* welcome(void)
{
	GtkWidget* box = vbox(0);
	GtkWidget* hints = vbox(0);
	GtkWidget* title = label(T(S_WELCOME), "title-big");
	GtkWidget* line = wrapped(T(S_WELCOME_LINE), "hint");

	gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
	gtk_widget_set_size_request(box, 540, -1);
	gtk_widget_set_margin_top(box, 60);
	gtk_box_append(GTK_BOX(box), accentImage(88));
	gtk_widget_set_halign(title, GTK_ALIGN_CENTER);
	margins(title, 16, 0, 8, 0);
	gtk_box_append(GTK_BOX(box), title);
	gtk_label_set_justify(GTK_LABEL(line), GTK_JUSTIFY_CENTER);
	gtk_label_set_xalign(GTK_LABEL(line), 0.5);
	gtk_box_append(GTK_BOX(box), line);
	gtk_widget_add_css_class(hints, "welcome-hints");
	gtk_widget_set_margin_top(hints, 22);
	hint(hints, "emoji-objects-symbolic", S_HINT_REASON);
	hint(hints, "bookmark-new-symbolic", S_HINT_MEM);
	hint(hints, "document-save-symbolic", S_HINT_SAVE);
	hint(hints, "text-x-generic-symbolic", S_HINT_DRAG);
	gtk_box_append(GTK_BOX(box), hints);
	return box;
}

static gboolean isLast(Message* m)
{
	Conversation* c = gChat.current;
	return c && c->messages->len && g_ptr_array_index(c->messages, c->messages->len - 1) == m;
}

static void refreshMessages(void)
{
	Conversation* c = gChat.current;

	if (!c || !c->messages->len)
	{
		if (gWelcome) return;
		clearBox(gMessages);
		g_hash_table_remove_all(gViews);
		g_hash_table_remove_all(gMessageWidgets);
		gtk_box_append(GTK_BOX(gMessages), welcome());
		gWelcome = TRUE;
		gShown = c;
		gShownCount = 0;
		return;
	}
	if (gWelcome || gShown != c || gShownCount != (int)c->messages->len)
	{
		clearBox(gMessages);
		g_hash_table_remove_all(gViews);
		g_hash_table_remove_all(gMessageWidgets);
		for (guint i = 0; i < c->messages->len; i++)
		{
			Message* m = c->messages->pdata[i];
			GtkWidget* w = messageView(m, gChat.generating && isLast(m));
			gtk_box_append(GTK_BOX(gMessages), w);
			g_hash_table_insert(gMessageWidgets, m->id, w);
		}
		gWelcome = FALSE;
		gShown = c;
		gShownCount = c->messages->len;
		if (!gGoingTo) gFollow = TRUE;
	}
	else
	{
		GHashTableIter it;
		gpointer v;
		g_hash_table_iter_init(&it, gViews);
		while (g_hash_table_iter_next(&it, NULL, &v)) answerUpdate(v, gChat.generating && isLast(((AnswerView*)v)->msg));
	}
}

static gboolean redrawAnswers(gpointer d)
{
	GHashTableIter it;
	gpointer id;

	(void)d;
	gStreamTimer = 0;
	g_hash_table_iter_init(&it, gDirty);
	while (g_hash_table_iter_next(&it, &id, NULL))
	{
		AnswerView* v = g_hash_table_lookup(gViews, id);
		if (v) answerUpdate(v, gChat.generating);
	}
	g_hash_table_remove_all(gDirty);
	gFollow = TRUE;
	return G_SOURCE_REMOVE;
}

/* A streaming answer is drawn again at most every 90 ms. */
static void onMessageChanged(Message* m)
{
	g_hash_table_add(gDirty, g_strdup(m->id));
	if (!gStreamTimer) gStreamTimer = g_timeout_add(90, redrawAnswers, NULL);
}

/* New content keeps the view at the end, unless a search result asked for a message. */
static void onScrollRange(GtkAdjustment* adj, gpointer d)
{
	(void)d;
	if (gFollow) gtk_adjustment_set_value(adj, gtk_adjustment_get_upper(adj) - gtk_adjustment_get_page_size(adj));
}

/* ------------------------------------------------------------------ the header */

static void onModelChosen(GtkListBox* list, GtkListBoxRow* row, gpointer d)
{
	int i = gtk_list_box_row_get_index(row);
	(void)list; (void)d;
	gtk_menu_button_popdown(GTK_MENU_BUTTON(gModelBtn));
	if (gModelNames && i >= 0 && i < (int)g_strv_length(gModelNames) && strcmp(gModelNames[i], chatModel())) chatSetModel(gModelNames[i]);
}

/* A model that cannot reason is marked, so the choice is clear before sending. */
static char* modelLabel(const char* name)
{
	return GPOINTER_TO_INT(g_hash_table_lookup(gChat.reasoning, name)) == 1 ? g_strconcat(name, T(S_NO_REASON), NULL) : g_strdup(name);
}

static void refreshModels(void)
{
	GStrvBuilder* b = g_strv_builder_new();
	gboolean has = FALSE;

	for (guint i = 0; i < gChat.models->len; i++) has |= !strcmp(gChat.models->pdata[i], chatModel());
	if (!has) g_strv_builder_add(b, chatModel());
	for (guint i = 0; i < gChat.models->len; i++) g_strv_builder_add(b, gChat.models->pdata[i]);
	g_strfreev(gModelNames);
	gModelNames = g_strv_builder_end(b);
	g_strv_builder_unref(b);
	gtk_list_box_remove_all(GTK_LIST_BOX(gModelList));
	for (int i = 0; gModelNames[i]; i++)
	{
		GtkWidget* row = hbox(8);
		GtkWidget* mark = gtk_image_new_from_icon_name("object-select-symbolic");
		char* t = modelLabel(gModelNames[i]);
		gtk_widget_set_opacity(mark, strcmp(gModelNames[i], chatModel()) ? 0 : 1);
		gtk_box_append(GTK_BOX(row), mark);
		gtk_box_append(GTK_BOX(row), gtk_label_new(t));
		margins(row, 4, 8, 4, 4);
		gtk_list_box_append(GTK_LIST_BOX(gModelList), row);
		g_free(t);
	}
	{
		char* t = modelLabel(chatModel());
		gtk_menu_button_set_label(GTK_MENU_BUTTON(gModelBtn), t);
		g_free(t);
	}
}

/* The list is read again from Ollama each time it opens. */
static void onModelMenu(GtkPopover* p, gpointer d)
{
	(void)p; (void)d;
	chatRefreshStatus();
}

static void onLanguage(GtkCheckButton* b, gpointer d)
{
	if (!gtk_check_button_get_active(b) || GPOINTER_TO_INT(d) == gLang) return;
	gLang = gSet.lang = GPOINTER_TO_INT(d);
	saveSettings();
	/* every window takes the new texts; the language menu closes with the old window */
	if (themeChanged) themeChanged();
}

static GtkWidget* languageMenu(void)
{
	GtkWidget* b = gtk_menu_button_new();
	GtkWidget* pop = gtk_popover_new();
	GtkWidget* box = vbox(4);
	GtkWidget* inside = hbox(6);
	GtkWidget* first = NULL;
	const int NAMES[LANG_COUNT] = { S_LANG_NAME_EN, S_LANG_NAME_ES, S_LANG_NAME_JA };

	gtk_box_append(GTK_BOX(box), label(T(S_LANGUAGE_MENU), "hint small heading"));
	for (int i = 0; i < LANG_COUNT; i++)
	{
		GtkWidget* k = gtk_check_button_new_with_label(T(NAMES[i]));
		if (first) gtk_check_button_set_group(GTK_CHECK_BUTTON(k), GTK_CHECK_BUTTON(first));
		else first = k;
		gtk_check_button_set_active(GTK_CHECK_BUTTON(k), gLang == i);
		g_signal_connect(k, "toggled", G_CALLBACK(onLanguage), GINT_TO_POINTER(i));
		gtk_box_append(GTK_BOX(box), k);
	}
	gtk_popover_set_child(GTK_POPOVER(pop), box);
	gtk_menu_button_set_popover(GTK_MENU_BUTTON(b), pop);
	gtk_box_append(GTK_BOX(inside), gtk_image_new_from_icon_name("preferences-desktop-locale-symbolic"));
	gtk_box_append(GTK_BOX(inside), gtk_label_new(T(NAMES[gLang])));
	gtk_menu_button_set_child(GTK_MENU_BUTTON(b), inside);
	gtk_menu_button_set_has_frame(GTK_MENU_BUTTON(b), FALSE);
	gtk_widget_set_tooltip_text(b, T(S_LANGUAGE_MENU));
	gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_LABEL, T(S_LANGUAGE_MENU), -1);
	return b;
}

static void onExportShown(GtkPopover* p, gpointer d)
{
	GtkWidget* item = d;
	(void)p;
	gtk_widget_set_sensitive(item, gChat.current && gChat.current->messages->len);
}

static GtkWidget* exportMenu(void)
{
	GtkWidget* b = gtk_menu_button_new();
	GtkWidget* pop = gtk_popover_new();
	GtkWidget* box = vbox(2);
	GtkWidget* item = menuItem(T(S_EXPORT_MENU), ACT_EXPORT, NULL);

	g_object_set_data(G_OBJECT(item), "current", GINT_TO_POINTER(1));
	gtk_box_append(GTK_BOX(box), item);
	gtk_box_append(GTK_BOX(box), openAfterCheck());
	gtk_popover_set_child(GTK_POPOVER(pop), box);
	g_signal_connect(pop, "show", G_CALLBACK(onExportShown), item);
	gtk_menu_button_set_popover(GTK_MENU_BUTTON(b), pop);
	gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(b), "document-save-as-symbolic");
	gtk_menu_button_set_has_frame(GTK_MENU_BUTTON(b), FALSE);
	gtk_widget_set_tooltip_text(b, T(S_EXPORT_TITLE));
	gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_LABEL, T(S_EXPORT_TITLE), -1);
	return b;
}

/* ------------------------------------------------------------------ the text box */

static void refreshAttachments(void);

static void onRemoveAttachment(GtkButton* b, gpointer d)
{
	(void)b;
	g_ptr_array_remove(gChat.attachments, d);
	refreshAll();
}

static void refreshAttachments(void)
{
	gtk_flow_box_remove_all(GTK_FLOW_BOX(gAttachBox));
	gtk_widget_set_visible(gAttachBox, gChat.attachments->len > 0);
	for (guint i = 0; i < gChat.attachments->len; i++)
	{
		Attachment* a = gChat.attachments->pdata[i];
		GtkWidget* row = hbox(0);
		char* text = g_strdup_printf("%s · %ld %s", a->name, g_utf8_strlen(a->text, -1), T(S_CHARS));
		gtk_box_append(GTK_BOX(row), chip("text-x-generic-symbolic", text));
		gtk_box_append(GTK_BOX(row), flatButton("window-close-symbolic", NULL, T(S_REMOVE), G_CALLBACK(onRemoveAttachment), a));
		gtk_flow_box_append(GTK_FLOW_BOX(gAttachBox), row);
		g_free(text);
	}
}

static void refreshComposerButtons(void)
{
	gboolean can = chatCanReason(), on = gSet.reason && can, busy = gChat.generating || gChat.drafting;
	char* tip = can ? g_strdup(T(S_REASON_TIP)) : TR(S_CANNOT_REASON, chatModel());

	gtk_widget_set_sensitive(gReasonBtn, can);
	gtk_widget_set_tooltip_text(gReasonBtn, tip);
	if (on) gtk_widget_add_css_class(gReasonBtn, "on"); else gtk_widget_remove_css_class(gReasonBtn, "on");
	gtk_widget_set_visible(gReasonHint, on);
	gtk_widget_set_sensitive(gSendBtn, busy || chatCanSend());
	gtk_widget_remove_css_class(gSendBtn, "ready");
	gtk_widget_remove_css_class(gSendBtn, "busy");
	if (busy) gtk_widget_add_css_class(gSendBtn, "busy");
	else if (chatCanSend()) gtk_widget_add_css_class(gSendBtn, "ready");
	gtk_button_set_icon_name(GTK_BUTTON(gSendBtn), busy ? "media-playback-stop-symbolic" : "go-up-symbolic");
	gtk_widget_set_tooltip_text(gSendBtn, T(busy ? S_STOP_TIP : S_SEND_TIP));
	gtk_accessible_update_property(GTK_ACCESSIBLE(gSendBtn), GTK_ACCESSIBLE_PROPERTY_LABEL, T(busy ? S_STOP : S_SEND), -1);
	g_free(tip);
}

static void onComposerChanged(GtkTextBuffer* b, gpointer d)
{
	GtkTextIter s, e;
	(void)d;
	if (gSyncing) return;
	gtk_text_buffer_get_bounds(b, &s, &e);
	g_free(gChat.composer);
	gChat.composer = gtk_text_buffer_get_text(b, &s, &e, FALSE);
	gtk_widget_set_visible(gPlaceholder, !*gChat.composer);
	refreshComposerButtons();
}

/* Enter sends; Shift+Enter or Alt+Enter starts a new line. A key the input method is composing
 * with (Japanese, for example) goes to it first. */
static gboolean onComposerKey(GtkEventControllerKey* k, guint key, guint code, GdkModifierType mods, gpointer d)
{
	GdkEvent* ev = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(k));
	(void)code; (void)d;
	if (key != GDK_KEY_Return && key != GDK_KEY_KP_Enter) return FALSE;
	if (gtk_text_view_im_context_filter_keypress(GTK_TEXT_VIEW(gComposer), ev)) return TRUE;
	if (mods & GDK_SHIFT_MASK) return FALSE;
	if (mods & GDK_ALT_MASK)
	{
		gtk_text_buffer_insert_at_cursor(gtk_text_view_get_buffer(GTK_TEXT_VIEW(gComposer)), "\n", 1);
		return TRUE;
	}
	chatSend();
	return TRUE;
}

static gboolean onDrop(GtkDropTarget* t, const GValue* v, double x, double y, gpointer d)
{
	GSList* files = g_value_get_boxed(v);
	(void)t; (void)x; (void)y; (void)d;
	for (GSList* l = files; l; l = l->next)
	{
		char* p = g_file_get_path(l->data);
		if (p) chatAttach(p);
		g_free(p);
	}
	return TRUE;
}

static void onReason(GtkButton* b, gpointer d) { (void)b; (void)d; chatSetReason(!gSet.reason); }

static void onSend(GtkButton* b, gpointer d)
{
	(void)b; (void)d;
	if (gChat.generating || gChat.drafting) chatStop();
	else chatSend();
}

/* ------------------------------------------------------------------ the status line */

static char* statusText(void)
{
	const char* host = remoteHost();
	GPtrArray* parts;
	char* where;
	char* out;

	if (gUpdateNote) return g_strdup(gUpdateNote);
	if (gChat.reachable < 0) return g_strdup(T(S_LOOKING));
	if (!gChat.reachable) return host ? notReachable() : g_strdup(T(S_NOT_REACHABLE_LOCAL));
	parts = g_ptr_array_new_with_free_func(g_free);
	where = host ? TR(S_OLLAMA_ON, host) : g_strdup(T(S_OLLAMA_CONNECTED));
	g_ptr_array_add(parts, g_strdup_printf("%s · %u %s", where, gChat.models->len, T(gChat.models->len == 1 ? S_MODEL_ONE : S_MODELS)));
	g_free(where);
	if (gChat.drafting)
	{
		g_ptr_array_add(parts, g_strdup(T(S_WRITING_MEMORY)));
		g_ptr_array_add(parts, g_strconcat(dtos(gChat.elapsed), " s", NULL));
	}
	else if (gChat.generating)
	{
		if (!gChat.firstToken) g_ptr_array_add(parts, TR(chatModelLoaded() ? S_LOADED : S_LOADING, chatModel()));
		else g_ptr_array_add(parts, g_strdup(T(gChat.receivingThinking ? S_STATUS_REASONING : S_STATUS_WRITING)));
		g_ptr_array_add(parts, g_strconcat(dtos(gChat.elapsed), " s", NULL));
	}
	else
	{
		g_ptr_array_add(parts, TR(chatModelLoaded() ? S_LOADED : S_LOADS_FIRST, chatModel()));
		if (gChat.last.model)
		{
			if (gChat.last.tps > 0) g_ptr_array_add(parts, g_strconcat(dtos(gChat.last.tps), " tok/s", NULL));
			g_ptr_array_add(parts, g_strconcat(dtos(gChat.last.seconds), " s", NULL));
		}
	}
	g_ptr_array_add(parts, NULL);
	out = g_strjoinv(" · ", (char**)parts->pdata);
	g_ptr_array_unref(parts);
	return out;
}

void refreshStatusLine(void)
{
	char* t;
	if (!gStatus) return;
	t = statusText();
	gtk_label_set_text(GTK_LABEL(gStatus), t);
	gtk_widget_set_tooltip_text(gStatus, t);
	gtk_widget_remove_css_class(gDot, "ok");
	gtk_widget_remove_css_class(gDot, "busy");
	gtk_widget_remove_css_class(gDot, "off");
	if (gChat.reachable == 0) gtk_widget_add_css_class(gDot, "off");
	else if (gChat.reachable > 0) gtk_widget_add_css_class(gDot, gChat.generating || gChat.drafting ? "busy" : "ok");
	g_free(t);
}

/* ------------------------------------------------------------------ keeping it together */

static void refreshAll(void)
{
	if (!gConvList) return;
	refreshSidebar();
	gtk_label_set_text(GTK_LABEL(gTitle), gChat.current ? conversationTitle(gChat.current) : APP_NAME);
	refreshModels();
	refreshMessages();
	{
		/* the chat cleared the text box (a message sent) or brought a draft back */
		GtkTextBuffer* b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(gComposer));
		GtkTextIter s, e;
		char* now;
		gtk_text_buffer_get_bounds(b, &s, &e);
		now = gtk_text_buffer_get_text(b, &s, &e, FALSE);
		if (strcmp(now, gChat.composer))
		{
			gSyncing = TRUE;
			gtk_text_buffer_set_text(b, gChat.composer, -1);
			gSyncing = FALSE;
			gtk_widget_set_visible(gPlaceholder, !*gChat.composer);
		}
		g_free(now);
	}
	refreshAttachments();
	refreshComposerButtons();
	refreshStatusLine();
}

static void onDraftReady(MemoryDraft* d)
{
	showMemoryPreview(d);
}

/* The messages and the text box keep a column of at most MAX_WIDTH pixels, centred. */
static gboolean fitWidth(GtkWidget* w, GdkFrameClock* clock, gpointer d)
{
	int width = gtk_widget_get_width(w);
	int side = MAX(32, (width - MAX_WIDTH) / 2);
	(void)clock; (void)d;
	if (gtk_widget_get_margin_start(gMessages) != side)
	{
		gtk_widget_set_margin_start(gMessages, side);
		gtk_widget_set_margin_end(gMessages, side);
		gtk_widget_set_margin_start(gComposerArea, MAX(24, side - 8));
		gtk_widget_set_margin_end(gComposerArea, MAX(24, side - 8));
	}
	return G_SOURCE_CONTINUE;
}

static gboolean onKey(GtkEventControllerKey* k, guint key, guint code, GdkModifierType mods, gpointer d)
{
	gboolean ctrl = (mods & GDK_CONTROL_MASK) != 0;
	(void)k; (void)code; (void)d;
	if (ctrl && (key == GDK_KEY_n || key == GDK_KEY_N)) { chatNew(); gtk_widget_grab_focus(gComposer); return TRUE; }
	if (ctrl && key == GDK_KEY_comma) { showSettings(-1); return TRUE; }
	if (ctrl && (key == GDK_KEY_f || key == GDK_KEY_F))
	{
		gtk_widget_grab_focus(gSearchEntry);
		gtk_editable_select_region(GTK_EDITABLE(gSearchEntry), 0, -1);
		return TRUE;
	}
	if (key == GDK_KEY_Escape && (gChat.generating || gChat.drafting)) { chatStop(); return TRUE; }
	return FALSE;
}

/* Size and maximised state, kept between sessions (a window cannot choose its place on Wayland). */
static gboolean onClose(GtkWindow* w, gpointer d)
{
	(void)d;
	if (!gNoSave)
	{
		gSet.maximized = gtk_window_is_maximized(w);
		if (!gSet.maximized) gtk_window_get_default_size(w, &gSet.width, &gSet.height);
		saveSettings();
	}
	return FALSE;
}

static void onNewClicked(GtkButton* b, gpointer d)      { (void)b; (void)d; chatNew(); gtk_widget_grab_focus(gComposer); }
static void onSettingsClicked(GtkButton* b, gpointer d) { (void)b; (void)d; showSettings(-1); }
static void onAboutClicked(GtkButton* b, gpointer d)    { (void)b; (void)d; showAbout(); }

/* ------------------------------------------------------------------ building */

static GtkWidget* buildSidebar(void)
{
	GtkWidget* side = vbox(0);
	GtkWidget* top = hbox(0);
	GtkWidget* name = label(APP_NAME, "app-name");
	GtkWidget* search = hbox(8);
	GtkWidget* scroll = gtk_scrolled_window_new();
	GtkWidget* bottom = hbox(2);

	gtk_widget_add_css_class(side, "sidebar");
	gtk_widget_set_size_request(side, 264, -1);
	gtk_widget_set_hexpand(side, FALSE);    /* its expanding children do not widen it */
	gtk_widget_set_hexpand(name, TRUE);
	margins(top, 12, 8, 10, 16);
	gtk_box_append(GTK_BOX(top), name);
	gtk_box_append(GTK_BOX(top), flatButton("document-edit-symbolic", NULL, T(S_NEW_TIP), G_CALLBACK(onNewClicked), NULL));
	gtk_box_append(GTK_BOX(side), top);

	gSearchEntry = gtk_entry_new();
	gtk_editable_set_width_chars(GTK_EDITABLE(gSearchEntry), 6);   /* the sidebar keeps its width */
	gtk_editable_set_max_width_chars(GTK_EDITABLE(gSearchEntry), 6);
	gtk_entry_set_placeholder_text(GTK_ENTRY(gSearchEntry), T(S_SEARCH));
	gtk_widget_set_hexpand(gSearchEntry, TRUE);
	gtk_accessible_update_property(GTK_ACCESSIBLE(gSearchEntry), GTK_ACCESSIBLE_PROPERTY_LABEL, T(S_SEARCH), -1);
	g_signal_connect(gSearchEntry, "changed", G_CALLBACK(onSearchChanged), NULL);
	gtk_widget_add_css_class(search, "search-box");
	margins(search, 0, 12, 10, 12);
	gtk_box_append(GTK_BOX(search), gtk_image_new_from_icon_name("system-search-symbolic"));
	gtk_box_append(GTK_BOX(search), gSearchEntry);
	gtk_box_append(GTK_BOX(side), search);

	gConvList = gtk_list_box_new();
	gtk_widget_add_css_class(gConvList, "convs");
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(gConvList), GTK_SELECTION_NONE);
	g_signal_connect(gConvList, "row-activated", G_CALLBACK(onRowActivated), NULL);
	margins(gConvList, 0, 8, 8, 8);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), gConvList);
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_box_append(GTK_BOX(side), scroll);
	gtk_box_append(GTK_BOX(side), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

	margins(bottom, 6, 10, 10, 10);
	gtk_box_append(GTK_BOX(bottom), flatButton("emblem-system-symbolic", T(S_SETTINGS), "Ctrl+,", G_CALLBACK(onSettingsClicked), NULL));
	gtk_box_append(GTK_BOX(bottom), flatButton("help-about-symbolic", NULL, T(S_ABOUT), G_CALLBACK(onAboutClicked), NULL));
	gtk_box_append(GTK_BOX(side), bottom);
	return side;
}

static GtkWidget* buildHeader(void)
{
	GtkWidget* head = hbox(6);
	GtkWidget* pop = gtk_popover_new();
	GtkWidget* scroll = gtk_scrolled_window_new();

	margins(head, 8, 14, 8, 22);
	gTitle = label(NULL, "chat-title");
	gtk_label_set_ellipsize(GTK_LABEL(gTitle), PANGO_ELLIPSIZE_END);
	gtk_widget_set_hexpand(gTitle, TRUE);
	gtk_box_append(GTK_BOX(head), gTitle);
	gExportBtn = exportMenu();
	gtk_box_append(GTK_BOX(head), gExportBtn);
	gtk_box_append(GTK_BOX(head), languageMenu());

	gModelBtn = gtk_menu_button_new();
	gModelList = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(gModelList), GTK_SELECTION_NONE);
	g_signal_connect(gModelList, "row-activated", G_CALLBACK(onModelChosen), NULL);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), TRUE);
	gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll), 420);
	gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(scroll), TRUE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), gModelList);
	gtk_popover_set_child(GTK_POPOVER(pop), scroll);
	g_signal_connect(pop, "show", G_CALLBACK(onModelMenu), NULL);
	gtk_menu_button_set_popover(GTK_MENU_BUTTON(gModelBtn), pop);
	gtk_widget_set_tooltip_text(gModelBtn, T(S_MODEL_TIP));
	gtk_widget_set_size_request(gModelBtn, 200, -1);
	gtk_box_append(GTK_BOX(head), gModelBtn);
	return head;
}

static GtkWidget* buildComposer(void)
{
	GtkWidget* area = vbox(0);
	GtkWidget* card = vbox(0);
	GtkWidget* over = gtk_overlay_new();
	GtkWidget* scroll = gtk_scrolled_window_new();
	GtkWidget* tools = hbox(0);
	GtkWidget* reason = hbox(6);
	GtkWidget* status = hbox(8);
	GtkEventController* keys = gtk_event_controller_key_new();
	GtkDropTarget* drop = gtk_drop_target_new(GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
	GtkTextBuffer* buf;

	gComposerArea = area;
	margins(area, 4, 24, 12, 24);
	gtk_widget_add_css_class(card, "composer");
	gAttachBox = gtk_flow_box_new();
	gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(gAttachBox), GTK_SELECTION_NONE);
	gtk_widget_set_margin_bottom(gAttachBox, 6);
	gtk_box_append(GTK_BOX(card), gAttachBox);

	gComposer = gtk_text_view_new();
	gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(gComposer), GTK_WRAP_WORD_CHAR);
	gtk_text_view_set_top_margin(GTK_TEXT_VIEW(gComposer), 4);
	gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(gComposer), 4);
	gtk_widget_add_css_class(gComposer, "plain");
	gtk_widget_add_css_class(gComposer, "composer-text");
	gtk_accessible_update_property(GTK_ACCESSIBLE(gComposer), GTK_ACCESSIBLE_PROPERTY_LABEL, T(S_PLACEHOLDER), -1);
	buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(gComposer));
	gtk_text_buffer_set_text(buf, gChat.composer, -1);
	g_signal_connect(buf, "changed", G_CALLBACK(onComposerChanged), NULL);
	gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
	g_signal_connect(keys, "key-pressed", G_CALLBACK(onComposerKey), NULL);
	gtk_widget_add_controller(gComposer, keys);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), TRUE);
	gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 26);
	gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll), 200);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), gComposer);
	gtk_overlay_set_child(GTK_OVERLAY(over), scroll);
	gPlaceholder = label(T(S_PLACEHOLDER), "faint");
	gtk_widget_set_can_target(gPlaceholder, FALSE);
	gtk_widget_set_valign(gPlaceholder, GTK_ALIGN_START);
	margins(gPlaceholder, 4, 0, 0, 2);
	gtk_widget_set_visible(gPlaceholder, !*gChat.composer);
	gtk_overlay_add_overlay(GTK_OVERLAY(over), gPlaceholder);
	gtk_box_append(GTK_BOX(card), over);

	gReasonBtn = gtk_button_new();
	gtk_box_append(GTK_BOX(reason), gtk_image_new_from_icon_name("emoji-objects-symbolic"));
	gtk_box_append(GTK_BOX(reason), label(T(S_REASON), "heading"));
	gtk_button_set_child(GTK_BUTTON(gReasonBtn), reason);
	gtk_widget_add_css_class(gReasonBtn, "reason");
	gtk_accessible_update_property(GTK_ACCESSIBLE(gReasonBtn), GTK_ACCESSIBLE_PROPERTY_LABEL, T(S_REASON), -1);
	g_signal_connect(gReasonBtn, "clicked", G_CALLBACK(onReason), NULL);
	gReasonHint = label(T(S_REASON_HINT), "hint small");
	gtk_label_set_ellipsize(GTK_LABEL(gReasonHint), PANGO_ELLIPSIZE_END);
	gtk_widget_set_hexpand(gReasonHint, TRUE);
	margins(gReasonHint, 0, 8, 0, 10);
	gSendBtn = gtk_button_new_from_icon_name("go-up-symbolic");
	gtk_widget_add_css_class(gSendBtn, "send");
	gtk_widget_set_halign(gSendBtn, GTK_ALIGN_END);
	gtk_widget_set_hexpand(gSendBtn, TRUE);
	g_signal_connect(gSendBtn, "clicked", G_CALLBACK(onSend), NULL);
	gtk_widget_set_margin_top(tools, 8);
	gtk_box_append(GTK_BOX(tools), gReasonBtn);
	gtk_box_append(GTK_BOX(tools), gReasonHint);
	gtk_box_append(GTK_BOX(tools), gSendBtn);
	gtk_box_append(GTK_BOX(card), tools);
	g_signal_connect(drop, "drop", G_CALLBACK(onDrop), NULL);
	gtk_widget_add_controller(card, GTK_EVENT_CONTROLLER(drop));
	gtk_box_append(GTK_BOX(area), card);

	gDot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_widget_add_css_class(gDot, "status-dot");
	gtk_widget_set_valign(gDot, GTK_ALIGN_CENTER);
	gStatus = label(NULL, "hint small");
	gtk_label_set_ellipsize(GTK_LABEL(gStatus), PANGO_ELLIPSIZE_END);
	margins(status, 7, 0, 0, 8);
	gtk_box_append(GTK_BOX(status), gDot);
	gtk_box_append(GTK_BOX(status), gStatus);
	gtk_box_append(GTK_BOX(area), status);
	return area;
}

static GtkWidget* buildChat(void)
{
	GtkWidget* chat = vbox(0);
	GtkWidget* over = gtk_overlay_new();
	GtkAdjustment* adj;

	gtk_widget_set_hexpand(chat, TRUE);
	gtk_box_append(GTK_BOX(chat), buildHeader());
	gtk_box_append(GTK_BOX(chat), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
	gScroll = gtk_scrolled_window_new();
	gMessages = vbox(0);
	margins(gMessages, 22, 32, 22, 32);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(gScroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(gScroll), gMessages);
	gtk_widget_set_vexpand(gScroll, TRUE);
	adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gScroll));
	g_signal_connect(adj, "changed", G_CALLBACK(onScrollRange), NULL);
	gtk_overlay_set_child(GTK_OVERLAY(over), gScroll);
	gToast = gtk_revealer_new();
	gToastLabel = label(NULL, "toast");
	gtk_revealer_set_child(GTK_REVEALER(gToast), gToastLabel);
	gtk_revealer_set_transition_type(GTK_REVEALER(gToast), GTK_REVEALER_TRANSITION_TYPE_CROSSFADE);
	gtk_widget_set_halign(gToast, GTK_ALIGN_CENTER);
	gtk_widget_set_valign(gToast, GTK_ALIGN_START);
	gtk_widget_set_margin_top(gToast, 14);
	gtk_widget_set_can_target(gToast, FALSE);
	gtk_overlay_add_overlay(GTK_OVERLAY(over), gToast);
	gtk_box_append(GTK_BOX(chat), over);
	gtk_box_append(GTK_BOX(chat), buildComposer());
	gtk_widget_add_tick_callback(gScroll, fitWidth, NULL, NULL);
	return chat;
}

/* Everything inside the window, built again for a new language or look. */
static void fill(void)
{
	GtkWidget* root = hbox(0);
	GtkWidget* line = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

	gtk_widget_add_css_class(line, "divider");
	gtk_box_append(GTK_BOX(root), buildSidebar());
	gtk_box_append(GTK_BOX(root), line);
	gtk_box_append(GTK_BOX(root), buildChat());
	gtk_window_set_child(gWin, root);
	gWelcome = FALSE;
	gShown = NULL;
	gShownCount = -1;
	g_hash_table_remove_all(gViews);
	g_hash_table_remove_all(gMessageWidgets);
	refreshAll();
	gtk_widget_grab_focus(gComposer);
}

static void onLook(void)
{
	char* search = g_strdup(gtk_editable_get_text(GTK_EDITABLE(gSearchEntry)));
	fill();
	gtk_editable_set_text(GTK_EDITABLE(gSearchEntry), search);
	g_free(search);
	gtk_window_set_title(gWin, APP_NAME);
	refreshSettingsWindow();
}

void buildWindow(void)
{
	GtkEventController* keys = gtk_event_controller_key_new();

	gViews = g_hash_table_new_full(g_str_hash, g_str_equal, NULL, viewFree);
	gMessageWidgets = g_hash_table_new(g_str_hash, g_str_equal);
	gDirty = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
	gWin = GTK_WINDOW(gtk_application_window_new(gApp));
	gtk_window_set_title(gWin, APP_NAME);
	gtk_widget_add_css_class(GTK_WIDGET(gWin), "citadel");
	gtk_widget_set_size_request(GTK_WIDGET(gWin), 820, 540);
	gtk_window_set_default_size(gWin, gSet.width > 0 ? gSet.width : 1180, gSet.height > 0 ? gSet.height : 760);
	if (gSet.maximized && !gNoSave) gtk_window_maximize(gWin);
	gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
	g_signal_connect(keys, "key-pressed", G_CALLBACK(onKey), NULL);
	gtk_widget_add_controller(GTK_WIDGET(gWin), keys);
	g_signal_connect(gWin, "close-request", G_CALLBACK(onClose), NULL);
	uiChanged = refreshAll;
	uiStatusChanged = refreshStatusLine;
	uiMessageChanged = onMessageChanged;
	uiDraftReady = onDraftReady;
	uiToast = showToast;
	themeChanged = onLook;
	fill();
}
