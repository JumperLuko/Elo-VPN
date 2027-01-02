/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c, after organic.h. A name of the Internet as a place to
 * meet again.
 *
 * Friends find each other by the addresses that they had the last time, and by
 * a friend of both. Two PCs that were off while the address of each changed
 * have neither. When one of them has a name that follows its address, as those
 * of DuckDNS or of many routers do, the other one asks for the name.
 *
 * Somebody else keeps the name up to date: a script, the router. Elo only tells
 * it to the friends, over the tunnel, and looks it up when one is missing.
 * What it finds is one more address to try, and WireGuard knows whether that is
 * the friend: a name that lies leads nowhere. The ports are the ones of the last
 * card, because a name has none.
 *
 *   'd' name     you find me here too; nothing after it: not any more
 *   'D' sum[4]   I have it
 *
 * Whoever has the name sees where its PC is for as long as the name exists. So
 * in a network of organic.h it only goes to who the person knows: who let this
 * PC in, who it let in, and who it allowed by name.
 *
 * Nothing here runs without a name. With one, and with everybody connected,
 * nothing runs either. */
enum { DOMAIN_MAX = 253, LOOK_AT_ONCE = 16, LOOK_FIRST = 4000, T_LOOK = 99 /* only wakes the service: domains_tick reads it */ };
static char my_domain[DOMAIN_MAX + 1];
static int had_domain; /* some friend may know one of this PC that is no longer good */
static struct dname { uint8_t pub[32]; char name[DOMAIN_MAX + 1]; } *dnames; /* of the friends */
static int ndnames;
static struct dpeer { uint8_t id[4]; int told, tries, looks; int64_t tell, look; } dpeers[MAX_PEERS];
static struct { int fd, len, n, mine; uint8_t id[LOOK_AT_ONCE][4]; char b[160]; } look = {.fd = -1};
static struct { int asked, done, n; struct ep e[4]; } mine_is; /* what my own name says */

static struct dpeer *dpeer_of(const struct peer *p)
{
    struct dpeer *d = &dpeers[p - peers];
    if (memcmp(d->id, p->id, 4)) memset(d, 0, sizeof *d), memcpy(d->id, p->id, 4);
    return d;
}
static struct dname *dname_of(const uint8_t who[32])
{
    for (int i = 0; i < ndnames; i++) if (!memcmp(dnames[i].pub, who, 32)) return &dnames[i];
    return 0;
}
static int dname_put(const uint8_t who[32], const char *name, size_t n) /* 1: it is another one now */
{
    struct dname *d = dname_of(who);
    if (!n) return d ? *d = dnames[--ndnames], 1 : 0;
    if (d && strlen(d->name) == n && !memcmp(d->name, name, n)) return 0;
    if (!d) {
        if (ndnames >= MAX_PEERS || !(d = realloc(dnames, (size_t)(ndnames + 1) * sizeof *d))) return 0;
        dnames = d, d += ndnames++, memcpy(d->pub, who, 32);
    }
    return memcpy(d->name, name, n), d->name[n] = 0, 1;
}
static uint32_t domain_sum(const void *name, size_t n)
{
    uint8_t h[4];
    return crypto_blake2b(h, 4, name, n), get32(h);
}

/* ---- telling mine */
static int domain_goes(const struct peer *p)
{
    for (int i = 0; i < MAX_NETS; i++) if (nets[i].used && nets[i].state == N_MEMBER && member(&nets[i], p->card.pub) >= 0) {
        const struct organic *o = org_of(&nets[i]);
        if (!o || org_named(o, p->card.pub)) return 1;
    }
    return 0;
}
static void domains_again(void) /* another name, or somebody else may have it */
{
    for (int i = 0; i < MAX_PEERS; i++) if (peers[i].used) dpeer_of(&peers[i])->told = dpeer_of(&peers[i])->tries = 0, dpeer_of(&peers[i])->tell = now;
}
static void domain_up(struct peer *p) /* a friend that knows about this connected */
{
    struct dpeer *d = dpeer_of(p);
    d->told = d->tries = 0, d->tell = now;
}
static void domain_in(struct peer *p, const uint8_t *b, int n)
{
    if (b[0] == 'D' && n == 5) {
        if (get32(b + 1) == domain_sum(my_domain, strlen(my_domain))) dpeer_of(p)->told = 1;
        return;
    }
    if (b[0] != 'd' || !p->admitted || (n > 1 && !rust_name_good(b + 1, (size_t)n - 1))) return;
    if (dname_put(p->card.pub, (const char *)b + 1, (size_t)n - 1)) dirty = 1, save_soon();
    uint8_t r[5] = {'D'};
    put32(r + 1, domain_sum(b + 1, (size_t)n - 1)), kin_send(p, r, 5);
}

/* ---- looking up */
#ifndef _WIN32
static void look_go(const char *const *names, int n)
{
    int f[2];
    if (ultra || look.fd >= 0 || pipe2(f, O_CLOEXEC) < 0) return;
    pid_t pid = fork();
    if (!pid) { /* as in helper_go(): the resolver never runs in the service, nor sees its key */
        sigset_t none;
        sigemptyset(&none), sigprocmask(SIG_SETMASK, &none, 0), prctl(PR_SET_PDEATHSIG, SIGKILL), explicit_bzero(key, sizeof key);
        if (dup2(f[1], 3) == 3) close_range(4, ~0u, 0), f[1] = 3;
        alarm(25);
        for (int i = 0; i < n; i++) {
            struct addrinfo h = {.ai_socktype = SOCK_DGRAM}, *r = 0;
            int seen[2] = {0};
            struct ep e;
            if (getaddrinfo(names[i], 0, &h, &r)) continue;
            for (struct addrinfo *a = r; a; a = a->ai_next) if (!ep_from_sa(&e, a->ai_addr) && ep_public(&e) && seen[!!e.v6]++ < 2) dprintf(f[1], "%d %s\n", i, ep_ip(&e));
        }
        _exit(0);
    }
    close(f[1]);
    if (pid < 0) { close(f[0]); return; }
    look.fd = f[0], look.len = 0, fcntl(look.fd, F_SETFL, O_NONBLOCK), watch_fd(look.fd, T_LOOK, 0, 0);
}
#else
static void look_go(const char *const *names, int n) { (void)names, (void)n; }
#endif
static void look_found(struct peer *p, const struct ep *at)
{
    uint16_t port_[CODE_CAND + 1];
    int n = 0, new_ = 0;
    port_[n++] = p->card.port;
    for (int i = 0; i < p->card.n; i++) if (p->card.c[i].kind != K_LAN && p->card.c[i].e.v6 == at->v6) port_[n++] = p->card.c[i].e.port;
    for (int i = 0; i < n; i++) {
        struct ep e = *at;
        int had = !port_[i];
        e.port = port_[i];
        for (int k = 0; k < p->nc && !had; k++) had = ep_eq(&p->cand[k].e, &e);
        if (!had) cand_add(p, K_SEEN, &e), new_ = 1;
    }
    if (new_ && p->state == S_SEARCH) dbg("%s: its name says %s", p->card.name, eps(at)), search(p, 60000);
}
static void look_line(const char *l)
{
    char ip[64];
    int i;
    struct ep e;
    if (sscanf(l, "%d %63s", &i, ip) != 2 || i < 0 || i >= look.n || ep_parse(&e, ip, 1) || !ep_public(&e)) return;
    if (i == look.mine) { if (mine_is.n < 4) mine_is.e[mine_is.n++] = e; return; }
    struct peer *p = by_id(look.id[i]);
    if (p && !online(p) && is_on) look_found(p, &e);
}
static void look_read(void)
{
    for (;;) {
        size_t left = sizeof look.b - 1 - (size_t)look.len % sizeof look.b;
        ssize_t n = left ? read(look.fd, look.b + sizeof look.b - 1 - left, left) : 0;
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
        if (n <= 0) break;
        look.len += (int)n, look.b[look.len] = 0;
        char *s = look.b, *e;
        while ((e = strchr(s, '\n'))) *e = 0, look_line(s), s = e + 1;
        look.len -= (int)(s - look.b), memmove(look.b, s, (size_t)look.len);
    }
    close(look.fd), look.fd = -1;
    if (look.mine >= 0) mine_is.done = 1, dirty = 1;
}
/* A friend that is missing: soon, then every 5 minutes for a day, and then every
 * half an hour. Until it is back, Elo calls its last addresses every 15 seconds
 * anyway, so one more question to the resolver is nothing. */
static int64_t look_gap(int looks) { return looks == 1 ? 40000 : looks == 2 ? 120000 : looks < 290 ? 300000 : 1800000; }
static void looks_again(void) { for (int i = 0; ndnames && i < MAX_PEERS; i++) dpeers[i].looks = 0, dpeers[i].look = 0; }
static int64_t domains_tick(void)
{
    int64_t next = INT64_MAX;
    if (look.fd >= 0) look_read();
    if (!had_domain && !ndnames && !mine_is.asked) return next;
    const char *names[LOOK_AT_ONCE];
    int n = 0;
    look.mine = look.fd >= 0 ? look.mine : -1;
    if (mine_is.asked && look.fd < 0) mine_is.asked = 0, mine_is.n = 0, *my_domain ? (void)(look.mine = n, names[n++] = my_domain) : (void)0;
    for (int i = 0; i < MAX_PEERS; i++) if (peers[i].used) {
        struct peer *p = &peers[i];
        struct dpeer *d = dpeer_of(p);
        if (online(p)) {
            d->look = 0, d->looks = 0;
            if (!had_domain || !d->tell || !(kin_of(p)->knows & KIN_ALL & KIN_DOMAIN)) continue;
            if (d->told || !p->admitted || !domain_goes(p)) { d->tell = 0; continue; }
            if (now >= d->tell) {
                uint8_t b[1 + DOMAIN_MAX] = {'d'};
                size_t len = strlen(my_domain);
                memcpy(b + 1, my_domain, len), kin_send(p, b, 1 + len), d->tell = ++d->tries < KIN_TRIES ? now + (400 << d->tries) : 0;
            }
            if (d->tell && d->tell < next) next = d->tell;
            continue;
        }
        const struct dname *w = ndnames && is_on && (have4 || have6) && p->admitted && p->card.n ? dname_of(p->card.pub) : 0;
        if (!w) { d->look = 0; continue; }
        if (!d->look) d->look = now + LOOK_FIRST;
        if (now >= d->look && look.fd < 0 && n < LOOK_AT_ONCE) memcpy(look.id[n], p->id, 4), names[n++] = w->name, d->look = now + look_gap(++d->looks);
        if (d->look > now && d->look < next) next = d->look; /* else its turn is when the ones of now are back */
    }
    if (n) look.n = n, look_go(names, n);
    return next;
}

/* ---- and the rest */
static void domains_sync(void) /* who is no friend any more has no name here */
{
    for (int i = ndnames - 1; i >= 0; i--) if (!known_friend(dnames[i].pub)) dnames[i] = dnames[--ndnames];
}
static void domains_save(FILE *f)
{
    if (had_domain) fprintf(f, "domain %s\n", *my_domain ? my_domain : "-");
    for (int i = 0; i < ndnames; i++) fputs("domain_of ", f), hex(f, dnames[i].pub, 32), fprintf(f, "%s\n", dnames[i].name);
}
static int domain_load(const char *l)
{
    if (!strncmp(l, "domain ", 7)) {
        if (rust_name_good((const uint8_t *)l + 7, strlen(l + 7))) snprintf(my_domain, sizeof my_domain, "%s", l + 7);
        return had_domain = 1;
    }
    if (strncmp(l, "domain_of ", 10)) return 0;
    uint8_t who[32];
    l += 10;
    if (unhex(&l, who, 32) != 32) return 1;
    while (*l == ' ') l++;
    if (rust_name_good((const uint8_t *)l, strlen(l))) dname_put(who, l, strlen(l));
    return 1;
}
/* domain set NAME | domain off | domain check */
static const char *domain_order(char *l)
{
    int off = !strcmp(l, "off");
    if (!strcmp(l, "check")) return mine_is.asked = *my_domain != 0, NULL;
    if (!off && strncmp(l, "set ", 4)) return "command";
    char *name = off ? l + 3 : l + 4;
    size_t n = strlen(name);
    if (n && name[n - 1] == '.') name[--n] = 0; /* the dot of the root */
    for (size_t i = 0; i < n; i++) name[i] = (char)tolower((unsigned char)name[i]);
    if (!off && !rust_name_good((const uint8_t *)name, n)) return "domain";
    if (!strcmp(my_domain, name)) return NULL;
    memcpy(my_domain, name, n + 1), had_domain = 1, mine_is.done = 0, mine_is.asked = n > 0, domains_again(), save_state();
    return NULL;
}
/* here: it says an address of this PC. A PC has many IPv6 addresses in the one network of its home */
static const char *domain_is(void)
{
    if (!mine_is.done || !ready || !have_card) return "asking";
    if (!mine_is.n) return "none";
    for (int i = 0; i < mine_is.n; i++) for (int k = 0; k < me.n; k++) {
        const struct ep *a = &mine_is.e[i], *b = &me.c[k].e;
        if (me.c[k].kind != K_LAN && a->v6 == b->v6 && !memcmp(a->a, b->a, a->v6 ? 8 : 4)) return "here";
    }
    return "other";
}
static void domain_json(char *b, size_t cap, size_t *at)
{
    size_t n = *at;
    ADD(",\"domain\":{\"name\":\"%s\"", my_domain);
    if (*my_domain) ADD(",\"is\":\"%s\",\"ip\":\"%s\"", domain_is(), mine_is.done && mine_is.n ? ep_ip(&mine_is.e[0]) : "");
    ADD("}"), *at = n;
}
static void domain_of_json(const struct peer *p, char *b, size_t cap, size_t *at)
{
    const struct dname *d = ndnames ? dname_of(p->card.pub) : 0;
    size_t n = *at;
    if (d) ADD(",\"domain\":\"%s\"", d->name), *at = n;
}
