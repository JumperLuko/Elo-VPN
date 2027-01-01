# elo-cli

Menus in the terminal for the [official Elo](https://github.com/Kxinha/Elo-VPN), next to its window, or on a server without one. In English and Portuguese, by the language of the system.

Elo is made by Kxinha. `elo-cli` is not part of it and is not official: if something in these menus is wrong, tell it [here](https://github.com/JumperLuko/Enlace/issues), and not there. It changes no file of Elo and only gives orders to `elod`, so your friends see the same official Elo.

**This is not for Enlace**, which has `enlace-cli`. Since Enlace 2.0.0 the two programs can be on the same PC, each with its own networks, its own codes and its own menus: `elo-cli` for Elo and `enlace-cli` for Enlace. Enlace 1 takes the place of Elo, so there the installer stops and changes nothing: [update it](../README.md#install) first.

## Install

```sh
curl -fsSL https://raw.githubusercontent.com/JumperLuko/Enlace/main/elo-cli/install.sh | sh
elo-cli
```

It installs the official Elo when it is not there, with the installer of Kxinha, then `jq`, and puts `elo-cli` in `/usr/local/bin`. On a PC without a desktop it also turns server mode on; `ELO_CLI_SERVER=0` before `sh` says no. Run it again to update `elo-cli`.

To take it away and keep Elo with its networks, put `| sh -s -- uninstall` at the end instead of `| sh`.

## Or only run it

[`elo-cli`](elo-cli) is one bash file, and works from any folder:

```sh
curl -fsSLO https://raw.githubusercontent.com/JumperLuko/Enlace/main/elo-cli/elo-cli
bash elo-cli
```

When `jq` or Elo is missing, it asks before it installs them.

## Use

Move with the arrows or press the number, `Enter` chooses and `q` goes back. `elo-cli help` lists the same as commands, for scripts. They end with 0 when it worked.

To invite: your friend opens **Join** and sends you a code, you paste it in **Invite a friend**, and send back the invitation. Then accept the request that shows up.

Chat is only to send. Calls, screens, files and remote access need the window of Elo.

## On a server

Elo turns itself off one minute after the last program that uses it. **Server mode**, in **This PC** or as `elo-cli server on`, keeps it on and starts it with the PC. It is one file of settings of systemd, `/etc/systemd/system/elo.service.d/elo-cli.conf`, and `elo-cli server off` takes it away.

**Elo only connects with the same version.** When a new one comes out, a server stays apart from the friends who updated until it is updated too. The menus say so when they open, and `elo-cli check` as well. `elo-cli update` installs it, with the signature of Kxinha checked by Elo itself. It asks nothing, so root can also run it from a timer.

## Test

`tests/elo_cli.sh`, from the root of the repository: two PCs in different homes, with the newest Elo built from its source.
