/**
  theme.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Light, dark or as the system, and the twelve accent colours: the palette and the style sheet
  built from them, whether the desktop prefers dark (followed while Citadel is open), and the
  icon on a tile of the accent's colour.
**/

#include "citadel.h"
#include "icon_svg.h"                   /* ICON_SVG: assets/icon.svg, made by the Makefile */

#define RGB(r, g, b) (((unsigned)(r) << 16) | ((unsigned)(g) << 8) | (unsigned)(b))
#define R_(c) (((c) >> 16) & 0xFF)
#define G_(c) (((c) >> 8) & 0xFF)
#define B_(c) ((c) & 0xFF)

/* key (kept in the settings), name, the deeper tone (light windows, the icon's tile) and the
 * brighter one (dark windows); the same colours as in the Windows and Mac versions */
const Accent ACCENTS[ACCENT_COUNT] = {
	{ "green",  S_COLOUR_GREEN,  0x2A9D57, 0x3CCF75 },   /* the default */
	{ "gold",   S_COLOUR_GOLD,   0x9A6F00, 0xE2B84C },
	{ "purple", S_COLOUR_PURPLE, 0x5B2A86, 0xB392E0 },
	{ "sky",    S_COLOUR_SKY,    0x1A8CD8, 0x5CB8F0 },
	{ "ember",  S_COLOUR_EMBER,  0xD9652F, 0xF08A5D },
	{ "red",    S_COLOUR_RED,    0xC8102E, 0xF2545B },
	{ "yellow", S_COLOUR_YELLOW, 0xB88A00, 0xF5C842 },
	{ "teal",   S_COLOUR_TEAL,   0x00796B, 0x4DB6AC },
	{ "blue",   S_COLOUR_BLUE,   0x1F5FD1, 0x6E9BFF },
	{ "pink",   S_COLOUR_PINK,   0xC2185B, 0xF06292 },
	{ "black",  S_COLOUR_BLACK,  0x1D1D1F, 0xC7C7CC },
	{ "white",  S_COLOUR_WHITE,  0x8E8E93, 0xF5F5F7 },
};

int gDark;
void (*themeChanged)(void);

static int gSystemDark;
static GtkCssProvider* gCss;
static char gHex[C_COUNT][8];

int accentFromKey(const char* key)
{
	for (int i = 0; key && i < ACCENT_COUNT; i++)
		if (!strcmp(key, ACCENTS[i].key)) return i;
	return 0;
}

const char* themeColor(int which)
{
	return which >= 0 && which < C_COUNT ? gHex[which] : "#000000";
}

/* ------------------------------------------------------------------ colours */

static unsigned mix(unsigned a, unsigned b, double t)
{
	return RGB(R_(a) + (R_(b) - (double)R_(a)) * t + 0.5,
	           G_(a) + (G_(b) - (double)G_(a)) * t + 0.5,
	           B_(a) + (B_(b) - (double)B_(a)) * t + 0.5);
}

static void hex(char* out, unsigned c)
{
	snprintf(out, 8, "#%02x%02x%02x", R_(c), G_(c), B_(c));
}

/* ------------------------------------------------------------------ the system's choice */

/* The desktop's light or dark preference, through the settings portal that GNOME, KDE,
 * Cinnamon and the other desktops provide, on Wayland and X11 alike (1 = prefer dark). */
static int readPortalDark(GDBusProxy* proxy, int* known)
{
	GVariant* r;
	GVariant* v = NULL;
	int dark = 0;

	*known = 0;
	if (!proxy) return 0;
	r = g_dbus_proxy_call_sync(proxy, "ReadOne", g_variant_new("(ss)", "org.freedesktop.appearance", "color-scheme"),
	                           G_DBUS_CALL_FLAGS_NONE, 500, NULL, NULL);
	if (r) g_variant_get(r, "(v)", &v);
	else
	{
		/* older portals have only Read, which wraps the value once more */
		r = g_dbus_proxy_call_sync(proxy, "Read", g_variant_new("(ss)", "org.freedesktop.appearance", "color-scheme"),
		                           G_DBUS_CALL_FLAGS_NONE, 500, NULL, NULL);
		if (r)
		{
			GVariant* outer = NULL;
			g_variant_get(r, "(v)", &outer);
			if (outer && g_variant_is_of_type(outer, G_VARIANT_TYPE_VARIANT)) v = g_variant_get_variant(outer);
			else if (outer) v = g_variant_ref(outer);
			if (outer) g_variant_unref(outer);
		}
	}
	if (v && g_variant_is_of_type(v, G_VARIANT_TYPE_UINT32))
	{
		dark = g_variant_get_uint32(v) == 1;
		*known = 1;
	}
	if (v) g_variant_unref(v);
	if (r) g_variant_unref(r);
	return dark;
}

/* Without a portal, a GTK theme whose name says "dark" counts as dark. */
static int themeNameDark(void)
{
	char* name = NULL;
	char* low;
	int dark;

	g_object_get(gtk_settings_get_default(), "gtk-theme-name", &name, NULL);
	low = name ? g_ascii_strdown(name, -1) : NULL;
	dark = low && g_strrstr(low, "dark");
	g_free(low);
	g_free(name);
	return dark;
}

static void onPortalSignal(GDBusProxy* proxy, const char* sender, const char* signal, GVariant* params, gpointer data)
{
	const char *ns, *key;
	GVariant* v;

	(void)proxy; (void)sender; (void)data;
	if (strcmp(signal, "SettingChanged")) return;
	g_variant_get(params, "(&s&sv)", &ns, &key, &v);
	if (!strcmp(ns, "org.freedesktop.appearance") && !strcmp(key, "color-scheme") && g_variant_is_of_type(v, G_VARIANT_TYPE_UINT32))
	{
		gSystemDark = g_variant_get_uint32(v) == 1;
		if (gSet.theme == THEME_SYSTEM)
		{
			refreshTheme();
			if (themeChanged) themeChanged();
		}
	}
	g_variant_unref(v);
}

void themeInit(void)
{
	GDBusProxy* proxy = g_dbus_proxy_new_for_bus_sync(G_BUS_TYPE_SESSION, G_DBUS_PROXY_FLAGS_DO_NOT_LOAD_PROPERTIES, NULL,
	                                                  "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
	                                                  "org.freedesktop.portal.Settings", NULL, NULL);
	int known;

	gSystemDark = readPortalDark(proxy, &known);
	if (!known) gSystemDark = themeNameDark();
	if (proxy) g_signal_connect(proxy, "g-signal", G_CALLBACK(onPortalSignal), NULL);   /* kept for the whole run */
}

/* ------------------------------------------------------------------ style sheet */

static void palette(void)
{
	const Accent* a = &ACCENTS[gSet.accent];
	unsigned accent = gDark ? a->bright : a->deep;
	unsigned c[C_COUNT] = {
		[C_PAGE]    = gDark ? RGB(0x20,0x20,0x20) : RGB(0xF7,0xF7,0xF7),
		[C_SIDEBAR] = gDark ? RGB(0x1A,0x1A,0x1B) : RGB(0xED,0xED,0xEE),
		[C_CARD]    = gDark ? RGB(0x2B,0x2B,0x2B) : RGB(0xE6,0xE6,0xE7),
		[C_CODE]    = gDark ? RGB(0x16,0x16,0x16) : RGB(0xEF,0xEF,0xF0),
		[C_BORDER]  = gDark ? RGB(0x3A,0x3A,0x3A) : RGB(0xD2,0xD2,0xD4),
		[C_TEXT]    = gDark ? RGB(0xF2,0xF2,0xF2) : RGB(0x1B,0x1B,0x1C),
		[C_HINT]    = gDark ? RGB(0xA8,0xA8,0xA8) : RGB(0x5A,0x5A,0x5E),
		[C_FAINT]   = gDark ? RGB(0x74,0x74,0x74) : RGB(0x8A,0x8A,0x8E),
		[C_WARN]    = gDark ? RGB(0xF2,0x9D,0x38) : RGB(0xB2,0x5C,0x00),
		[C_ACCENT]  = accent,
		[C_SOFT]    = mix(gDark ? RGB(0x20,0x20,0x20) : RGB(0xF7,0xF7,0xF7), accent, gDark ? 0.33 : 0.20),
	};
	for (int i = 0; i < C_COUNT; i++) hex(gHex[i], c[i]);
}

/* Black or white text, whichever reads better on the accent. */
static const char* onAccent(void)
{
	const Accent* a = &ACCENTS[gSet.accent];
	unsigned c = gDark ? a->bright : a->deep;
	return 0.299 * R_(c) + 0.587 * G_(c) + 0.114 * B_(c) > 150 ? "#000000" : "#ffffff";
}

static void buildCss(void)
{
	const char* hover = gDark ? "rgba(255,255,255,0.13)" : "rgba(0,0,0,0.08)";
	unsigned cardHover = gDark ? RGB(0x33,0x33,0x33) : RGB(0xDC,0xDC,0xDD);
	char cHover[8];
	GString* css = g_string_new(NULL);

	hex(cHover, cardHover);
#define P(k) gHex[k]
	g_string_append_printf(css,
		"window.citadel, window.citadel-dialog { background: %s; color: %s; }\n"
		".citadel .sidebar { background: %s; }\n"
		".citadel .divider { background: %s; min-width: 1px; min-height: 1px; }\n"
		".citadel label.app-name { font-size: 13pt; font-weight: 700; }\n"
		".citadel label.title-big, .citadel-dialog label.title-big { font-size: 19pt; font-weight: 700; }\n"
		".citadel label.heading, .citadel-dialog label.heading { font-weight: 700; }\n"
		".citadel label.chat-title { font-size: 11.5pt; font-weight: 700; }\n"
		".citadel label.hint, .citadel-dialog label.hint { color: %s; }\n"
		".citadel label.faint, .citadel-dialog label.faint { color: %s; }\n"
		".citadel label.small, .citadel-dialog label.small { font-size: 8.5pt; }\n"
		".citadel label.warning, .citadel-dialog label.warning, .citadel-dialog image.warning { color: %s; }\n"
		".citadel label.mono, .citadel-dialog label.mono { font-family: monospace; }\n"
		".citadel .search-box { background: %s; border-radius: 8px; padding: 2px 8px; }\n"
		".citadel .search-box entry, .citadel .search-box text { background: none; border: none; box-shadow: none; outline: none; }\n"
		".citadel list.convs { background: none; }\n"
		".citadel list.convs > row { border-radius: 8px; padding: 6px 10px; margin-bottom: 2px; background: none; }\n"
		".citadel list.convs > row:hover { background: %s; }\n"
		".citadel list.convs > row.current, .citadel list.convs > row.current:hover { background: %s; }\n"
		".citadel list.convs > row.section { background: none; padding-top: 12px; }\n"
		".citadel .composer { background: %s; border: 1px solid %s; border-radius: 16px; padding: 8px 10px 8px 14px; }\n"
		".citadel textview.plain, .citadel textview.plain text { background: transparent; color: %s; }\n"
		".citadel textview.composer-text text { caret-color: %s; }\n"
		"button.reason { border-radius: 13px; padding: 3px 12px 3px 10px; background: %s; color: %s; border: none; box-shadow: none; }\n"
		"button.reason.on { background: %s; color: %s; }\n"
		"button.reason:disabled { opacity: 0.45; }\n"
		"button.send { border-radius: 999px; min-width: 30px; min-height: 30px; padding: 0; border: none; box-shadow: none;"
		" background: %s; color: %s; }\n"
		"button.send.ready { background: %s; color: %s; }\n"
		"button.send.busy { background: %s; color: %s; }\n"
		".status-dot { min-width: 7px; min-height: 7px; border-radius: 999px; background: %s; }\n"
		".status-dot.ok { background: %s; }\n"
		".status-dot.busy { background: #e6b800; }\n"
		".status-dot.off { background: %s; }\n"
		".citadel .bubble { background: %s; border-radius: 16px; padding: 8px 14px; }\n"
		".citadel .chip { background: %s; border-radius: 12px; padding: 3px 12px 3px 10px; }\n"
		".citadel .chip image { color: %s; }\n"
		".citadel .chip label { font-size: 9pt; font-weight: 700; }\n"
		".citadel .code-block { background: %s; border: 1px solid %s; border-radius: 8px; }\n"
		".citadel .code-block textview, .citadel .code-block textview text { background: transparent; color: %s; font-family: monospace; }\n"
		".citadel .md-table { border: 1px solid %s; }\n"
		".citadel .md-table .head { background: %s; }\n"
		".citadel .md-table .cell { padding: 4px 8px; border-bottom: 1px solid %s; }\n"
		".citadel .md-rule { background: %s; min-height: 1px; }\n"
		".citadel .think-body { border-left: 2px solid %s; padding-left: 12px; }\n"
		".citadel .toast { background: %s; border-radius: 14px; padding: 6px 14px; }\n"
		".citadel .welcome-hints { background: %s; border-radius: 14px; padding: 14px 18px; }\n"
		".citadel .welcome-hints image { color: %s; }\n"
		"button.flat-icon, button.small-flat { background: none; border: none; box-shadow: none; padding: 4px 8px; border-radius: 6px; }\n"
		"button.flat-icon:hover, button.small-flat:hover { background: %s; }\n"
		"button.small-flat label, button.small-flat image { color: %s; font-size: 9pt; }\n"
		"button:focus-visible { outline: 2px solid %s; outline-offset: 1px; }\n"
		"button.accent-button { background: %s; color: %s; border: none; box-shadow: none; border-radius: 6px; padding: 5px 16px; font-weight: 700; }\n"
		"button.choice { background: %s; color: %s; border: none; box-shadow: none; border-radius: 6px; padding: 5px 14px; }\n"
		"button.choice.on { background: %s; color: %s; }\n"
		"button.swatch { background: none; border: 2px solid transparent; box-shadow: none; border-radius: 8px; padding: 4px; }\n"
		"button.swatch.current { background: %s; border-color: %s; }\n"
		".citadel-dialog .frame-list { border: 1px solid %s; border-radius: 6px; }\n"
		".citadel-dialog textview.edit, .citadel-dialog textview.edit text { font-family: monospace; }\n"
		".citadel a, .citadel-dialog a, .citadel link, .citadel-dialog link, .citadel-dialog button.link label { color: %s; }\n",
		P(C_PAGE), P(C_TEXT),
		P(C_SIDEBAR),
		P(C_BORDER),
		P(C_HINT),
		P(C_FAINT),
		P(C_WARN),
		P(C_CARD),
		P(C_CARD),
		P(C_SOFT),
		P(C_CARD), P(C_BORDER),
		P(C_TEXT),
		P(C_ACCENT),
		cHover, P(C_HINT),
		P(C_ACCENT), onAccent(),
		cHover, P(C_HINT),
		P(C_ACCENT), onAccent(),
		P(C_TEXT), P(C_PAGE),
		P(C_FAINT),
		P(C_ACCENT),
		P(C_WARN),
		P(C_SOFT),
		P(C_CARD),
		P(C_ACCENT),
		P(C_CODE), P(C_BORDER),
		P(C_TEXT),
		P(C_BORDER),
		P(C_CARD),
		P(C_BORDER),
		P(C_BORDER),
		P(C_FAINT),
		cHover,
		P(C_SIDEBAR),
		P(C_ACCENT),
		hover,
		P(C_HINT),
		P(C_ACCENT),
		P(C_ACCENT), onAccent(),
		P(C_CARD), P(C_TEXT),
		P(C_ACCENT), onAccent(),
		P(C_SOFT), P(C_ACCENT),
		P(C_BORDER),
		P(C_ACCENT));
#undef P
	if (!gCss)
	{
		gCss = gtk_css_provider_new();
		gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(gCss),
		                                           GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	}
	gtk_css_provider_load_from_string(gCss, css->str);
	g_string_free(css, TRUE);
}

void refreshTheme(void)
{
	gDark = gSet.theme == THEME_DARK || (gSet.theme == THEME_SYSTEM && gSystemDark);
	/* menus, popovers, text boxes and file dialogs follow the same choice */
	g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", gDark, NULL);
	palette();
	buildCss();
}

/* ------------------------------------------------------------------ the icon, in the accent */

/* The citadel on a rounded tile of the accent's deeper tone; the three dots in the pennant take
 * the same colour. */
GdkTexture* iconTexture(int accent, int size)
{
	char tile[8], *svg, *at;
	GdkPixbufLoader* ld;
	GdkTexture* tex = NULL;

	hex(tile, ACCENTS[accent].deep);
	svg = g_strdup(ICON_SVG);
	for (at = strstr(svg, "#2A9D57"); at; at = strstr(at + 7, "#2A9D57")) memcpy(at, tile, 7);

	ld = gdk_pixbuf_loader_new_with_type("svg", NULL);
	if (ld)
	{
		GBytes* bytes;

		gdk_pixbuf_loader_set_size(ld, size, size);
		bytes = g_bytes_new_take(svg, strlen(svg));
		svg = NULL;
		if (gdk_pixbuf_loader_write_bytes(ld, bytes, NULL) && gdk_pixbuf_loader_close(ld, NULL))
		{
			GdkPixbuf* pb = gdk_pixbuf_loader_get_pixbuf(ld);
			if (pb) tex = gdk_texture_new_for_pixbuf(pb);
		}
		else gdk_pixbuf_loader_close(ld, NULL);
		g_bytes_unref(bytes);
		g_object_unref(ld);
	}
	g_free(svg);
	return tex;
}
