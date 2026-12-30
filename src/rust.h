/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What the service asks to Rust: rust/src/border.rs is the other side, and
 * these two files say the same. The memory is of C, before and after: Rust
 * reads and writes it during the call, keeps nothing and frees nothing. */
#ifndef ELO_RUST_H
#define ELO_RUST_H
#include <stddef.h>
#include <stdint.h>

enum { BOOK_LINE = 36, BOOK_MAX = 511 * BOOK_LINE, COUNCIL_MAX = 44 + 32 + BOOK_MAX + 64 };
/* Two books of who is in a network become one, in out, that is apart from both:
 * see rust/src/book.rs. The length of it, or -1: one of them is no book, or the
 * two together have no room. */
#ifndef _WIN32
int rust_book_join(const uint8_t *a, size_t an, const uint8_t *b, size_t bn, uint8_t *out, size_t cap);
/* Where the book begins in the signed decisions of a network, or -1 when they
 * cannot be read: see rust/src/council.rs. The signature is not looked at. */
int rust_council_book(const uint8_t *b, size_t n);
#else /* no Rust there: a network has one administrator */
static inline int rust_book_join(const uint8_t *a, size_t an, const uint8_t *b, size_t bn, uint8_t *out, size_t cap) { return (void)a, (void)an, (void)b, (void)bn, (void)out, (void)cap, -1; }
static inline int rust_council_book(const uint8_t *b, size_t n) { return (void)b, (void)n, -1; }
#endif

/* elod --check: does the part in Rust work in this PC? */
static inline int rust_check(void)
{
    uint8_t a[BOOK_LINE] = {[33] = 2, [35] = 1}, b[2 * BOOK_LINE] = {[33] = 3, [36] = 1, [69] = 2}, out[3 * BOOK_LINE];
    return rust_book_join(a, sizeof a, b, sizeof b, out, sizeof out) == sizeof b && out[33] == 3 && out[35] == 1 && out[36] == 1 && out[69] == 2 && rust_book_join(b, 40, a, 36, out, sizeof out) == -1
        && rust_council_book(b, sizeof b) == -1;
}
#endif
