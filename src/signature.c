/**
  signature.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 13, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The author's signature on Citadel's packages, shared by the program and by install-update, the
  helper that pkexec runs as root to install an update (install_update.c). Only GLib and GnuTLS:
  the helper links this file and nothing of the window.

  The package Citadel downloaded sits in the user's folder, where any program of the same user
  can change it while the administrator password is asked for. So what runs as root never
  installs that file: takePackage reads it once, without following a symbolic link, into a new
  folder that only root can write, and checks the signature on that copy, which is the one
  apt-get receives once isCitadel finds it is Citadel of the version offered.
**/

#include "citadel.h"

#include <fcntl.h>
#include <gnutls/abstract.h>
#include <gnutls/crypto.h>
#include <gnutls/gnutls.h>
#include <glib/gstdio.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAX_PACKAGE  (512 * 1024 * 1024)   /* far above Citadel's package; stops a huge file filling the disk */

/* X||Y of the author's P-256 public keys, in base64: the author's PC and the author's Mac, the
 * same keys as in the Windows and Mac versions */
const char* const RELEASE_KEYS[2] = {
#ifdef TEST_KEY
	/* only in build/test/install-update (make test-helper), which is never installed: a key made
	 * for trying the helper as root with packages the author did not sign */
	TEST_KEY, TEST_KEY,
#else
	"A6RpVoY34Wts4tIWkpmbD8BsdZrjb8GXnlS79HO90GfcAPr+dCWy96twq4qxdU8uWPDcJmgyp1UJIc2hLUbEiw==",
	"NE/n9pyImBDUa2NzbD1Yj1H8sVFtEyS4ohI5rWthYucqnl/jJLAin9GpIB6+HC0LCNDGPLx4CF8Crp77+6123g==",
#endif
};

/* An unsigned big-endian number as ASN.1 wants it: a leading zero when the top bit is set. */
static gnutls_datum_t positive(const guint8* p, unsigned n, guint8* buf)
{
	gnutls_datum_t d;
	unsigned off = p[0] & 0x80 ? 1 : 0;
	buf[0] = 0;
	memcpy(buf + off, p, n);
	d.data = buf;
	d.size = n + off;
	return d;
}

/* ECDSA P-256 with SHA-256; the signature is base64 of r||s (64 bytes), the key base64 of X||Y. */
gboolean signatureValid(const guint8* data, gsize len, const char* sigBase64, const char* keyBase64)
{
	gsize sl = 0, kl = 0;
	guint8 *sig = NULL, *key = NULL;
	guint8 bx[33], by[33], br[33], bs[33];
	gnutls_pubkey_t pk = NULL;
	gnutls_datum_t x, y, r, s, der = { NULL, 0 }, msg;
	gboolean ok = FALSE;
	char* clean;

	if (!data || !sigBase64 || !keyBase64) return FALSE;
	clean = g_strstrip(g_strdup(sigBase64));
	if (*clean) sig = g_base64_decode(clean, &sl);
	g_free(clean);
	key = g_base64_decode(keyBase64, &kl);
	if (sl != 64 || kl != 64) goto out;
	x = positive(key, 32, bx); y = positive(key + 32, 32, by);
	r = positive(sig, 32, br); s = positive(sig + 32, 32, bs);
	if (gnutls_pubkey_init(&pk) < 0) goto out;
	if (gnutls_pubkey_import_ecc_raw(pk, GNUTLS_ECC_CURVE_SECP256R1, &x, &y) < 0) goto out;
	if (gnutls_encode_rs_value(&der, &r, &s) < 0) goto out;
	msg.data = (unsigned char*)data;
	msg.size = len;
	ok = gnutls_pubkey_verify_data2(pk, GNUTLS_SIGN_ECDSA_SHA256, 0, &msg, &der) >= 0;
out:
	if (der.data) gnutls_free(der.data);
	if (pk) gnutls_pubkey_deinit(pk);
	g_free(sig);
	g_free(key);
	return ok;
}

gboolean releaseSigned(const guint8* data, gsize len, const char* sigBase64)
{
	for (unsigned i = 0; i < G_N_ELEMENTS(RELEASE_KEYS); i++)
		if (signatureValid(data, len, sigBase64, RELEASE_KEYS[i])) return TRUE;
	return FALSE;
}

gboolean fileSigned(const char* path, const char* sigBase64)
{
	char* data = NULL;
	gsize len = 0;
	gboolean ok = g_file_get_contents(path, &data, &len, NULL) && releaseSigned((guint8*)data, len, sigBase64);
	g_free(data);
	return ok;
}

/* A regular file's bytes, read once; NULL for a symbolic link (O_NOFOLLOW), a device or a pipe
 * (O_NONBLOCK keeps a pipe from blocking the open), or a file larger than MAX_PACKAGE. */
static GByteArray* readRegular(const char* path)
{
	int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
	struct stat st;
	GByteArray* buf = NULL;
	guint8 chunk[65536];
	ssize_t n;

	if (fd < 0) return NULL;
	if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size <= MAX_PACKAGE)
	{
		buf = g_byte_array_sized_new((guint)st.st_size);
		while ((n = read(fd, chunk, sizeof chunk)) > 0 && buf->len + (gsize)n <= MAX_PACKAGE)
			g_byte_array_append(buf, chunk, (guint)n);
		if (n != 0) { g_byte_array_unref(buf); buf = NULL; }   /* a read error, or it grew too large */
	}
	close(fd);
	return buf;
}

static gboolean writeNew(const char* path, const GByteArray* bytes)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
	gsize done = 0;
	ssize_t n = 0;

	if (fd < 0) return FALSE;
	while (done < bytes->len && (n = write(fd, bytes->data + done, bytes->len - done)) > 0) done += (gsize)n;
	return close(fd) == 0 && done == bytes->len;
}

char* takePackage(const char* deb, const char* sigBase64, const char* parent)
{
	char* dir = g_build_filename(parent, "citadel-update-XXXXXX", NULL);
	char* copy = NULL;
	GByteArray* bytes = readRegular(deb);

	/* g_mkdtemp makes the folder 0700: nobody but its owner can add, replace or change a file in it */
	if (bytes && g_mkdtemp(dir))
	{
		copy = g_build_filename(dir, "citadel.deb", NULL);
		if (!writeNew(copy, bytes) || !fileSigned(copy, sigBase64)) { dropPackage(copy); g_clear_pointer(&copy, g_free); }
	}
	if (bytes) g_byte_array_unref(bytes);
	g_free(dir);
	return copy;
}

void dropPackage(const char* copy)
{
	char* dir = g_path_get_dirname(copy);
	g_unlink(copy);
	g_rmdir(dir);
	g_free(dir);
}

/* The package's own fields, not its file name: a signed package of another version (an older one
 * put on a newer release's page) or of another program is refused too. */
gboolean isCitadel(const char* deb, const char* version)
{
	const char* argv[] = { "/usr/bin/dpkg-deb", "--field", deb, "Package", "Version", NULL };
	char* want = g_strdup_printf("Package: citadel\nVersion: %s", version);
	char* out = NULL;
	int status;
	gboolean ok = g_spawn_sync(NULL, (char**)argv, NULL, G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, &out, NULL, &status, NULL)
	              && g_spawn_check_wait_status(status, NULL) && !strcmp(g_strstrip(out), want);
	g_free(want);
	g_free(out);
	return ok;
}
