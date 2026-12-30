# Rust in Enlace

The service is C, and it stays C: that is how the fixes of Elo keep coming in. Only what is new in Enlace, and reads what friends send, is written here.

- **`src/border.rs` and [`../src/rust.h`](../src/rust.h) are the whole border.** They say the same thing in two languages, and change together. `border.rs` is the only file with `unsafe`.
- **The memory is of C.** It lends the bytes for the time of a call and gets bytes back. Rust keeps no pointer, and there is nothing to free.
- **Only `core`**, without `std` and without other crates. The small functions of today need no more, and this is why the service grows by 1 kB instead of 260 kB, and needs no other library. If a function needs lists that grow, `alloc` with the `malloc` of C comes before `std`.
- **Nothing that a friend sends may cause a panic**, because it would end the service. The lints in `Cargo.toml` refuse `unwrap`, `expect`, `[i]` and sums that may overflow. They do not see everything, so `make check-rust` also looks in the library for code that can panic, and fails if there is any.
- **What comes from outside has a limit of size and a test with damaged bytes**, as `tests/fuzz_book.c`.

`make check-rust` runs all of this in a few seconds. `elod --check` says if this part works in the PC where it is.

It needs Rust 1.75 or newer. The packages are built with the version that is written in `packaging/build.sh`, with its checksums.
