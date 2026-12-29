/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c. Ports lent to some friends while a plugin asks for it.
 *
 * "allow" opens a port to everybody, and is remembered. This is for the window,
 * when a plugin with "ports" is on. One line says all of it, and takes the
 * place of the one before; "lend" alone ends it:
 *   lend PORTS FRIEND... PORTS FRIEND...      lend tcp/22,80 1a2b3c4d 5e6f7a8b
 * Nothing is saved, and it ends with the window that asked: if anything breaks,
 * the ports are closed. It can only open, so nobody counts on it to keep a
 * friend out.
 *
 * What came in by a lent port carries LENT_MARK, and is looked up again with
 * each packet: that is how taking the port back ends it. All the rest of the
 * firewall is as it was, and until something is lent it does not change. */
#ifdef USER_NET /* plugins are only on Linux: filter.c knows nothing of this */
static const char *lend(struct client *c, char *s) { return (void)c, *s ? "system" : NULL; }
static void lend_client_gone(struct client *c) { (void)c; }
#else
enum { MAX_LENT = 4096, LENT_MARK = 0xE101E47 };
struct lent { uint8_t id[4], proto; uint16_t lo, hi; uint32_t ip; }; /* one protocol, and no two of a friend meet: nft refuses that */
static struct lent *lent;
static int nlent, lent_seen; /* seen: something was, and what it let in may still be there */
static struct client *lent_by;

static int lent_add(struct lent *l, int n, struct lent x)
{
    for (int i = 0; i < n;) {
        if (l[i].proto != x.proto || memcmp(l[i].id, x.id, 4) || l[i].lo > x.hi + 1 || x.lo > l[i].hi + 1) { i++; continue; }
        if (l[i].lo < x.lo) x.lo = l[i].lo;
        if (l[i].hi > x.hi) x.hi = l[i].hi;
        l[i] = l[--n];
    }
    if (n == MAX_LENT) return -1;
    return l[n] = x, n + 1;
}
/* the sets for the nft table; empty ones when it is all taken back */
static size_t lent_sets(char *b, size_t cap, size_t n)
{
    for (int six = 0; six < 2; six++) {
        ADD(" set lent%d { type ipv%d_addr . inet_proto . inet_service; flags interval;%s", six ? 6 : 4, six ? 6 : 4, nlent ? " elements = { " : " }\n");
        for (int i = 0; i < nlent; i++) {
            const struct lent *l = &lent[i];
            ADD("%s%s . %s . %d", i ? ", " : "", six ? ip6s(l->id) : ip4s(l->ip), l->proto == R_TCP ? "tcp" : "udp", l->lo);
            if (l->hi > l->lo) ADD("-%d", l->hi);
        }
        if (nlent) ADD(" }; }\n");
    }
    return n;
}
static const char *lend(struct client *c, char *s)
{
    struct lent *l = *s ? malloc(MAX_LENT * sizeof *l) : 0, *old = lent;
    struct rule r[MAX_RULES];
    int n = 0, k = 0, had = nlent;
    const char *err = 0;
    if (*s && !l) return "full";
    for (char *w = strtok(s, " "); w && !err; w = strtok(0, " ")) {
        uint8_t id[4];
        const char *h = w;
        if (strchr(w, '/')) { if ((k = parse_rules(w, r)) < 0) err = "port"; continue; }
        if (!k || unhex(&h, id, 4) != 4 || *h) { err = "command"; continue; }
        const struct peer *p = by_id(id);
        for (int i = 0; p && i < k; i++) for (int t = R_TCP; t <= R_UDP && n >= 0; t++) if (r[i].proto & t) {
            struct lent x = {.proto = (uint8_t)t, .lo = r[i].lo, .hi = r[i].hi, .ip = p->ip};
            memcpy(x.id, id, 4), n = lent_add(l, n, x);
        }
        if (n < 0) err = "full";
    }
    if (!err && !n && lent_by && lent_by != c) return free(l), NULL; /* of another window */
    if (!err) {
        lent = l, nlent = n, lent_seen |= n > 0;
        if (is_on && (n || had) && firewall()) err = "firewall", lent = old, nlent = had, firewall();
    }
    if (err) return free(l), err;
    lent_by = n ? c : 0;
    if (!n) free(l), lent = 0;
    return free(old), NULL;
}
static void lend_client_gone(struct client *c)
{
    if (lent_by != c) return;
    lent_by = 0, nlent = 0;
    free(lent), lent = 0;
    if (is_on) firewall();
}
#endif
