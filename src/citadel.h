/**
  citadel.h
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  What the modules share: the settings, the conversations and their messages, the chat state,
  the functions one module calls in another, and the hooks through which the chat tells the
  window what changed. Each module says at its top what it does.
**/

#ifndef CITADEL_H
#define CITADEL_H

#include <gtk/gtk.h>
#include <json-glib/json-glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui_strings.h"
#include "version.h"

#define APP_ID          "io.github.gabriel_castiglia.Citadel"
#define APP_NAME        "Citadel"
#define APP_AUTHOR      "Gabriel Castiglia"
#define CITADEL_REPO    "Gabriel-Castiglia/citadel-linux"
#define WINDOWS_REPO    "github.com/Gabriel-Castiglia/citadel-windows"
#define MAC_REPO        "github.com/Gabriel-Castiglia/citadel"

#define DEFAULT_MODEL   "qwen3-8b-32k:latest"   /* Qwen3 8B with a 32,768-token context (README) */
#define OLLAMA_PORT     11434
#define ACCENT_COUNT    12
#define MAX_ATTACHMENT  (2 * 1024 * 1024)       /* already more text than a local model takes in at once */
#define MAX_HITS        200                     /* search results in the messages */

enum { THEME_SYSTEM = 0, THEME_LIGHT = 1, THEME_DARK = 2 };

/* ------------------------------------------------------------------ citadel.c: texts, folders, log */

extern int gLang;
const char* T(int id);
/* The text with "{0}", "{1}"... filled in from a NULL-terminated list; the caller frees it. */
char* trv(int id, const char* const* args);
#define TR(id, ...) trv((id), (const char* const[]){ __VA_ARGS__, NULL })
const char* itos(long v);               /* a number as text, in one of a few rotating buffers */
const char* dtos(double v);             /* "12.3", always with a point, in the same buffers */
int  placeholdersMatch(const char* a, const char* b);

/* Settings and rules (~/.config/citadel), conversations and the default memory folder
 * (~/.local/share/citadel) and the log (~/.local/state/citadel). --data moves all three. */
extern char* gConfigDir;
extern char* gDataDir;
extern char* gStateDir;
void  setDataRoot(const char* dir);
char* conversationsDir(void);
char* rulesFile(void);
char* defaultMemoryFolder(void);
char* shortPath(const char* path);      /* "~/..." and, in screenshots, the default folders */
gboolean writeText(const char* path, const char* text, GError** error);
void  logLine(const char* fmt, ...) G_GNUC_PRINTF(1, 2);

/* ------------------------------------------------------------------ settings.c */

typedef struct {
	int lang;
	char* model;
	int reason;
	char* memoryFolder;                 /* NULL: the default one */
	int useSsh;
	char* sshHost;
	int width, height, maximized;
	int theme, accent;
	int openAfterExport;
	gint64 lastCheck;                   /* the last look for a new version (seconds since 1970) */
} Settings;

extern Settings gSet;
extern int gNoSave;                     /* screenshots and the self-test leave the settings alone */
void loadSettings(void);
void saveSettings(void);

/* ------------------------------------------------------------------ text.c */

char* foldText(const char* s);          /* lowercase, without accents */
GPtrArray* words(const char* s);        /* folded words of letters and digits (char*) */
char* cutChars(const char* s, long n);  /* the first n characters, never half of one */
char* oneLine(const char* s);           /* every run of white space as one space, trimmed */
char* decodeText(const guint8* data, gsize len);
gboolean isTextFile(const char* name);

/* ------------------------------------------------------------------ conversation.c */

typedef enum { ROLE_USER, ROLE_ASSISTANT, ROLE_MEMORY, ROLE_NOTICE } Role;

typedef struct { char* name; char* text; } Attachment;
typedef struct { char* model; int tokens; double tps; double seconds; } Stats;

typedef struct {
	char* id;
	Role role;
	GString* content;
	GString* thinking;
	GPtrArray* attachments;             /* of Attachment* */
	char* memoryFile;
	Stats* stats;
	gboolean reasoned, stopped;
	gint64 date;                        /* microseconds since 1970, UTC */
} Message;

typedef struct {
	char* id;
	char* title;
	gint64 created, updated;
	GPtrArray* messages;                /* of Message* */
} Conversation;

Attachment* attachmentNew(const char* name, const char* text);
void attachmentFree(gpointer a);
Message* messageNew(Role role, const char* content);
void messageFree(gpointer m);
Conversation* conversationNew(void);
void conversationFree(gpointer c);
const char* conversationTitle(Conversation* c);   /* "New conversation" when it has none */
char* titleFrom(const char* text);
char* conversationJson(Conversation* c);
Conversation* conversationParse(const char* json, GError** error);
GPtrArray* conversationsLoad(void);     /* newest first */
void conversationSave(Conversation* c);
void conversationDelete(Conversation* c);
char* newId(void);

/* ------------------------------------------------------------------ search.c */

typedef struct {
	Conversation* conv;
	Message* msg;
	char* before;                       /* the fragment shown: before + match + after, one line */
	char* match;
	char* after;
} Hit;

#define SEARCH_MIN 2                    /* shorter queries would match almost everything */
char* foldQuery(const char* q);
GPtrArray* searchMessages(GPtrArray* convs, const char* query, int perConversation, int max);   /* of Hit* */
gboolean titleMatches(Conversation* c, const char* foldedQuery);

/* ------------------------------------------------------------------ export.c */

char* exportMarkdown(Conversation* c, int lang, GTimeZone* zone, const char* version);
char* exportFileName(Conversation* c);
char* closeFences(const char* text);

/* ------------------------------------------------------------------ memory.c */

typedef struct { char* file; char* topic; } MemoryEntry;
typedef struct { char* file; char* indexLine; char* content; } MemoryDraft;

extern char* gMemoryOverride;           /* --memory-folder, for the checks against Ollama */
char* memoryFolder(void);
char* memoryIndexText(void);
gboolean parseIndexLine(const char* line, char** file, char** topic);
GPtrArray* memoryEntries(gboolean withUnlisted);   /* of MemoryEntry*; with the .md files the index misses */
void memoryEntryFree(gpointer e);
MemoryEntry* memoryBestMatch(const char* topic);
char* memoryRead(const char* file);
gboolean memoryExists(const char* file);
char* sanitizeFileName(const char* raw);
char* normalizeMemory(const char* raw, const char* title, const char* model);
gboolean memorySave(MemoryDraft* d, GError** error);
gboolean memoryDelete(const char* file, GError** error);
char* memoryDraftPrompt(const char* model);
MemoryDraft* memoryDraftParse(const char* answer, const char* model);
void memoryDraftFree(MemoryDraft* d);

/* ------------------------------------------------------------------ connection.c: where Ollama runs */

typedef void (*BaseFn)(const char* base, const char* error, gpointer data);
const char* remoteHost(void);           /* the SSH destination in use, NULL for this computer */
void connBase(BaseFn done, gpointer data);
void connStop(void);
const char* connError(void);

/* ------------------------------------------------------------------ ollama.c */

typedef struct {
	char* error;
	gboolean unreachable, cancelled;
	JsonNode* root;                     /* a whole answer */
	int evalCount;                      /* a streamed answer */
	gint64 evalDuration;
} Reply;

typedef void (*ReplyFn)(Reply* r, gpointer data);
typedef void (*ChunkFn)(const char* content, const char* thinking, gpointer data);

void ollamaGet(const char* path, ReplyFn done, gpointer data);
void ollamaPost(const char* path, JsonNode* body, GCancellable* c, ReplyFn done, gpointer data);
void ollamaStream(JsonNode* body, GCancellable* c, ChunkFn chunk, ReplyFn done, gpointer data);
JsonNode* chatBody(const char* model, JsonArray* messages, gboolean think, gboolean stream, int numPredict, gboolean json);
GPtrArray* modelNames(JsonNode* root, gboolean sorted);
gboolean hasCapability(JsonNode* root, const char* what);
char* notReachable(void);

/* ------------------------------------------------------------------ chat.c */

typedef struct {
	gboolean inside;
	GString* pending;
} ThinkTags;

void thinkInit(ThinkTags* t);
void thinkFeed(ThinkTags* t, const char* piece, GString* thinking, GString* content);
void thinkFlush(ThinkTags* t, GString* thinking, GString* content);

typedef struct {
	GPtrArray* convs;                   /* of Conversation*, newest first */
	Conversation* current;
	char* composer;
	GPtrArray* attachments;             /* of Attachment*, for the next message */
	GPtrArray* models;                  /* of char* */
	int reachable;                      /* -1 not known yet */
	GPtrArray* loaded;
	GHashTable* reasoning;              /* model -> GINT_TO_POINTER(1 or 2): 2 can reason */
	gboolean generating, drafting, firstToken, receivingThinking;
	double elapsed;
	Stats last;
	gboolean persist;                   /* FALSE in the self-test and screenshots */
} Chat;

extern Chat gChat;
/* the window's hooks; NULL in the self-test */
extern void (*uiChanged)(void);
extern void (*uiStatusChanged)(void);
extern void (*uiMessageChanged)(Message* m);
extern void (*uiDraftReady)(MemoryDraft* d);
extern void (*uiToast)(const char* text);

void chatStart(gboolean loadSaved);
void chatRefreshStatus(void);
void chatFixState(char** models, const char* loaded);
const char* chatModel(void);
void chatSetModel(const char* name);
void chatSetReason(gboolean on);
gboolean chatCanReason(void);
gboolean chatModelLoaded(void);
gboolean chatCanSend(void);
void chatNew(void);
void chatSelect(Conversation* c);
void chatRename(Conversation* c, const char* title);
void chatDelete(Conversation* c);
void chatAttach(const char* path);
void chatSend(void);
void chatStop(void);
char* chatSystemPrompt(Conversation* c);
JsonArray* chatWire(Conversation* c);
char* chatTranscript(Conversation* c);
void chatLoadMemory(const char* topic);
void chatDraftMemory(void);
gboolean chatConfirmMemory(MemoryDraft* d, char** error);
Conversation* chatFind(const char* id);
char* rulesText(void);
const char* defaultRules(void);
gboolean saveRules(const char* text, GError** error);

/* ------------------------------------------------------------------ theme.c */

typedef struct { const char* key; int name; unsigned deep, bright; } Accent;
extern const Accent ACCENTS[ACCENT_COUNT];
extern int gDark;

enum { C_PAGE, C_SIDEBAR, C_CARD, C_CODE, C_BORDER, C_TEXT, C_HINT, C_FAINT, C_WARN, C_ACCENT, C_SOFT, C_COUNT };
void themeInit(void);                   /* follows the system's light or dark choice */
void refreshTheme(void);                /* palette, CSS and icon for gSet.theme and gSet.accent */
extern void (*themeChanged)(void);      /* the windows: rebuilt when the look changes */
const char* themeColor(int which);      /* "#rrggbb" */
GdkTexture* iconTexture(int accent, int size);
int  accentFromKey(const char* key);

/* ------------------------------------------------------------------ markdown.c */

GtkWidget* markdownView(const char* text);
GtkWidget* copyButton(const char* text);
void copyText(GtkWidget* from, const char* text);

/* ------------------------------------------------------------------ net.c */

typedef void (*Progress)(int percent, gpointer data);
typedef struct { char* tag; char* page; GHashTable* assets; } Release;

void     netSetAgent(void);
GBytes*  netGet(const char* url, GError** error);
gboolean netDownload(const char* url, const char* path, Progress p, gpointer data, GError** error);
Release* releaseLatest(const char* repo, GError** error);
Release* releaseParse(const char* json, GError** error);
const char* releaseAsset(Release* r, const char* name);
void     releaseFree(Release* r);
int      versionCmp(const char* a, const char* b);
gboolean versionNewer(const char* tag, const char* mine);
gboolean versionValid(const char* s);

/* ------------------------------------------------------------------ signature.c (also in install-update) */

extern const char* const RELEASE_KEYS[2];
gboolean signatureValid(const guint8* data, gsize len, const char* sigBase64, const char* keyBase64);
gboolean releaseSigned(const guint8* data, gsize len, const char* sigBase64);
gboolean fileSigned(const char* path, const char* sigBase64);
/* The package at "deb" read once, without following a symbolic link, into a new 0700 folder made
 * in "parent", and the author's signature checked on that copy: the copy's path, or NULL (and
 * nothing left behind). dropPackage deletes the copy and its folder. */
char* takePackage(const char* deb, const char* sigBase64, const char* parent);
void  dropPackage(const char* copy);
/* Whether the package at "deb" says it is Citadel of exactly "version" (dpkg-deb). */
gboolean isCitadel(const char* deb, const char* version);
#define PACKAGE_REFUSED 3              /* install-update's exit status for a package it would not install */

/* ------------------------------------------------------------------ update.c */

char* debAssetName(const char* version);
char** installCommand(const char* deb, const char* version, const char* sig);   /* pkexec install-update … */
void updateInit(void);                 /* the result of an update, then the daily check */
void updateCheck(gboolean interactive);
gboolean updateRelaunch(void);          /* main(): start the new Citadel after the update */
void saveDraft(void);                   /* what is being typed, kept across the restart */
void restoreDraft(void);
extern const char* gUpdateNote;         /* the status line shows it while an update runs */

/* ------------------------------------------------------------------ window.c, settingswin.c, dialogs.c */

extern GtkApplication* gApp;
extern GtkWindow* gWin;
void buildWindow(void);
void showToast(const char* text);
void refreshStatusLine(void);
void showSearch(const char* text);
void showMessage(const char* text);
void ask(const char* title, const char* text, const char* const* buttons, int def,
         void (*answer)(int choice, gpointer data), gpointer data);
void openUri(const char* uri);
void openPath(const char* path);
void showInFolder(const char* file);
void showSettings(int tab);             /* -1: the tab shown last */
void refreshSettingsWindow(void);       /* built again for a new language or look */
void showAbout(void);
void showMemoryPreview(MemoryDraft* d);
gboolean previewOpen(void);
GtkWidget* accentImage(int size);
void showNewVersion(const char* version, gboolean installable, void (*answer)(int choice, gpointer data), gpointer data);
void prompt(const char* title, const char* label, const char* initial, const char* ok,
            void (*answer)(const char* text, gpointer data), gpointer data);
GtkWidget* dialogWindow(const char* title, int width, gboolean resizable);
GtkWidget* label(const char* text, const char* css);
GtkWidget* hbox(int spacing);
GtkWidget* vbox(int spacing);
GtkWidget* flatButton(const char* icon, const char* text, const char* tip, GCallback cb, gpointer data);
extern GtkWidget* gDialog;              /* the window open for a screenshot */

/* ------------------------------------------------------------------ selftest.c */

int selfTest(const char* logPath, gboolean ollama);

#endif
