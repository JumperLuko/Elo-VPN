# Enlace

**A private network between friends, with no company in the middle. Made for Linux.** Enlace joins computers in different homes as if they were on the same local network, to play, share files or reach any service. The connection goes straight from one PC to the other, encrypted with WireGuard. It also has chat, voice messages, calls and screen sharing.

**Enlace is a fork of [Elo VPN](https://github.com/Kxinha/Elo-VPN), created by [Kxinha](https://github.com/Kxinha).** The design and nearly all of the code are his. [JumperLuko](https://github.com/JumperLuko) develops Enlace, which adds what did not fit in Elo and follows it for everything else. It is a project apart: please report a problem with Enlace [here](https://github.com/JumperLuko/Enlace/issues), and not to Kxinha.

**The two talk to each other.** You can use Enlace while your friends stay on Elo, in the same networks. [See what works between them](#with-friends-who-have-elo).

<p align="center">
  <img src="docs/images/enlace/window.png" width="270" alt="Main window with two networks and the friends of each one, and a crown on the owner">
  &nbsp;
  <img src="docs/images/enlace/access.png" width="300" alt="Window of the access of one friend, with a port open for good and another one for one hour">
  &nbsp;
  <img src="docs/images/enlace/voice.png" width="280" alt="Chat with voice messages, one of them playing 1.5 times as fast">
</p>

- [Linux first](#linux-first)
- [Install](#install)
- [What is different from Elo](#what-is-different-from-elo)
- [With friends who have Elo](#with-friends-who-have-elo)
- [How to use](#how-to-use)
- [In the terminal](#in-the-terminal)
- [On a server](#on-a-server)
- [Updates](#updates)
- [Limits](#limits)
- [Build and test](#build-and-test)
- [How Enlace follows Elo](#how-enlace-follows-elo)
- [License and credits](#license-and-credits)

## Linux first

Enlace is made for Linux and tested on Linux. That is where the work goes, and new functions do not wait for Windows.

**On Windows, use [the official Elo](https://github.com/Kxinha/Elo-VPN#windows-10-and-11).** It connects to friends who have Enlace. The code for Windows that comes from Elo stays in this repository, but it is frozen: there is no installer, nobody tests it, and a new function may not exist there.

## Install

| You want | Command |
|---|---|
| Install or update | `curl -fsSL https://raw.githubusercontent.com/JumperLuko/Enlace/main/install.sh \| sh` |
| A certain version | `curl -fsSL https://raw.githubusercontent.com/JumperLuko/Enlace/main/install.sh \| ENLACE_VERSION=1.0.0 sh` |
| [For a server](#on-a-server), chosen by itself when there is no desktop | `curl -fsSL https://raw.githubusercontent.com/JumperLuko/Enlace/main/install.sh \| ENLACE_SERVER=1 sh` |
| Remove, keep networks and keys | `curl -fsSL https://raw.githubusercontent.com/JumperLuko/Enlace/main/install.sh \| sh -s -- uninstall` |
| Remove everything | `curl -fsSL https://raw.githubusercontent.com/JumperLuko/Enlace/main/install.sh \| sh -s -- uninstall --purge` |

**Already have Elo?** The same command puts Enlace in its place. Your name, friends, networks and allowed ports stay, and nobody has to invite you again. The two cannot be installed at the same time, because they are the same service on the PC. To go back, run the first command with `uninstall` and install Elo again: everything is still there, except for the ports of each friend and the blocks, which Elo does not know.

The installer picks the package of your system (`.rpm`, `.pkg.tar.zst` or `.deb`), checks its SHA256, checks the signature of the release when OpenSSL 3 is present, and hands the package to your package manager. The packages are also in the [`updates` branch](https://github.com/JumperLuko/Enlace/tree/updates).

You need a 64 bit x86 PC, systemd, and a kernel with WireGuard and VXLAN, which Fedora, Arch, Debian, Ubuntu and openSUSE have. On GNOME the tray icon needs the AppIndicator extension. Without it, open Enlace from the menu of applications.

## What is different from Elo

| | Elo 0.25.1 | Enlace |
|---|---|---|
| Ports for all friends | Yes | Yes |
| [Ports for one friend or one network](#ports-for-one-friend-or-one-network), also for a time | No | Yes |
| Ask a friend for a port | No | Yes |
| [Block a friend](#block) on this PC | No | Yes |
| [Invite with one text](#invitations), without a code from the friend first | No | Yes |
| [Several administrators](#several-administrators) in a network, and [managers](#managers) | No, only who made it | Yes |
| [Organic networks](#organic-networks), that belong to nobody | No | Yes |
| A [domain](#a-domain-to-meet-again) to meet again when both addresses changed | No | Yes |
| [Tor as a meeting point](#tor-as-a-meeting-point): the same without a domain, and invitations without your IP address | No | Yes |
| [Voice messages](#voice-messages) in the chat | Taken out in 0.24.0 | Yes |
| [Menus in the terminal](#in-the-terminal) | No | Yes |
| [On a server](#on-a-server), without a window and always on | No | Yes |
| Who owns a network, and how each friend is connected | In Properties | Also in the list, with small signs |
| The picture of a shared screen is made by | The processor | [The graphics card](#screens-by-the-graphics-card), between two Enlaces |
| A shared screen starts with | Full | Balanced, which leaves room for games and calls |
| Windows | Yes | Frozen, use Elo |
| Updates come from | Kxinha | JumperLuko, with another key |

Everything else is the same: [networks, invitations, connections, calls, groups and screens](docs/elo.md).

### Ports for one friend or one network

With **Protect this PC** on, which is the default, friends reach only the ports in **Settings → Network**. That list is for everybody. To give something to one friend, such as a game server, right click the friend and choose **Ports for this friend…**. The same line on a network is for all who are in it.

- **Only for** this friend: ports that nobody else gets, for good or for a time that you choose. Write the ports yourself, as `25565` or `7777-7780`, for TCP, UDP or both. The program that uses the port has to be on in your PC.
- **Use the general list**: turn it off and only the ports above get in, or none. That holds also with **Protect this PC** off, and games on the network do not see your PC either.

A friend is one PC with one address, so who is in two of your networks has what both allow. What you choose for the friend is stronger than the network: use it to hold somebody back.

When you close a port, who is using it at that moment is cut off. Files, calls and screens that were accepted go on. Chat, calls, files and `ping` do not depend on any of this. Who has ports of their own shows up in **Settings → Network**.

<p align="center">
  <img src="docs/images/enlace/ask.png" width="330" alt="The other half of the window: what is open for you on the PC of the friend, and the request for one more port">
  &nbsp;&nbsp;
  <img src="docs/images/enlace/asked.png" width="260" alt="The request in the list of friends, with Allow and a button to refuse">
</p>

The other half of the window, **PC of** your friend, shows what is open for you there, and asks for more, also for a time. Your friend gets a notice, and the request shows up in the list of friends with **Allow** and a button to refuse. Nothing opens by itself. After a refusal the same friend is not heard about it for 10 minutes.

### Block

To have nothing to do with somebody who is in a network of yours, right click the friend and choose **Block…**. It is only on your PC: no messages, calls, files, remote access, `ping` or ports between the two of you, and that friend sees you as offline. The others notice nothing. The name stays in the list as **Blocked on this PC**, and a right click on it undoes that.

### Invitations

You send one text, and your friend pastes it in **Join**. Nothing has to come back: the request to get in shows up on your PC, with the name and the photo, and nobody is in before you press **Accept**.

- **It works with Enlace and with Elo.** Your IP address and the name of the network are in the text, and somebody who knows how can read them. Send it only to who will join.
- **With a PIN**, only who knows its four digits can ask. It is off until you turn on **Ask for a PIN**. Say it in another way than the text, as in a phone call. Your PC looks at it: a wrong one is not shown to you, and after 10 of them the invitation stops working (30 when it is for many people). It does not hide your IP address, because four digits are too few to close a text: a computer goes through all of them in no time. Your friend needs Enlace 1.4.0.
- **For one person**, it works once and for one hour. **For many people**, it lasts 24 hours. You can choose 1 hour, 24 hours or 7 days for both. Up to four invitations can be open in each network, and you can see or cancel them in **Invite friends**.
- **A text that got around lets nobody in by itself.** Whoever has it can only ask, at most four people of one invitation wait at a time, and only two from the same address.
- **To hide your IP address too**, turn on **Hide my IP address (Tor)**: [the text has a place inside Tor](#tor-as-a-meeting-point) in its stead. Or use the way of Elo, behind **My friend sent me a code…**: your friend sends a code first, and the invitation that you send back can be opened only on that PC.

When the router of who invites lets nobody in, the request does not arrive by itself. After 15 seconds your friend sees a reply code to send you, as in Elo.

### Several administrators

A network does not have to depend on one PC. Right click a friend in a network of yours and choose **Make administrator…**. That friend can then do all that you do: invite, accept and remove people, and change the name, also while your PC is off. Everybody sees a crown on each administrator.

- **There is no way back.** No administrator can take out another one: each one only leaves alone. What keeps this rule is the program, and not the encryption, because all of them have the key of the network. Somebody with a changed program could break it, and then the way out is another network. Choose who you trust.
- **You can leave**, and the network goes on. The last administrator can choose **Hand over and leave**, or delete the network for everybody.
- **Two may decide at the same time**, also without a connection between them. When they meet, or meet somebody who met the other, both decisions are joined. Between letting somebody in and taking the same person out, taking out wins. It can happen that this person needs a new invitation.
- **The friend needs Enlace 1.3.0** to be an administrator. The others can have Elo: for them it is the same network as always. An administrator who goes back to Elo is a member there, and gets the crown again with Enlace.

### Managers

A manager helps while you are away, and does not get the key of the network. Right click a friend in a network of yours and choose **Make manager…**. You choose what this friend may do, and can change it or take it back at any time:

- **Invite and accept** new people. Who was taken out of the network before comes back only by an administrator.
- **Remove people**, but not an administrator or another manager.

What a manager decides counts at once when an administrator is online: the PC of the administrator writes it in the list without asking. While there is none, the friends with Enlace already follow it, and the new friend shows up as **Waiting for an administrator**. Friends with Elo see it when an administrator comes back. If you take the post back before that, what still waits is gone, and who was already in the list stays. Up to 20 people can wait for each manager.

A manager needs Enlace 1.4.0, and so does the administrator who makes one. A manager has a crown that is only drawn as a line.

### Organic networks

In **New network** you choose the type. A **private** network is yours, as in Elo. An **organic** one belongs to everybody in it, for friends of friends:

- **Every member invites and accepts** new people, as in [Invitations](#invitations).
- **Nobody removes anybody or changes the name**, not even who began it. Each one only leaves alone. It ends when the last one leaves.
- The list says who invited each friend. Three linked dots mark the network, in the place of the crown.

You may not know everybody in it, so you choose who your PC connects with, when you join and later in **Who connects with me…**:

- **Everybody**, when you change nothing. They get your IP address, as in the other networks.
- **Only who I allow**. You connect with who invited you, and the others are in the list with a button, **Allow**. Your friends do not pass your IP address to who you did not allow. The two sides have to want the connection.

The ports that you opened for everybody do not count for an organic network, until you turn them on in **Ports for this network…**, and its notices begin turned off. Somebody that bothers you can be [blocked](#block).

There is no list with an owner that signs it. Each PC keeps a line for every member, signed by who let that person in, so two groups that did not see each other for a while put theirs together, and nobody can write that another one left. It holds up to 255 people, and each one lets in up to 32. All of them need Enlace 1.5.0.

### A domain to meet again

Friends find each other by the last address that each had, or by a friend who is connected to both. When two PCs were off and both addresses changed, there is nothing to begin with. A domain on one side is enough: the other one asks for it, and connects.

1. Have a domain that follows the address of your PC, of [DuckDNS](https://www.duckdns.org) or any other. Your router or a small program keeps it up to date, not Enlace.
2. Write it in **Settings, P2P, Domain**. Enlace says whether it gives the address of this PC.
3. That is all. Your friends get it over the tunnel the next time that you are connected, and look it up only while you are missing.

It also needs a way in: a port open in the router, which Enlace asks for by itself, or IPv6. It does not help behind a provider that shares one IPv4 among its customers, when there is no IPv6 either.

**Whoever has your domain can see your IP address at any time**, also after leaving the network. In an organic network it only goes to who invited you, who you let in and who you allowed. A friend with Elo, or with an Enlace before 1.6.0, does not get it.

### Tor as a meeting point

[Tor](https://www.torproject.org) carries a few kilobytes between two PCs that cannot reach each other yet, so that they find the direct way. **Your traffic never goes over it**: chat, calls, files and games are as fast as before. Both uses are off until you want them, and need the program `tor` of the system on both PCs (`sudo dnf install tor`, or `apt`) and Enlace 1.8.0. The service that the package brings does not have to be on: Enlace starts one for itself, and ends it.

**Friends who lost each other.** Turn on **Settings, P2P, Find friends again over Tor**, and your friend does the same. When both addresses changed, each one tells the new one to the other inside Tor, and they connect. It needs no domain and no open port. Each pair of friends has a place of its own, that both work out from the key that they share: nobody else can find it, and it leads nowhere when you are no friends any more.

**An invitation without your IP address.** In **Invite friends** turn on **Hide my IP address (Tor)**. The text has a place inside Tor in the stead of your address, only for that invitation. The request comes from there, also when no router lets anything in, and does not say where your friend is either. Who gets the text by accident learns the name of the network and yours, and not where you are. It can have a PIN, and works in organic networks.

- When you **accept**, the two PCs tell each other their addresses, because they connect directly. This does not hide your IP address from your friends.
- Your Internet provider can see that this PC uses Tor. In a network that blocks Tor it does not work.
- It costs nothing while nobody is missing and no such invitation is open. Then `tor` takes some 50 MB of memory and almost no processor. For a friend who is missing it is open during the first hour, and after that for two minutes in each quarter of an hour, or in each hour after a day. For an invitation, while it is good.
- An invitation takes from some seconds to a minute to get there. Keep your PC on.

### Screens by the graphics card

VP9, which Elo uses for a shared screen, is made by the processor. Between two Enlaces 1.7.0 the graphics card makes the picture: AV1, or HEVC on a card without it. That is measured on one PC, a Ryzen 7 5700X3D with a Radeon RX 7600 XT, where 100% is one core:

| Sharing | VP9, by the processor | AV1, by the card |
|---|---|---|
| 1080p at 60 fps | 183% | 9% |
| 1440p at 60 fps | 317% | 13% |
| 1080p at 120 fps | 360% | 17% |

It uses as much of the Internet as before, and looks a little better with it. H.264 would look worse than VP9, so a card that only makes that one is not used.

Nothing has to be chosen. It needs a driver with VA-API, which Mesa has for AMD and Intel; some systems, such as Fedora, only bring AV1 in it, and HEVC comes from another package. The driver of NVIDIA does not make pictures that way, and there it goes on with VP9, as with a friend who has Elo or an older Enlace, and in a group with one of them. The line over the screen says which one is in use, and the switch is in **Settings → General**.

`elo-card`, a program of its own, talks to the driver, and runs only while a screen needs it. If the driver fails, the processor takes over in the same picture. A card that stops answering, even once, stays off until you turn it on again in the settings: when a card hangs the system may have to reset it, and your session can end with it. What a friend sends is opened there without your files and without the network, or in `elo-media`, which may do even less.

### Voice messages

With nothing written in the chat, the microphone takes the place of the arrow. Click it, speak, and press `Enter` or the arrow. `Esc` throws it away, and the pause button lets you hear it before it goes. Up to 5 minutes, about 150 kB for each one, for a friend or for a group.

Your friend presses play, and only then it is downloaded, into a folder that Enlace empties later. You see when it was heard, and can take it back before that. It can play 1.5 or 2 times as fast with the same voice, and the next one plays by itself when it comes right after. The microphone and the noise reduction are those of the calls.

## With friends who have Elo

Everybody can be in the same network. Enlace speaks the language of Elo, and what only Enlace knows goes in a message that Elo skips.

| | A friend with Elo | A friend with Enlace |
|---|---|---|
| Networks, invitations, direct connection, relay | Yes | Yes |
| Invitation with a PIN | No, but without one it works | Yes, from 1.4.0 on |
| Chat, files, calls, groups, shared screens | Yes | Yes |
| Ports for that friend, for a time, and block | Yes, the rules are on your PC | Yes |
| Ask for a port, and see what is open there | No, and the window says so | Yes |
| Be one of the administrators of a network | No, but all that they decide counts | Yes, from 1.3.0 on |
| Be a manager of a network | No, and what one decides counts when an administrator is online | Yes, from 1.4.0 on |
| Be in an organic network | No | Yes, from 1.5.0 on |
| Find each other again over Tor, or an invitation that hides the IP address | No | Yes, from 1.8.0 on |
| A screen made by the graphics card | No, by the processor as before | Yes, from 1.7.0 on |
| Voice messages | With Elo 0.23.0 yes. With the others it is a sound file to accept and play | Yes |

[A test](tests/compat.sh) puts the official Elo, or the Enlace of before, on one of the PCs, first as a member and then as the owner of the network.

## How to use

1. Press **New network** and give it a name.
2. Press **Create invitation** and send the text to your friend.
3. Your friend presses **Join**, and pastes the text.
4. You see the name and the photo of who asks to get in, and press **Accept**.

Every PC gets a fixed address that starts with `10.66`. Use it in games and programs as you would use an address of your local network. Allow the port of the game only on the PC that hosts it.

[The manual of Elo](docs/elo.md#how-to-use) explains the rest, and it is all valid here: what each sign in the list means, [how the connection is found](docs/elo.md#connection-methods), [the help of a friend](docs/elo.md#help-from-a-friend), [calls](docs/elo.md#voice-calls), [screens](docs/elo.md#screen-sharing), [groups](docs/elo.md#groups), [plugins](docs/elo.md#plugins), [encryption](docs/elo.md#encryption) and [what leaves your PC](docs/elo.md#what-leaves-your-pc).

A crown marks the owner of each network, or all of its administrators, and an empty one its managers. Three linked dots are an [organic network](#organic-networks). The sign before the kind of connection is a house for the same local network, **6** or **4** for IPv6 or IPv4, **T** for TCP, and a bridge when a friend lends the Internet.

## In the terminal

`enlace-cli` opens menus. Move with the arrows or press the number, `Enter` chooses and `q` goes back. The list of friends is alive while you look at it.

```
 Enlace 1.8.0  ·  server  ·  10.66.241.214

 Connected, 2 of 3 friends online

  1 Requests (1)
  2 Networks and friends
  3 New network
  4 Join a network
  5 Ports open to everybody
  6 Help friends connect
  7 This PC: name, server mode, diagnosis, update
  8 Disconnect
  9 Exit

 arrows or number, Enter chooses, q goes back
```

It invites and joins, answers who asks, opens ports for everybody or only for one friend and for how long, blocks, pauses, measures the delay, and says what may be wrong. It needs [jq](https://jqlang.org), which comes with `enlace-server`. On a desktop install it once: `sudo dnf install jq`, or the same with your package manager.

The same as commands, for scripts. They end with 0 when it worked, and `enlace-cli help` lists all of them:

| Command | What it does |
|---|---|
| `enlace-cli status` | Networks and friends |
| `enlace-cli new NAME`, `enlace-cli invite NET` | A network, and an invitation. `many` at the end is for more than one person, `pin` asks for a PIN, and `tor` hides your IP address |
| `enlace-cli join INVITATION`, or with the PIN after it | Use one |
| `enlace-cli domain NAME` | The [domain](#a-domain-to-meet-again) of this PC. Alone it says where it points, and `off` takes it away |
| `enlace-cli tor on` | [Tor](#tor-as-a-meeting-point), to find friends again. Alone it says how it is, and `off` turns it off |
| `enlace-cli organic NAME`, `enlace-cli people NET` | A network that belongs to nobody, and who is in one. `only` after it: connect only with who I allow, with `let` and `unlet` |
| `enlace-cli code`, `enlace-cli invite NET CODE` | My code, and an invitation only for the code of a friend |
| `enlace-cli requests`, `enlace-cli accept` | Who wants to get in or wants a port, and yes to them |
| `enlace-cli allow tcp/22`, `enlace-cli allow tcp/22 WHO 60` | A port for everybody, or for one friend or network, here for 60 minutes |
| `enlace-cli check` | What may be wrong |

`elod` is still there with [its own commands](docs/elo.md#command-line), for everything that the service understands. `elod --help` has those of Enlace too.

## On a server

```sh
curl -fsSL https://raw.githubusercontent.com/JumperLuko/Enlace/main/install.sh | sh
enlace-cli
```

On a PC without a desktop the installer chooses `enlace-server`: only the service and `enlace-cli`, and nothing of Qt. It starts with the PC and stays on, also when nobody is logged in. To change from the version with the window, run the installer with `ENLACE_SERVER=1`. Networks and friends stay.

- **To join the network of a friend**: `enlace-cli`, **Join a network**, and paste the invitation.
- **Ports**: friends reach nothing until you allow it. For SSH only to yourself, choose your other PC in **Networks and friends**, then **Ports only for this friend**, and `tcp/22`.
- **Firewall**: with firewalld or ufw, Enlace opens its own port. If the provider has a firewall outside, `enlace-cli check` says which UDP port to let in. Without it a connection is still found, because Enlace also calls out.
- **Who may give orders**: root, and whoever is logged in, also over SSH.
- **On a desktop PC**, `enlace-cli server on` does the same for the version with the window, and `server off` undoes it.
- **In a container** (LXC, Docker), the PC outside needs the modules `wireguard` and `vxlan`, and the container needs `NET_ADMIN`. OpenVZ does not work.

## Updates

When there is a new version, a notice shows up in the main window. Select **Update** and approve the prompt of the system. You can also turn the check off, or do it yourself, in **Settings → About**. In the terminal it is `enlace-cli update`.

Enlace looks only in this repository. The list of the files of each version is signed with a key that is only on the PC of JumperLuko, and the public half is inside Enlace. If somebody breaks into GitHub and publishes a changed package, Enlace refuses it. GitHub compiles the packages [in the open](https://github.com/JumperLuko/Enlace/actions), and has no key.

[CHANGELOG.md](CHANGELOG.md) says what each version changes.

## Limits

- **Nobody outside the project has audited it**, and the same is true for Elo.
- **Your friend finds out your IP address**, as in every direct connection. Use it with people you know.
- **An organic network has nobody to clean it.** Who disappears without leaving stays in the list, a member can let in whoever it wants, and that your address is not passed on depends on the program of your friends. Who allows only the one that invited them stays alone when that one leaves.
- **Some pairs of networks cannot connect directly.** [A friend who accepts can carry the traffic](docs/elo.md#help-from-a-friend).
- **Going back to Elo** forgets the organic networks and the ports of each friend: who was held back has the general list again, and who was blocked is back.
- **It is not a VPN to hide on the Internet.** Your browsing keeps going out through your own provider.

## Build and test

You need a C and C++ compiler, Rust 1.75 or newer (`cargo`), `make`, `pkg-config`, `curl`, `sha256sum`, `nasm`, `perl`, `meson`, `ninja`, and the development files of Qt 6 (Widgets and DBus), libopus, libpipewire and zlib. With `patch` and the ones of libdrm it also builds `elo-card`, for [the graphics card](#screens-by-the-graphics-card).

```sh
make
sudo make install
sudo systemctl enable --now elo.socket
```

A copy installed this way does not update itself. On Fedora the packages are `gcc gcc-c++ cargo make pkgconf curl nasm perl meson ninja-build qt6-qtbase-devel opus-devel pipewire-devel zlib-devel patch libdrm-devel`.
The tests also need `nftables iproute iputils python3 libasan libubsan`, those of the windows `ffmpeg` and the development files of its libavcodec, and the lints of Rust `clippy`.

| Test | What it checks |
|---|---|
| `make quick` | Only what your change can break, in a minute or two. `tests/quick.sh chat t_wg` picks the tests by hand |
| `make check-rust` | The [part in Rust](rust/README.md): the lints, damaged bytes, and that nothing in it can panic |
| `make check` | The connection lab: private networks with routers of several kinds, no root needed. Includes the window, clicked from start to end |
| `tests/compat.sh` | Enlace and the official Elo in the same network, on both sides |
| `tests/distros.sh` | Install over Elo, use, update and remove, in each distro. With `SERVER=1`, the same for a server that is turned off and on |
| `tests/gnome.sh` | The window in a real GNOME, clicked |

[The others](docs/elo.md#tests) are the ones of Elo.

### Release

1. Change `ENLACE_VERSION` in [`src/enlace.h`](src/enlace.h), write [CHANGELOG.md](CHANGELOG.md) and push to `main`. GitHub [builds the packages](.github/workflows/build.yml) and leaves them in the branch `build`.
2. On the PC with the key, `packaging/release.sh` downloads them, checks that they come from that commit, signs the list and publishes it in the branch `updates`.

## How Enlace follows Elo

The files of the service stay as close as possible to the ones of Elo. What is ours lives in files of its own, with few lines in the others: [`access.h`](src/access.h), [`access_ask.h`](src/access_ask.h), [`access_ui.h`](src/access_ui.h), [`compat.h`](src/compat.h) and [`enlace.h`](src/enlace.h). [`packaging/sync.sh`](packaging/sync.sh) brings a new version of Elo in. GitHub [looks for one every day](.github/workflows/elo.yml), tries the compatibility with it and opens an issue here.

Enlace tells your friends the version of the Elo inside, so everybody knows which functions the two sides have. If Elo changes the way it talks, `compat.h` is where Enlace keeps both ways.

## License and credits

[GPL-3.0-or-later](LICENSE), the license of Elo. **Created by Kxinha, https://github.com/Kxinha/Elo-VPN**, copyright (C) 2026 Kxinha. This is a changed version: JumperLuko has changed it since December 29, 2026, and the history of this repository shows each change.

You can use, change and share it. If you share it, changed or not, the source code has to stay open under the same license, and the credit to Kxinha with the link to his repository has to stay, in the source and in the About screen. That is an additional term under section 7(b) of the GPL, written at the end of [LICENSE](LICENSE).

Monocypher has its [own license](vendor/LICENCE.md), and the library of Rust [too](rust/LICENSE.core). The window contains libvpx, libyuv and RNNoise (BSD 3 clause). `elo-media` contains FFmpeg (LGPL 2.1 or later) and dav1d (BSD 2 clause), both built from the unchanged source by [`packaging/media.sh`](packaging/media.sh). `elo-card` contains FFmpeg too, with [one small change](packaging/card-rate.patch), built by [`packaging/card.sh`](packaging/card.sh). The sounds are made from the [Versilian Community Sample Library](https://github.com/sgossner/VCSL) (CC0).
