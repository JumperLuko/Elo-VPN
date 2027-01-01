/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c. Ports for one friend, or for the friends of a network.
 *
 * "allow" opens a port to everybody. Here a person or a network gets ports of
 * its own, and can lose the ones for everybody:
 *   - who lost them as a person has only the ports given to that person;
 *   - all others have those, the ones of each network that both are in, and
 *     the ones for everybody when at least one of these networks has them.
 * It is a sum because a friend has one address, whatever the network: who has
 * to be held back is held back as a person.
 *
 * A port can have an end, after which it is as if it had been closed by hand.
 *
 * A person can also be blocked: then it is no friend of this PC, as if it had
 * left (peers_sync), and only here. The others in the network keep it.
 *
 * When any of this changes the firewall asks again for each connection, so a
 * port that is closed also ends what came by it. Chat, calls, files and ping
 * belong to Elo and go on. What it says to the friend is in access_ask.h; older
 * versions skip these lines of the state. */
enum { LEASES = 16 };
struct grant {
    int used, net, shut, blocked;  /* net: of a network, not of a person; shut: without the ports for everybody; blocked: a person that is no friend here */
    uint8_t who[32];      /* the key of the person, or the 8 bytes of the network */
    struct list l, f;     /* f: of forward.h, while it runs */
    int64_t until[LEASES]; /* when each port ends, by the clock on the wall; 0 = it does not */
};
static struct grant grants[MAX_LISTS];
static int talks_stale;   /* the rules changed: maybe there is something to tell, see access_ask.h */

static int firewall(void), member(const struct net *t, const uint8_t k[32]), parse_rules(const char *s, struct rule r[MAX_RULES]), id_is(const uint8_t k[32], const char *h);
static struct peer *by_pub(const uint8_t k[32]), *peer_find(const char *who);
static struct net *net_by_id(const char *h);
static void peers_sync(void), councils_sync(void), orgs_sync(void), domains_sync(void), onion_sync(void), fwds_sync(void);
static int rules_all(struct rule r[MAX_RULES + 16]); /* forward.h: the ports for everybody, with its own */
static const char *talk_order(const char *what, char *v, const char *who); /* access_ask.h */
static void passes_json(const char *name, const struct rule *r, int k, int all, char *b, size_t cap, size_t *at); /* passage.h */

static const char *spare_name(const uint8_t k[32]) /* of somebody that is not a friend at the moment */
{
    for (int i = 0; i < nspare; i++) if (!memcmp(spare[i].pub, k, 32)) return spare[i].name;
    return "";
}
static struct grant *grant_of(const uint8_t *who, int net)
{
    for (int i = 0; i < MAX_LISTS; i++) if (grants[i].used && grants[i].net == net && !memcmp(grants[i].who, who, net ? 8 : 32)) return &grants[i];
    return 0;
}
static void grant_tidy(struct grant *g) { if (!g->l.n && !g->f.n && !g->shut && !g->blocked) g->used = 0; }
static int blocked(const uint8_t k[32])
{
    const struct grant *g = grant_of(k, 0);
    return g && g->blocked;
}
/* a friend, now or when a network is turned on again */
static int known_friend(const uint8_t k[32])
{
    for (int i = 0; i < MAX_NETS; i++) if (nets[i].used && (nets[i].state == N_MEMBER || nets[i].state == N_PAUSED) && member(&nets[i], k) >= 0) return 1;
    return by_pub(k) != 0;
}
static struct grant *grant_new(const uint8_t *who, int net)
{
    struct grant *g = grant_of(who, net);
    for (int i = 0; i < MAX_LISTS && !g; i++) if (!grants[i].used) g = &grants[i], *g = (struct grant){.used = 1, .net = net}, memcpy(g->who, who, net ? 8 : 32);
    /* no room: who was held back and is not a friend any more makes some */
    for (int i = 0; i < MAX_LISTS && !g; i++) if (!grants[i].net && !known_friend(grants[i].who)) g = &grants[i], *g = (struct grant){.used = 1, .net = net}, memcpy(g->who, who, net ? 8 : 32);
    return g;
}
static void lease_drop(struct grant *g, int k)
{
    int left = --g->l.n - k;
    memmove(g->l.r + k, g->l.r + k + 1, (size_t)left * sizeof *g->l.r), memmove(g->until + k, g->until + k + 1, (size_t)left * sizeof *g->until);
}
static void lease_del(struct grant *g, struct rule r)
{
    for (int k = g->l.n; k--;) if (g->l.r[k].lo == r.lo && g->l.r[k].hi == r.hi && !(g->l.r[k].proto &= (uint8_t)~r.proto)) lease_drop(g, k);
}
/* what was given last is what counts; -1 when there is no room */
static int lease_add(struct grant *g, struct rule r, int64_t until)
{
    for (int k = 0; k < g->l.n; k++) if (g->l.r[k].lo == r.lo && g->l.r[k].hi == r.hi) r.pass |= g->l.r[k].pass; /* only its end changes */
    lease_del(g, r);
    for (int k = 0; k < g->l.n; k++) if (g->l.r[k].lo == r.lo && g->l.r[k].hi == r.hi && g->until[k] == until) return g->l.r[k].proto |= r.proto, 0;
    if (g->l.n == LEASES) return -1;
    g->l.r[g->l.n] = r, g->until[g->l.n++] = until;
    return 0;
}
/* what this friend has: which lists, and whether the ports for everybody. 0 = the same as anybody */
static int guest_of(const struct peer *p, struct guest *g)
{
    int nets_ = 0, shut = 0, any = 0;
    for (int i = 0; i < MAX_LISTS; i++) any |= grants[i].used;
    if (!any) return 0;
    *g = (struct guest){.ip = p->ip, .id = get32(p->id)};
    for (int i = 0; i < MAX_LISTS; i++) if (grants[i].used && !grants[i].net && !memcmp(grants[i].who, p->card.pub, 32)) g->lists |= (uint64_t)1 << i, g->shut = grants[i].shut;
    for (int i = 0; i < MAX_NETS && !g->shut; i++) if (nets[i].used && nets[i].state == N_MEMBER && member(&nets[i], p->card.pub) >= 0) {
        const struct grant *a = grant_of(nets[i].id, 1);
        nets_++;
        if (a) g->lists |= (uint64_t)1 << (a - grants), shut += a->shut;
    }
    if (nets_ && shut == nets_) g->shut = 1;
    return g->lists || g->shut;
}
/* all of them, and a copy of the lists for who looks at the packets */
static int guests_all(struct guest g[MAX_PEERS], struct list l[MAX_LISTS])
{
    static int had;
    int n = 0, any = 0;
    for (int i = 0; i < MAX_LISTS; i++) any |= grants[i].used;
    for (int i = 0; i < MAX_LISTS && (any || had); i++) for (int k = (l[i] = grants[i].l).n; k < LIST_PORTS && k - grants[i].l.n < grants[i].f.n; k++) l[i].r[k] = grants[i].f.r[k - grants[i].l.n], l[i].n++;
    had = any;
    for (int i = 0; i < MAX_PEERS && any; i++) if (peers[i].used && guest_of(&peers[i], &g[n])) n++;
    return n;
}
/* who is in the networks changed: the ports of who left go too, but who was
 * held back is still held back after coming in again */
static void grants_sync(void)
{
    int any = 0;
    for (int i = 0; i < MAX_LISTS; i++) if (grants[i].used) {
        struct grant *g = &grants[i];
        int there = !g->net && known_friend(g->who);
        for (int k = 0; k < MAX_NETS && g->net; k++) there |= nets[k].used && !memcmp(nets[k].id, g->who, 8);
        if (!there) g->l.n = 0, g->shut &= !g->net;
        grant_tidy(g);
        any = 1;
    }
    if (any && is_on) firewall();
    councils_sync(), orgs_sync(), domains_sync(), onion_sync(), fwds_sync();
}
static int64_t grants_tick(void)
{
    int64_t t = wall(), next = INT64_MAX;
    static int late; /* the firewall refused it: what ended may still be open */
    int ended = 0;
    for (int i = 0; i < MAX_LISTS; i++) if (grants[i].used) {
        struct grant *g = &grants[i];
        for (int k = g->l.n; k--;) if (g->until[k]) {
            if (g->until[k] <= t) lease_drop(g, k), ended = 1;
            else if (g->until[k] - t < next) next = g->until[k] - t;
        }
        grant_tidy(g);
    }
    if (ended) dirty = 1, save_state();
    if (ended || late) late = is_on && firewall();
    if (late) return now + 5000;
    return next == INT64_MAX ? next : now + (next < 60000 ? next : 60000); /* somebody may set the clock */
}
static void rule_text(char b[24], struct rule r)
{
    int n = snprintf(b, 24, "%s/%d", r.proto == R_BOTH ? "both" : r.proto == R_TCP ? "tcp" : "udp", r.lo);
    if (r.hi > r.lo) snprintf(b + n, 24 - (size_t)n, "-%d", r.hi);
}
static void grants_save(FILE *f)
{
    for (int i = 0; i < MAX_LISTS; i++) if (grants[i].used && (grants[i].l.n || grants[i].shut || grants[i].blocked)) {
        const struct grant *g = &grants[i];
        fprintf(f, "access %c %d ", g->net ? 'n' : 'p', g->shut | g->blocked << 1), hex(f, g->who, g->net ? 8 : 32), fputs("\n", f);
        for (int k = 0; k < g->l.n; k++) fprintf(f, "lease %d %d %d %lld%s\n", g->l.r[k].proto, g->l.r[k].lo, g->l.r[k].hi, (long long)g->until[k], g->l.r[k].pass ? " 1" : "");
    }
}
static struct grant *grant_read;
static void grant_load(const char *l)
{
    uint8_t who[32];
    int net = *l == 'n', len = net ? 8 : 32;
    const char *h = l + 4;
    grant_read = 0;
    if (strlen(l) > 4 && unhex(&h, who, len) == len && (grant_read = grant_new(who, net))) grant_read->shut = l[2] == '1' || l[2] == '3', grant_read->blocked = !net && (l[2] == '2' || l[2] == '3');
}
static void lease_load(const char *l)
{
    int p, lo, hi, pass = 0;
    long long until;
    if (grant_read && sscanf(l, "%d %d %d %lld %d", &p, &lo, &hi, &until, &pass) >= 4 && p >= R_TCP && p <= R_BOTH && lo > 0 && hi >= lo && hi < 65536 && (!until || until > wall()))
        lease_add(grant_read, (struct rule){(uint8_t)p, (uint16_t)lo, (uint16_t)hi, pass == 1}, until);
}
static const char *access_to(const char *s, uint8_t who[32], int *net) /* an id, an address or a name */
{
    const struct net *t = net_by_id(s);
    const struct peer *p = t || !*s ? 0 : peer_find(s);
    for (int i = 0; i < MAX_NETS && !t && !p; i++) if (nets[i].used && !strcasecmp(nets[i].name, s)) t = &nets[i];
    if (t && t->state != N_MEMBER && t->state != N_PAUSED) return "not_member";
    for (int i = 0; i < MAX_LISTS && !t && !p; i++) if (grants[i].used && *s && grants[i].blocked && (id_is(grants[i].who, s) || !strcasecmp(spare_name(grants[i].who), s))) return memcpy(who, grants[i].who, 32), *net = 0, NULL;
    if (t) memset(who, 0, 32), memcpy(who, t->id, 8), *net = 1;
    else if (p) memcpy(who, p->card.pub, 32), *net = 0;
    return t || p ? 0 : "unknown";
}
/* everything or nothing: the change stays when the firewall takes it and it is saved */
static struct grant grants_old[MAX_LISTS];
static const char *grants_done(const char *err)
{
    if (!err && is_on && firewall()) err = "firewall";
    if (!err) return save_state(), NULL;
    memcpy(grants, grants_old, sizeof grants);
    if (is_on) firewall();
    return err;
}
static const char *grant_give(const uint8_t *who, int net, const struct rule *r, int n, long minutes)
{
    const char *err = 0;
    memcpy(grants_old, grants, sizeof grants);
    struct grant *g = grant_new(who, net);
    if (!g) return "full";
    for (int i = 0; i < n && !err; i++) if (lease_add(g, r[i], minutes ? wall() + minutes * 60000 : 0)) err = "full";
    return grants_done(err);
}
static const char *grant_block(const uint8_t *who, int on)
{
    struct grant *g = on ? grant_new(who, 0) : grant_of(who, 0);
    if (!g) return on ? "full" : NULL;
    if (on) { /* what it had does not come back with it, nor the use of this PC without a question */
        const struct peer *p = by_pub(who);
        g->l.n = 0, trust_set(who, 0);
        if (p) chat_left(p->id); /* who is using this PC, or watching its screen, stops now: the window hears it */
    }
    g->blocked = on, grant_tidy(g);
    return peers_sync(), save_state(), NULL;
}
/* "tcp/22@60": takes the minutes off */
static int minutes_of(char *v, long *minutes)
{
    char *end = strchr(v, '@'), *rest;
    if (!end || !isdigit((unsigned char)end[1])) return 0;
    *minutes = strtol(end + 1, &rest, 10), *end = 0;
    return *rest || *minutes < 1 || *minutes > 65535; /* 45 days */
}
/* "allow PORTS WHO", or PORTS@MINUTES for that long; "deny PORTS WHO",
 * "everybody 0|1 WHO": whether the ports for everybody are for this one too; "block 0|1 WHO" */
static const char *access_order(char *what)
{
    char *v = strchr(what, ' '), *to = v ? strchr(v + 1, ' ') : 0;
    struct rule r[MAX_RULES];
    uint8_t who[32];
    long minutes = 0;
    int net = 0, k = 0, gives = !strncmp(what, "allow ", 6);
    if (!to) return "command";
    *v++ = 0, *to++ = 0;
    if (!strcmp(what, "ask") || !strcmp(what, "unask") || !strcmp(what, "yes") || !strcmp(what, "no")) return talk_order(what, v, to);
    if (strcmp(what, "everybody") && strcmp(what, "block")) {
        if (!gives && strcmp(what, "deny")) return "command";
        if (gives && minutes_of(v, &minutes)) return "command";
        if ((k = parse_rules(v, r)) < 0) return "port";
    } else if ((*v != '0' && *v != '1') || v[1]) return "command";
    const char *err = access_to(to, who, &net);
    if (err) return err;
    if (gives) return grant_give(who, net, r, k, minutes);
    if (*what == 'b') return net ? "command" : grant_block(who, *v == '1');
    memcpy(grants_old, grants, sizeof grants);
    struct grant *g = grant_new(who, net);
    if (!g) return "full";
    if (*what == 'e') g->shut = *v == '0';
    for (int i = 0; i < k; i++) lease_del(g, r[i]);
    grant_tidy(g);
    return grants_done(0);
}
/* for the window: what is set for it ("tcp/22@1767052800" with its end, in seconds since 1970), and what a friend has in all */
static void access_json(const struct grant *g, char *b, size_t cap, size_t *at)
{
    size_t n = *at;
    char t[24];
    if (!g || (!g->l.n && !g->shut && !g->blocked)) return;
    ADD(",\"access\":{\"everybody\":%s,\"ports\":[", g->shut ? "false" : "true");
    for (int i = 0; i < g->l.n; i++) {
        rule_text(t, g->l.r[i]), ADD("%s\"%s", i ? "," : "", t);
        if (g->until[i]) ADD("@%lld", (long long)g->until[i] / 1000);
        ADD("\"");
    }
    ADD("]");
    for (int i = 0; i < g->l.n; i++) if (g->l.r[i].pass) { passes_json("passes", g->l.r, g->l.n, 0, b, cap, &n); break; }
    ADD("}"), *at = n;
}
static void list_add(struct rule *l, int *n, int most, struct rule r) /* as rule_add(), to any list */
{
    for (int i = 0; i < *n; i++) if (l[i].lo == r.lo && l[i].hi == r.hi) { l[i].proto |= r.proto; return; }
    if (*n < most) l[(*n)++] = r;
}
static void reach_json(const struct peer *p, char *b, size_t cap, size_t *at)
{
    struct guest g;
    struct rule r[64];
    size_t n = *at;
    int k = 0;
    char t[24];
    if (!guest_of(p, &g)) return;
    for (int i = 0; i < MAX_LISTS; i++) if (g.lists >> i & 1) {
        for (int m = 0; m < grants[i].l.n; m++) list_add(r, &k, 64, grants[i].l.r[m]);
        for (int m = 0; m < grants[i].f.n; m++) list_add(r, &k, 64, grants[i].f.r[m]);
    }
    ADD(",\"reach\":{\"everybody\":%s,\"ports\":[", g.shut ? "false" : "true");
    for (int i = 0; i < k; i++) rule_text(t, r[i]), ADD("%s\"%s\"", i ? "," : "", t);
    ADD("]}"), *at = n;
}

/* ---- the lists in the firewall, for firewall() in elod.c */
#ifdef USER_NET
static void guests_tell(void) /* filter.c looks at every packet of a friend */
{
    static struct guest g[MAX_GUESTS];
    static struct list l[MAX_LISTS];
    int n = guests_all(g, l);
    talks_stale = 1, tun_guests(g, n, l);
}
#else
#define PORTS(r) for (int p = R_TCP; p <= R_UDP; p++) if ((r).proto & p) { /* older nft refuses a range of one port */ \
        ADD("  %s dport %d", p == R_TCP ? "tcp" : "udp", (r).lo); \
        if ((r).hi > (r).lo) ADD("-%d", (r).hi); \
        ADD(" ct mark set %u accept\n", mark); \
    }
/* those of the guests that are wanted, as "ip saddr { ... } WHAT" and the same for IPv6 */
static const char *guests_by = ""; /* or "ct original ": who began it, in passage.h */
static size_t guests_in(char *b, size_t cap, size_t n, const struct guest *g, int ng, int list, const char *what)
{
    for (int six = 0; six < 2; six++) {
        int some = 0;
        for (int i = 0; i < ng; i++) if (list < 0 ? g[i].shut : (int)(g[i].lists >> list & 1)) {
            uint8_t id[4];
            put32(id, g[i].id);
            if (some++) ADD(", ");
            else ADD("  %s%s saddr { ", guests_by, six ? "ip6" : "ip");
            ADD("%s", six ? ip6s(id) : ip4s(g[i].ip));
        }
        if (some) ADD(" } %s\n", what);
    }
    return n;
}
#endif
