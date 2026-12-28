# Plugins

Extra functions for Elo. Nothing of this comes with the program: who opens the tab **Plugins** in the settings reads a warning first, and only after **Accept** Elo gets the list from this repository. A plugin is downloaded when somebody turns it on.

Anybody can send one, with a pull request that adds a folder here.

## What is in a folder

| File | What for |
|---|---|
| `plugin.json` | Name, description, what it uses, and its settings |
| `build.sh PLATFORM PROGRAM` | Compiles one program, from source |
| `README.md` | What it does, what it costs, what it does not do |
| `LICENSES` | Its license and those of what it contains |

[`louder-voice`](louder-voice) is a complete one, in 40 lines of C, and a good start for another.

`plugin.json` has every text in English and Portuguese. `uses` says what the plugin works with, and Elo turns that into the words that people read, so a plugin cannot hide it:

| `uses` | What it gets |
|---|---|
| `voice` | The microphone, during calls, 20 ms at a time |
| `network` | The Internet |
| `friends` | Not made yet, see below |

Each of the `settings` is a `switch`, a `choice`, a `number` or a `text`. Elo makes the dialog from them.

    python3 plugins/tools/catalog.py check

says what is wrong in a `plugin.json`.

## How a plugin works

It is one program of its own, not a library inside Elo: if it breaks, the call goes on. Elo writes to its standard input and reads its standard output. [`kit/elo_plugin.h`](kit/elo_plugin.h) has the whole protocol and what a program in C needs. Any language will do, if the result is one file that runs alone.

It runs only when it is needed: one that uses `voice` starts with a call and ends with it. A piece of voice that does not come back in 8 ms goes on as it was.

## Trying one, or giving it to a friend

    plugins/build.sh OUT ID
    python3 plugins/tools/catalog.py pack OUT ID ID.eloplugin

makes one file, for every system that was compiled. **Settings → Plugins → Add from a file…** takes it. Elo says that the project did not sign it, asks, and leaves it turned off. It is kept apart as any other, and never updates by itself: add the newer file in its place.

One that came from this repository is not replaced by a file, and one that was taken back cannot be added.

## What a plugin cannot do

On Linux ([`src/plugin_box.h`](../src/plugin_box.h)) it sees its own folder and the programs of the system, and nothing else: no files of the person, no desktop, no other programs, no service of Elo. Without `network` it has no Internet either. If the system cannot do that (Landlock, Linux 5.13), there is no tab and no plugin starts.

On Windows plugins do not run yet, and the tab is not shown. There it will be an AppContainer, as `elo-media` has.

That does not replace reading the source: one with `voice` and `network` could send what it hears.

## How they are published

The maintainer reads the source and compiles it. Programs that somebody sends are never used.

    plugins/build.sh OUT
    packaging/sign.sh OUT

What is in `OUT` goes to the root of a branch `plugins` in this repository, as it does for `updates`. Until that branch exists the tab says that GitHub did not answer. The key is the one of the releases. Raise `number` in [`catalog.txt`](catalog.txt) each time: Elo refuses a list older than the last one that it saw. `taken-back ID` there turns a plugin off in every PC that opens the list.

Before that, send the programs for Windows through Microsoft Defender, as the installer.

`tests/plugins.sh` tries all of it, with a key and a site of its own.

## What comes next: finding friends

Tor and DNS do the same thing for Elo: when a friend does not answer at any known address, they carry a small letter between the two PCs, and then Elo connects directly, as always. For that the service needs three things, and then a plugin that uses `friends` can be written without knowing anything about the network of Elo:

1. A letter with the addresses of this PC, sealed for one friend. The plugin carries it and cannot read or change it.
2. A letter that came from a friend: the service opens it and tries what it says.
3. A line that a plugin sends to the same plugin of a friend, over the tunnel, while both are connected. Tor uses it to give its onion address once.

```
from Elo         seek FRIEND LETTER   this friend is missing
from Elo         line FRIEND TEXT     what its plugin over there sent
from the plugin  line FRIEND TEXT
from the plugin  letter TEXT          one arrived
```
