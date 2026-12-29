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
 * When any of this changes the firewall asks again for each connection, so a
 * port that is closed also ends what came by it. Chat, calls, files and ping
 * belong to Elo and go on. Nothing of this is told to anybody, and older versions
 * skip these lines of the state. */
struct grant {
    int used, net, shut;  /* net: of a network, not of a person; shut: without the ports for everybody */
    uint8_t who[32];      /* the key of the person, or the 8 bytes of the network */
    struct list l;
};
static struct grant grants[MAX_LISTS];

static struct grant *grant_of(const uint8_t *who, int net)
{
    for (int i = 0; i < MAX_LISTS; i++) if (grants[i].used && grants[i].net == net && !memcmp(grants[i].who, who, net ? 8 : 32)) return &grants[i];
    return 0;
}
static struct grant *grant_new(const uint8_t *who, int net)
{
    struct grant *g = grant_of(who, net);
    for (int i = 0; i < MAX_LISTS && !g; i++) if (!grants[i].used) g = &grants[i], *g = (struct grant){.used = 1, .net = net}, memcpy(g->who, who, net ? 8 : 32);
    return g;
}
/* a friend, now or when a network is turned on again */
static int known_friend(const uint8_t k[32])
{
    for (int i = 0; i < MAX_NETS; i++) if (nets[i].used && (nets[i].state == N_MEMBER || nets[i].state == N_PAUSED) && member(&nets[i], k) >= 0) return 1;
    return by_pub(k) != 0;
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
    for (int i = 0; i < MAX_LISTS && (any || had); i++) l[i] = grants[i].l;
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
        if (!g->l.n && !g->shut) g->used = 0;
        any = 1;
    }
    if (any && is_on) firewall();
}
static void rule_text(char b[24], struct rule r)
{
    int n = snprintf(b, 24, "%s/%d", r.proto == R_BOTH ? "both" : r.proto == R_TCP ? "tcp" : "udp", r.lo);
    if (r.hi > r.lo) snprintf(b + n, 24 - (size_t)n, "-%d", r.hi);
}
static void grants_save(FILE *f)
{
    for (int i = 0; i < MAX_LISTS; i++) if (grants[i].used) {
        const struct grant *g = &grants[i];
        fprintf(f, "access %c %d ", g->net ? 'n' : 'p', g->shut), hex(f, g->who, g->net ? 8 : 32), fputs("\n", f);
        for (int k = 0; k < g->l.n; k++) fprintf(f, "lease %d %d %d\n", g->l.r[k].proto, g->l.r[k].lo, g->l.r[k].hi);
    }
}
static struct grant *grant_read;
static void grant_load(const char *l)
{
    uint8_t who[32];
    int net = *l == 'n', len = net ? 8 : 32;
    const char *h = l + 4;
    grant_read = 0;
    if (strlen(l) > 4 && unhex(&h, who, len) == len && (grant_read = grant_new(who, net))) grant_read->shut = l[2] == '1';
}
static void lease_load(const char *l)
{
    int p, lo, hi;
    if (grant_read && sscanf(l, "%d %d %d", &p, &lo, &hi) == 3 && p >= R_TCP && p <= R_BOTH && lo > 0 && hi >= lo && hi < 65536)
        rule_add(grant_read->l.r, &grant_read->l.n, LIST_PORTS, (struct rule){(uint8_t)p, (uint16_t)lo, (uint16_t)hi});
}
static const char *access_to(const char *s, uint8_t who[32], int *net) /* an id, an address or a name */
{
    const struct net *t = net_by_id(s);
    const struct peer *p = t ? 0 : peer_find(s);
    for (int i = 0; i < MAX_NETS && !t && !p; i++) if (nets[i].used && !strcasecmp(nets[i].name, s)) t = &nets[i];
    if (t && t->state != N_MEMBER && t->state != N_PAUSED) return "not_member";
    if (t) memset(who, 0, 32), memcpy(who, t->id, 8), *net = 1;
    else if (p) memcpy(who, p->card.pub, 32), *net = 0;
    return t || p ? 0 : "unknown";
}
/* "allow PORTS WHO", "deny PORTS WHO", and "everybody 0|1 WHO": whether the ports for everybody are for this one too */
static const char *access_order(char *what)
{
    static struct grant old[MAX_LISTS];
    char *v = strchr(what, ' '), *to = v ? strchr(v + 1, ' ') : 0;
    struct rule r[MAX_RULES];
    uint8_t who[32];
    int net = 0, k = 0, gives = !strncmp(what, "allow ", 6);
    if (!to) return "command";
    *v++ = 0, *to++ = 0;
    if (strcmp(what, "everybody")) {
        if (!gives && strcmp(what, "deny")) return "command";
        if ((k = parse_rules(v, r)) < 0) return "port";
    } else if ((*v != '0' && *v != '1') || v[1]) return "command";
    const char *err = access_to(to, who, &net);
    if (err) return err;
    memcpy(old, grants, sizeof old);
    struct grant *g = grant_new(who, net);
    if (!g) return "full";
    if (*what == 'e') g->shut = *v == '0';
    for (int i = 0; i < k && !err; i++) {
        if (!gives) rule_del(g->l.r, &g->l.n, r[i]);
        else if (rule_add(g->l.r, &g->l.n, LIST_PORTS, r[i])) err = "full";
    }
    if (!g->l.n && !g->shut) g->used = 0;
    if (!err && is_on && firewall()) err = "firewall";
    if (!err) return save_state(), NULL;
    memcpy(grants, old, sizeof old);
    if (is_on) firewall();
    return err;
}
/* for the window: what is set for it, and what a friend has in all */
static void access_json(const struct grant *g, char *b, size_t cap, size_t *at)
{
    size_t n = *at;
    char t[24];
    if (!g) return;
    ADD(",\"access\":{\"everybody\":%s,\"ports\":[", g->shut ? "false" : "true");
    for (int i = 0; i < g->l.n; i++) rule_text(t, g->l.r[i]), ADD("%s\"%s\"", i ? "," : "", t);
    ADD("]}"), *at = n;
}
static void reach_json(const struct peer *p, char *b, size_t cap, size_t *at)
{
    struct guest g;
    struct rule r[64];
    size_t n = *at;
    int k = 0;
    char t[24];
    if (!guest_of(p, &g)) return;
    for (int i = 0; i < MAX_LISTS; i++) if (g.lists >> i & 1) for (int m = 0; m < grants[i].l.n; m++) rule_add(r, &k, 64, grants[i].l.r[m]);
    ADD(",\"reach\":{\"everybody\":%s,\"ports\":[", g.shut ? "false" : "true");
    for (int i = 0; i < k; i++) rule_text(t, r[i]), ADD("%s\"%s\"", i ? "," : "", t);
    ADD("]}"), *at = n;
}
