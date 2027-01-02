/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What the service asks to Rust: rust/src/border.rs is the other side, and
 * these two files say the same. The memory is of C, before and after: Rust
 * reads and writes it during the call, keeps nothing and frees nothing. */
#ifndef ELO_RUST_H
#define ELO_RUST_H
#include <stddef.h>
#include <stdint.h>

enum { BOOK_LINE = 36, BOOK_MAX = 511 * BOOK_LINE, COUNCIL_MAX = 44 + 32 + BOOK_MAX + 64,
    POST_LINE = 67, POSTS_MAX = 64 * POST_LINE, SLIP = 130, DESK_MAX = 2 + 33 + POSTS_MAX + 64 + 64 * SLIP, BRANCH_MAX = 132 + 32 + 64 + 96 };
/* Two books of who is in a network become one, in out, that is apart from both:
 * see rust/src/book.rs. The length of it, or -1: one of them is no book, or the
 * two together have no room. */
#ifndef _WIN32
int rust_book_join(const uint8_t *a, size_t an, const uint8_t *b, size_t bn, uint8_t *out, size_t cap);
/* Where the book begins in the signed decisions of a network, or -1 when they
 * cannot be read: see rust/src/council.rs. The signature is not looked at. */
int rust_council_book(const uint8_t *b, size_t n);
/* The managers and what they decided, see rust/src/desk.rs: how many slips, or
 * -1 when it cannot be read; and two lists of posts as one, as the books. */
int rust_desk_slips(const uint8_t *b, size_t n);
int rust_posts_join(const uint8_t *a, size_t an, const uint8_t *b, size_t bn, uint8_t *out, size_t cap);
/* One person of a network that belongs to nobody, see rust/src/tree.rs: how long
 * the line is that b begins with, and two lines of the same person as one. */
int rust_tree_line(const uint8_t *b, size_t n);
int rust_tree_join(const uint8_t *a, size_t an, const uint8_t *b, size_t bn, uint8_t *out, size_t cap);
/* A name of the Internet, see rust/src/names.rs: 1 when it can be one. */
int rust_name_good(const uint8_t *b, size_t n);
/* What comes over Tor, see rust/src/onion.rs: how long the frame is that b
 * begins with, with the two bytes of its length, or 0 when it is not whole yet;
 * and how to use an invitation: 1 with a PIN, 2 of a network of organic.h,
 * 4 of the mode of ultra.h. */
int rust_onion_frame(const uint8_t *b, size_t n);
int rust_onion_text(const uint8_t *b, size_t n);
/* What comes to the ports of a rule of forward.h goes on to ip and port, and the
 * next port to the next one; protos: 1 TCP, 2 UDP. The descriptor 3 is where it
 * tells who uses it, 4 and on are the sockets that listen, for each port first
 * the one of TCP. See rust/src/forward.rs. It comes back when 3 is closed.
 * Only who is in net gets in; 0 and 0 when the firewall decides that. */
size_t rust_forward_room(void);
void rust_forward(void *room, uint32_t ip, uint16_t port, uint16_t ports, int protos, uint32_t net, uint32_t mask);
#else /* no Rust there: a network has one administrator */
static inline int rust_book_join(const uint8_t *a, size_t an, const uint8_t *b, size_t bn, uint8_t *out, size_t cap) { return (void)a, (void)an, (void)b, (void)bn, (void)out, (void)cap, -1; }
static inline int rust_council_book(const uint8_t *b, size_t n) { return (void)b, (void)n, -1; }
static inline int rust_desk_slips(const uint8_t *b, size_t n) { return (void)b, (void)n, -1; }
static inline int rust_posts_join(const uint8_t *a, size_t an, const uint8_t *b, size_t bn, uint8_t *out, size_t cap) { return rust_book_join(a, an, b, bn, out, cap); }
static inline int rust_name_good(const uint8_t *b, size_t n) { return (void)b, (void)n, 0; }
static inline int rust_onion_frame(const uint8_t *b, size_t n) { return (void)b, (void)n, -1; }
static inline int rust_onion_text(const uint8_t *b, size_t n) { return (void)b, (void)n, -1; }
static inline int rust_tree_line(const uint8_t *b, size_t n) { return (void)b, (void)n, -1; }
static inline int rust_tree_join(const uint8_t *a, size_t an, const uint8_t *b, size_t bn, uint8_t *out, size_t cap) { return rust_book_join(a, an, b, bn, out, cap); }
#endif

/* elod --check: does the part in Rust work in this PC? */
static inline int rust_check(void)
{
    uint8_t a[BOOK_LINE] = {[33] = 2, [35] = 1}, b[2 * BOOK_LINE] = {[33] = 3, [36] = 1, [69] = 2}, out[3 * BOOK_LINE];
    return rust_book_join(a, sizeof a, b, sizeof b, out, sizeof out) == sizeof b && out[33] == 3 && out[35] == 1 && out[36] == 1 && out[69] == 2 && rust_book_join(b, 40, a, 36, out, sizeof out) == -1
        && rust_council_book(b, sizeof b) == -1 && rust_desk_slips(b, sizeof b) == -1 && rust_tree_line(b, sizeof b) == -1 && rust_name_good((const uint8_t *)"a.b", 3) && !rust_name_good((const uint8_t *)"a..b", 4)
        && !rust_onion_frame((const uint8_t *)"\1", 1) && rust_onion_text(b, sizeof b) == -1;
}
#endif
