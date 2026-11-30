/**
  settings.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The preferences: settings.ini in Citadel's configuration folder (~/.config/citadel), one
  [settings] group. Language, model, Reason, memory folder, where Ollama runs, window size,
  appearance and colour, "Open after exporting" and the date of the last look for a new
  version. Deleting the file while Citadel is closed resets everything.
**/

#include "citadel.h"

#define GROUP "settings"

Settings gSet;
int gNoSave;

static char* iniFile(void)
{
	return g_build_filename(gConfigDir, "settings.ini", NULL);
}

static int keyInt(GKeyFile* k, const char* key, int def, int lo, int hi)
{
	GError* e = NULL;
	int v = g_key_file_get_integer(k, GROUP, key, &e);
	if (e) { g_error_free(e); return def; }
	return v < lo ? lo : v > hi ? hi : v;
}

/* A text setting; an empty one is the same as none. */
static char* keyText(GKeyFile* k, const char* key)
{
	char* s = g_key_file_get_string(k, GROUP, key, NULL);
	if (s && !*g_strstrip(s)) g_clear_pointer(&s, g_free);
	return s;
}

/* The desktop's language when it is Spanish or Japanese, English otherwise. */
static int systemLanguage(void)
{
	const char* const* names = g_get_language_names();
	for (int i = 0; names[i]; i++)
	{
		if (!strncmp(names[i], "ja", 2)) return LANG_JA;
		if (!strncmp(names[i], "es", 2)) return LANG_ES;
		if (!strncmp(names[i], "en", 2)) return LANG_EN;
	}
	return LANG_EN;
}

void loadSettings(void)
{
	GKeyFile* k = g_key_file_new();
	char* f = iniFile();
	char* s;
	GError* e = NULL;

	g_key_file_load_from_file(k, f, G_KEY_FILE_NONE, NULL);
	gSet.lang = keyInt(k, "Language", systemLanguage(), 0, LANG_COUNT - 1);
	g_free(gSet.model);        gSet.model = keyText(k, "Model");
	gSet.reason = keyInt(k, "Reason", 0, 0, 1);
	g_free(gSet.memoryFolder); gSet.memoryFolder = keyText(k, "MemoryFolder");
	gSet.useSsh = keyInt(k, "UseSsh", 0, 0, 1);
	g_free(gSet.sshHost);      gSet.sshHost = keyText(k, "SshHost");
	gSet.width = keyInt(k, "Width", 0, 0, 20000);
	gSet.height = keyInt(k, "Height", 0, 0, 20000);
	gSet.maximized = keyInt(k, "Maximized", 0, 0, 1);
	/* dark is the default look, as in the Windows and Mac versions */
	gSet.theme = keyInt(k, "Theme", THEME_DARK, THEME_SYSTEM, THEME_DARK);
	s = keyText(k, "Colour");
	gSet.accent = accentFromKey(s);
	g_free(s);
	gSet.openAfterExport = keyInt(k, "OpenAfterExport", 0, 0, 1);
	gSet.lastCheck = g_key_file_get_int64(k, GROUP, "LastCheck", &e);
	if (e) { g_error_free(e); gSet.lastCheck = 0; }
	g_key_file_free(k);
	g_free(f);
}

/* g_key_file_save_to_file writes a temporary file and renames it over the old one, so a crash
 * never leaves half a settings file. A preference that cannot be saved never stops Citadel. */
void saveSettings(void)
{
	GKeyFile* k;
	char* f;

	if (gNoSave || g_mkdir_with_parents(gConfigDir, 0700) != 0) return;
	k = g_key_file_new();
	g_key_file_set_integer(k, GROUP, "Language", gSet.lang);
	if (gSet.model) g_key_file_set_string(k, GROUP, "Model", gSet.model);
	g_key_file_set_integer(k, GROUP, "Reason", gSet.reason);
	if (gSet.memoryFolder) g_key_file_set_string(k, GROUP, "MemoryFolder", gSet.memoryFolder);
	g_key_file_set_integer(k, GROUP, "UseSsh", gSet.useSsh);
	if (gSet.sshHost) g_key_file_set_string(k, GROUP, "SshHost", gSet.sshHost);
	g_key_file_set_integer(k, GROUP, "Width", gSet.width);
	g_key_file_set_integer(k, GROUP, "Height", gSet.height);
	g_key_file_set_integer(k, GROUP, "Maximized", gSet.maximized);
	g_key_file_set_integer(k, GROUP, "Theme", gSet.theme);
	g_key_file_set_string(k, GROUP, "Colour", ACCENTS[gSet.accent].key);
	g_key_file_set_integer(k, GROUP, "OpenAfterExport", gSet.openAfterExport);
	g_key_file_set_int64(k, GROUP, "LastCheck", gSet.lastCheck);
	f = iniFile();
	if (!g_key_file_save_to_file(k, f, NULL)) logLine("Could not write %s", f);
	g_free(f);
	g_key_file_free(k);
}
