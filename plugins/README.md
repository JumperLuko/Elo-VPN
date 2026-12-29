# Optional plugins

The Elo packages contain the consent prompt and a native renderer. The signed catalog supplies the tab's sections, display order, descriptions and settings. The tab never runs scripts or loads web pages. The client contacts the project's GitHub repository first and tries GitLab if needed. It does this only after the user accepts and only when opening the tab or explicitly requesting a download.

## Contributing

Send a pull request with one directory per plugin. [Louder voice](louder-voice) is a working example. Include the following files.

| File | Purpose |
|---|---|
| `plugin.json` | ID, version, permissions, descriptions in English and Portuguese, settings and supported platforms |
| `build.sh PLATFORM PROGRAM` | Build a single executable from the reviewed source |
| `README.md` | Explain what the plugin does, its costs and its limitations |
| `LICENSES` | Include its license and any third-party notices |

[tab.json](tab.json) defines the sections and the order of the plugin IDs. The final `*` collects any remaining entries. Empty sections are omitted. The client displays all text as plain text. Permission notices and confirmations belong to Elo.

Run `python3 plugins/tools/catalog.py check` to validate the tab and plugin manifests. The available setting types are `switch`, `choice`, `number` and `text`.

## Voice API

API 1 supports microphone processing. A plugin must declare `voice` and may request `network`. Enabling a network plugin requires an additional confirmation. Review its source carefully. A program with both permissions could send microphone audio to other people.

The client launches each enabled program separately for a call. [kit/elo_plugin.h](kit/elo_plugin.h) documents the messages over standard input and output. Each frame contains 20 ms of audio. The whole chain has an 8 ms budget per frame. If a plugin misses the deadline, the call continues with the audio available before that plugin.

Build a static executable for Linux x86-64. [The sandbox](../src/plugin_box.h) requires Landlock ABI 3 or later and seccomp. It limits file access to the executable, the plugin's data directory and selected system files. The current client hides the tab on Windows and on Linux systems without the required isolation.

## Friends API

API 2 is for plugins that talk to the same plugin on other PCs. A plugin must declare `friends` and may request `network`. It cannot declare `voice` as well. Enabling one requires an additional confirmation, and it runs only while **Let plugins talk to friends** is on.

The client starts the program when it is enabled and keeps it running with the window closed. Elo finds the friends, connects to them and reconnects. The plugin receives `friend ID NAME` and `gone ID`, and exchanges data in pieces of up to 65532 bytes. Pieces arrive whole and in order. Nothing is stored for a friend who is away.

Stop sending to a friend after `full ID` and continue after `room ID`. A connection with more than 4 MB waiting is closed. Treat everything a friend sends as untrusted input, since their plugin may be modified. Start the first message with a version of your own format, because friends may have another version of the plugin.

Friends must have the same plugin ID from the same source. A catalog plugin does not connect to a local file. Up to 16 of these plugins can run at a time. Clients older than this API show that a newer Elo is needed.

[tests/plugin_talk.c](../tests/plugin_talk.c) is a small example.

## Pages and ports

API 3 is API 2 with two additions. An older Elo says that it needs a newer one. [Access](access) uses both.

**Pages.** `pages` in `plugin.json` names the windows of the plugin, in English and Portuguese: `friend` and `net` add a line to the right click of a friend and of a network, and `all` adds a button to the entry in the settings. The plugin sends what the window contains as lines of text, and Elo draws it with its own controls and sends back what was pressed. The name and picture of the friend, or the name of the plugin, come from Elo. A plugin can also tell the person that a connected friend wants something. [kit/elo_plugin.h](kit/elo_plugin.h) has the format.

**Ports.** A plugin that declares `ports` tells Elo which ports of this PC are open for which friend or network. Elo opens them in the firewall for those friends only, and only for the ones who have the same plugin on. It shows them in the settings, and closes them when the plugin ends on either side. They only add to the ports in the settings of Elo. Elo starts such a plugin together with its icon, with the window hidden, so the ports are there before the window is opened for the first time.

What a friend sends must never open a port by itself. Ask the person first. A plugin has nothing to do with people who do not have it: Elo opens no port, opens no connection and passes no request for them.

## Testing a local file

For a local build of the example, start with an empty output directory.

    PLATFORMS=linux-x86_64 plugins/build.sh OUT louder-voice
    python3 plugins/tools/catalog.py pack OUT louder-voice test.eloplugin

After accepting the warning in **Settings → Plugins**, enable **Developer mode** and choose **Add file…**. Review the permissions, then confirm the import. An imported file can execute code. The SHA-256 digest detects corruption but cannot verify the author. Only use files from sources you trust.

Local plugins have separate settings and data directories. They start disabled on each import. Enable them individually to try them in a call. Disabling developer mode stops them and leaves them off until you enable them again. Remove any installed catalog copy of the same ID before importing a file. Elo rejects IDs withdrawn by the most recent signed catalog it has seen.

## Publishing the catalog

The maintainer reviews the source and build scripts and builds from source in a clean environment. Keep the release key out of the build environment. Use a new, empty output directory.

    PLATFORMS=linux-x86_64 plugins/build.sh OUT

Review the output before signing it with the existing release key on the maintainer's machine.

    packaging/sign.sh OUT

Publish the contents of `OUT` at the root of the **plugins** branch on both GitHub and GitLab. This is independent of the `updates` branch. The two mirrors must contain the same files. Without a published catalog, the tab offers retry and opt-out.

Increase `number` in [catalog.txt](catalog.txt) with every publication. To withdraw a plugin, remove it from the build and add a `taken-back ID` line. The client disables it the next time it opens the tab and receives that signed catalog. An older catalog is rejected even after opting out. Plugin updates require a click and preserve the previous enabled state.

`make build/t_plugins && tests/plugins.sh` runs the integration tests with a temporary key and local HTTP server. Run the tests in an isolated environment with only loopback networking.
