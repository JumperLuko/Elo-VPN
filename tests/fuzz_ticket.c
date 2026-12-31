/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What can be done with an invitation that is one text: asked with after its
 * end, by a crowd that one person made up, with damaged requests, and with every
 * PIN there is. In one process, built with the sanitizers. */
#include <time.h>
static long later; /* seconds that this PC is ahead */
static int test_clock(clockid_t c, struct timespec *t);
#define clock_gettime test_clock
#define main elod_main
#include "../src/elod.c"
#undef main
#undef clock_gettime
#include <assert.h>
static int test_clock(clockid_t c, struct timespec *t) { int r = clock_gettime(c, t); if (c == CLOCK_REALTIME) t->tv_sec += later; return r; }
static void who_am_i(int n)
{
    uint8_t seed[2] = {(uint8_t)n, (uint8_t)(n >> 8)};
    crypto_blake2b(key, 32, seed, 2), crypto_blake2b_keyed(once, 32, key, 32, seed, 2);
    crypto_x25519_public_key(pub, key), crypto_x25519_public_key(once_pub, once);
    derive(pub, my_id, &my_ip, &my_under, my_mac);
    me = (struct card){.port = 24601, .n = 1, .stamp = 7};
    memcpy(me.pub, pub, 32), snprintf(me.name, sizeof me.name, "PC %d", n);
    me.c[0].kind = K_V4, ep_parse(&me.c[0].e, "8.8.4.4", 24601);
}
static struct net owner;
static struct ticket mine[TICKETS];
/* the request of PC n, that has this text, as it goes out; elo: as an Elo that knows nothing of tickets */
static int pin_ = -1; /* the one that the guest writes */
static int request(int n, const char *text, int elo, uint8_t o[SEAL_MAX])
{
    static char b[4000];
    memcpy(&owner, &nets[0], sizeof owner), memcpy(mine, tickets, sizeof mine);
    memset(&nets[0], 0, sizeof *nets), memset(tickets, 0, sizeof tickets), peers_sync();
    who_am_i(n);
    if (pin_ < 0) snprintf(b, sizeof b, "%s", text);
    else snprintf(b, sizeof b, "%04d %s", pin_, text);
    const char *e = pin_ < 0 ? paste(b) : ticket_use(b);
    assert(!e && nets[0].state == N_JOIN && nets[0].tagged);
    if (elo) nets[0].tagged = 0;
    int len = seal(&nets[0], o);
    memset(&nets[0], 0, sizeof *nets), peers_sync(), who_am_i(1);
    memcpy(&nets[0], &owner, sizeof owner), memcpy(tickets, mine, sizeof mine), peers_sync();
    return len;
}
static int asks(void) { int n = 0; for (int i = 0; i < MAX_ASK; i++) n += nets[0].ask[i].used && !nets[0].ask[i].refused; return n; }
static void nobody(void) { for (int i = 0; i < MAX_ASK; i++) ask_clear(&nets[0].ask[i]); }
static struct ep from_(int n) { struct ep e; char a[20]; snprintf(a, sizeof a, "7.7.%d.%d", n >> 8, n & 255), ep_parse(&e, a, 4000); return e; }
static void order(const char *what, const char *more, char *out)
{
    static char l[CODE_MAX + 200];
    char net_[9];
    snprintf(net_, sizeof net_, "%02x%02x%02x%02x", nets[0].id[0], nets[0].id[1], nets[0].id[2], nets[0].id[3]);
    snprintf(l, sizeof l, "%s %s %s", what, net_, more), *out = 0;
    const char *e = ticket_order(l, out);
    if (e) snprintf(out, 20, "err %s", e);
}
static struct ask *by_name(const char *n) { for (int i = 0; i < MAX_ASK; i++) if (nets[0].ask[i].used && !strcmp(nets[0].ask[i].card.name, n)) return &nets[0].ask[i]; return 0; }

int main(void)
{
    static char one[CODE_MAX], many[CODE_MAX], x[CODE_MAX], y[CODE_MAX], id[9];
    static uint8_t r[SEAL_MAX], q[SEAL_MAX];
    struct ep e;
    srand(7);
    snprintf(state_path, sizeof state_path, "/dev/null/none"), verbose = -1; /* nothing is saved, nothing is said */
    for (int i = 0; i < MAX_CLIENTS; i++) clients[i].fd = -1;
    for (int i = 0; i < MAX_TCP; i++) tcps[i].fd = -1;
    now = 100000, ready = have_card = 1; /* off: no packet leaves this PC */
    who_am_i(1), assert(!net_create("Rede"));
    order("new", "60 0", one), order("new", "1440 1", many);
    assert(!strncmp(one, "elo-", 4) && !strncmp(many, "elo-", 4) && strcmp(one, many));

    /* a crowd that has the text: from one address, from many, and who has another invitation still gets in */
    for (int i = 0; i < 40; i++) e = from_(1), on_ask(r, request(100 + i, many, i & 1, r), &e, 0);
    assert(asks() == TICKET_HOME);
    for (int i = 0; i < 200; i++) e = from_(300 + i), on_ask(r, request(200 + i, many, i & 1, r), &e, 0);
    assert(asks() == TICKET_ASKS);
    e = from_(9), on_ask(r, request(500, one, 0, r), &e, 0);
    assert(asks() == TICKET_ASKS + 1 && by_name("PC 500"));
    printf("PASS ticket: a crowd waits %d at a time\n", TICKET_ASKS);
    nobody();

    /* damaged requests, and requests to a network that has no ticket */
    int in = 0, n = request(500, one, 0, r);
    for (int i = 0; i < 50000; i++) {
        int m = n;
        memcpy(q, r, sizeof q);
        for (int k = rand() % 4; k >= 0; k--) q[rand() % n] ^= (uint8_t)(1 << rand() % 8);
        if (rand() % 3 == 0) m = rand() % (SEAL_MAX + 1);
        if (rand() % 9 == 0) rnd(q + 8, sizeof q - 8);
        if (m >= n && !memcmp(q, r, (size_t)n)) continue;
        on_ask(q, m, &e, 0), in += asks();
    }
    assert(!in);
    puts("PASS ticket: no damaged request is heard");

    /* for one person: used up, but that one is still heard, to find the way */
    e = from_(1), on_ask(r, request(500, one, 0, r), &e, 0), on_ask(r, request(501, one, 1, r), &e, 0);
    struct ask a = *by_name("PC 500");
    assert(asks() == 2 && !admit(&nets[0], &a.card, 0) && nets[0].n == 2 && !asks());
    struct card c;
    uint8_t face[16], k[32];
    on_ask(r, request(502, one, 0, r), &e, 0), on_ask(r, request(501, one, 1, r), &e, 0), assert(!asks());
    assert(!unseal(&nets[0], &c, face, k, r, request(500, one, 0, r)) && !strcmp(c.name, "PC 500"));
    on_ask(r, request(502, many, 0, r), &e, 0), assert(asks() == 1); /* the other one goes on */
    puts("PASS ticket: for one person it works once");

    /* and its time */
    later = 1440 * 60 + 1;
    on_ask(r, request(503, many, 0, r), &e, 0), assert(asks() == 1 && by_name("PC 502"));
    assert(!unseal(&nets[0], &c, face, k, r, request(502, many, 0, r))); /* it asked in time */
    later += TICKET_LATE, tickets_tick(), assert(unseal(&nets[0], &c, face, k, r, request(502, many, 0, r)) && !asks());
    puts("PASS ticket: after its time nobody else asks");

    /* cancelled, and the order with all of them. What is saved comes back */
    order("new", "60 1", many), on_ask(r, request(600, many, 0, r), &e, 0), assert(asks() == 1);
    for (int i = 0; i < TICKETS; i++) if (tickets[i].used) ticket_id(&tickets[i], id);
    order("text", id, x), assert(!strcmp(x, many)), order("end", id, x), assert(!*x && !asks());
    on_ask(r, request(600, many, 0, r), &e, 0), assert(!asks()), order("text", id, x), assert(!strcmp(x, "err unknown"));
    order("new", "60 1", many), order("new", "60 2", x), order("new", "60 3", y), order("new", "60 0", x), order("new", "60 0", x), assert(!strcmp(x, "err tickets"));
    char *t = 0; size_t tn = 0; FILE *f = open_memstream(&t, &tn);
    tickets_save(f), fclose(f), memcpy(mine, tickets, sizeof mine), memset(tickets, 0, sizeof tickets);
    for (char *l = strtok(t, "\n"); l; l = strtok(0, "\n")) assert(ticket_load(l));
    int back = 0;
    for (int i = 0; i < TICKETS; i++) for (int j = 0; j < TICKETS; j++) back += mine[i].used && !memcmp(&mine[i], &tickets[j], sizeof mine[i]);
    assert(back == TICKETS_NET);
    for (const char *const *l = (const char *const[]){"ticket ", "ticket zz", "ticket 00 11 1 1", "ticket 0011223344556677 - 1 1", "ticket 0011223344556677 00112233445566778899aabbccddeeff 1 9999999999 5 30", 0}; *l; l++) assert(ticket_load(*l));
    own_reinvite(&nets[0]), on_ask(r, request(600, many, 0, r), &e, 0), assert(!asks());
    for (const char *const *l = (const char *const[]){"0 0", "60 4", "60", "x", "99999999 0", "-5 1", 0}; *l; l++) order("new", *l, x), assert(!strcmp(x, "err command"));
    free(t), puts("PASS ticket: cancelled, and saved");

    /* the PIN: only the right one is shown, a repeated one is one try, and then it is over */
    nobody(), order("new", "60 2", one), assert(!strncmp(one, "enlace-", 7) && strlen(one) > 100);
    struct ticket *w = 0;
    for (int i = 0; i < TICKETS; i++) if (tickets[i].used && tickets[i].how & TK_PIN) w = &tickets[i];
    char *sp = strchr(one, ' ');
    assert(w && sp && strlen(sp) == 5 && atoi(sp + 1) == w->pin), *sp = 0;
    snprintf(x, sizeof x, "%s", one), assert(!strcmp(paste(x), "code")); /* Elo does not take it */
    pin_ = (w->pin + 1) % 10000, n = request(700, one, 0, r);
    for (int i = 0; i < 50; i++) on_ask(r, n, &e, 0);
    assert(!asks() && w->nwrong == 1);
    request(701, one, 1, r); /* the same text in an Elo that was made to take it: it has no PIN to show */
    on_ask(r, request(701, one, 1, r), &e, 0), assert(!asks() && w->nwrong == 2);
    pin_ = w->pin, n = request(702, one, 0, r), on_ask(r, n, &e, 0), assert(asks() == 1 && w->nwrong == 2);
    nobody(), memcpy(q, r, sizeof q), n = request(703, one, 0, r), memcpy(r + 8, q + 8, 32), on_ask(r, n, &e, 0), assert(!asks()); /* what another one showed */
    pin_ = -1;
    char *u = 0; f = open_memstream(&u, &tn), tickets_save(f), fclose(f), assert(strstr(u, " 2 ")), free(u);
    int tries = 0, got = 0;
    for (int i = 0; i < 10000; i += 97) if (i != w->pin) pin_ = i, tries++, on_ask(r, request(800 + i, one, 0, r), &e, 0), got += asks();
    assert(!got && w->how & TK_SHUT && w->nwrong == TICKET_TRIES && tries > 90);
    pin_ = w->pin, on_ask(r, request(702, one, 0, r), &e, 0), assert(!asks());
    ticket_id(w, id), order("text", id, x), assert(!strcmp(x, "err pin_shut")), order("end", id, x), assert(!*x && !w->used);
    for (const char *const *l = (const char *const[]){"use 123 enlace-a", "use 1234", "use 12345 enlace-", "use ", "pin 00000000", "pin 00000000 1", 0}; *l; l++) snprintf(y, sizeof y, "%s", *l), assert(ticket_order(y, x));
    puts("PASS ticket: the right PIN, or nothing");
    return 0;
}
