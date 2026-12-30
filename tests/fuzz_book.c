// SPDX-License-Identifier: GPL-3.0-or-later
// rust_book_join() against a slow and simple join written here, and against
// damaged books. Each buffer ends where a page that nobody may touch begins,
// so one byte too far ends the test.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include "../src/rust.h"
#define DIE(...) do { printf("FAIL book: " __VA_ARGS__); puts(""); exit(1); } while (0)

static uint8_t *room[4];
static size_t most;
static uint32_t rnd(uint32_t n) { static uint64_t x = 88172645463325252u; x ^= x << 13, x ^= x >> 7, x ^= x << 17; return (uint32_t)(x >> 20) % n; }
static uint8_t *put(int i, const uint8_t *b, size_t n) { uint8_t *p = room[i] + most - n; if (n) memcpy(p, b, n); return p; }

static size_t a_book(uint8_t *b, uint32_t people)
{
    size_t n = 0;
    for (uint32_t i = 0; i < 600 && n < BOOK_MAX; i++) if (rnd(600) < people) {
        memset(b + n, 0, 28), b[n + 28] = 7, b[n + 29] = 0, b[n + 30] = (uint8_t)(i >> 8), b[n + 31] = (uint8_t)i;
        memset(b + n + 32, 0, 4), b[n + 33] = (uint8_t)rnd(5), b[n + 35] = (uint8_t)rnd(4), n += BOOK_LINE;
        if (!rnd(40)) memset(b + n - 4, 255, 4);
    }
    return n;
}
static int slow_join(const uint8_t *a, size_t an, const uint8_t *b, size_t bn, uint8_t *o)
{
    size_t n = 0, i = 0, k = 0;
    while (i < an || k < bn) {
        int d = i == an ? 1 : k == bn ? -1 : memcmp(a + i, b + k, 32);
        if (n == BOOK_MAX) return -1;
        memcpy(o + n, d > 0 ? b + k : a + i, BOOK_LINE);
        for (int h = 32; !d && h < 36; h += 2) if (memcmp(a + i + h, b + k + h, 2) < 0) memcpy(o + n + h, b + k + h, 2);
        n += BOOK_LINE;
        if (d <= 0) i += BOOK_LINE;
        if (d >= 0) k += BOOK_LINE;
    }
    return (int)n;
}
static int is_book(const uint8_t *b, size_t n)
{
    if (n > BOOK_MAX || n % BOOK_LINE) return 0;
    for (size_t i = BOOK_LINE; i < n; i += BOOK_LINE) if (memcmp(b + i - BOOK_LINE, b + i, 32) >= 0) return 0;
    return 1;
}
static int join(const uint8_t *a, size_t an, const uint8_t *b, size_t bn, uint8_t *o, size_t cap)
{
    uint8_t *to = room[2] + most - cap;
    int n = rust_book_join(put(0, a, an), an, put(1, b, bn), bn, to, cap);
    if (n > (int)cap) DIE("says %d in %zu", n, cap);
    if (n > 0) memcpy(o, to, (size_t)n);
    return n;
}
int main(void)
{
    static uint8_t a[2 * BOOK_MAX], b[2 * BOOK_MAX], c[2 * BOOK_MAX], x[2 * BOOK_MAX], y[2 * BOOK_MAX], z[2 * BOOK_MAX];
    size_t page = (size_t)sysconf(_SC_PAGESIZE);
    most = (2 * BOOK_MAX / page + 1) * page;
    for (int i = 0; i < 4; i++) {
        room[i] = mmap(0, most + page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (room[i] == MAP_FAILED || mprotect(room[i] + most, page, PROT_NONE)) DIE("no memory");
    }
    int full = 0, bad = 0;
    for (int r = 0; r < 20000; r++) {
        uint32_t people = r % 10 ? 1 + rnd(30) : 300 + rnd(300);
        size_t an = a_book(a, people), bn = a_book(b, people), cn = a_book(c, people);
        int n = join(a, an, b, bn, x, BOOK_MAX), m = slow_join(a, an, b, bn, y);
        if (n != m || (n > 0 && memcmp(x, y, (size_t)n))) DIE("round %d: not what the slow one says", r);
        if (n < 0) { full++; continue; }
        if (join(b, bn, a, an, y, (size_t)n) != n || memcmp(x, y, (size_t)n)) DIE("round %d: the order matters", r);
        if (join(x, (size_t)n, a, an, y, BOOK_MAX) != n || memcmp(x, y, (size_t)n)) DIE("round %d: twice is not once", r);
        if (n && join(a, an, b, bn, y, (size_t)n - 1) != -1) DIE("round %d: fits where it does not", r);
        int l = join(x, (size_t)n, c, cn, y, BOOK_MAX), k = join(b, bn, c, cn, z, BOOK_MAX);
        if (l >= 0 && k >= 0 && (join(a, an, z, (size_t)k, z, BOOK_MAX) != l || memcmp(y, z, (size_t)l))) DIE("round %d: three in another order", r);
        /* damaged: some bytes, the length, or both */
        for (uint32_t i = rnd(4); an && i; i--) a[rnd((uint32_t)an)] ^= (uint8_t)(1 << rnd(8));
        if (rnd(2)) an = rnd((uint32_t)an + 40);
        if (r % 500 == 1) an = BOOK_MAX + BOOK_LINE;
        n = join(a, an, b, bn, x, BOOK_MAX);
        if (!is_book(a, an) ? n != -1 : n != slow_join(a, an, b, bn, y)) DIE("round %d: a damaged book gave %d", r, n);
        bad += n < 0;
    }
    /* the decisions of a network: any bytes, and whole ones with some of them changed */
    int read = 0;
    for (int r = 0; r < 200000; r++) {
        size_t nl = 1 + rnd(32), n = 44 + nl;
        for (size_t i = 0; i < n; i++) a[i] = (uint8_t)(i < 44 ? rnd(256) : 'a' + rnd(20));
        a[0] = 'B', a[43] = (uint8_t)nl, n += a_book(a + n, r % 100 ? 1 + rnd(20) : 600) + 64;
        int whole = rnd(2), at;
        for (uint32_t i = whole ? 0 : 1 + rnd(3); i; i--) a[rnd(2) ? rnd(80) : rnd((uint32_t)n)] = (uint8_t)rnd(256);
        if (!whole && rnd(2)) n = rnd(2) ? rnd((uint32_t)n) : n + rnd(80);
        at = rust_council_book(put(0, a, n), n);
        if (at < 0 ? whole : a[0] != 'B' || at != 44 + a[43] || a[43] > 32 || (size_t)at + 64 > n || !is_book(a + at, n - 64 - (size_t)at)) DIE("decisions, round %d: %d", r, at);
        read += at >= 0;
    }
    if (rust_council_book(0, 0) != -1 || rust_council_book(put(0, a, COUNCIL_MAX + 1), COUNCIL_MAX + 1) != -1) DIE("too long");
    if (rust_book_join(0, 0, b, 0, x, 1) != -1 || !rust_check()) DIE("the check");
    printf("PASS book: 20000 rounds, %d too full, %d refused; decisions: 200000, %d read\n", full, bad, read);
}
