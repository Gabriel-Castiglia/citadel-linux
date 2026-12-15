/**
  markdown.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The Markdown of the answers, drawn with GTK: headings, paragraphs, lists and quotes go into
  one read-only text view (so they can be selected together), with bold, italics, inline code
  and links; code blocks are boxes of their own with a Copy button, and tables are grids. A link
  opens in the web browser, and pointing at it shows its address.
**/

#include "citadel.h"

typedef enum { B_HEADING, B_PARA, B_LIST, B_QUOTE, B_CODE, B_RULE, B_TABLE } Kind;

typedef struct { int indent; char* marker; char* text; } Item;

typedef struct {
	Kind kind;
	int level;                          /* headings */
	GString* text;                      /* paragraphs, quotes, code */
	char* lang;                         /* code */
	GPtrArray* items;                   /* lists (Item*) and tables (char* rows) */
} Block;

static void itemFree(gpointer p)
{
	Item* i = p;
	g_free(i->marker);
	g_free(i->text);
	g_free(i);
}

static Block* block(Kind k)
{
	Block* b = g_new0(Block, 1);
	b->kind = k;
	b->text = g_string_new(NULL);
	b->items = g_ptr_array_new_with_free_func(k == B_LIST ? itemFree : g_free);
	return b;
}

static void blockFree(gpointer p)
{
	Block* b = p;
	g_string_free(b->text, TRUE);
	g_free(b->lang);
	g_ptr_array_unref(b->items);
	g_free(b);
}

/* ------------------------------------------------------------------ parsing */

typedef struct {
	GPtrArray* blocks;
	Block* para;                        /* the block being filled, of one of these kinds */
	Block* list;
	Block* quote;
	Block* table;
} Parser;

static void flush(Parser* p)
{
	Block** open[] = { &p->para, &p->list, &p->quote, &p->table };
	for (unsigned i = 0; i < G_N_ELEMENTS(open); i++)
		if (*open[i]) { g_ptr_array_add(p->blocks, *open[i]); *open[i] = NULL; }
}

static void addLine(Block** b, Kind k, const char* text, const char* sep)
{
	if (!*b) *b = block(k);
	if ((*b)->text->len) g_string_append((*b)->text, sep);
	g_string_append((*b)->text, text);
}

static gboolean isRule(const char* t)
{
	return !strcmp(t, "---") || !strcmp(t, "***") || !strcmp(t, "___");
}

/* "12. " or "12) ": the length of the marker with its space, 0 when the line is not one. */
static int numbered(const char* t)
{
	int n = 0;
	while (g_ascii_isdigit(t[n])) n++;
	return n && (t[n] == '.' || t[n] == ')') && (t[n + 1] == ' ' || t[n + 1] == '\t') ? n + 2 : 0;
}

static void listItem(Parser* p, gboolean num, int indent, const char* marker, const char* text)
{
	Item* it;
	if (!p->list || p->list->level != num) { flush(p); p->list = block(B_LIST); p->list->level = num; }
	it = g_new0(Item, 1);
	it->indent = indent;
	it->marker = g_strdup(marker);
	it->text = g_strstrip(g_strdup(text));
	g_ptr_array_add(p->list->items, it);
}

static GPtrArray* parse(const char* text)
{
	Parser p = { g_ptr_array_new_with_free_func(blockFree), NULL, NULL, NULL, NULL };
	char** lines = g_strsplit(text, "\n", -1);
	Block* code = NULL;

	for (int i = 0; lines[i]; i++)
	{
		char* line = lines[i];
		char* t;
		int indent = 0, n;

		g_strdelimit(line, "\r", ' ');
		t = g_strstrip(g_strdup(line));
		if (code)
		{
			if (g_str_has_prefix(t, "```")) { g_ptr_array_add(p.blocks, code); code = NULL; }
			else
			{
				if (code->level++) g_string_append_c(code->text, '\n');   /* level counts the lines */
				g_string_append(code->text, line);
			}
		}
		else if (g_str_has_prefix(t, "```"))
		{
			flush(&p);
			code = block(B_CODE);
			code->lang = g_strstrip(g_strdup(t + 3));
		}
		else if (!*t) flush(&p);
		else if (t[0] == '#' && (n = strspn(t, "#")) <= 6 && t[n] == ' ')
		{
			Block* h = block(B_HEADING);
			flush(&p);
			h->level = n;
			g_string_assign(h->text, g_strstrip(t + n));
			g_ptr_array_add(p.blocks, h);
		}
		else if (isRule(t)) { flush(&p); g_ptr_array_add(p.blocks, block(B_RULE)); }
		else if (t[0] == '|' && (p.table || !p.para))
		{
			if (!p.table) { flush(&p); p.table = block(B_TABLE); }
			g_ptr_array_add(p.table->items, g_strdup(t));
		}
		else if (t[0] == '>')
		{
			char* q = g_strstrip(g_strdup(t + 1));
			if (!p.quote) flush(&p);
			addLine(&p.quote, B_QUOTE, q, "\n");
			g_free(q);
		}
		else
		{
			while (line[indent] == ' ' || line[indent] == '\t') indent++;
			indent /= 2;
			if ((t[0] == '-' || t[0] == '*' || t[0] == '+') && t[1] == ' ') listItem(&p, FALSE, indent, "•", t + 2);
			else if ((n = numbered(t)))
			{
				char* marker = g_strndup(t, n - 1);
				listItem(&p, TRUE, indent, marker, t + n);
				g_free(marker);
			}
			else if (p.list && indent > 0)
			{
				/* a continuation line of a list item stays with it */
				Item* last = g_ptr_array_index(p.list->items, p.list->items->len - 1);
				char* joined = g_strconcat(last->text, " ", t, NULL);
				g_free(last->text);
				last->text = joined;
			}
			else
			{
				if (p.list || p.quote || p.table) flush(&p);
				addLine(&p.para, B_PARA, t, " ");
			}
		}
		g_free(t);
	}
	if (code) g_ptr_array_add(p.blocks, code);
	flush(&p);
	g_strfreev(lines);
	return p.blocks;
}

/* ------------------------------------------------------------------ inline styles */

static GRegex* gInline;

static GRegex* inlineRegex(void)
{
	if (!gInline)
		gInline = g_regex_new("`([^`]+)`|\\*\\*(.+?)\\*\\*|__(.+?)__|\\*([^*\\s][^*]*?)\\*|(?<![\\w])_([^_\\s][^_]*?)_(?![\\w])"
		                      "|\\[([^\\]]+)\\]\\((https?://[^)\\s]+)\\)", 0, 0, NULL);
	return gInline;
}

/* Only http and https links open; an address that is not valid stays as plain text. */
static gboolean webLink(const char* uri)
{
	return (g_str_has_prefix(uri, "http://") || g_str_has_prefix(uri, "https://")) && g_uri_is_valid(uri, G_URI_FLAGS_NONE, NULL);
}

static char* group(GMatchInfo* m, int n)
{
	int s, e;
	if (!g_match_info_fetch_pos(m, n, &s, &e) || s < 0) return NULL;
	return g_match_info_fetch(m, n);
}

static void escaped(GString* out, const char* s, gssize n)
{
	char* e = g_markup_escape_text(s, n);
	g_string_append(out, e);
	g_free(e);
}

/* Inline Markdown as Pango markup: inline code, bold and italics; links as <a> (labels) or, in
 * a text view, as their text (the text view marks them itself). */
static void markup(GString* out, const char* s, gboolean links)
{
	GMatchInfo* m;
	int pos = 0;

	g_regex_match(inlineRegex(), s, 0, &m);
	while (g_match_info_matches(m))
	{
		int st, en;
		char* x;
		g_match_info_fetch_pos(m, 0, &st, &en);
		escaped(out, s + pos, st - pos);
		if ((x = group(m, 1)))
		{
			g_string_append_printf(out, "<span font_family=\"monospace\" background=\"%s\">", themeColor(C_CARD));
			escaped(out, x, -1);
			g_string_append(out, "</span>");
		}
		else if ((x = group(m, 2)) || (x = group(m, 3))) { g_string_append(out, "<b>"); markup(out, x, links); g_string_append(out, "</b>"); }
		else if ((x = group(m, 4)) || (x = group(m, 5))) { g_string_append(out, "<i>"); markup(out, x, links); g_string_append(out, "</i>"); }
		else
		{
			char* uri = group(m, 7);
			x = group(m, 6);
			if (links && webLink(uri))
			{
				char* u = g_markup_escape_text(uri, -1);
				g_string_append_printf(out, "<a href=\"%s\" title=\"%s\">", u, u);
				escaped(out, x, -1);
				g_string_append(out, "</a>");
				g_free(u);
			}
			else if (webLink(uri)) escaped(out, x, -1);
			else escaped(out, s + st, en - st);
			g_free(uri);
		}
		g_free(x);
		pos = en;
		g_match_info_next(m, NULL);
	}
	g_match_info_free(m);
	escaped(out, s + pos, -1);
}

/* ------------------------------------------------------------------ the text view */

static void insertMarkup(GtkTextBuffer* b, GtkTextIter* it, const char* s)
{
	GString* m = g_string_new(NULL);
	markup(m, s, FALSE);
	gtk_text_buffer_insert_markup(b, it, m->str, -1);
	g_string_free(m, TRUE);
}

/* The inline text with its links as tags that carry their address. */
static void insertInline(GtkTextBuffer* b, GtkTextIter* it, const char* s)
{
	GMatchInfo* m;
	int pos = 0;
	GtkTextTagTable* table = gtk_text_buffer_get_tag_table(b);

	g_regex_match(inlineRegex(), s, 0, &m);
	while (g_match_info_matches(m))
	{
		char* uri = group(m, 7);
		int st, en;
		g_match_info_fetch_pos(m, 0, &st, &en);
		if (uri && webLink(uri))
		{
			char* before = g_strndup(s + pos, st - pos);
			char* text = group(m, 6);
			GtkTextTag* tag = gtk_text_tag_new(NULL);
			insertMarkup(b, it, before);
			g_object_set(tag, "foreground", themeColor(C_ACCENT), "underline", PANGO_UNDERLINE_SINGLE, NULL);
			g_object_set_data_full(G_OBJECT(tag), "uri", g_strdup(uri), g_free);
			gtk_text_tag_table_add(table, tag);
			gtk_text_buffer_insert_with_tags(b, it, text, -1, tag, NULL);
			g_object_unref(tag);
			g_free(before);
			g_free(text);
			pos = en;
		}
		g_free(uri);
		g_match_info_next(m, NULL);
	}
	g_match_info_free(m);
	insertMarkup(b, it, s + pos);
}

/* The text from "mark" to the end, under a block tag. */
static void tagFrom(GtkTextBuffer* b, GtkTextMark* mark, GtkTextTag* tag)
{
	GtkTextIter s, e;
	gtk_text_buffer_get_iter_at_mark(b, &s, mark);
	gtk_text_buffer_get_end_iter(b, &e);
	gtk_text_buffer_apply_tag(b, tag, &s, &e);
}

static const char* linkAt(GtkTextView* v, double x, double y)
{
	int bx, by;
	GtkTextIter it;
	GSList* tags;
	const char* uri = NULL;

	gtk_text_view_window_to_buffer_coords(v, GTK_TEXT_WINDOW_WIDGET, (int)x, (int)y, &bx, &by);
	if (!gtk_text_view_get_iter_at_location(v, &it, bx, by)) return NULL;
	tags = gtk_text_iter_get_tags(&it);
	for (GSList* l = tags; l && !uri; l = l->next) uri = g_object_get_data(l->data, "uri");
	g_slist_free(tags);
	return uri;
}

static void onRelease(GtkGestureClick* g, int n, double x, double y, gpointer d)
{
	GtkTextView* v = GTK_TEXT_VIEW(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g)));
	const char* uri = linkAt(v, x, y);
	(void)n; (void)d;
	/* a drag that selected text is not a click on the link */
	if (uri && !gtk_text_buffer_get_has_selection(gtk_text_view_get_buffer(v))) openUri(uri);
}

static void onMotion(GtkEventControllerMotion* c, double x, double y, gpointer d)
{
	GtkWidget* v = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(c));
	const char* uri = linkAt(GTK_TEXT_VIEW(v), x, y);
	(void)d;
	gtk_widget_set_cursor_from_name(v, uri ? "pointer" : NULL);
	gtk_widget_set_tooltip_text(v, uri);
}

static GtkWidget* textView(void)
{
	GtkWidget* v = gtk_text_view_new();
	GtkGesture* click = gtk_gesture_click_new();
	GtkEventController* motion = gtk_event_controller_motion_new();

	gtk_text_view_set_editable(GTK_TEXT_VIEW(v), FALSE);
	gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(v), FALSE);
	gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(v), GTK_WRAP_WORD_CHAR);
	gtk_widget_add_css_class(v, "plain");
	g_signal_connect(click, "released", G_CALLBACK(onRelease), NULL);
	g_signal_connect(motion, "motion", G_CALLBACK(onMotion), NULL);
	gtk_widget_add_controller(v, GTK_EVENT_CONTROLLER(click));
	gtk_widget_add_controller(v, motion);
	return v;
}

static GtkTextTag* tag(GtkTextBuffer* b, const char* name, const char* first, ...)
{
	GtkTextTag* t = gtk_text_tag_table_lookup(gtk_text_buffer_get_tag_table(b), name);
	va_list ap;
	if (t) return t;
	t = gtk_text_buffer_create_tag(b, name, NULL);
	va_start(ap, first);
	g_object_set_valist(G_OBJECT(t), first, ap);
	va_end(ap);
	return t;
}

static void textBlock(GtkTextBuffer* b, Block* k)
{
	GtkTextIter end;
	GtkTextMark* mark;

	gtk_text_buffer_get_end_iter(b, &end);
	if (gtk_text_buffer_get_char_count(b)) gtk_text_buffer_insert(b, &end, "\n", 1);
	mark = gtk_text_buffer_create_mark(b, NULL, &end, TRUE);
	switch (k->kind)
	{
	case B_HEADING:
		insertInline(b, &end, k->text->str);
		tagFrom(b, mark, k->level == 1 ? tag(b, "h1", "scale", 1.5, "weight", 700, "pixels-above-lines", 6, "pixels-below-lines", 8, NULL)
		               : k->level == 2 ? tag(b, "h2", "scale", 1.3, "weight", 700, "pixels-above-lines", 6, "pixels-below-lines", 8, NULL)
		                               : tag(b, "h3", "scale", 1.15, "weight", 700, "pixels-above-lines", 6, "pixels-below-lines", 6, NULL));
		break;
	case B_PARA:
		insertInline(b, &end, k->text->str);
		tagFrom(b, mark, tag(b, "para", "pixels-below-lines", 10, NULL));
		break;
	case B_QUOTE:
		insertInline(b, &end, k->text->str);
		tagFrom(b, mark, tag(b, "quote", "left-margin", 14, "foreground", themeColor(C_HINT), "pixels-below-lines", 10,
		                     "paragraph-background", themeColor(C_CARD), NULL));
		break;
	default:
		for (guint i = 0; i < k->items->len; i++)
		{
			Item* it = k->items->pdata[i];
			char name[16];
			char* marker = g_strconcat(it->marker, strcmp(it->marker, "•") ? " " : "  ", NULL);
			GtkTextMark* line;

			snprintf(name, sizeof name, "li%d", MIN(it->indent, 8));
			if (i) gtk_text_buffer_insert(b, &end, "\n", 1);
			line = gtk_text_buffer_create_mark(b, NULL, &end, TRUE);
			gtk_text_buffer_insert_with_tags(b, &end, marker, -1, tag(b, "marker", "foreground", themeColor(C_HINT), NULL), NULL);
			insertInline(b, &end, it->text);
			tagFrom(b, line, tag(b, name, "left-margin", 24 + MIN(it->indent, 8) * 18, "indent", -18,
			                     "pixels-below-lines", i + 1 == k->items->len ? 10 : 4, NULL));
			gtk_text_buffer_delete_mark(b, line);
			g_free(marker);
		}
	}
	gtk_text_buffer_delete_mark(b, mark);
}

/* ------------------------------------------------------------------ code blocks and tables */

typedef struct { GtkWidget* label; GtkWidget* icon; } CopyFeedback;

static gboolean copyBack(gpointer d)
{
	CopyFeedback* f = d;
	gtk_label_set_text(GTK_LABEL(f->label), T(S_COPY));
	gtk_image_set_from_icon_name(GTK_IMAGE(f->icon), "edit-copy-symbolic");
	g_object_unref(f->label);
	g_object_unref(f->icon);
	g_free(f);
	return G_SOURCE_REMOVE;
}

void copyText(GtkWidget* from, const char* text)
{
	gdk_clipboard_set_text(gtk_widget_get_clipboard(from), text);
}

/* Copy, then "Copied" with a check mark for a moment. */
static void onCopy(GtkButton* b, gpointer d)
{
	GtkWidget* box = gtk_button_get_child(b);
	CopyFeedback* f = g_new0(CopyFeedback, 1);

	copyText(GTK_WIDGET(b), g_object_get_data(G_OBJECT(b), "text"));
	(void)d;
	f->icon = g_object_ref(gtk_widget_get_first_child(box));
	f->label = g_object_ref(gtk_widget_get_last_child(box));
	gtk_label_set_text(GTK_LABEL(f->label), T(S_COPIED));
	gtk_image_set_from_icon_name(GTK_IMAGE(f->icon), "object-select-symbolic");
	g_timeout_add(1500, copyBack, f);
}

/* A small Copy button for a code block or a whole answer. */
GtkWidget* copyButton(const char* text)
{
	GtkWidget* b = gtk_button_new();
	GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);

	gtk_box_append(GTK_BOX(box), gtk_image_new_from_icon_name("edit-copy-symbolic"));
	gtk_box_append(GTK_BOX(box), gtk_label_new(T(S_COPY)));
	gtk_button_set_child(GTK_BUTTON(b), box);
	gtk_widget_add_css_class(b, "small-flat");
	gtk_widget_set_tooltip_text(b, T(S_COPY));
	g_object_set_data_full(G_OBJECT(b), "text", g_strdup(text), g_free);
	g_signal_connect(b, "clicked", G_CALLBACK(onCopy), NULL);
	return b;
}

static GtkWidget* codeView(Block* k)
{
	GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	GtkWidget* head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	GtkWidget* lang = label(*k->lang ? k->lang : "code", "hint");
	GtkWidget* scroll = gtk_scrolled_window_new();
	GtkWidget* view = gtk_text_view_new();

	gtk_widget_add_css_class(box, "code-block");
	gtk_widget_add_css_class(lang, "small");
	gtk_widget_set_hexpand(lang, TRUE);
	gtk_widget_set_margin_start(head, 12);
	gtk_widget_set_margin_end(head, 6);
	gtk_widget_set_margin_top(head, 3);
	gtk_widget_set_margin_bottom(head, 3);
	gtk_box_append(GTK_BOX(head), lang);
	gtk_box_append(GTK_BOX(head), copyButton(k->text->str));
	gtk_box_append(GTK_BOX(box), head);
	gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
	gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(view)), k->text->str, -1);
	gtk_text_view_set_editable(GTK_TEXT_VIEW(view), FALSE);
	gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(view), FALSE);
	gtk_text_view_set_monospace(GTK_TEXT_VIEW(view), TRUE);
	gtk_text_view_set_left_margin(GTK_TEXT_VIEW(view), 12);
	gtk_text_view_set_right_margin(GTK_TEXT_VIEW(view), 12);
	gtk_text_view_set_top_margin(GTK_TEXT_VIEW(view), 10);
	gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(view), 12);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
	gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), TRUE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), view);
	gtk_box_append(GTK_BOX(box), scroll);
	gtk_widget_set_margin_bottom(box, 12);
	return box;
}

static gboolean dividerRow(const char* row)
{
	for (const char* p = row; *p; p++)
		if (!strchr("|-: ", *p)) return FALSE;
	return TRUE;
}

static GtkWidget* tableView(Block* k)
{
	GtkWidget* grid = gtk_grid_new();
	int r = 0;

	gtk_widget_add_css_class(grid, "md-table");
	gtk_widget_set_halign(grid, GTK_ALIGN_START);
	gtk_widget_set_margin_bottom(grid, 12);
	for (guint i = 0; i < k->items->len; i++)
	{
		char* row = g_strstrip(g_strdup(k->items->pdata[i]));
		char* inner = row;
		char** cells;
		size_t n;

		if (dividerRow(row)) { g_free(row); continue; }
		if (*inner == '|') inner++;
		n = strlen(inner);
		if (n && inner[n - 1] == '|') inner[n - 1] = 0;
		cells = g_strsplit(inner, "|", -1);
		for (int c = 0; cells[c]; c++)
		{
			GString* m = g_string_new(NULL);
			GtkWidget* l = gtk_label_new(NULL);
			markup(m, g_strstrip(cells[c]), TRUE);
			if (!r) { g_string_prepend(m, "<b>"); g_string_append(m, "</b>"); }
			gtk_label_set_markup(GTK_LABEL(l), m->str);
			gtk_label_set_wrap(GTK_LABEL(l), TRUE);
			gtk_label_set_xalign(GTK_LABEL(l), 0);
			gtk_label_set_selectable(GTK_LABEL(l), TRUE);
			gtk_widget_add_css_class(l, "cell");
			if (!r) gtk_widget_add_css_class(l, "head");
			gtk_grid_attach(GTK_GRID(grid), l, c, r, 1, 1);
			g_string_free(m, TRUE);
		}
		g_strfreev(cells);
		g_free(row);
		r++;
	}
	return grid;
}

/* ------------------------------------------------------------------ the answer */

GtkWidget* markdownView(const char* text)
{
	GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	GPtrArray* blocks = parse(text);
	GtkWidget* view = NULL;

	for (guint i = 0; i < blocks->len; i++)
	{
		Block* k = blocks->pdata[i];
		GtkWidget* w = NULL;

		if (k->kind == B_CODE) w = codeView(k);
		else if (k->kind == B_TABLE) w = tableView(k);
		else if (k->kind == B_RULE)
		{
			w = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
			gtk_widget_add_css_class(w, "md-rule");
			gtk_widget_set_margin_top(w, 6);
			gtk_widget_set_margin_bottom(w, 12);
		}
		else
		{
			if (!view) { view = textView(); gtk_box_append(GTK_BOX(box), view); }
			textBlock(gtk_text_view_get_buffer(GTK_TEXT_VIEW(view)), k);
		}
		if (w) { view = NULL; gtk_box_append(GTK_BOX(box), w); }
	}
	g_ptr_array_unref(blocks);
	return box;
}
