<p align="center"><img src="assets/icon.svg" width="128" alt="Citadel"></p>

<h1 align="center">Citadel for Linux</h1>
<p align="center"><b>Chat with local language models served by Ollama.</b></p>

<p align="center"><b>English</b> · <a href="README.es.md">Español</a> · <a href="README.ja.md">日本語</a></p>

<p align="center"><img src="docs/images/chat_dark_en.png" width="560" alt="A conversation in Citadel, dark theme"></p>

Gabriel Castiglia · December 13, 2026 · version 1.4.3 · GPL-2.0-only

> **Made for 64-bit Linux with GTK 4.14 or later**: Debian 13, Ubuntu 24.04, Linux Mint 22 or newer, under any
> desktop, on Wayland and on X11. Tested on Linux Mint 22.3 with Cinnamon (X11) and on Weston (Wayland).
> [Ollama](https://ollama.com) runs the models.

Citadel is a chat window for the language models that [Ollama](https://ollama.com) runs on the same computer. Nothing
you write leaves the computer: the app only talks to Ollama at `127.0.0.1:11434`, unless you choose to reach Ollama on
another computer of yours through SSH (see [Ollama on another computer](#ollama-on-another-computer)); the only other
connection is the daily look for a new version on GitHub (see [Updates](#updates)), which sends nothing of yours.
Windows version: <https://github.com/Gabriel-Castiglia/citadel-windows> · macOS version:
<https://github.com/Gabriel-Castiglia/citadel>. Same features; the conversations are the same files in the three.

Citadel is a chat window, not an agent. The model cannot open files, run commands or browse the web. What it gets is
what you type, the text files you attach, a set of rules sent with every request and, when you ask for it, one of
your saved memories.

- Answers appear as they are written, rendered as Markdown, with code blocks that have their own Copy button.
- **Reason** makes the model think before it answers: slower, much more accurate on arithmetic, counting, logic and
  dates.
- **Memories:** `/save` has the model draft a memory of the conversation, which you review before the app writes it;
  `/mem <topic>` loads one into the conversation.
- Search in every conversation, export to Markdown, text files as attachments.
- English, Spanish and Japanese; light, dark or as-the-system theme and twelve colours.

## Requirements and installation

1. **Ollama**, from its official installer (it leaves Ollama running as a system service that starts with the
   computer):

   ```sh
   curl -fsSL https://ollama.com/install.sh | sh
   ```

   Then download a model:

   ```sh
   ollama pull qwen3:8b
   ```

   Citadel starts with the model `qwen3-8b-32k:latest` selected when it is installed, and otherwise with the first
   model Ollama lists. That name is Qwen3 8B with a 32,768-token context, created like this:

   ```sh
   printf 'FROM qwen3:8b\nPARAMETER num_ctx 32768\n' > Modelfile
   ollama create qwen3-8b-32k -f Modelfile
   ```

   Qwen3 8B needs about 7 GB of memory while loaded. Without a graphics card that Ollama supports, the model runs on
   the processor and answers much more slowly; on a small computer, try a small model such as `qwen3:1.7b`.

2. **Citadel:** `citadel_<version>_amd64.deb` from
   [Releases](https://github.com/Gabriel-Castiglia/citadel-linux/releases/latest). Open it with the software
   installer of your desktop, or:

   ```sh
   sudo apt install ./citadel_1.4.3_amd64.deb
   ```

   Citadel appears in the applications menu (Accessories) and as the command `citadel`. It starts in the language of
   the desktop when that is Spanish or Japanese, in English otherwise.

To uninstall: `sudo apt remove citadel`. Your conversations, memories and settings stay in your home folder (see
[Files](#files)), so a later installation finds them; delete those folders to remove them too.

### Updates

Citadel looks for a newer version once a day, a few seconds after it starts, and About → Check for updates looks at
once. When there is one, it asks a single question: Update now, What's new (opens the release page) or Later. Update
now does the rest by itself: it downloads the package with its signature (`citadel_<version>_<arch>.deb.sig`, made with
one of the author's two keys); a package without a valid signature is deleted and never installed. If an answer is
being written, Citadel first asks whether to wait for it or stop it, so it is saved in its conversation. The
installation asks for the administrator password (`pkexec`); what then runs as administrator copies the package into a
folder only the administrator can write, checks again on that copy the signature, and that it is Citadel of the version
offered, and installs the copy, so neither a package changed in the meantime nor an older one, signed as well, is
installed. Then Citadel closes, the new version opens, and the text being typed, its attachments and the open
conversation come back. A
notice at the top of the window says "Citadel was updated to version …". If the password is not given or the
installation fails, a message says "Citadel … was not installed; this is still version …" and Citadel goes on
as it was. A release that has no package for this computer offers Open the page or Later instead, to download it by
hand.

<p align="center"><img src="docs/images/update_en.png" width="380" alt="The question about a new version"></p>

## Using Citadel

<p align="center"><img src="docs/images/welcome_en.png" width="480" alt="The welcome screen"></p>

Type in the box at the bottom and press Enter to send. Shift+Enter (or Alt+Enter) starts a new line. The answer appears
as it is written, rendered as Markdown: headings, lists, tables, quotes, bold, inline code, links, and code blocks in a
monospaced box with their own Copy button. A link opens in the web browser, and pointing at it shows its address. The
text of an answer can be selected with the mouse. Under each answer are a Copy button for the whole answer, the model,
its speed in tokens per second, the seconds it took and, if Reason was on, "reasoned".

Citadel opens one window at a time: starting it again (from the menu, for example) brings the open window to the
front. The window opens with the size it had when it was closed, maximized if it was maximized.

### Conversations

The sidebar lists the conversations, newest first. Ctrl+N or the pencil button starts a new one, and its title is the
first line of the first message. Right-click a conversation for Rename…, Export to Markdown… and Delete…; deleting asks
first and removes its file from disk, and it cannot be undone.

### Search

The search field (Ctrl+F) looks in every saved conversation, ignoring case, accents and line breaks. Conversations whose
title matches come first; below, under "In the messages", each message that contains the text (what you wrote or an
answer) is listed with its conversation, its date and the words around the match, highlighted. Clicking a result opens
that conversation at that message.

<p align="center"><img src="docs/images/search_en.png" width="480" alt="Search results in the messages"></p>

### Export to Markdown

The export button in the header, next to the language, saves the conversation shown as a `.md` file; right-clicking a
conversation in the sidebar exports that one. The file has the title, the date, the model, and each turn under a "User"
or "Assistant" heading; answers keep their Markdown and their code blocks intact, and attachments and reasoning go in
folded blocks. With "Open after exporting" checked in the same menu, the file opens in the app your desktop uses for
`.md` files.

### Models

The model list at the top right shows every model installed in Ollama and reads them again each time it opens; pick
one and the next message goes to it. The choice is remembered, and each answer shows under it the model that wrote it,
so one conversation can compare several models. To add a model, install it from a terminal and open the list again:

```sh
ollama pull gemma3:12b
```

Any chat model in the [Ollama library](https://ollama.com/library) works. Models that cannot reason (Ollama does not
list "thinking" among their capabilities) appear in the list with "(no Reason)", and with one of them selected the
Reason button is dimmed and its tooltip says why.

Ollama gives each model a context window of a few thousand tokens unless the model says otherwise. For long
conversations or large attachments, create a variant with a bigger window, as in
[Requirements and installation](#requirements-and-installation), and select it in the list.

### Status

The line under the text box says whether Ollama answers and where (on this computer, or on another one through SSH),
whether the model is loaded or will load with the next message, what the model is doing (loading, reasoning, writing)
with the seconds elapsed, and the speed of the last answer. When Ollama does not answer, the same line says how to
start it, or gives the SSH error.

### Reason

The Reason button makes the model think before it answers; it fills with the accent colour while it is on. The
reasoning goes in a dimmed block above the answer. The block stays folded, showing the latest line while the model
thinks, and opens with a click. Reason is slower and much more accurate on arithmetic, counting letters or words, logic
and dates. Without it, the model answers at once and is fine for explanations, writing, translation and code. With
Reason on, an answer may write up to 8,000 tokens; with it off, up to 3,000.

### Stop

While an answer is being written, the send button becomes a Stop button (also Esc). It closes the connection and Ollama
stops generating; what was written so far stays, marked "Stopped". Esc also cancels a memory that `/save` is still
drafting.

### Attachments

Drag a `.txt` or `.md` file onto the text box to attach its text to the next message; a chip shows the file name and its
length in characters, with a button to remove it. Several files can be attached to one message. Other kinds of file
are refused with "Only .txt and .md files can be attached.", and a file larger than 2 MB is refused. The text is read in
the encoding the file was saved in: the one its byte order mark names, otherwise UTF-8, otherwise the encoding of the
desktop, Shift_JIS on a Japanese desktop, or Windows-1252, so an old file from Windows does not show broken characters.

### Memories

A memory is a short Markdown file in the memory folder, listed in that folder's `_index.md` with one line per memory:

```
`kyoto-trip.md` — Kyoto trip in March: dates and bookings
```

The index goes with every request, so the model knows which memories exist. Their content does not, until you load one:

- `/mem <topic>` finds the memory whose index line or file name shares the most words with the topic (accents and case
  are ignored), and adds it to the conversation. A chip shows "memory loaded:" and the file name.
- `/save` asks the model to write a memory from the current conversation: a title, the line
  `_Updated: YYYY-MM-DD | Model: <model>_`, and the facts worth keeping, in the language of the conversation. A preview
  opens where the file name, the index line and the text can be edited. If the file already exists, the preview says it
  will be replaced. Save writes the file and its index line, then reads both back from disk, and only then confirms in
  the conversation.

<p align="center"><img src="docs/images/save_en.png" width="460" alt="The memory preview after /save"></p>

Citadel writes the memories, not the model. Small local models often reply "saved" without saving anything, so the
model only drafts the text and the app does the writing and the checking.

## Settings

The Settings button at the bottom of the sidebar (or Ctrl+,) opens a window with four tabs.

<p align="center"><img src="docs/images/settings_en.png" width="460" alt="Settings, Memories tab"></p>

| Tab | What it holds |
|---|---|
| Memories | The memory folder (Choose…, or Default to go back to `~/.local/share/citadel/memories`), the list of memories with their index lines, Refresh (reads the folder again), Open folder, Show in the file manager for each memory, and Delete, which asks first and removes the file and its index line. |
| Rules | The rules sent at the start of every request, editable. Save (Ctrl+S) writes them; Revert discards the changes; Restore defaults puts back the original rules. |
| Ollama | Where Ollama runs: on this computer (127.0.0.1:11434), or on another one through SSH. Apply and test connects at once and lists the models found. |
| Appearance | The interface language, As the system, Light or Dark, and the colour of the buttons and the icon. |

Changing the language or the theme with Settings open redraws the window without losing rules that are being edited
and not yet saved, or an SSH destination not yet applied. Any folder can be the memory folder, including one that
another tool also uses, as long as it keeps the same `_index.md` format.

### Rules

Every request starts with a system message made of the rules file, the memory index and any memories loaded with
`/mem`. The rules file is `~/.config/citadel/rules.md`, created on the first start with these rules:

1. Answer in the user's language and exactly what was asked; when only the result is asked for, give only the result.
2. Do not invent: if the answer is unknown, after the training data, private, or about something that may not exist,
   say so in one sentence.
3. Check the premise and say first if it is false.
4. Exact formats: only JSON, only a list or exactly N items means exactly that.
5. Code: one fenced Markdown code block with the complete function, without `input()` or example calls.
6. Translation: keep text between backticks, paths, commands, numbers and names unchanged, and reply only with the
   translation.
7. The model runs locally through Ollama and nothing leaves the computer.

The last rule exists because a local model asked where it runs tends to answer that it runs in the cloud, which it
cannot know.

### Language, theme and colour

The interface is in English, Spanish and Japanese. The language button at the top right, next to the model list, opens
the language menu, and Settings → Appearance has the same choice under "Idioma / Language / 言語"; the change applies at
once to every open window and is remembered. The language of the interface does not change the language of the
answers: the model answers in the language you write in.

Settings → Appearance also chooses the look: as the system (light or dark, like your other apps, followed while
Citadel is open), light or dark, which is the default. Below it, twelve colours change the buttons, the selection and
the icon inside Citadel's windows; green is the original. The applications menu and the task bar keep the green icon.

<p align="center"><img src="docs/images/appearance_en.png" width="460" alt="Settings, Appearance tab"></p>

## About

The ⓘ button at the bottom of the sidebar, next to Settings, opens About Citadel: the version, the author, the licence
and the addresses of the repositories, which open in the browser. View license opens the text of the GPL version 2
that the system keeps, Check for updates looks for a new version at once, and Close closes the window.

<p align="center"><img src="docs/images/about_en.png" width="340" alt="About Citadel"></p>

## Privacy

- Conversations, rules, memories and settings are plain files in your home folder (see [Files](#files)); nothing is
  sent to a cloud service, and Citadel has no account, analytics or telemetry.
- Requests go only to Ollama: on this computer, or on another computer of yours through an SSH tunnel.
- The daily update check asks GitHub for the latest release of Citadel; it sends the version of Citadel and nothing
  else. An update is installed only if its package carries the author's signature.
- The model only sees what you type, the files you attach, the rules, the memory index and the memories you load with
  `/mem`. It cannot read files, run commands or browse the web.

## Ollama on another computer

A model too big for this computer can run on another computer of yours, and Citadel can use it through SSH. Citadel
starts the system's `ssh` command with a tunnel from a free local port to port 11434 of that computer, sends every
request through it, and closes it on exit (the system ends it even if Citadel is killed). Ollama's port is never
opened to the network: the other computer only has to accept SSH.

On the computer that runs the model:

1. Install Ollama and the models, as in [Requirements and installation](#requirements-and-installation). Ollama only
   needs to listen on `127.0.0.1`, its default.
2. Turn on the SSH server: on Linux, `sudo apt install openssh-server`; on a Mac, System Settings → General → Sharing →
   Remote Login.
3. Authorize this computer's public key (`~/.ssh/id_ed25519.pub`; create it with `ssh-keygen -t ed25519` if it does not
   exist). In the user's `~/.ssh/authorized_keys` on the other computer, a line like this lets that key forward
   Ollama's port and nothing else (no shell, no commands, no other ports):

   ```
   restrict,port-forwarding,permitopen="127.0.0.1:11434",command="/usr/bin/false" ssh-ed25519 AAAA… name
   ```

On this computer, open Settings → Ollama, choose "On another computer, through SSH", type the destination
(`user@host`, or a `Host` name from `~/.ssh/config`) and click Apply and test. The result line lists the models found
there, and the status line under the text box says "Ollama on <host> (SSH)". Citadel never asks for a password (it
runs ssh in batch mode), so the key must work without one, or be loaded in the SSH agent. The first connection to a new
host records its key in `known_hosts`; a later change of that key makes the connection fail, as in any SSH client. If
the connection drops, Citadel opens it again with the next request.

## Keyboard

| Keys | Action |
|---|---|
| Enter | Send |
| Shift+Enter, Alt+Enter | New line |
| Ctrl+N | New conversation |
| Ctrl+F | Search in the conversations |
| Esc | Stop the answer (or the memory being drafted) |
| Ctrl+, | Settings |
| Ctrl+S | Save the rules (Rules tab) |
| Tab, Shift+Tab | Move between the text boxes, lists and buttons; Space or Enter presses the one with the focus |

## Troubleshooting

| What you see | What to do |
|---|---|
| The status line says "Ollama is not reachable at 127.0.0.1:11434" | Ollama is not running: `systemctl start ollama`, or `ollama serve` in a terminal. Citadel checks again every few seconds and the line turns to "Ollama connected" by itself. |
| The model list is empty | Ollama has no models yet: run `ollama pull qwen3:8b` (or another model) and open the list again. |
| A model appears with "(no Reason)" and the Reason button is dimmed | That model cannot reason. Choose another one, such as Qwen3, to use Reason. |
| Answers are very slow | The model is running on the processor, or it does not fit in the memory of the graphics card. Try a smaller model; the first answer after starting also includes the time to load the model. |
| The model forgets the start of a long conversation or of a large attachment | Its context window is too small: create a variant with a larger `num_ctx`. |
| "SSH to … failed" or "did not answer within 20 s" | Check the destination, that the other computer accepts SSH, and that `ssh <destination>` works in a terminal without asking for a password. |
| `/save` says "The model did not return valid JSON." | Small models sometimes fail at it; try `/save` again or with another model. Nothing was written. |
| "Ollama returned an answer that cannot be read." | What answers at `127.0.0.1:11434` is not Ollama, or is a very old version of it. |
| Something else fails | The details are in `~/.local/state/citadel/citadel.log`. |

## Files

| What | Where |
|---|---|
| Program | `/usr/bin/citadel` and `/usr/libexec/citadel/install-update` (what installs an update), with the menu entry, the icons, the manual page (`man citadel`) and the user guides in `/usr/share/doc/citadel` |
| Settings (language, model, Reason, memory folder, Ollama location and SSH destination, appearance, colour, "Open after exporting", window size, date of the last update check) | `~/.config/citadel/settings.ini` |
| Rules | `~/.config/citadel/rules.md` |
| Conversations | `~/.local/share/citadel/conversations/`, one JSON file each |
| Memories (default folder) | `~/.local/share/citadel/memories/`, with `_index.md` |
| Error log, if anything fails | `~/.local/state/citadel/citadel.log`; past 512 KB it becomes `citadel.old.log` |

The conversations are plain JSON in the same format as the Windows and macOS versions, so they can be copied between
the three.

<!-- end of the user guide -->

## Technical notes

- C (gnu11) with GTK 4, libsoup 3 for HTTP, json-glib and GnuTLS (the signature of updates). The answers stream from
  `/api/chat` as one JSON object per line on GLib's main loop; Stop cancels the request, which closes the connection,
  and Ollama then cancels the generation. Models that write their reasoning between `<think>` tags instead of in the
  `thinking` field are handled too, even when a tag arrives split between two pieces of the answer.
- Ollama answers a request with `"think": true` to a model without that capability with an error. Citadel reads the
  capabilities from `/api/show` and sends `"think": false` to those models, whatever the state of the Reason button.
- `/save` asks the model for JSON (`"format": "json"`) without reasoning and with a 3,000-token cap. Citadel then makes
  the file name kebab-case, rewrites the `_Updated` line with the real date and model, and replaces the old index line
  of the same file instead of adding a second one.
- The SSH tunnel runs `ssh -N` with `BatchMode=yes`, `ExitOnForwardFailure=yes` and keepalives every 15 seconds;
  Citadel waits until the local end accepts connections before sending. The kernel ends ssh when Citadel ends
  (`PR_SET_PDEATHSIG`).
- Files are written to a temporary file that is flushed to the disk before it replaces the old one, so a power cut
  never leaves half a conversation.
- What the Windows version does that this one does not: a window cannot choose its place on the screen under Wayland,
  so only its size and maximized state are kept; the task bar icon is the installed one (on Wayland the desktop takes
  it from the menu entry), so the colour applies inside Citadel's windows.

## Build

```sh
sudo apt install build-essential pkg-config libgtk-4-dev libjson-glib-dev libsoup-3.0-dev libgnutls28-dev librsvg2-bin
make            # build/bin/citadel
make check      # the self-test and the source audit
make deb        # out/citadel_<version>_amd64.deb (needs dpkg-dev)
make test-helper TEST_KEY=<base64>   # build/test/install-update, trusting only a test key (never installed)
```

`make shots` draws the pictures of this README from demonstration data (`tools/make_demo.py`, which also gives the
state of Ollama they show) on a virtual screen (needs Xvfb, not Ollama), and `make guides` writes the user guides in `docs/` from the three READMEs (needs
python3-docx and LibreOffice). The version is set in one place, `src/version.h`.

Tested with: Linux Mint 22.3 (kernel 6.8), GCC 13.3, GTK 4.14.5, Ollama 0.40.19 with qwen3:0.6b and smollm2:135m, on the
Cinnamon 6.6 desktop (X11), on a virtual X11 screen (Xvfb) and on Weston 13 (Wayland). The tests used those two small
models, so they run fast; qwen3:8b, recommended above, was not among them. Debian, Ubuntu, GNOME and KDE will be tested
later.

## Checks

- `citadel --selftest=LOG` (run by `make check`) checks, without a window and with throw-away data, that every interface
  text is in the three languages with the same placeholders, the `<think>` tags split across pieces of an answer, the
  encodings of attachments, conversations written and read back (also one written by the Windows version), the search,
  the Markdown export (against the expected file), the memory folder, what goes to the model, versions, releases,
  the author's signature, the private copy an update is installed from and the version that copy must be.
- `make check-ollama MODEL=<name>` adds end-to-end checks of the main features against Ollama: the models, an answer with Reason
  off and with Reason on, Stop, `/save` (file, index line, no byte order mark) and `/mem`.
- `sh tools/check_window.sh x11|wayland <model>` starts the real window on a private screen, types a question, sends it
  with Enter and waits for the streamed answer to be saved.
- `tools/audit_sources.py` checks the licence headers, English comments, line endings, the version in one place, the
  three languages of every text, and that there is no dead code.
- `citadel --shot=FILE.png` draws a window into a picture (`--window=main|settings|about|save|update`, `--tab=0..3`,
  `--lang`, `--theme`, `--accent`, `--size=WxH`, `--search=TEXT`, `--model=NAME`), with the folder of `--data` shown as
  the default one and the state of Ollama given by the `shot.json` in it; `--memory-folder DIR` uses another memory
  folder for one run.

## Licence

Copyright (C) 2026 Gabriel Castiglia. Citadel is free software: you can redistribute it and/or modify it under the
terms of the GNU General Public License, version 2 only (GPL-2.0-only), as published by the Free Software Foundation.
It is distributed WITHOUT ANY WARRANTY. See [`LICENSE`](LICENSE) for the full text.

Citadel uses [Ollama](https://ollama.com) (MIT licence) to run the models, which are downloaded separately under their
own licences.
