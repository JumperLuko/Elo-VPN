# Contributing to Enlace

Fixes are always welcome. Before writing a feature, open an issue and wait for a yes.

- **Linux first.** A change has to work on Linux. The code for Windows that is here is frozen: do not spend time on it, and do not take it out either.
- **Do not break the talk with the Enlace of a friend.** Everybody updates on another day, so all versions from 2.0.0 on understand each other: `tests/compat.sh` has to pass. What is new says first that it is there, in `src/compat.h`, and a friend that does not know it goes on as before.
- **Own things in own files.** Enlace is a fork of [Elo](https://github.com/Kxinha/Elo-VPN), and a fix of a mistake that both have is worth bringing in. So the files that came from there keep their names and their shape, with as few lines as possible of ours (`elod.c`, `elo.h` and the build have the old name, and what is installed has the new one), and each new thing lives in these:
  - the service: `src/own_svc.h`, called from one line at each moment of `src/elod.c` ([`src/own.h`](src/own.h) says which);
  - who is in a network, when it has several administrators: `src/council.h` and `rust/src/council.rs`, and for the managers `src/manager.h` and `rust/src/desk.rs`. `tests/sim_council.c` plays hundreds of networks where they decide apart, and has to pass;
  - the invitations that are one text: `src/ticket.h`. `tests/fuzz_ticket.c` does what somebody could with a text that got around;
  - what the system sends on to a network inside of this PC, as containers: `src/passage.h`, and `src/passage_ui.h` for the window;
  - the colours and the manners of GNOME and of Plasma: `src/look.h`. No colour is written anywhere else; `ENLACE_LOOK="light plasma #3584e4" tests/shots.sh DIR`, with any of the three words left out, takes pictures of the windows, and the ones of before and after show what a change did;
  - the profile that only talks inside Tor: `src/ultra.h`, and `src/ultra_ui.h` for the window. What sends anything out of this PC has to ask `ultra` first, and an order that goes with nothing of it belongs in `ultra_no()`;
  - the conversations that stay on this PC: `src/history.h`, with `src/history_ui.h` for the window;
  - a port that goes on to another PC: the rules in `src/forward.h`, and the process without privilege that carries the data in `rust/src/forward.rs`. `tests/forward.py` tries that one by itself;
  - the window: `access_ui.h`, `forward_ui.h`, `admins_ui.h`, `invite_ui.h`, `spoken_ui.h` and `signs.h`. What goes in a menu that is there already is put there after it is made, as `access_menu()` does;
  - the tray icon: `src/own_tray.h`. The name of the program is put in the texts there, and by `T()` in the window, so the texts of the source say "Elo": write new ones like that;
  - what is built, tested and installed: `enlace.mk`, and the lab in `tests/lab_own.py`.
- **The service is C. Something new that reads what friends send may be Rust**, by the rules of [rust/README.md](rust/README.md).
- **What is off costs nothing**: no timer, no memory, no packet that passes through the service.
- Code, commits and documents in English, and the texts of the window in English and in Portuguese, `T("en", "pt")`.
- A [plugin](plugins/README.md) is still the best place for what serves only some people.
