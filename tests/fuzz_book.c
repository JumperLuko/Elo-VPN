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
/* one person of a network of nobody, few enough different ones that they meet */
static size_t a_branch(uint8_t *b)
{
    uint32_t no = 2 + rnd(6), depth = rnd(4), nl = depth ? rnd(3) : 0, end = 132 + nl;
    if (!rnd(50)) no = 65530 + rnd(6);
    memset(b, 0, BRANCH_MAX), memset(b, 9, 32), b[32] = (uint8_t)(no >> 8), b[33] = (uint8_t)no, b[34] = (uint8_t)depth, b[35] = (uint8_t)nl;
    memset(b + 36, depth ? 1 + (int)rnd(2) : 9, 32);
    if (depth) memset(b + 68, (int)rnd(2), 64), memset(b + 132, 'a', nl);
    if (no > 2) memset(b + end, (int)rnd(2), 64), end += 64;
    if (no > 3 && no % 2 == 0) memset(b + end, 1 + (int)rnd(2), 32), memset(b + end + 32, (int)rnd(2), 64), end += 96;
    return end;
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
    /* the managers: two lists of posts against a slow join, and whole desks with something changed */
    int desks = 0;
    for (int r = 0; r < 60000; r++) {
        size_t an = 0, bn = 0, k = 0, i = 0, q = 0;
        for (uint32_t w = 0; w < 80; w++) for (int which = 0; which < 2; which++) if (rnd(r % 20 ? 8 : 2) == 0) {
            uint8_t *l = which ? b + bn : a + an;
            if ((which ? bn : an) == POSTS_MAX) continue;
            memset(l, 9, POST_LINE), l[31] = (uint8_t)w, l[32] = 0, l[33] = (uint8_t)rnd(3), l[34] = (uint8_t)rnd(4), l[66] = (uint8_t)rnd(3);
            *(which ? &bn : &an) += POST_LINE;
        }
        while (i < an || q < bn) {
            int d = i == an ? 1 : q == bn ? -1 : memcmp(a + i, b + q, 32), take_b = d > 0;
            if (!d) { int e = memcmp(a + i + 32, b + q + 32, 2); take_b = e < 0 || (!e && memcmp(a + i + 34, b + q + 34, 33) > 0); }
            memcpy(y + k, take_b ? b + q : a + i, POST_LINE), k += POST_LINE;
            if (d <= 0) i += POST_LINE;
            if (d >= 0) q += POST_LINE;
        }
        uint8_t *to = room[2] + most - POSTS_MAX;
        int n = rust_posts_join(put(0, a, an), an, put(1, b, bn), bn, to, POSTS_MAX);
        if (n != (k > POSTS_MAX ? -1 : (int)k) || (n > 0 && memcmp(to, y, k))) DIE("posts, round %d: %d and not %zu", r, n, k);
        /* a desk with these posts and some slips */
        size_t pl = 33 + an + 64, at = 2 + pl, slips = rnd(r % 50 ? 6 : 65);
        c[0] = (uint8_t)(pl >> 8), c[1] = (uint8_t)pl, memset(c + 2, 5, pl), c[2] = 'M', memcpy(c + 35, a, an);
        for (size_t s = 0; s < slips; s++, at += SLIP) memset(c + at, 3, SLIP), c[at + 31] = (uint8_t)s;
        int whole = rnd(2);
        if (!whole) for (uint32_t s = 1 + rnd(3); s; s--) c[rnd(3) ? rnd((uint32_t)at) : rnd(3)] = (uint8_t)rnd(256);
        if (!whole && rnd(2)) at = rnd((uint32_t)at + 1);
        n = rust_desk_slips(put(0, c, at), at), desks += n >= 0;
        if (whole ? n != (int)slips : n > 64) DIE("desk, round %d: %d", r, n);
    }
    /* who is in a network of nobody: in any order it comes to the same, and what is damaged is not read past its end */
    int lines = 0;
    for (int r = 0; r < 200000; r++) {
        uint8_t l[3][BRANCH_MAX], j[4][BRANCH_MAX];
        int n[3], k[4];
        for (int i = 0; i < 3; i++) if (n[i] = (int)a_branch(l[i]), rust_tree_line(put(i, l[i], (size_t)n[i]), (size_t)n[i]) != n[i] || rust_tree_line(put(i, l[i], (size_t)n[i] - 1), (size_t)n[i] - 1) != -1) DIE("line, round %d", r);
#define JOIN(o, a_, an, b_, bn) (k[o] = rust_tree_join(put(0, a_, (size_t)(an)), (size_t)(an), put(1, b_, (size_t)(bn)), (size_t)(bn), j[o], BRANCH_MAX))
        if (JOIN(0, l[0], n[0], l[1], n[1]) < 0 || JOIN(1, j[0], k[0], l[2], n[2]) < 0 || JOIN(2, l[2], n[2], l[1], n[1]) < 0 || JOIN(3, j[2], k[2], l[0], n[0]) < 0) DIE("lines, round %d", r);
        if (k[1] != k[3] || memcmp(j[1], j[3], (size_t)k[1]) || rust_tree_line(j[1], (size_t)k[1]) != k[1] || JOIN(0, j[1], k[1], j[1], k[1]) != k[1] || memcmp(j[0], j[1], (size_t)k[1])) DIE("lines in another order, round %d", r);
        if (rust_tree_join(l[0], (size_t)n[0], l[0], (size_t)n[0], room[2] + most - n[0] + 1, (size_t)n[0] - 1) != -1) DIE("a line without room");
        for (uint32_t i = 1 + rnd(3); i; i--) l[0][rnd(3) ? 32 + rnd(4) : rnd(BRANCH_MAX)] = (uint8_t)rnd(256);
        size_t at = rnd(3) ? BRANCH_MAX : rnd(BRANCH_MAX);
        int is = rust_tree_line(put(0, l[0], at), at);
        lines += is > 0;
        if (is > (int)at || (is > 0 && (is < 132 || l[0][35] > 32 || is != 132 + l[0][35] + 64 * ((l[0][32] << 8 | l[0][33]) > 2) + 96 * ((l[0][32] << 8 | l[0][33]) > 3 && l[0][33] % 2 == 0)))) DIE("a damaged line, round %d: %d", r, is);
    }
    if (rust_tree_line(0, 0) != -1 || rust_tree_join(0, 0, b, 0, x, 1) != -1) DIE("no line");
    /* a name of the Internet, against the same rules written in another way */
    int names = 0;
    for (int r = 0; r < 200000; r++) {
        char nm[300];
        size_t len = rnd(20) ? rnd(12) : 240 + rnd(20), run = 0;
        int dots = 0, ok = 1;
        for (size_t i = 0; i < len; i++) nm[i] = "ab.0-_zA /\xc3"[rnd(rnd(4) ? 7 : 11)];
        if (len > 200) memset(nm, 'x', len), nm[60] = nm[120] = nm[180] = '.', nm[rnd((uint32_t)len)] = '.';
        for (size_t i = 0; i <= len; i++) {
            if (i < len && nm[i] != '.') { run++, ok &= (nm[i] >= 'a' && nm[i] <= 'z') || (nm[i] >= '0' && nm[i] <= '9') || nm[i] == '-' || nm[i] == '_'; continue; }
            ok &= run > 0 && run < 64 && nm[i - 1] != '-' && nm[i - run] != '-', dots += i < len, run = 0;
            if (!ok) break;
        }
        ok &= dots > 0 && len < 254;
        if (rust_name_good(put(0, nm, len), len) != ok) DIE("a name, round %d: %.*s", r, (int)len, nm);
        names += ok;
    }
    if (rust_name_good(0, 0) || !names) DIE("names");
    if (rust_desk_slips(0, 0) != -1 || rust_desk_slips(put(0, a, DESK_MAX + 1), DESK_MAX + 1) != -1 || rust_posts_join(0, 0, b, 0, x, 1) != -1) DIE("a desk too long");
    if (rust_council_book(0, 0) != -1 || rust_council_book(put(0, a, COUNCIL_MAX + 1), COUNCIL_MAX + 1) != -1) DIE("too long");
    if (rust_book_join(0, 0, b, 0, x, 1) != -1 || !rust_check()) DIE("the check");
    printf("PASS book: 20000 rounds, %d too full, %d refused; decisions: 200000, %d read; managers: 60000, %d read; of nobody: 200000, %d read; names: 200000, %d good\n", full, bad, read, desks, lines, names);
}
