# Contributing to Enlace

Enlace is [Elo](https://github.com/Kxinha/Elo-VPN), by Kxinha, with what did not fit in it. Fixes are always welcome. Before writing a feature, open an issue and wait for a yes.

- **Linux first.** A change has to work on Linux. Windows is frozen: do not spend time on it, and do not take its code out either, because that makes each new Elo harder to bring in.
- **A fix for something that Elo also has goes to [Elo](https://github.com/Kxinha/Elo-VPN) first.** It comes here with the next sync, and helps everybody.
- **Do not break the talk with Elo.** `tests/compat.sh` has to pass. What only Enlace knows goes through `src/compat.h`, in a message that Elo skips.
- **Own things in own files**, with as few lines as possible in the files of Elo, so that a new Elo comes in without conflicts. These are the places for them:
  - the service: `src/own_svc.h`, called from one line at each moment of `src/elod.c` ([`src/own.h`](src/own.h) says which);
  - who is in a network, when it has several administrators: `src/council.h` and `rust/src/council.rs`, and for the managers `src/manager.h` and `rust/src/desk.rs`. `tests/sim_council.c` plays hundreds of networks where they decide apart, and has to pass;
  - the invitations that are one text: `src/ticket.h` in the service, and `src/lock.h`, that closes them with words in a process of its own. `tests/fuzz_ticket.c` does what somebody could with a text that got around;
  - the window: `access_ui.h`, `admins_ui.h`, `invite_ui.h`, `spoken_ui.h` and `signs.h`. What goes in a menu of Elo is put there after it is made, as `access_menu()` does;
  - the tray icon: `src/own_tray.h`. The name of the program is put in the texts there, and by `T()` in the window: write new texts with "Elo";
  - what is built, tested and installed: `enlace.mk`, and the lab in `tests/lab_own.py`.
- **The service is C. Something new that reads what friends send may be Rust**, by the rules of [rust/README.md](rust/README.md).
- **What is off costs nothing**: no timer, no memory, no packet that passes through the service.
- The same language as Elo: code, commits and documents in English, and the texts of the window in English and in Portuguese, `T("en", "pt")`.
- A [plugin](plugins/README.md) is still the best place for what serves only some people.
