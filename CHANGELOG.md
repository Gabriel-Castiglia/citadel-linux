# Changelog

**English** · [Español](CHANGELOG.es.md) · [日本語](CHANGELOG.ja.md)

## 1.4.3 — 2026-12-13

- Updates: the downloaded package stayed in the user's folder between the last check of its signature and
  `pkexec apt-get install`, so another program of the same user could replace it while the administrator password was
  asked for. Now pkexec runs a small helper, `/usr/libexec/citadel/install-update`, that copies the package into a new
  folder under `/var/cache` that only root can write, checks on that copy the author's signature and that it is Citadel
  of exactly the version offered, has apt-get install the copy and deletes it. So neither a package changed in the
  meantime nor an older one, signed as well, is installed; it is refused with "The package is not Citadel … with the
  author's signature."

## 1.4.2 — 2026-11-30

- Documentation, guides and screenshots: the user guides now show the subheadings, the numbered lists and the address
  of the macOS version; the screenshots show a connected Ollama and a well-written memory without needing Ollama; the
  READMEs, the manual page and the AppStream data were completed and corrected.

## 1.4.1 — 2026-11-30

- Deleting a memory left the Windows line ends of a memory index edited by hand; it is now written with LF line
  ends, as saving a memory writes it.

## 1.4.0 — 2026-11-30

The first version for Linux, with the features of Citadel 1.4.0 for Windows.

- **GTK 4**, on Wayland and on X11, made for any desktop (tested on Cinnamon and Weston); light, dark or as-the-system theme (read from the desktop's
  settings portal, and followed when it changes) and twelve colours, which also colour the icon in the windows.
- **The chat as on Windows:** answers streamed from Ollama and rendered as Markdown, code blocks with their own Copy
  button, Reason (with the reasoning folded above the answer, also for models that write it between `<think>` tags),
  Stop (Esc), text attachments read in their own encoding, and the model list with the models that cannot reason
  marked.
- **Memories:** `/save` drafts a memory that is reviewed before the app writes it and reads it back from the disk;
  `/mem` loads one into the conversation; Settings lists, opens and deletes them.
- **Search** in every conversation, ignoring case, accents and line breaks, with the words around each match;
  **export to Markdown**, the same file as on Windows.
- **Ollama on another computer** through an SSH tunnel made with the system's `ssh`, which ends with Citadel.
- **Conversations in the same JSON format** as the Windows and macOS versions, in `~/.local/share/citadel`; settings and
  rules in `~/.config/citadel`.
- **Updates:** Citadel's own package with the author's ECDSA signature, checked after the download and
  again right before `pkexec apt-get install`; the text being typed and the open conversation come back after the restart.
- A Debian package, a manual page, user guides in Word and PDF, and the interface, READMEs and guides in English, Spanish
  and Japanese.
- Not carried over, because Linux does it otherwise: the setup program and the MSI (the Debian package replaces them),
  the position of the window (Wayland does not let a window choose it; the size and the maximized state are kept), and
  the coloured icon on the task bar (the desktop takes it from the menu entry).
