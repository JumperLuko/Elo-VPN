/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What the service asks to Rust: rust/src/border.rs is the other side, and
 * these two files say the same. The memory is of C, before and after: Rust
 * reads and writes it during the call, keeps nothing and frees nothing. */
#ifndef ELO_RUST_H
#define ELO_RUST_H
#include <stddef.h>
#include <stdint.h>

enum { BOOK_LINE = 36, BOOK_MAX = 511 * BOOK_LINE };
/* Two books of who is in a network become one, in out, that is apart from both:
 * see rust/src/book.rs. The length of it, or -1: one of them is no book, or the
 * two together have no room. */
int rust_book_join(const uint8_t *a, size_t an, const uint8_t *b, size_t bn, uint8_t *out, size_t cap);

/* elod --check: does the part in Rust work in this PC? */
static inline int rust_check(void)
{
    uint8_t a[BOOK_LINE] = {[35] = 2}, b[2 * BOOK_LINE] = {[35] = 3, [36] = 1, [71] = 2}, out[3 * BOOK_LINE];
    return rust_book_join(a, sizeof a, b, sizeof b, out, sizeof out) == sizeof b && out[35] == 3 && out[36] == 1 && out[71] == 2 && rust_book_join(b, 40, a, 36, out, sizeof out) == -1;
}
#endif
