/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What can come out of Tor: damaged frames, the card of somebody else, one that
 * was heard before, invitations with other bytes, and a tor that says anything.
 * In one process, built with the sanitizers. There is no tor in it. */
#define main elod_main
#include "../src/elod.c"
#undef main
#include <assert.h>
static void who_am_i(int n)
{
    uint8_t seed[2] = {(uint8_t)n, 77};
    crypto_blake2b(key, 32, seed, 2), crypto_blake2b_keyed(once, 32, key, 32, seed, 2);
    crypto_x25519_public_key(pub, key), crypto_x25519_public_key(once_pub, once);
    derive(pub, my_id, &my_ip, &my_under, my_mac);
    me = (struct card){.port = 24601, .n = 1, .stamp = wall() / 1000 + n};
    memcpy(me.pub, pub, 32), snprintf(me.name, sizeof me.name, "PC %d", n);
    me.c[0].kind = K_V4, ep_parse(&me.c[0].e, "8.8.4.4", 24601);
}
/* a stream that somebody opened to this PC, or that this one opened; its other end is in far_ */
static int far_;
static struct ostream *opened(int in)
{
    int v[2];
    struct ostream *s = &ostreams[3];
    if (s->stage) ostream_close(s);
    if (far_) close(far_);
    assert(!socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, v)), far_ = v[1];
    *s = (struct ostream){.fd = v[0], .stage = 2, .in = in, .uid = (uint16_t)(s->uid + 1), .since = now, .heard = now};
    return s;
}
static int says(struct ostream *s, const void *b, size_t n) /* and is it still open after that? */
{
    assert(send(far_, b, n, MSG_DONTWAIT) == (ssize_t)n), ostream_read(s);
    return s->stage == 2;
}
static int hears(uint8_t *b, size_t cap) { ssize_t n = recv(far_, b, cap, MSG_DONTWAIT); return n < 0 ? 0 : (int)n; }
/* the card of PC n, as that PC says it to me (1) */
static int card_of(int n, int as, uint8_t *o)
{
    uint8_t b[ONION_CARD + CARD_MAX] = {MAGIC >> 24, MAGIC >> 16 & 255, MAGIC >> 8 & 255, MAGIC & 255, 6}, c[CARD_MAX], k[32], from[4];
    who_am_i(n), memcpy(from, my_id, 4), who_am_i(1);
    struct peer *f = 0;
    for (int i = 0; i < MAX_PEERS; i++) if (peers[i].used && !memcmp(peers[i].id, from, 4)) f = &peers[i];
    assert(f), who_am_i(as);
    int len = card_pack(&me, c);
    who_am_i(1), crypto_blake2b_keyed(k, 32, f->kp, 32, (const uint8_t *)"enlace onion card 1", 19);
    memcpy(b + 8, from, 4), rnd(b + 12, 24), crypto_aead_lock(b + ONION_CARD, b + 36, k, b + 12, b, 12, c, (size_t)len);
    len += ONION_CARD, o[0] = (uint8_t)(len >> 8), o[1] = (uint8_t)len, memcpy(o + 2, b, (size_t)len);
    return len + 2;
}
static struct peer *friend_(int n) { uint8_t id[4]; who_am_i(n), memcpy(id, my_id, 4), who_am_i(1); return by_id(id); }
static void joins(int n) { who_am_i(n), memcpy(nets[0].m[nets[0].n++], pub, 32), who_am_i(1), peers_sync(); }

int main(void)
{
    static uint8_t b[BLOB_MAX], q[8000], r[8000], some[16][600];
    static char text[CODE_MAX], x[CODE_MAX * 2], y[CODE_MAX * 2];
    srand(7);
    snprintf(state_path, sizeof state_path, "/dev/null/none"), verbose = -1; /* nothing is saved, nothing is said */
    for (int i = 0; i < MAX_CLIENTS; i++) clients[i].fd = -1;
    for (int i = 0; i < MAX_TCP; i++) tcps[i].fd = -1;
    now = 100000, ready = have_card = 1, is_on = 0; /* off: no packet leaves this PC */
    who_am_i(1), assert(!net_create("Rede")), joins(2), joins(3);

    /* a friend says where it is, hears it back, and nobody else gets an answer */
    struct ostream *s = opened(1);
    int n = card_of(2, 2, b);
    assert(says(s, b, (size_t)n) && s->told && friend_(2)->card.n == 1 && !friend_(3)->card.n);
    int m = hears(r, sizeof r);
    struct card c;
    uint8_t k[32], o[CARD_MAX];
    crypto_blake2b_keyed(k, 32, friend_(2)->kp, 32, (const uint8_t *)"enlace onion card 1", 19);
    assert(m == rust_onion_frame(r, (size_t)m) && r[6] == 6 && !memcmp(r + 10, my_id, 4));
    assert(!crypto_aead_unlock(o, r + 38, k, r + 14, r + 2, 12, r + 2 + ONION_CARD, (size_t)(m - 2 - ONION_CARD)) && !card_unpack(&c, o, m - 2 - ONION_CARD) && !memcmp(c.pub, pub, 32) && c.n == 1);
    assert(says(s, b, (size_t)n) && !hears(r, sizeof r)); /* once in a stream */
    s = opened(1), assert(!says(s, b, (size_t)card_of(2, 3, b)) && !hears(r, sizeof r) && !friend_(3)->card.n); /* the card of another one */
    n = card_of(3, 3, b), friend_(3)->admitted = 0, s = opened(1), assert(!says(s, b, (size_t)n) && !hears(r, sizeof r));
    s = opened(0), assert(!says(s, b, (size_t)n) && !hears(r, sizeof r)), peers_sync(); /* it did not say yes, or I did not */
    puts("PASS onion: only a friend hears where this PC is");

    /* anything else, whole and in pieces */
    int left = 0, len[16];
    for (int i = 0; i < 16; i++) len[i] = card_of(2 + i % 2, 2, some[i]);
    for (int i = 0; i < 40000; i++) {
        m = rand() % 16, n = len[m], memcpy(b, some[m], sizeof some[m]), memcpy(q, b, sizeof some[m]), m = n, s = opened(rand() % 2);
        for (int j = rand() % 4; j >= 0; j--) q[rand() % n] ^= (uint8_t)(1 << rand() % 8);
        if (rand() % 3 == 0) rnd(q + 2, (size_t)n - 2), put32(q + 2, MAGIC), q[6] = (uint8_t)(rand() % 8);
        if (rand() % 3 == 0) m = rand() % n;
        if (rand() % 9 == 0) rnd(q, sizeof q), m = rand() % (int)sizeof q;
        if (m >= n && !memcmp(q, b, (size_t)n)) continue;
        for (int at = 0; at < m && s->stage == 2;) { int go = 1 + rand() % m; if (go > m - at) go = m - at; says(s, q + at, (size_t)go), at += go; }
        assert(!hears(r, sizeof r)), left += s->stage == 2;
    }
    printf("PASS onion: damaged frames get no answer (%d still wait for the rest)\n", left);

    /* what the tor of this PC says, or what is there in its place */
    for (int i = 0; i < 10000; i++) {
        s = opened(0), s->stage = 1, memcpy(s->net, nets[0].id, 8);
        rnd(q, 60), m = 1 + rand() % 60;
        if (i % 2) memcpy(q, (uint8_t[]){5, 0, 5, 0, 0, (uint8_t)(rand() % 6)}, 6);
        says(s, q, (size_t)m);
        int v[2];
        assert(!socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, v)), tor.ctl = v[0], tor.len = 0, tor.state = TOR_JOINS, tor.pid = 0;
        static const char *const w[] = {"650 STATUS_CLIENT NOTICE BOOTSTRAP PROGRESS=", "100", "-7", "99999999999", " TAG=done", "\r\n", "250 OK\r\n", "551 no\r\n", "\r", "\n", "BOOTSTRAP", "PROGRESS="};
        for (int j = rand() % 99; j > 0; j--) { const char *z = w[rand() % 12]; if (send(v[1], z, strlen(z), MSG_DONTWAIT) < 0) break; if (rand() % 9 == 0) tor_read(); }
        tor_read(), assert(tor.len < (int)sizeof tor.b), close(v[0]), close(v[1]), tor.ctl = -1, tor.state = TOR_OFF, tor.fails = 0;
    }
    puts("PASS onion: a tor that says anything");

    /* the invitation: no address in it, and no other text is one */
    char l[80];
    snprintf(l, sizeof l, "new %02x%02x%02x%02x 60 16", nets[0].id[0], nets[0].id[1], nets[0].id[2], nets[0].id[3]);
    setenv("ENLACE_TOR", "/bin/true", 1);
    const char *e = ticket_order(l, text);
    assert(!e && !strncmp(text, "enlace-b", 8)), snprintf(x, sizeof x, "elo-%s", text + 7), n = code_read(b, x);
    assert(n > 100 && !memmem(b, (size_t)n, me.c[0].e.a, 4) && !memmem(b, (size_t)n, "\x60\x19", 2)); /* neither 8.8.4.4 nor its port */
    snprintf(x, sizeof x, "look: %s", text), assert(onion_inside(x) == 1 && !memcmp(onion_next, b + 2, 32) && !strncmp(strstr(x, "elo-"), "elo-", 4));
    uint8_t was[32];
    memcpy(was, onion_next, 32);
    for (int i = 0; i < 5000; i++) {
        snprintf(x, sizeof x, "%s", text);
        size_t z = strlen(x);
        for (int j = rand() % 3; j >= 0; j--) x[7 + (size_t)rand() % (z - 7)] = "abcdefghijklmnopqrstuvwxyz234567 -\n~\xff"[rand() % 37];
        if (rand() % 3 == 0) x[(size_t)rand() % z] = 0;
        if (rand() % 9 == 0) memset(x + z, 'a' + rand() % 26, CODE_MAX), x[z + CODE_MAX] = 0;
        snprintf(y, sizeof y, "%s", x);
        int said = onion_inside(x);
        assert(strlen(x) <= strlen(y) && (said || !strcmp(x, y)));
    }
    memcpy(onion_next, was, 32);
    setenv("ENLACE_TOR", "/nowhere", 1), snprintf(x, sizeof x, "%s", text), assert(onion_inside(x) == -1 && !strcmp(onion_order("on"), "tor") && !onion_on);
    puts("PASS onion: the invitation has no address, and other texts are none");

    /* what is saved comes back, and other lines do nothing */
    setenv("ENLACE_TOR", "/bin/true", 1), assert(!onion_order("on") && onion_on), onion_knows(friend_(2), 1), assert(nokins == 1 && onion_kin(friend_(2)) && !onion_kin(friend_(3)));
    char *t = 0; size_t tn = 0; FILE *f = open_memstream(&t, &tn);
    onion_save(f), fclose(f), onion_on = nokins = 0;
    for (char *w = strtok(t, "\n"); w; w = strtok(0, "\n")) assert(onion_load(w));
    assert(onion_on && nokins == 1 && onion_kin(friend_(2))), free(t);
    for (const char *const *w = (const char *const[]){"onion", "onion_kin ", "onion_kin zz", "onion_kin 0011", "onion_net ", "onion_net 0011223344556677", "onion_net 0011223344556677 99", "onion_x", 0}; *w; w++) assert(onion_load(*w));
    assert(nokins == 1 && !memcmp(ojoins[0].net, (uint8_t[8]){0}, 8));
    nets[0].n = 1, peers_sync(), onion_sync(), assert(!nokins); /* no friend any more */
    puts("PASS onion: saved, and forgotten with the friend");
    return 0;
}
