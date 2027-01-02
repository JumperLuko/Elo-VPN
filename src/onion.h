/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c, after domain.h. The network of Tor as a place to meet.
 *
 * It carries a few small packets, and then the two PCs connect as always: never
 * the traffic of the friends. For two things:
 *
 *   An invitation without the address of this PC. The text has a place inside
 *   Tor in its stead (an "onion service"), made for that invitation and gone
 *   with it. The request of the guest goes there, also when no router lets
 *   anything in, and has no address either. Only when the person of this PC
 *   accepts do the two PCs tell each other where they are.
 *
 *   Friends who lost each other, because the address of both changed. Each pair
 *   of friends has a place of its own, that both work out from the key that they
 *   share: nobody has to be told, and who is no friend any more finds nothing
 *   there. One of them waits at it, the other one calls, and each says its card.
 *   Only between friends who both turned this on.
 *
 * The tor of the system does it, in a process of its own that this one starts,
 * and ends when nothing needs it: it takes some 50 MB. A friend that is missing
 * is waited for during an hour, and then for two minutes of each quarter of an
 * hour by the clock, so that both PCs are there at the same time; after a day,
 * of each hour.
 *
 * In a stream go the packets of UDP as they are, sealed, each after its length:
 *   length[2]  MAGIC type 0 0 0 ...
 *   type 3, 4, 5: a request to get in, "it arrived", the photo: see on_knock()
 *   type 6: id[4] nonce[24] mac[16] card     where I am, for this friend
 * For on_knock() who is at the other end of a stream is an address too: one
 * with v6 = 2, that no packet and no card can have. */
#ifndef _WIN32
enum { T_ONION = 98 /* only wakes the service, as T_LOOK */, C_ONION = 13, ONION_EP = 2, ONION_BARE = 1 /* the stamp of a card without addresses */ };
enum { ONION_HOSTS = 24, ONION_STREAMS = 16, ONION_AT_ONCE = 8, ONION_FRAME = 1400, ONION_CARD = 8 + 4 + 24 + 16 };
enum { ONION_HOUR = 3600000, ONION_DAY = 86400000, ONION_STAY = 120, ONION_IDLE = 20000, ONION_AGAIN = 11000, ONION_WAIT = 25000 /* most friends are found without it */ };
enum { TOR_OFF, TOR_OPENS, TOR_JOINS, TOR_READY };
static int onion_on;                                             /* friends may be looked for there */
static uint8_t (*okins)[32]; static int nokins;                  /* the friends that said so too */
static struct ojoin { uint8_t net[8], at[32]; int64_t dial; int tries; } ojoins[MAX_NETS]; /* where I ask to get in */
static uint8_t onion_next[32];                                   /* the place in the invitation that is being used now */
static struct olost { uint8_t id[4]; int64_t since, dial, met; int tries; } olost[MAX_PEERS]; /* missing since; not again before; the cards went */
static struct ohost { uint8_t id[17]; char name[57]; int on, want; } ohosts[ONION_HOSTS];
static struct ostream { int fd, stage, in, len, told; uint8_t id[4], net[8]; uint16_t uid; int64_t since, heard, say, wait; uint8_t b[ONION_FRAME + 2]; } ostreams[ONION_STREAMS]; /* stage: 0 none, 1 tor is calling, 2 open */
static struct { pid_t pid; int state, pct, ctl, srv, len, fails; int64_t at, plan, retry, idle, fresh; char b[2048]; } tor = {.ctl = -1, .srv = -1};

/* ---- the name of a place: its key, a checksum and a version, in base32 */
static void sha3_256(uint8_t out[32], const uint8_t *m, size_t n) /* of less than 136 bytes */
{
    uint64_t s[25] = {0}, c[5], t;
    uint8_t b[136] = {0}, lfsr = 1;
    memcpy(b, m, n), b[n] = 6, b[135] |= 0x80;
    for (int i = 0; i < 17; i++) for (int k = 0; k < 8; k++) s[i] ^= (uint64_t)b[i * 8 + k] << (8 * k);
#define ROL(x, r) ((r) ? (x) << (r) | (x) >> (64 - (r)) : (x))
    for (int round = 0; round < 24; round++) {
        for (int x = 0; x < 5; x++) c[x] = s[x] ^ s[x + 5] ^ s[x + 10] ^ s[x + 15] ^ s[x + 20];
        for (int i = 0; i < 25; i++) s[i] ^= c[(i + 4) % 5] ^ ROL(c[(i + 1) % 5], 1);
        t = s[1];
        for (int i = 0, x = 1, y = 0; i < 24; i++) { /* rho and pi: from place to place */
            int z = (2 * x + 3 * y) % 5, r = (i + 1) * (i + 2) / 2 % 64;
            x = y, y = z;
            uint64_t was = s[x + 5 * y];
            s[x + 5 * y] = ROL(t, r), t = was;
        }
        for (int y = 0; y < 25; y += 5) {
            memcpy(c, s + y, sizeof c);
            for (int x = 0; x < 5; x++) s[y + x] = c[x] ^ (~c[(x + 1) % 5] & c[(x + 2) % 5]);
        }
        for (int k = 0; k < 7; k++) { /* iota */
            if (lfsr & 1) s[0] ^= 1ull << ((1 << k) - 1);
            lfsr = (uint8_t)(lfsr << 1 ^ (lfsr >> 7) * 0x71);
        }
    }
#undef ROL
    for (int i = 0; i < 32; i++) out[i] = (uint8_t)(s[i / 8] >> (8 * (i % 8)));
}
static void onion_name(const uint8_t at[32], char o[57])
{
    uint8_t m[15 + 32 + 1] = ".onion checksum", h[32], b[35];
    memcpy(m + 15, at, 32), m[47] = 3, sha3_256(h, m, sizeof m);
    memcpy(b, at, 32), b[32] = h[0], b[33] = h[1], b[34] = 3;
    for (int i = 0; i < 56; i++) {
        int k = i * 5, v = b[k / 8] << 8 | (k / 8 < 34 ? b[k / 8 + 1] : 0);
        *o++ = "abcdefghijklmnopqrstuvwxyz234567"[v >> (11 - k % 8) & 31];
    }
    *o = 0;
}
/* the key of a place, as tor wants it, from a secret; and what it is called by */
static void onion_key(const uint8_t from[32], const char *what, const uint8_t more[32], uint8_t k[64], uint8_t at[32])
{
    uint8_t m[24 + 32] = {0};
    memcpy(m, what, strlen(what)), memcpy(m + 24, more, 32);
    crypto_blake2b_keyed(k, 64, from, 32, m, sizeof m);
    crypto_eddsa_trim_scalar(k, k), crypto_eddsa_scalarbase(at, k);
}
static void onion_ticket(const struct ticket *t, uint8_t k[64], uint8_t at[32]) /* only this PC comes to it: who has the text cannot wait there in its place */
{
    uint8_t m[32] = {0};
    memcpy(m, t->secret, 16), onion_key(key, "enlace onion ticket 1", m, k, at);
}
static int onion_waits(const struct peer *p) { return memcmp(pub, p->card.pub, 32) < 0; } /* one waits, the other one calls */
static void onion_pair(const struct peer *p, uint8_t k[64], uint8_t at[32]) { onion_key(p->kp, "enlace onion friends 1", onion_waits(p) ? pub : p->card.pub, k, at); }

/* ---- the process */
static const char *tor_exe(void)
{
    static const char *const at[] = {"/usr/bin/tor", "/usr/sbin/tor", "/usr/local/bin/tor"};
    const char *e = getenv("ENLACE_TOR");
    if (e) return access(e, X_OK) ? 0 : e;
    for (int i = 0; i < 3; i++) if (!access(at[i], X_OK)) return at[i];
    return 0;
}
static int own_tor(void) { return tor_exe() != 0; }
static int tor_socket(const char *what, int serve)
{
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    int fd, n = snprintf(a.sun_path, sizeof a.sun_path, "%s.tor/%s", state_path, what);
    if (n >= (int)sizeof a.sun_path || (fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0)) < 0) return -1;
    if (serve) unlink(a.sun_path);
    if (serve ? bind(fd, (void *)&a, sizeof a) || listen(fd, 8) : connect(fd, (void *)&a, sizeof a)) return close(fd), -1;
    return watch_fd(fd, T_ONION, 0, 0), fd;
}
static void ostream_close(struct ostream *s) { if (s->stage) close(s->fd), s->stage = 0, s->uid++; }
static void tor_down(void)
{
    for (int i = 0; i < ONION_STREAMS; i++) ostream_close(&ostreams[i]);
    if (tor.pid) kill(tor.pid, SIGTERM);
    if (tor.ctl >= 0) close(tor.ctl); /* and it ends when that one does, see TAKEOWNERSHIP */
    if (tor.srv >= 0) close(tor.srv);
    memset(ohosts, 0, sizeof ohosts);
    tor.pid = 0, tor.ctl = tor.srv = -1, tor.state = TOR_OFF, tor.pct = tor.len = 0, tor.idle = 0, dirty = 1;
}
static void tor_broke(const char *why)
{
    say("tor: %s", why);
    tor_down(), tor.fails++, tor.retry = now + (tor.fails < 4 ? 15000 : 300000);
}
static void tor_up(void)
{
    const char *exe = tor_exe(), *more = getenv("ENLACE_TOR_CONF");
    char dir[560], conf[3000];
    int f[2];
    if (!exe || now < tor.retry) return;
    snprintf(dir, sizeof dir, "%s.tor", state_path), mkdir(dir, 0700);
    if ((tor.srv = tor_socket("in", 1)) < 0) { tor.retry = now + 60000; return; }
    int n = snprintf(conf, sizeof conf, "DataDirectory %s/data\nSocksPort unix:%s/out\nControlSocket %s/say\nCookieAuthentication 0\nClientOnly 1\nAvoidDiskWrites 1\n"
                     "Log err stderr\n__OwningControllerProcess %d\n%s%s\n", dir, dir, dir, (int)getpid(), more ? "%include " : "", more ? more : "");
    if (pipe2(f, O_CLOEXEC) < 0) { tor_broke("no pipe"); return; }
    tor.pid = fork();
    if (!tor.pid) { /* as in helper_go(): nothing of the service, neither its key nor its two permissions */
        char path[600], home[600];
        sigset_t none;
        sigemptyset(&none), sigprocmask(SIG_SETMASK, &none, 0), prctl(PR_SET_PDEATHSIG, SIGKILL), explicit_bzero(key, sizeof key);
        prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_CLEAR_ALL, 0, 0, 0);
        snprintf(path, sizeof path, "%s", exe), snprintf(home, sizeof home, "HOME=%s", dir);
        int nul = open("/dev/null", O_WRONLY);
        dup2(f[0], 0), dup2(nul, 1), close_range(3, ~0u, 0);
        execve(path, (char *[]){path, (char *)"--defaults-torrc", (char *)"/dev/null", (char *)"-f", (char *)"-", 0}, (char *[]){home, (char *)"PATH=/usr/bin:/bin", 0});
        _exit(127);
    }
    close(f[0]);
    int bad = tor.pid < 0 || write(f[1], conf, (size_t)n) != n;
    close(f[1]);
    if (bad) { tor.pid = tor.pid < 0 ? 0 : tor.pid, tor_broke("it did not start"); return; }
    tor.state = TOR_OPENS, tor.at = now, tor.idle = 0, dirty = 1;
}
static void tor_say(const char *s) { if (tor.ctl >= 0 && send(tor.ctl, s, strlen(s), MSG_NOSIGNAL | MSG_DONTWAIT) < 0) dbg("tor: cannot say %.20s", s); }
static void tor_line(const char *l)
{
    const char *p = strstr(l, "PROGRESS=");
    if (p && strstr(l, "BOOTSTRAP") && atoi(p + 9) != tor.pct) {
        tor.pct = atoi(p + 9), dirty = 1;
        if (tor.pct == 100 && tor.state == TOR_JOINS) tor.state = TOR_READY, tor.fails = 0, tor.plan = now, dbg("tor: ready after %lld ms", (long long)(now - tor.at));
    } else if (*l == '5') dbg("tor: %s", l);
}
static void tor_read(void)
{
    for (;;) {
        ssize_t n = recv(tor.ctl, tor.b + tor.len, sizeof tor.b - 1 - (size_t)tor.len, MSG_DONTWAIT);
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
        if (n <= 0) { tor_broke("it ended"); return; }
        tor.len += (int)n, tor.b[tor.len] = 0;
        char *s = tor.b, *e;
        while ((e = strstr(s, "\r\n"))) *e = 0, tor_line(s), s = e + 2;
        tor.len -= (int)(s - tor.b), memmove(tor.b, s, (size_t)tor.len);
        if (tor.len >= (int)sizeof tor.b - 1) tor.len = 0; /* no line that matters is that long */
    }
}

/* ---- the streams */
static void ostream_ep(const struct ostream *s, struct ep *e)
{
    *e = (struct ep){.v6 = ONION_EP, .port = 1};
    e->a[0] = (uint8_t)(s - ostreams), e->a[1] = (uint8_t)(s->uid >> 8), e->a[2] = (uint8_t)s->uid;
}
static struct ostream *ostream_at(const struct ep *e)
{
    struct ostream *s = &ostreams[e->a[0] % ONION_STREAMS];
    return e->v6 == ONION_EP && s->stage == 2 && s->uid == (e->a[1] << 8 | e->a[2]) ? s : 0;
}
static int ostream_say(struct ostream *s, const void *data, size_t n)
{
    uint8_t b[2 + ONION_FRAME];
    if (n > ONION_FRAME) return -1;
    b[0] = (uint8_t)(n >> 8), b[1] = (uint8_t)n, memcpy(b + 2, data, n);
    if (send(s->fd, b, n + 2, MSG_NOSIGNAL | MSG_DONTWAIT) != (ssize_t)n + 2) return ostream_close(s), -1; /* half a frame is of no use */
    return 0;
}
static int own_send(const struct ep *to, const void *data, size_t n) { struct ostream *s = ostream_at(to); return s ? ostream_say(s, data, n) : -1; }
/* where I am, for a friend, and only for that one */
static void onion_tell(struct ostream *s, const struct peer *p)
{
    uint8_t b[ONION_CARD + CARD_MAX] = {MAGIC >> 24, MAGIC >> 16 & 255, MAGIC >> 8 & 255, MAGIC & 255, 6}, c[CARD_MAX], k[32];
    if (s->told || !have_card || !ready) return;
    int n = card_pack(&me, c);
    crypto_blake2b_keyed(k, 32, p->kp, 32, (const uint8_t *)"enlace onion card 1", 19);
    memcpy(b + 8, my_id, 4), rnd(b + 12, 24);
    crypto_aead_lock(b + ONION_CARD, b + 36, k, b + 12, b, 12, c, (size_t)n), crypto_wipe(k, 32);
    s->told = 1, memcpy(s->id, p->id, 4), ostream_say(s, b, (size_t)(ONION_CARD + n));
}
static int onion_asks(const struct peer *p) /* the owner of a network that I ask to get in */
{
    for (int i = 0; i < MAX_NETS; i++) if (nets[i].used && nets[i].state == N_JOIN && !memcmp(nets[i].owner, p->card.pub, 32)) return 1;
    return 0;
}
static void onion_told(struct ostream *s, const uint8_t *b, int n)
{
    uint8_t c[CARD_MAX], k[32];
    struct card x;
    struct peer *p = n > ONION_CARD && n <= ONION_CARD + CARD_MAX ? by_id(b + 8) : 0;
    /* for a friend; or for who I asked, and that one says it only after yes */
    if (!p || (!p->admitted && (s->in || !onion_asks(p)))) { ostream_close(s); return; }
    crypto_blake2b_keyed(k, 32, p->kp, 32, (const uint8_t *)"enlace onion card 1", 19);
    int bad = crypto_aead_unlock(c, b + 36, k, b + 12, b, 12, b + ONION_CARD, (size_t)(n - ONION_CARD)) || card_unpack(&x, c, n - ONION_CARD) || memcmp(x.pub, p->card.pub, 32);
    crypto_wipe(k, 32);
    if (bad) { ostream_close(s); return; }
    dbg("%s: found over tor", p->card.name);
    onion_tell(s, p), olost[p - peers].met = now;
    if (!card_news(p, &x, 0) && is_on && p->state == S_SEARCH) search(p, 60000);
}
/* A packet of this friend came by that address. If it is a stream, and the
 * person of this PC said yes, the friend hears now where to connect. */
static int own_seen(struct peer *p, const struct ep *e)
{
    if (e->v6 != ONION_EP) return 0;
    struct ostream *s = ostream_at(e);
    if (s && p->admitted) onion_tell(s, p);
    return 1;
}
static void onion_ask(struct ostream *s) /* the request to get in, as in join_tick() */
{
    uint8_t b[8 + SEAL_MAX] = {MAGIC >> 24, MAGIC >> 16 & 255, MAGIC >> 8 & 255, MAGIC & 255, 3};
    for (int i = 0; i < MAX_NETS; i++) if (nets[i].used && nets[i].state == N_JOIN && !memcmp(nets[i].id, s->net, 8)) {
        s->say = now + (nets[i].heard ? 25000 : 5000);
        ostream_say(s, b, (size_t)seal(&nets[i], b + 8) + 8);
        return;
    }
    ostream_close(s);
}
static void onion_frame(struct ostream *s, const uint8_t *b, int n)
{
    struct ep e;
    int asks = 0;
    if (get32(b) != MAGIC || (b[4] != 6 && (b[4] == 4) == s->in)) { ostream_close(s); return; }
    s->heard = now;
    if (b[4] == 6) { onion_told(s, b, n); return; }
    ostream_ep(s, &e), on_knock(b, n, &e);
    if (!s->in || !s->stage || s->told) return;
    for (int i = 0; i < MAX_NETS; i++) for (int k = 0; k < MAX_ASK && nets[i].used; k++) asks |= nets[i].ask[k].used && ep_eq(&nets[i].ask[k].from, &e);
    if (!asks) ostream_close(s); /* no invitation of mine, or not any more: nothing else to say */
}
static void ostream_read(struct ostream *s)
{
    while (s->stage) {
        ssize_t n = recv(s->fd, s->b + s->len, sizeof s->b - (size_t)s->len, MSG_DONTWAIT);
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
        if (n <= 0) { ostream_close(s); return; }
        s->len += (int)n;
        if (s->stage == 1) { /* SOCKS 5: "no password" and then "connected", with an address that says nothing */
            int k = s->len < 6 ? 6 : s->b[5] == 4 ? 24 : 12;
            if ((s->len >= 2 && s->b[1]) || (s->len >= 4 && s->b[3])) { dbg("tor: not there (%d)", s->len >= 4 ? s->b[3] : -1), ostream_close(s); return; }
            if (s->len < k) continue;
            s->len -= k, memmove(s->b, s->b + k, (size_t)s->len), s->stage = 2, s->heard = now;
            struct peer *p = by_id(s->id);
            if (ultra && p) { int c = tcp_slot(s->fd, (int)(p - peers)); dbg("tor: a way to %s", p->card.name); s->stage = 0, s->since = 0, s->uid++, olost[p - peers].dial = now + ONION_AGAIN; if (c >= 0) tcp_events(c, 1); return; }
            if (p && !memcmp(s->net, (uint8_t[8]){0}, 8)) onion_tell(s, p);
            else onion_ask(s);
        }
        int k;
        while (s->stage == 2 && (k = rust_onion_frame(s->b, (size_t)s->len))) {
            if (k < 0) { ostream_close(s); return; }
            uint8_t b[ONION_FRAME];
            memcpy(b, s->b + 2, (size_t)k - 2), s->len -= k, memmove(s->b, s->b + k, (size_t)s->len);
            onion_frame(s, b, k - 2);
        }
    }
}
static void onion_accept(void)
{
    for (int fd; (fd = accept4(tor.srv, 0, 0, SOCK_CLOEXEC | SOCK_NONBLOCK)) >= 0;) {
        if (ultra) { int c = tcp_slot(fd, -1); dbg("tor: somebody came"); if (c >= 0) tcp_events(c, 0); continue; }
        struct ostream *s = 0;
        int in = 0;
        for (int i = 0; i < ONION_STREAMS; i++) if (ostreams[i].stage) in += ostreams[i].in; else s = &ostreams[i];
        if (!s || in >= ONION_STREAMS / 2) { close(fd); continue; } /* half of the places are for the ones that I call */
        *s = (struct ostream){.fd = fd, .stage = 2, .in = 1, .uid = s->uid, .since = now, .heard = now};
        watch_fd(fd, T_ONION, 0, 0);
    }
}
static struct ostream *onion_dial(const uint8_t at[32], const uint8_t id[4], const uint8_t net[8], int64_t wait)
{
    struct ostream *s = 0;
    uint8_t b[3 + 4 + 1 + 62 + 2] = {5, 1, 0, 5, 1, 0, 3, 62};
    char name[57];
    for (int i = 0; i < ONION_STREAMS && !s; i++) if (!ostreams[i].stage) s = &ostreams[i];
    int fd = s ? tor_socket("out", 0) : -1;
    if (fd < 0) return 0;
    *s = (struct ostream){.fd = fd, .stage = 1, .uid = s->uid, .since = now, .heard = now, .wait = wait};
    if (id) memcpy(s->id, id, 4);
    if (net) memcpy(s->net, net, 8);
    onion_name(at, name), memcpy(b + 8, name, 56), memcpy(b + 64, ".onion", 6), b[71] = 1;
    if (send(fd, b, sizeof b, MSG_NOSIGNAL | MSG_DONTWAIT) != sizeof b) return ostream_close(s), NULL;
    return s;
}
static struct ostream *ostream_of(const uint8_t id[4], const uint8_t net[8])
{
    for (int i = 0; i < ONION_STREAMS; i++) if (ostreams[i].stage && !ostreams[i].in && !memcmp(ostreams[i].net, net, 8) && (!id || !memcmp(ostreams[i].id, id, 4))) return &ostreams[i];
    return 0;
}
/* A place that was not there is not asked for again by tor for a quarter of an
 * hour. Unless it forgets, and that one can have every ten seconds. And who came
 * back a moment ago may still be known by the way of before, which is not there
 * any more: tor would try that one for long, so the first calls are short. */
static void onion_call(int64_t *next, int *tries, const uint8_t at[32], const uint8_t id[4], const uint8_t net[8])
{
    if (now < *next) return;
    if (*next && now >= tor.fresh) tor_say("SIGNAL NEWNYM\r\n"), tor.fresh = now + ONION_AGAIN - 1000;
    *next = now + ONION_AGAIN + 45000; /* until it is known how it went: see onion_streams() */
    if (!onion_dial(at, id, net, *tries < 2 ? 20000 + 10000 * *tries : 45000)) *next = now + ONION_AGAIN;
    else ++*tries;
}

/* ---- what is needed now */
static void ohost_want(const uint8_t id[17], const uint8_t from[32], const void *what)
{
    struct ohost *h = 0;
    for (int i = 0; i < ONION_HOSTS; i++) if (ohosts[i].on && !memcmp(ohosts[i].id, id, 17)) { ohosts[i].want = 1; return; }
    for (int i = 0; i < ONION_HOSTS && !h; i++) if (!ohosts[i].on) h = &ohosts[i];
    if (!h || tor.state != TOR_READY) return;
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint8_t k[66] = {0}, at[32];
    char o[89], line[800];
    from ? onion_pair(what, k, at) : onion_ticket(what, k, at);
    for (int i = 0, n = 0; i < 64; i += 3) {
        uint32_t v = (uint32_t)k[i] << 16 | (uint32_t)k[i + 1] << 8 | k[i + 2];
        for (int j = 18; j >= 0; j -= 6) o[n++] = b64[v >> j & 63];
        o[n] = 0;
    }
    memcpy(o + 86, "==", 3), onion_name(at, h->name);
    snprintf(line, sizeof line, "ADD_ONION ED25519-V3:%s Flags=Detach,DiscardPK Port=1,unix:%s.tor/in\r\n", o, state_path);
    tor_say(line), crypto_wipe(k, 66), crypto_wipe(o, sizeof o), crypto_wipe(line, sizeof line);
    memcpy(h->id, id, 17), h->on = h->want = 1, dbg("tor: waiting at %.12s...", h->name);
}
static int onion_kin(const struct peer *p)
{
    for (int i = 0; i < nokins; i++) if (!memcmp(okins[i], p->card.pub, 32)) return 1;
    return 0;
}
/* whether to be there for something that is missing since then, and when that changes */
static int onion_hour(int64_t since, int64_t *next)
{
    int64_t gone = now - since, every = gone < ONION_DAY ? 900 : 3600, s = wall() / 1000 % every, change;
    int in = gone < ONION_HOUR || s < ONION_STAY;
    change = gone < ONION_HOUR ? since + ONION_HOUR : now + (s < ONION_STAY ? ONION_STAY - s : every - s) * 1000;
    if (change < *next) *next = change;
    return in;
}
static int onion_plan(int64_t *next) /* 1: tor is needed */
{
    int need = 0, lost = 0, share = 1;
    int64_t w = wall() / 1000;
    for (int i = 0; i < ONION_HOSTS; i++) ohosts[i].want = 0;
    if (ultra) {
        static const uint8_t none_[8];
        if (!is_on) return 0;
        if (now + 1000 < *next) *next = now + 1000;
        for (int i = 0; i < MAX_PEERS; i++) if (peers[i].used && peers[i].admitted) {
            struct peer *p = &peers[i];
            struct olost *o = &olost[i];
            if (memcmp(o->id, p->id, 4)) *o = (struct olost){0}, memcpy(o->id, p->id, 4);
            if (tor.state != TOR_READY) continue;
            if (onion_waits(p)) { uint8_t id[17] = {2}; memcpy(id + 1, p->id, 4), ohost_want(id, p->kp, p); continue; }
            int has = 0;
            for (int k = 0; k < MAX_TCP; k++) if (tcps[k].fd >= 0 && tcps[k].peer == i) { if (tcps[k].up || now - tcps[k].born < 30000) has = 1; else tcp_close(k); }
            if (!has && !ostream_of(p->id, none_)) { uint8_t k[64], at[32]; onion_pair(p, k, at), crypto_wipe(k, 64), onion_call(&o->dial, &o->tries, at, p->id, 0); }
        }
        return 1;
    }
    for (int i = 0; i < TICKETS; i++) if (tickets[i].used && tickets[i].how & TICKET_TOR && is_on) {
        const struct net *t = ticket_net(&tickets[i]);
        int goes = !(tickets[i].how & TK_USED);
        uint8_t id[17] = {1};
        /* used up: only until the one that came by it has said where it is */
        for (int k = 0; t && k < t->n && !goes; k++) { const struct peer *p = by_pub(t->m[k]); goes = p && p->card.stamp == ONION_BARE; }
        if (!t || !goes || w >= tickets[i].until + TICKET_LATE) continue;
        need = 1, memcpy(id + 1, tickets[i].secret, 16), ohost_want(id, 0, &tickets[i]);
    }
    for (int i = 0; i < MAX_NETS; i++) if (is_on && nets[i].used && nets[i].state == N_JOIN) for (int k = 0; k < MAX_NETS; k++) if (!memcmp(ojoins[k].net, nets[i].id, 8) && !pin_told(&nets[i])) {
        struct peer *p = by_pub(nets[i].owner);
        if ((p && online(p)) || !onion_hour(nets[i].since, next)) continue;
        need = 1;
        if (tor.state == TOR_READY && !ostream_of(0, nets[i].id)) onion_call(&ojoins[k].dial, &ojoins[k].tries, ojoins[k].at, p ? p->id : 0, nets[i].id);
    }
    if (!onion_on || !is_on) return need;
    static const uint8_t none[8];
    for (int i = 0; i < MAX_PEERS; i++) if (peers[i].used) {
        struct olost *o = &olost[i];
        if (memcmp(o->id, peers[i].id, 4)) *o = (struct olost){0}, memcpy(o->id, peers[i].id, 4);
        if (online(&peers[i]) || !peers[i].admitted || !onion_kin(&peers[i])) o->since = o->tries = 0;
        else lost++, o->since = o->since ? o->since : now;
    }
    /* A few at a time. Which ones goes by the hour and by the pair, so that both sides come to the same */
    while (lost > ONION_AT_ONCE * share) share *= 2;
    for (int i = 0; i < MAX_PEERS; i++) if (peers[i].used && olost[i].since) {
        struct peer *p = &peers[i];
        struct olost *o = &olost[i];
        if (now - o->since < ONION_WAIT) { if (o->since + ONION_WAIT < *next) *next = o->since + ONION_WAIT; continue; }
        if ((unsigned)(p->kp[0] % share) != (unsigned)(w / 3600 % share) || !onion_hour(o->since, next)) { if (share > 1 && now + 60000 < *next) *next = now + 60000; continue; }
        need = 1;
        if (tor.state != TOR_READY || !ready || !have_card || (o->met && now - o->met < 45000)) continue; /* they know where, and are trying */
        if (onion_waits(p)) { uint8_t id[17] = {2}; memcpy(id + 1, p->id, 4), ohost_want(id, p->kp, p); }
        else if (!ostream_of(p->id, none)) { uint8_t k[64], at[32]; onion_pair(p, k, at), crypto_wipe(k, 64), onion_call(&o->dial, &o->tries, at, p->id, 0); }
    }
    return need;
}
static void onion_streams(int64_t *next)
{
    for (int i = 0; i < ONION_STREAMS; i++) {
        struct ostream *s = &ostreams[i];
        if (s->stage) ostream_read(s);
        if (s->stage == 2 && !s->in && s->say && now >= s->say) onion_ask(s);
        if (s->stage && now - s->heard > (s->stage == 1 ? s->wait : s->told && !s->say ? 45000 : 90000)) ostream_close(s);
        if (s->stage) { if (now + 5000 < *next) *next = now + 5000; }
        else if (s->since && !s->in) { /* it ended: how soon to call again */
            struct peer *p = by_id(s->id);
            for (int k = 0; k < MAX_NETS; k++) if (!memcmp(ojoins[k].net, s->net, 8)) ojoins[k].dial = now + ONION_AGAIN;
            if (p) olost[p - peers].dial = now + ONION_AGAIN;
            s->since = 0, tor.plan = now + ONION_AGAIN;
        }
    }
}
static int64_t onion_tick(void)
{
    int64_t next = INT64_MAX;
    if (tor.state == TOR_OPENS) {
        if ((tor.ctl = tor_socket("say", 0)) >= 0) tor.state = TOR_JOINS, tor_say("AUTHENTICATE\r\nTAKEOWNERSHIP\r\nSETEVENTS STATUS_CLIENT\r\nGETINFO status/bootstrap-phase\r\n");
        else if (now - tor.at > 15000 || (kill(tor.pid, 0) && errno == ESRCH)) tor_broke("it did not open");
        else next = now + 100;
    }
    if (tor.ctl >= 0) tor_read();
    if (tor.srv >= 0) onion_accept(), onion_streams(&next);
    if (dirty || now >= tor.plan) {
        int64_t then = now + ONION_HOUR;
        if (onion_plan(&then)) {
            tor.idle = 0;
            if (!tor.pid) tor_up();
            if (!tor.pid && tor.retry > now && tor.retry < then) then = tor.retry;
            if (tor.pid && now + 1000 < then) then = now + 1000;
        } else if (tor.pid) {
            if (!tor.idle) tor.idle = now;
            if (now - tor.idle >= ONION_IDLE) tor_down(), dbg("tor: not needed now");
            else then = now + 1000;
        }
        for (int i = 0; i < ONION_HOSTS; i++) if (ohosts[i].on && !ohosts[i].want) {
            char l[80];
            snprintf(l, sizeof l, "DEL_ONION %s\r\n", ohosts[i].name), tor_say(l), ohosts[i].on = 0;
        }
        tor.plan = then;
    }
    return tor.plan < next ? tor.plan : next;
}

/* ---- the invitation */
static const struct card *own_face(const struct net *t) /* what a request says of this PC: over Tor not where it is */
{
    static struct card bare;
    for (int k = 0; k < MAX_NETS; k++) if (t && t->state == N_JOIN && !memcmp(ojoins[k].net, t->id, 8)) t = 0;
    if (t) return &me;
    if (memcmp(bare.pub, pub, 32) || strcmp(bare.name, me.name)) { /* signed once: the same card is the same code */
        bare = (struct card){.port = 1, .stamp = ONION_BARE};
        memcpy(bare.pub, pub, 32), memcpy(bare.name, me.name, sizeof bare.name), card_sign(&bare, key);
    }
    return &bare;
}
static void onion_text(const struct net *t, const struct ticket *k, char out[CODE_MAX])
{
    uint8_t b[34 + 50 + NAME_MAX_LEN + CARD_MAX] = {C_ONION, (uint8_t)((k->how & TK_PIN ? 0x80 : 0) | (own_saves(t) ? 0x40 : 0))}, s[64], *i = b + 33;
    int nl = (int)strlen(t->name);
    onion_ticket(k, s, b + 2), crypto_wipe(s, 64);
    memcpy(i + 1, t->npub, 32), memcpy(i + 33, k->secret, 16), i[49] = (uint8_t)nl, memcpy(i + 50, t->name, (size_t)nl);
    code_write(b, 33 + 50 + nl + card_pack(own_face(0), i + 50 + nl), out);
}
/* The orders that take an invitation. One that goes over Tor has another one
 * inside, as they know it: arg becomes that, and the place is kept apart. */
static int onion_inside(char *arg)
{
    static char code[CODE_MAX];
    uint8_t b[BLOB_MAX];
    char *t = arg;
    while (*t && strncasecmp(t, "enlace-", 7)) t++;
    if (!*t || strlen(t) > 2000) return 0;
    int n = code_read(b, t), how = n > 0 ? rust_onion_text(b, (size_t)n) : -1;
    if (how < 0) return 0;
    if (!tor_exe()) return -1;
    memcpy(onion_next, b + 2, 32);
    b[33] = how & 2 ? (how & 1 ? C_TREE_PIN : C_TREE) : how & 1 ? C_PIN : C_OPEN, code_write(b + 33, n - 33, code);
    if (strlen(code) > strlen(t)) return -1;
    return strcpy(t, code), 1;
}
static void onion_joined(void) /* that went well: ask there, and from now on */
{
    for (int i = 0; i < MAX_NETS; i++) if (nets[i].used && nets[i].state == N_JOIN && nets[i].since == now) for (int k = 0, at = -1; k <= MAX_NETS; k++) {
        if (k < MAX_NETS) { if (!memcmp(ojoins[k].net, nets[i].id, 8)) at = k; else if (at < 0 && !memcmp(ojoins[k].net, (uint8_t[8]){0}, 8)) at = k; continue; }
        if (at < 0) return;
        ojoins[at] = (struct ojoin){0}, memcpy(ojoins[at].net, nets[i].id, 8), memcpy(ojoins[at].at, onion_next, 32);
        tor.plan = tor.retry = 0, save_state();
        return;
    }
}

/* ---- and the rest */
static void kins_again(void);
static void onion_knows(const struct peer *p, int on) /* the friend has this on, or not any more */
{
    int i = 0;
    while (i < nokins && memcmp(okins[i], p->card.pub, 32)) i++;
    if (on == (i < nokins)) return;
    if (!on) memcpy(okins[i], okins[--nokins], 32);
    else {
        void *b = nokins < MAX_PEERS ? realloc(okins, (size_t)(nokins + 1) * sizeof *okins) : 0;
        if (!b) return;
        okins = b, memcpy(okins[nokins++], p->card.pub, 32);
    }
    dirty = 1, save_soon();
}
static void onion_sync(void) /* who is no friend, and what I do not ask any more */
{
    for (int i = nokins; i--;) if (!known_friend(okins[i])) memcpy(okins[i], okins[--nokins], 32);
    for (int k = 0; k < MAX_NETS; k++) {
        int asks = 0;
        for (int i = 0; i < MAX_NETS; i++) asks |= nets[i].used && nets[i].state == N_JOIN && !memcmp(nets[i].id, ojoins[k].net, 8);
        if (!asks) ojoins[k] = (struct ojoin){0};
    }
}
static void onion_retry(void) { for (int i = 0; i < MAX_PEERS; i++) olost[i] = (struct olost){0}; tor.plan = tor.retry = 0; }
static void onion_save(FILE *f)
{
    if (onion_on) fputs("onion on\n", f);
    for (int i = 0; i < nokins; i++) fputs("onion_kin ", f), hex(f, okins[i], 32), fputs("\n", f);
    for (int i = 0; i < MAX_NETS; i++) if (memcmp(ojoins[i].net, (uint8_t[8]){0}, 8)) fputs("onion_net ", f), hex(f, ojoins[i].net, 8), hex(f, ojoins[i].at, 32), fputs("\n", f);
}
static int onion_load(const char *l)
{
    if (strncmp(l, "onion", 5)) return 0;
    if (!strcmp(l, "onion on")) return onion_on = 1;
    uint8_t b[32];
    if (!strncmp(l, "onion_kin ", 10)) {
        l += 10;
        void *n = unhex(&l, b, 32) == 32 && nokins < MAX_PEERS ? realloc(okins, (size_t)(nokins + 1) * sizeof *okins) : 0;
        if (n) okins = n, memcpy(okins[nokins++], b, 32);
    } else if (!strncmp(l, "onion_net ", 10)) for (int i = 0; i < MAX_NETS; i++) if (!memcmp(ojoins[i].net, (uint8_t[8]){0}, 8)) {
        l += 10;
        if (unhex(&l, ojoins[i].net, 8) != 8 || unhex(&l, ojoins[i].at, 32) != 32) ojoins[i] = (struct ojoin){0};
        break;
    }
    return 1;
}
static const char *onion_order(const char *l) /* tor on | tor off */
{
    int on = !strcmp(l, "on");
    if (!on && strcmp(l, "off")) return "command";
    if (on && !tor_exe()) return "tor";
    if (on != onion_on) onion_on = on, onion_retry(), kins_again(), save_state();
    return dirty = 1, NULL;
}
static void onion_json(char *b, size_t cap, size_t *at)
{
    size_t n = *at;
    ADD(",\"tor\":{\"on\":%s,\"have\":%s,\"is\":\"%s\",\"pct\":%d}", onion_on ? "true" : "false", tor_exe() ? "true" : "false", tor.state == TOR_READY ? "ready" : tor.pid ? "starting" : tor.fails ? "failed" : "off", tor.pct), *at = n;
}
static void onion_peer_json(const struct peer *p, char *b, size_t cap, size_t *at)
{
    size_t n = *at;
    if (nokins && onion_kin(p)) ADD(",\"tor\":true"), *at = n;
}
static void onion_net_json(const struct net *t, char *b, size_t cap, size_t *at)
{
    size_t n = *at;
    for (int k = 0; k < MAX_NETS && t->state == N_JOIN; k++) if (!memcmp(ojoins[k].net, t->id, 8)) ADD(",\"tor\":true"), *at = n;
}
#else /* no Rust there, and no tor of the system */
static int onion_on;
static int own_tor(void) { return 0; }
static int own_send(const struct ep *to, const void *data, size_t n) { return (void)to, (void)data, (void)n, -1; }
static int own_seen(struct peer *p, const struct ep *e) { return (void)p, (void)e, 0; }
static const struct card *own_face(const struct net *t) { return (void)t, &me; }
static void onion_text(const struct net *t, const struct ticket *k, char out[CODE_MAX]) { (void)t, (void)k, *out = 0; }
static void onion_knows(const struct peer *p, int on) { (void)p, (void)on; }
static void onion_sync(void) {}
static void onion_joined(void) {}
static void onion_retry(void) {}
static void onion_save(FILE *f) { (void)f; }
static int onion_load(const char *l) { return !strncmp(l, "onion", 5); }
static int onion_inside(char *arg) { return (void)arg, 0; }
static const char *onion_order(const char *l) { return (void)l, "tor"; }
static int64_t onion_tick(void) { return INT64_MAX; }
static void onion_json(char *b, size_t cap, size_t *at) { (void)b, (void)cap, (void)at; }
static void onion_peer_json(const struct peer *p, char *b, size_t cap, size_t *at) { (void)p, onion_json(b, cap, at); }
static void onion_net_json(const struct net *t, char *b, size_t cap, size_t *at) { (void)t, onion_json(b, cap, at); }
#endif
