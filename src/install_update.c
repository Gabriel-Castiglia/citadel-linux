/**
  install_update.c
  Citadel for Linux: chat with local language models served by Ollama.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 13, 2026
  SPDX-License-Identifier: GPL-2.0-only

  install-update PACKAGE VERSION SIGNATURE: the small program Citadel runs through pkexec, as
  root, to install its own update (update.c). PACKAGE is the .deb Citadel downloaded into the
  user's folder, VERSION the version the update check offered, as the package's Version field
  writes it, and SIGNATURE the author's signature of the package, in base64. The package is
  copied into a new folder under /var/cache that only root can write, and apt-get installs that
  copy only when it carries the author's signature (signature.c) and is the package "citadel" of
  exactly that VERSION, so an older (or any other) signed package is never installed. The copy
  and its folder are deleted afterwards. Nothing in the environment changes the folder or the
  keys. Exit status: 0 installed, 1 apt-get failed, 2 a wrong call, 3 the package was refused.
**/

#include "citadel.h"

#include <sys/stat.h>
#include <unistd.h>

#define PRIVATE_PARENT  "/var/cache"     /* writable by root only */

static gboolean aptInstall(const char* deb)
{
	const char* argv[] = { "/usr/bin/apt-get", "install", "-y", deb, NULL };
	int status;
	return g_spawn_sync(NULL, (char**)argv, NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL, NULL, &status, NULL)
	       && g_spawn_check_wait_status(status, NULL);
}

int main(int argc, char** argv)
{
	char* copy;
	gboolean installed;

	if (argc != 4)
	{
		fprintf(stderr, "usage: install-update PACKAGE VERSION SIGNATURE (run by Citadel through pkexec)\n");
		return 2;
	}
	if (geteuid() != 0)
	{
		fprintf(stderr, "install-update: it installs a package, so it runs as root (Citadel starts it with pkexec)\n");
		return 2;
	}
	umask(077);                         /* nothing it makes is readable by anyone but root */
	copy = takePackage(argv[1], argv[3], PRIVATE_PARENT);
	if (!copy || !isCitadel(copy, argv[2]))
	{
		fprintf(stderr, "install-update: %s is not Citadel %s with the author's signature; nothing was installed\n", argv[1], argv[2]);
		if (copy) dropPackage(copy);
		g_free(copy);
		return PACKAGE_REFUSED;
	}
	installed = aptInstall(copy);
	dropPackage(copy);
	g_free(copy);
	return installed ? 0 : 1;
}
