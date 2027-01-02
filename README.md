# Enlace

**A private network between friends, with no company in the middle. Made for Linux.** Enlace joins computers in different homes as if they were on the same local network, to play, share files or reach any service. The connection goes straight from one PC to the other, encrypted with WireGuard. It also has chat, voice messages, calls and screen sharing.

<p align="center">
  <img src="docs/images/enlace/window.png" width="270" alt="Main window with two networks and the friends of each one, and a crown on the owner">
  &nbsp;
  <img src="docs/images/enlace/access.png" width="300" alt="Window of the access of one friend, with a port open for good and another one for one hour">
  &nbsp;
  <img src="docs/images/enlace/voice.png" width="280" alt="Chat with voice messages, one of them playing 1.5 times as fast">
</p>

- [Linux first](#linux-first)
- [Install](#install)
- [What it does](#what-it-does)
- [How to use](#how-to-use)
- [In the terminal](#in-the-terminal)
- [On a server](#on-a-server)
- [Updates](#updates)
- [Limits](#limits)
- [Build and test](#build-and-test)
- [Origin and license](#origin-and-license)

## Linux first

Enlace is made for Linux and tested on Linux. That is where the work goes.

**There is no Enlace for Windows yet**, nor for phones. Everybody in your networks needs a PC with Linux.

## Install

| You want | Command |
|---|---|
| Install or update | `curl -fsSL https://raw.githubusercontent.com/JumperLuko/Enlace/main/install.sh \| sh` |
| A certain version | `curl -fsSL https://raw.githubusercontent.com/JumperLuko/Enlace/main/install.sh \| ENLACE_VERSION=2.5.1 sh` |
| [For a server](#on-a-server), chosen by itself when there is no desktop | `curl -fsSL https://raw.githubusercontent.com/JumperLuko/Enlace/main/install.sh \| ENLACE_SERVER=1 sh` |
| Remove, keep networks and keys | `curl -fsSL https://raw.githubusercontent.com/JumperLuko/Enlace/main/install.sh \| sh -s -- uninstall` |
| Remove everything | `curl -fsSL https://raw.githubusercontent.com/JumperLuko/Enlace/main/install.sh \| sh -s -- uninstall --purge` |

**Coming from Enlace 1?** 2.0.0 is another network, and begins from zero: make your networks again, and invite your friends again. It does not connect to an Enlace before it, so everybody updates. Use the command above to go from 1 to 2, and not the button of the window: that one installs it too, but says at the end that it failed. What you had before stays in `/var/lib/elo`. Only the official Elo reads it, if you install it.

The installer picks the package of your system (`.rpm`, `.pkg.tar.zst` or `.deb`), checks its SHA256, checks the signature of the release when OpenSSL 3 is present, and hands the package to your package manager. The packages are also in the [`updates` branch](https://github.com/JumperLuko/Enlace/tree/updates).

You need a 64 bit x86 PC, systemd, and a kernel with WireGuard and VXLAN, which Fedora, Arch, Debian, Ubuntu and openSUSE have. On GNOME the tray icon needs the AppIndicator extension. Without it, open Enlace from the menu of applications.

## What it does

- **A network between PCs in different homes**, as if they were on the same one. The connection goes straight from one PC to the other, over IPv6, IPv4 or TCP, and when nothing opens a friend can carry it.
- **Games find each other** on the network, also the ones that look for a match by themselves.
- **Chat, [voice messages](#voice-messages), calls, groups, files and shared screens**, with [the graphics card](#screens-by-the-graphics-card) making the picture. A friend that you allow can also use your PC.
- **Conversations stay on your PC**, [until you clear them or turn it off](#saved-conversations).
- **You say who reaches what**: [ports for everybody, for one friend or for one network](#ports-for-one-friend-or-one-network), for good or for a time, and a way to [block somebody](#block).
- **[A port of your PC can go on to another PC](#ports-that-go-on-to-another-pc)**, so a friend reaches the printer of your home, or a console of your home reaches the server of a friend.
- **[One text invites](#invitations)**, for one person or for many, with a PIN if you want. And you see who asks before anybody gets in.
- **Networks that do not depend on one person**: with [several administrators](#several-administrators) and [managers](#managers), or [organic](#organic-networks), that belong to nobody.
- **Friends find each other again** when both addresses changed, by [a domain](#a-domain-to-meet-again) or [inside Tor](#tor-as-a-meeting-point). Tor also makes invitations without your IP address.
- **[In the terminal](#in-the-terminal) and [on a server](#on-a-server)**, without a window and always on.

[The manual](docs/elo.md) explains networks, connections, calls, groups and screens in detail.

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

### Containers and virtual machines

The system can send a port of your PC on to a network inside of it, as Docker, Podman and libvirt do with the ports of a container or a virtual machine. What comes to such a port passes through your PC, and Enlace holds it, also when the port is allowed. To open one:

- **Let pass**, beside the list of ports in Settings, Network, or in the ports of a friend or of a network. When you allow a port that the system sends on, Enlace notices it and asks. A port that is allowed and held says so in the list.
- It follows the port: the same friends, the same time limit, and closing the port ends it. The program in there sees the address of your friend, and any port number works, also 80.
- **Block passage to other networks**, in Settings, Network, is on. Turned off, your friends reach every port that the system sends on, also the ones that are not in the list. Who has only ports of their own, and organic networks, stay out.

Nobody in there can call your friends. The firewall of the system still has its say: Docker and the others open their own ports in it. It is only for ports that this PC redirects: for a device of your home, see below. In a terminal, `enlace-cli pass PORT` and `enlace-cli passage`.

### Ports that go on to another PC

In Settings, Network, **Forward ports to another PC**, or in `enlace-cli`. Who connects to a port of your PC gets to another place, that your PC reaches:

| You choose | To do what |
| --- | --- |
| A friend, or all of them → `192.168.0.20:8080` | Friends use a device of your home that has no Enlace: a camera, a NAS, a server |
| A network of this PC, as `192.168.0.0/24` → a friend | A phone, a TV or a console of your home reaches the server of your friend, by the address of your PC |
| A friend → a port of this PC | The friend uses a container, or a program that only answers to this PC. The window lists the ports that are open here |

- **One port or a row of them**, up to 64, as `7777-7780`, for TCP, UDP or both, for good or for a time. The port here is from 1024 on, and there it can be any. Up to 16 of these at the same time.
- **Only who you chose gets in**, and the list shows who is using each one. Turned off or removed, who is using it is cut off.
- **The program at the end sees only your PC.** It gets everybody as if they were you, so a block by address there blocks all of them. If the end is the PC of a friend, tell them first.
- **It works where you write an address.** A game that only looks for matches by itself does not find them through here.
- **A port that only this PC reaches** (`127.0.0.1`) asks you once more, because such programs often have no password.
- **For a network of your home**, the firewall of your PC may need the port too. Fedora Workstation already lets these numbers in; elsewhere, `sudo firewall-cmd --add-port=8000/tcp` or `sudo ufw allow 8000/tcp`. In another house, with another network, the rule waits and opens nothing.

Your friends need nothing new. A small program without any privilege carries the data, and only runs while one of these is on.

### Block

To have nothing to do with somebody who is in a network of yours, right click the friend and choose **Block…**. It is only on your PC: no messages, calls, files, remote access, `ping` or ports between the two of you, and that friend sees you as offline. The others notice nothing. The name stays in the list as **Blocked on this PC**, and a right click on it undoes that.

### Invitations

You send one text, and your friend pastes it in **Join**. Nothing has to come back: the request to get in shows up on your PC, with the name and the photo, and nobody is in before you press **Accept**.

- **Your IP address and the name of the network are in the text**, and somebody who knows how can read them. Send it only to who will join.
- **With a PIN**, only who knows its four digits can ask. It is off until you turn on **Ask for a PIN**. Say it in another way than the text, as in a phone call. Your PC looks at it: a wrong one is not shown to you, and after 10 of them the invitation stops working (30 when it is for many people). It does not hide your IP address, because four digits are too few to close a text: a computer goes through all of them in no time.
- **For one person**, it works once and for one hour. **For many people**, it lasts 24 hours. You can choose 1 hour, 24 hours or 7 days for both. Up to four invitations can be open in each network, and you can see or cancel them in **Invite friends**.
- **A text that got around lets nobody in by itself.** Whoever has it can only ask, at most four people of one invitation wait at a time, and only two from the same address.
- **To hide your IP address too**, turn on **Hide my IP address (Tor)**: [the text has a place inside Tor](#tor-as-a-meeting-point) in its stead. Or use the other way, behind **My friend sent me a code…**: your friend sends a code first, and the invitation that you send back can be opened only on that PC.

When the router of who invites lets nobody in, the request does not arrive by itself. After 15 seconds your friend sees a reply code to send you.

### Several administrators

A network does not have to depend on one PC. Right click a friend in a network of yours and choose **Make administrator…**. That friend can then do all that you do: invite, accept and remove people, and change the name, also while your PC is off. Everybody sees a crown on each administrator.

- **There is no way back.** No administrator can take out another one: each one only leaves alone. What keeps this rule is the program, and not the encryption, because all of them have the key of the network. Somebody with a changed program could break it, and then the way out is another network. Choose who you trust.
- **You can leave**, and the network goes on. The last administrator can choose **Hand over and leave**, or delete the network for everybody.
- **Two may decide at the same time**, also without a connection between them. When they meet, or meet somebody who met the other, both decisions are joined. Between letting somebody in and taking the same person out, taking out wins. It can happen that this person needs a new invitation.

### Managers

A manager helps while you are away, and does not get the key of the network. Right click a friend in a network of yours and choose **Make manager…**. You choose what this friend may do, and can change it or take it back at any time:

- **Invite and accept** new people. Who was taken out of the network before comes back only by an administrator.
- **Remove people**, but not an administrator or another manager.

What a manager decides counts at once when an administrator is online: the PC of the administrator writes it in the list without asking. While there is none, the friends already follow it, and the new friend shows up as **Waiting for an administrator**. If you take the post back before that, what still waits is gone, and who was already in the list stays. Up to 20 people can wait for each manager.

A manager has a crown that is only drawn as a line.

### Organic networks

In **New network** you choose the type. A **private** network is yours. An **organic** one belongs to everybody in it, for friends of friends:

- **Every member invites and accepts** new people, as in [Invitations](#invitations).
- **Nobody removes anybody or changes the name**, not even who began it. Each one only leaves alone. It ends when the last one leaves.
- The list says who invited each friend. Three linked dots mark the network, in the place of the crown.

You may not know everybody in it, so you choose who your PC connects with, when you join and later in **Who connects with me…**:

- **Everybody**, when you change nothing. They get your IP address, as in the other networks.
- **Only who I allow**. You connect with who invited you, and the others are in the list with a button, **Allow**. Your friends do not pass your IP address to who you did not allow. The two sides have to want the connection.

The ports that you opened for everybody do not count for an organic network, until you turn them on in **Ports for this network…**, and its notices begin turned off. Somebody that bothers you can be [blocked](#block).

There is no list with an owner that signs it. Each PC keeps a line for every member, signed by who let that person in, so two groups that did not see each other for a while put theirs together, and nobody can write that another one left. It holds up to 255 people, and each one lets in up to 32.

### A domain to meet again

Friends find each other by the last address that each had, or by a friend who is connected to both. When two PCs were off and both addresses changed, there is nothing to begin with. A domain on one side is enough: the other one asks for it, and connects.

1. Have a domain that follows the address of your PC, of [DuckDNS](https://www.duckdns.org) or any other. Your router or a small program keeps it up to date, not Enlace.
2. Write it in **Settings, P2P, Domain**. Enlace says whether it gives the address of this PC.
3. That is all. Your friends get it over the tunnel the next time that you are connected, and look it up only while you are missing.

It also needs a way in: a port open in the router, which Enlace asks for by itself, or IPv6. It does not help behind a provider that shares one IPv4 among its customers, when there is no IPv6 either.

**Whoever has your domain can see your IP address at any time**, also after leaving the network. In an organic network it only goes to who invited you, who you let in and who you allowed.

### Tor as a meeting point

[Tor](https://www.torproject.org) carries a few kilobytes between two PCs that cannot reach each other yet, so that they find the direct way. **Your traffic never goes over it**: chat, calls, files and games are as fast as before. Both uses are off until you want them, and need the program `tor` of the system on both PCs (`sudo dnf install tor`, or `apt`). The service that the package brings does not have to be on: Enlace starts one for itself, and ends it.

**Friends who lost each other.** Turn on **Settings, P2P, Find friends again over Tor**, and your friend does the same. When both addresses changed, each one tells the new one to the other inside Tor, and they connect. It needs no domain and no open port. Each pair of friends has a place of its own, that both work out from the key that they share: nobody else can find it, and it leads nowhere when you are no friends any more.

**An invitation without your IP address.** In **Invite friends** turn on **Hide my IP address (Tor)**. The text has a place inside Tor in the stead of your address, only for that invitation. The request comes from there, also when no router lets anything in, and does not say where your friend is either. Who gets the text by accident learns the name of the network and yours, and not where you are. It can have a PIN, and works in organic networks.

- When you **accept**, the two PCs tell each other their addresses, because they connect directly. This does not hide your IP address from your friends: for that there is [Ultra private](#ultra-private).
- Your Internet provider can see that this PC uses Tor. In a network that blocks Tor it does not work.
- It costs nothing while nobody is missing and no such invitation is open. Then `tor` takes some 50 MB of memory and almost no processor. For a friend who is missing it is open during the first hour, and after that for two minutes in each quarter of an hour, or in each hour after a day. For an invitation, while it is good.
- An invitation takes from some seconds to a minute to get there. Keep your PC on.

### Ultra private

**Settings, General, Ultra private** is another profile, where everything between you and your friends goes inside [Tor](https://www.torproject.org), and nobody in a network learns your IP address, not even your friends. It has its own key, name, photo, networks and allowed ports, so nobody can tell that it is you, unless you say so: choose another name. Only one profile is on at a time. The common networks are off meanwhile, and come back as they were when you leave.

It needs the program `tor` of the system and Enlace 2.4.0 on both PCs, and both have to be in Ultra private: its invitations only work there, and the ones of the common networks do not.

- **If Tor stops, the connection stops.** Nothing is tried another way. Two locks see to that: the service does not send anything but to Tor, and the firewall of the PC throws away what would get out, also when it comes from WireGuard itself. In the same way a friend cannot find out which other addresses this PC has, and the names that a Linux announces by itself do not get to the friends.
- **What works:** chat, group chat, voice messages, files, ports for a friend or a network, organic networks, managers. Measured over the real Tor, between two services on one PC: connected in 18 to 40 seconds, half a second to the friend and back, some 4 Mbit/s.
- **What is off,** because it would leave another way, stay written, or come too late: calls, screen sharing and remote access, ports that go on to another PC or to containers, help for friends and the relay, the port in the router, the domain, finding games, saved conversations, and the search for a new version. Leave the mode to update.
- **What it does not do:** it does not hide from your provider that this PC uses Tor, and it is no promise of anonymity: nobody audited it. Your browser and your other programs go out as always. A program that you let a friend reach may tell who you are by itself. And who sees both of your profiles come and go at the same moments can guess that they are one.
- While it is on, `tor` takes some 50 MB of memory. Off, it costs nothing.

In the terminal: `enlace-cli ultra on NAME`, `enlace-cli ultra off`.

### Screens by the graphics card

The graphics card makes the picture of a shared screen: AV1, or HEVC on a card without it. Where it cannot, the processor makes VP9. Measured on one PC, a Ryzen 7 5700X3D with a Radeon RX 7600 XT, where 100% is one core:

| Sharing | VP9, by the processor | AV1, by the card |
|---|---|---|
| 1080p at 60 fps | 183% | 9% |
| 1440p at 60 fps | 317% | 13% |
| 1080p at 120 fps | 360% | 17% |

It uses as much of the Internet as before, and looks a little better with it. H.264 would look worse than VP9, so a card that only makes that one is not used.

Nothing has to be chosen. It needs a driver with VA-API, which Mesa has for AMD and Intel; some systems, such as Fedora, only bring AV1 in it, and HEVC comes from another package. The driver of NVIDIA does not make pictures that way, and there it goes on with VP9, as in a group with somebody whose PC cannot open the other two. The line over the screen says which one is in use, and the switch is in **Settings → General**.

`enlace-card`, a program of its own, talks to the driver, and runs only while a screen needs it. If the driver fails, the processor takes over in the same picture. A card that stops answering, even once, stays off until you turn it on again in the settings: when a card hangs the system may have to reset it, and your session can end with it. What a friend sends is opened there without your files and without the network, or in `enlace-media`, which may do even less.

In GNOME the picture of the screen also comes from the card, as OBS takes it, and not through plain memory: GNOME does not have to paint everything a second time, and windows that an extension bends are whole. `enlace-grab` reads it, with OpenGL, and the part of the card that compresses has nothing to do with it. It needs a driver of Mesa. Without one, or when something goes wrong, the picture comes in plain memory, and after a driver that crashed or hung it stays that way until the next version of Enlace.

### Saved conversations

Messages with friends and with groups stay on this PC, so you can read them later, also with the friend away. The day is beside the time of what was said before today.

- **To turn it off:** Settings, General, **Save conversations**. It stops at once, and asks whether to delete what was saved too.
- **To clear one:** **Clear conversation…** in the Properties of the friend, or in the menu of the network. It clears only your side: your friend has a copy, and decides about it.
- **What stays:** the text, the time, the name, and of a file its name and where you saved it. Screens, calls and remote access do not. The last 500 messages of each conversation.
- **Leaving a network** takes its conversation along, and the ones with who is no longer your friend. A network that you only turn off keeps them.
- **Who can read it:** the service and the administrator of this PC. It is not encrypted there: for a PC that gets stolen, use an encrypted disk.

In a terminal, `enlace-cli history` says whether it is on, with `on`, `off`, `erase` and `clear WHO`.

### Voice messages

With nothing written in the chat, the microphone takes the place of the arrow. Click it, speak, and press `Enter` or the arrow. `Esc` throws it away, and the pause button lets you hear it before it goes. Up to 5 minutes, about 150 kB for each one, for a friend or for a group.

Your friend presses play, and only then it is downloaded, into a folder that Enlace empties later. You see when it was heard, and can take it back before that. It can play 1.5 or 2 times as fast with the same voice, and the next one plays by itself when it comes right after. The microphone and the noise reduction are those of the calls.

### How it looks

Enlace is light or dark as your desktop, with its accent colour, and changes with it. In **Settings → General → Look** you choose another way: light or dark, whatever the desktop says, and the manner of GNOME or the one of Plasma. In Plasma it takes the colours of your theme. Enlace asks the desktop through its portal (`xdg-desktop-portal`), and without one it is dark. Screens, pictures and videos have a dark frame always.

## How to use

1. Press **New network** and give it a name.
2. Press **Create invitation** and send the text to your friend.
3. Your friend presses **Join**, and pastes the text.
4. You see the name and the photo of who asks to get in, and press **Accept**.

Every PC gets a fixed address that starts with `10.77`. Use it in games and programs as you would use an address of your local network. Allow the port of the game only on the PC that hosts it.

[The manual](docs/elo.md#how-to-use) explains the rest: what each sign in the list means, [how the connection is found](docs/elo.md#connection-methods), [the help of a friend](docs/elo.md#help-from-a-friend), [calls](docs/elo.md#voice-calls), [screens](docs/elo.md#screen-sharing), [groups](docs/elo.md#groups), [plugins](docs/elo.md#plugins), [encryption](docs/elo.md#encryption) and [what leaves your PC](docs/elo.md#what-leaves-your-pc).

A crown marks the owner of each network, or all of its administrators, and an empty one its managers. Three linked dots are an [organic network](#organic-networks). The sign before the kind of connection is a house for the same local network, **6** or **4** for IPv6 or IPv4, **T** for TCP, and a bridge when a friend lends the Internet.

## In the terminal

`enlace-cli` opens menus. Move with the arrows or press the number, `Enter` chooses and `q` goes back. The list of friends is alive while you look at it.

```
 Enlace 2.5.1  ·  server  ·  10.77.241.214

 Connected, 2 of 3 friends online

  1 Requests (1)
  2 Networks and friends
  3 New network
  4 Join a network
  5 Ports open to everybody
  6 Forward ports to another PC
  7 Help friends connect
  8 This PC: name, server mode, diagnosis, update
  9 Disconnect
    Exit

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
| `enlace-cli ultra on NAME` | [Ultra private](#ultra-private), another profile where everything goes inside Tor. `off` goes back to the common networks |
| `enlace-cli organic NAME`, `enlace-cli people NET` | A network that belongs to nobody, and who is in one. `only` after it: connect only with who I allow, with `let` and `unlet` |
| `enlace-cli code`, `enlace-cli invite NET CODE` | My code, and an invitation only for the code of a friend |
| `enlace-cli requests`, `enlace-cli accept` | Who wants to get in or wants a port, and yes to them |
| `enlace-cli allow tcp/22`, `enlace-cli allow tcp/22 WHO 60` | A port for everybody, or for one friend or network, here for 60 minutes |
| `enlace-cli forward add 8000 192.168.0.20:80 WHO` | A [port that goes on to another PC](#ports-that-go-on-to-another-pc). `forward` alone lists them, and `forward off 1` turns the first one off |
| `enlace-cli check` | What may be wrong |

`enlaced` has [commands of its own](docs/elo.md#command-line), for everything that the service understands. `enlaced --help` lists them.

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

- **Nobody outside the project has audited it.**
- **Your friend finds out your IP address**, as in every direct connection. Use it with people you know.
- **An organic network has nobody to clean it.** Who disappears without leaving stays in the list, a member can let in whoever it wants, and that your address is not passed on depends on the program of your friends. Who allows only the one that invited them stays alone when that one leaves.
- **Some pairs of networks cannot connect directly.** [A friend who accepts can carry the traffic](docs/elo.md#help-from-a-friend).
- **It is not a VPN to hide on the Internet.** Your browsing keeps going out through your own provider.

## Build and test

You need a C and C++ compiler, Rust 1.75 or newer (`cargo`), `make`, `pkg-config`, `curl`, `sha256sum`, `nasm`, `perl`, `meson`, `ninja`, and the development files of Qt 6 (Widgets and DBus), libopus, libpipewire and zlib. With `patch` and the ones of libdrm it also builds `enlace-card`, for [the graphics card](#screens-by-the-graphics-card).

```sh
make
sudo make install
sudo systemctl enable --now enlace.socket
```

A copy installed this way does not update itself. On Fedora the packages are `gcc gcc-c++ cargo make pkgconf curl nasm perl meson ninja-build qt6-qtbase-devel opus-devel pipewire-devel zlib-devel patch libdrm-devel`.
The tests also need `nftables iproute iputils python3 libasan libubsan`, those of the windows `ffmpeg` and the development files of its libavcodec, and the lints of Rust `clippy`.

| Test | What it checks |
|---|---|
| `make quick` | Only what your change can break, in a minute or two. `tests/quick.sh chat t_wg` picks the tests by hand |
| `make check-rust` | The [part in Rust](rust/README.md): the lints, damaged bytes, and that nothing in it can panic |
| `make check` | The connection lab: private networks with routers of several kinds, no root needed. Includes the window, clicked from start to end |
| `tests/compat.sh` | This Enlace and the ones since 2.0.0 in the same network, on both sides |
| `tests/distros.sh` | Install, use, update and remove, in each distro, also over Enlace 1 and beside Elo. With `SERVER=1`, the same for a server that is turned off and on |
| `tests/gnome.sh` | The window in a real GNOME, clicked |
| `tests/grab.sh` | The screen of a real GNOME, by a pretended graphics card and by plain memory, with a window that is bent |

[The others](docs/elo.md#tests) are in the manual.

### Release

1. Change `ENLACE_VERSION` in [`src/enlace.h`](src/enlace.h), write [CHANGELOG.md](CHANGELOG.md) and push to `main`. GitHub [builds the packages](.github/workflows/build.yml) and leaves them in the branch `build`.
2. On the PC with the key, `packaging/release.sh` downloads them, checks that they come from that commit, signs the list and publishes it in the branch `updates`.

## Origin and license

Enlace is a fork of [Elo VPN](https://github.com/Kxinha/Elo-VPN). **Created by Kxinha, https://github.com/Kxinha/Elo-VPN**, copyright (C) 2026 Kxinha: the design and most of the code are his. This is a changed version: [JumperLuko](https://github.com/JumperLuko) has changed it since December 29, 2026, and the history of this repository shows each change. It is a project apart, so report a problem with Enlace [here](https://github.com/JumperLuko/Enlace/issues), and not to Kxinha.

The two do not connect to each other: since its version 0.28.0 the official Elo only connects to the same official Elo. They can be installed and on at the same time on one PC, each with its own networks. For the official Elo in the terminal there is [`elo-cli`](elo-cli/README.md), a file apart.

The license is [GPL-3.0-or-later](LICENSE). You can use, change and share it. If you share it, changed or not, the source code has to stay open under the same license, and the credit to Kxinha with the link to his repository has to stay, in the source and in the About screen. That is an additional term under section 7(b) of the GPL, written at the end of [LICENSE](LICENSE).

Monocypher has its [own license](vendor/LICENCE.md), and the library of Rust [too](rust/LICENSE.core). The window contains libvpx, libyuv and RNNoise (BSD 3 clause). `enlace-media` contains FFmpeg (LGPL 2.1 or later) and dav1d (BSD 2 clause), both built from the unchanged source by [`packaging/media.sh`](packaging/media.sh). `enlace-card` contains FFmpeg too, with [one small change](packaging/card-rate.patch), built by [`packaging/card.sh`](packaging/card.sh). The sounds are made from the [Versilian Community Sample Library](https://github.com/sgossner/VCSL) (CC0).
