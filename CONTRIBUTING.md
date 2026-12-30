# Contributing to Enlace

Enlace is [Elo](https://github.com/Kxinha/Elo-VPN), by Kxinha, with what did not fit in it. Fixes are always welcome. Before writing a feature, open an issue and wait for a yes.

- **Linux first.** A change has to work on Linux. Windows is frozen: do not spend time on it, and do not take its code out either, because that makes each new Elo harder to bring in.
- **A fix for something that Elo also has goes to [Elo](https://github.com/Kxinha/Elo-VPN) first.** It comes here with the next sync, and helps everybody.
- **Do not break the talk with Elo.** `tests/compat.sh` has to pass. What only Enlace knows goes through `src/compat.h`, in a message that Elo skips.
- **Own things in own files**, with as few lines as possible in the files of Elo.
- **The service is C. Something new that reads what friends send may be Rust**, by the rules of [rust/README.md](rust/README.md).
- **What is off costs nothing**: no timer, no memory, no packet that passes through the service.
- The same language as Elo: code, commits and documents in English, and the texts of the window in English and in Portuguese, `T("en", "pt")`.
- A [plugin](plugins/README.md) is still the best place for what serves only some people.
