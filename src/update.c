/**
  update.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Updates that install themselves: "Check for updates" in the About window, and once a day by
  itself a few seconds after the start. When GitHub has a newer release, one question (Update
  now / What's new / Later), and then everything happens alone: the package is downloaded with
  its signature (citadel_<version>_<arch>.deb.sig, made with one of the author's two keys, each
  kept on one of the author's computers); a package without a valid one is deleted and never
  installed. An answer being written is waited for or stopped, as the user chooses, so it is
  saved. Then pkexec (which asks for the administrator password) runs install-update as root: it
  copies the package into a folder only root can write, checks the signature again on that copy
  and that it is Citadel's package of the version offered (never an older one), and has apt-get
  install the copy (signature.c, install_update.c). Then Citadel keeps the text being typed, its
  attachments and the open conversation, closes and starts the new version, which brings them
  back. Anyone may still download, install and share the package; what the signature stops is an
  automatic update to a release someone else put on the page.
**/

#include "citadel.h"

#include <errno.h>
#include <glib/gstdio.h>
#include <sys/utsname.h>
#include <unistd.h>

#define DAY        (24 * 3600)
#define DRAFT_AGE  (6 * 3600)           /* a kept draft older than this is not brought back */

const char* gUpdateNote;
static char* gNote;
static gboolean gUpdating;              /* a check, a download or the wait for an answer */
static gboolean gRelaunch;

static void setNote(char* text)
{
	g_free(gNote);
	gUpdateNote = gNote = text;
	refreshStatusLine();
}

/* ------------------------------------------------------------------ the package */

/* The package of a version for this computer, as tools/make_deb.sh names it. */
char* debAssetName(const char* version)
{
	struct utsname u;
	const char* arch = uname(&u) == 0 && (!strcmp(u.machine, "aarch64") || !strcmp(u.machine, "arm64")) ? "arm64" : "amd64";
	return g_strdup_printf("citadel_%s_%s.deb", version, arch);
}

/* install-update, beside the program: <prefix>/libexec/citadel for <prefix>/bin/citadel (also
 * build/libexec/citadel for build/bin/citadel). */
static char* helperPath(void)
{
	char* exe = g_file_read_link("/proc/self/exe", NULL);
	char* bin = exe ? g_path_get_dirname(exe) : g_strdup("/usr/bin");
	char* prefix = g_path_get_dirname(bin);
	char* path = g_build_filename(prefix, "libexec", "citadel", "install-update", NULL);
	g_free(exe); g_free(bin); g_free(prefix);
	return path;
}

/* The version offered goes along: the helper installs the package only if its own Version field
 * says exactly that, so an older package, signed as well, is not installed in its place. The
 * signature travels as an argument, not as a file the user could change. */
char** installCommand(const char* deb, const char* version, const char* sig)
{
	char** argv = g_new0(char*, 6);
	argv[0] = g_strdup("pkexec");
	argv[1] = helperPath();
	argv[2] = g_strdup(deb);
	argv[3] = g_strdup(version);
	argv[4] = g_strdup(sig);
	return argv;
}

/* ------------------------------------------------------------------ the draft kept across the restart */

static char* draftFile(void)
{
	return g_build_filename(gStateDir, "update-draft.json", NULL);
}

/* The text being typed, its attachments and the open conversation, for the Citadel that opens
 * after the update. */
void saveDraft(void)
{
	JsonObject* o = json_object_new();
	JsonArray* a = json_array_new();
	JsonNode* n = json_node_new(JSON_NODE_OBJECT);
	char* f = draftFile();
	char* text;

	if (gChat.current && gChat.current->messages->len) json_object_set_string_member(o, "conversation", gChat.current->id);
	json_object_set_string_member(o, "composer", gChat.composer);
	for (guint i = 0; i < gChat.attachments->len; i++)
	{
		Attachment* x = gChat.attachments->pdata[i];
		JsonObject* ao = json_object_new();
		json_object_set_string_member(ao, "name", x->name);
		json_object_set_string_member(ao, "text", x->text);
		json_array_add_object_element(a, ao);
	}
	json_object_set_array_member(o, "attachments", a);
	json_node_take_object(n, o);
	text = json_to_string(n, FALSE);
	if (!writeText(f, text, NULL)) logLine("Could not keep the draft for the update");
	g_free(text);
	json_node_unref(n);
	g_free(f);
}

/* After an update (or one that did not go ahead), what was being typed comes back. */
void restoreDraft(void)
{
	char* f = draftFile();
	char* text = NULL;
	GStatBuf st;
	JsonParser* p = json_parser_new();
	JsonNode* r;

	if (g_stat(f, &st) == 0 && g_get_real_time() / G_USEC_PER_SEC - st.st_mtime < DRAFT_AGE && g_file_get_contents(f, &text, NULL, NULL)
	    && json_parser_load_from_data(p, text, -1, NULL) && (r = json_parser_get_root(p)) && JSON_NODE_HOLDS_OBJECT(r))
	{
		JsonObject* o = json_node_get_object(r);
		Conversation* c = chatFind(json_object_get_string_member_with_default(o, "conversation", NULL));
		JsonNode* an = json_object_get_member(o, "attachments");
		JsonArray* a = an && JSON_NODE_HOLDS_ARRAY(an) ? json_node_get_array(an) : NULL;

		if (c) chatSelect(c);
		g_free(gChat.composer);
		gChat.composer = g_strdup(json_object_get_string_member_with_default(o, "composer", ""));
		for (guint i = 0; a && i < json_array_get_length(a); i++)
		{
			JsonNode* x = json_array_get_element(a, i);
			if (!JSON_NODE_HOLDS_OBJECT(x)) continue;
			g_ptr_array_add(gChat.attachments, attachmentNew(json_object_get_string_member_with_default(json_node_get_object(x), "name", ""),
			                                                 json_object_get_string_member_with_default(json_node_get_object(x), "text", "")));
		}
	}
	g_unlink(f);
	g_object_unref(p);
	g_free(text);
	g_free(f);
}

/* ------------------------------------------------------------------ installing */

static char* pendingFile(void)
{
	return g_build_filename(gConfigDir, "update-pending.txt", NULL);
}

typedef struct {
	char* version;
	char* debUrl;
	char* sigUrl;
	char* page;
	char* dir;                          /* a private folder for the package */
	char* deb;
	char* sig;
	char* error;
} Install;

static void installFree(Install* in)
{
	if (in->deb) g_unlink(in->deb);
	if (in->dir) g_rmdir(in->dir);
	g_free(in->version); g_free(in->debUrl); g_free(in->sigUrl); g_free(in->page);
	g_free(in->dir); g_free(in->deb); g_free(in->sig); g_free(in->error);
	g_free(in);
}

static void finish(const char* error)
{
	gUpdating = FALSE;
	setNote(NULL);
	if (error) showMessage(error);
}

/* Nothing was installed: no pending version, no kept draft. */
static void installFailed(Install* in, const char* message)
{
	char* pf = pendingFile();
	char* df = draftFile();
	g_unlink(pf);
	g_unlink(df);
	finish(message);
	installFree(in);
	g_free(pf);
	g_free(df);
}

static void aptDone(GObject* src, GAsyncResult* res, gpointer data)
{
	Install* in = data;
	GSubprocess* p = G_SUBPROCESS(src);

	gboolean ended = g_subprocess_wait_finish(p, res, NULL);
	char* msg;

	if (ended && g_subprocess_get_successful(p))
	{
		/* the new Citadel starts once this one has closed (main) */
		gRelaunch = TRUE;
		installFree(in);
		g_application_quit(G_APPLICATION(gApp));
		g_object_unref(p);
		return;
	}
	if (ended && g_subprocess_get_if_exited(p) && g_subprocess_get_exit_status(p) == PACKAGE_REFUSED)
	{
		char* why = TR(S_PACKAGE_REFUSED, in->version);
		msg = TR(S_NOT_UPDATED, why);
		g_free(why);
	}
	else msg = TR(S_NOT_INSTALLED, in->version, CITADEL_VERSION_STR);
	installFailed(in, msg);
	g_free(msg);
	g_object_unref(p);
}

static void runInstaller(Install* in)
{
	GError* err = NULL;
	GSubprocess* p;
	char* pf = pendingFile();
	char** argv;

	setNote(g_strdup(T(S_INSTALLING)));
	/* the version it is going to install, so the Citadel that opens next can say whether it worked */
	if (g_mkdir_with_parents(gConfigDir, 0700) == 0) g_file_set_contents(pf, in->version, -1, NULL);
	g_free(pf);
	saveDraft();
	/* in->deb can still be changed by any program of this user while the password is asked for:
	 * the helper copies it where only root can write and checks the signature again on the copy,
	 * which is the file apt-get installs */
	argv = installCommand(in->deb, in->version, in->sig);
	p = g_subprocess_newv((const char* const*)argv, G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, &err);
	g_strfreev(argv);
	if (!p)
	{
		char* msg = TR(S_NOT_UPDATED, err->message);
		g_error_free(err);
		installFailed(in, msg);
		g_free(msg);
		return;
	}
	g_subprocess_wait_async(p, NULL, aptDone, in);
}

/* The answer (or the memory draft and its preview) is finished first, so nothing is lost. */
static gboolean waitAnswer(gpointer data)
{
	if (gChat.generating || gChat.drafting || previewOpen()) return G_SOURCE_CONTINUE;
	if (!gtk_widget_get_visible(GTK_WIDGET(gWin))) { installFailed(data, NULL); return G_SOURCE_REMOVE; }
	runInstaller(data);
	return G_SOURCE_REMOVE;
}

static void onAnswerBusy(int choice, gpointer data)
{
	if (choice <= 0) { installFailed(data, NULL); return; }
	if (choice == 1) chatStop();
	else setNote(g_strdup(T(S_UPDATE_WAITS)));
	g_timeout_add(250, waitAnswer, data);
}

typedef struct { char* version; int pct; } Note;

static gboolean showProgress(gpointer data)
{
	Note* n = data;
	setNote(n->pct >= 0 ? TR(S_DOWNLOADING_PERCENT, n->version, itos(n->pct)) : TR(S_DOWNLOADING, n->version));
	g_free(n);
	return G_SOURCE_REMOVE;
}

static void progress(int pct, gpointer data)
{
	Note* n = g_new0(Note, 1);
	n->version = data;                  /* lives as long as the Install */
	n->pct = pct;
	g_idle_add(showProgress, n);
}

static void downloadPackage(GTask* task, gpointer src, gpointer data, GCancellable* c)
{
	Install* in = data;
	GError* err = NULL;
	GBytes* sig;

	(void)src; (void)c;
	/* the signature first: without a valid one, nothing is installed */
	if (!(sig = netGet(in->sigUrl, &err))) { in->error = g_strdup(err->message); g_error_free(err); }
	else
	{
		in->sig = g_strndup(g_bytes_get_data(sig, NULL), g_bytes_get_size(sig));
		g_bytes_unref(sig);
		if (!netDownload(in->debUrl, in->deb, progress, in->version, &err)) { in->error = g_strdup(err->message); g_error_free(err); }
		else if (!fileSigned(in->deb, in->sig)) in->error = g_strdup(T(S_BAD_SIGNATURE));
	}
	g_task_return_boolean(task, TRUE);
}

static void packageReady(GObject* src, GAsyncResult* res, gpointer data)
{
	Install* in = data;

	(void)src; (void)res;
	if (in->error)
	{
		char* msg = TR(S_NOT_UPDATED, in->error);
		installFailed(in, msg);
		g_free(msg);
	}
	else if (gChat.generating || gChat.drafting)
	{
		const char* buttons[] = { T(S_CANCEL), T(S_STOP_AND_UPDATE), T(S_WAIT_FOR_IT), NULL };
		ask(T(S_ANSWER_BUSY_TITLE), T(S_ANSWER_BUSY_TEXT), buttons, 2, onAnswerBusy, in);
	}
	else g_timeout_add(250, waitAnswer, in);
}

static void onNewVersion(int choice, gpointer data)
{
	Install* in = data;
	GTask* t;

	if (choice == 1) openUri(in->page ? in->page : "https://" CITADEL_REPO_STR "/releases/latest");
	if (choice != 2 || !in->debUrl) { finish(NULL); installFree(in); return; }
	in->dir = g_dir_make_tmp("citadel-update-XXXXXX", NULL);
	if (!in->dir)
	{
		char* msg = TR(S_NOT_UPDATED, g_strerror(errno));
		installFailed(in, msg);
		g_free(msg);
		return;
	}
	{
		char* name = debAssetName(in->version);
		in->deb = g_build_filename(in->dir, name, NULL);
		g_free(name);
	}
	setNote(TR(S_DOWNLOADING, in->version));
	t = g_task_new(NULL, NULL, packageReady, in);
	g_task_set_task_data(t, in, NULL);
	g_task_run_in_thread(t, downloadPackage);
	g_object_unref(t);
}

/* ------------------------------------------------------------------ checking */

typedef struct { gboolean interactive; Release* r; char* error; } Check;

static void askGitHub(GTask* task, gpointer src, gpointer data, GCancellable* c)
{
	Check* ch = data;
	GError* err = NULL;

	(void)src; (void)c;
	ch->r = releaseLatest(CITADEL_REPO, &err);
	if (!ch->r) { ch->error = g_strdup(err->message); g_error_free(err); }
	g_task_return_boolean(task, TRUE);
}

static void checked(GObject* src, GAsyncResult* res, gpointer data)
{
	Check* ch = data;
	Release* r = ch->r;

	(void)src; (void)res;
	if (!r || !versionNewer(r->tag, CITADEL_VERSION_STR) || (!ch->interactive && previewOpen()))
	{
		/* the daily check says nothing, and does not interrupt the review of a memory */
		char* m = !ch->interactive ? NULL : r ? TR(S_LATEST, CITADEL_VERSION_STR) : TR(S_GITHUB_UNREACHABLE, ch->error);
		finish(m);
		g_free(m);
	}
	else
	{
		Install* in = g_new0(Install, 1);
		const char* tag = r->tag[0] == 'v' || r->tag[0] == 'V' ? r->tag + 1 : r->tag;
		char* deb = debAssetName(tag);
		char* sig = g_strconcat(deb, ".sig", NULL);

		setNote(NULL);
		in->version = g_strdup(tag);
		if (releaseAsset(r, deb) && releaseAsset(r, sig))
		{
			in->debUrl = g_strdup(releaseAsset(r, deb));
			in->sigUrl = g_strdup(releaseAsset(r, sig));
		}
		in->page = g_strdup(r->page);
		g_free(deb);
		g_free(sig);
		showNewVersion(in->version, in->debUrl != NULL, onNewVersion, in);
	}
	releaseFree(r);
	g_free(ch->error);
	g_free(ch);
}

void updateCheck(gboolean interactive)
{
	gint64 now = g_get_real_time() / G_USEC_PER_SEC;
	Check* ch;
	GTask* t;

	if (gUpdating)
	{
		/* "Check for updates" pressed while a check, a download or the wait for an answer runs */
		if (interactive) showMessage(T(S_UPDATE_IN_PROGRESS));
		return;
	}
	if (!interactive && now - gSet.lastCheck < DAY && gSet.lastCheck <= now) return;
	gUpdating = TRUE;
	gSet.lastCheck = now;               /* even without network: one try a day */
	saveSettings();
	if (interactive) setNote(g_strdup(T(S_ASKING_GITHUB)));
	ch = g_new0(Check, 1);
	ch->interactive = interactive;
	t = g_task_new(NULL, NULL, checked, ch);
	g_task_set_task_data(t, ch, NULL);
	g_task_run_in_thread(t, askGitHub);
	g_object_unref(t);
}

/* The Citadel started after an update says whether the version it was going to install runs now. */
static void afterUpdate(void)
{
	char* pf = pendingFile();
	char* want = NULL;

	if (g_file_get_contents(pf, &want, NULL, NULL))
	{
		g_strstrip(want);
		g_unlink(pf);
		if (versionValid(want))
		{
			char* m;
			if (versionCmp(CITADEL_VERSION_STR, want) >= 0) { m = TR(S_UPDATED_TO, CITADEL_VERSION_STR); showToast(m); }
			else { m = TR(S_NOT_INSTALLED, want, CITADEL_VERSION_STR); showMessage(m); }
			g_free(m);
		}
		g_free(want);
	}
	g_free(pf);
}

gboolean updateRelaunch(void)
{
	char* me;

	if (!gRelaunch) return FALSE;
	me = g_find_program_in_path("citadel");
	if (me) execl(me, me, (char*)NULL);
	g_free(me);
	return TRUE;
}

static gboolean daily(gpointer data)
{
	(void)data;
	if (gtk_widget_get_visible(GTK_WIDGET(gWin))) updateCheck(FALSE);
	return G_SOURCE_REMOVE;
}

/* A little after the start: the result of an update that just ran, then the daily check. */
void updateInit(void)
{
	afterUpdate();
	g_timeout_add_seconds(8, daily, NULL);
}
