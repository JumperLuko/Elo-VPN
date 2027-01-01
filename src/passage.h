/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c, after access.h. What a friend reaches through this PC.
 *
 * A port of this PC may not end in it: the system can send it on to a network
 * inside of it, as the one of containers or of virtual machines. The packet
 * then passes through and never arrives here, so a port that was allowed does
 * not open it: see "chain forward" of firewall().
 *   - "pass" of a rule: what comes to that port may be sent on. The same lists,
 *     limits and friends as the port itself, looked up by the port that the
 *     friend called and not by the one where it goes;
 *   - open: every port that this PC sends on, for all friends. Not for who only
 *     has the ports of its own, nor for an organic network.
 * It is only what this PC redirects, and only what a friend began: nobody in
 * there can call a friend, and no other PC is reached by its own address (the
 * answer would come from an address that is not of this friend, and every
 * Enlace throws that away).
 *
 * Nothing of this is in the rules while nobody wants it. */
static int passage_open;
static struct rule sent_on[32]; /* the ports that the system sends on, when somebody looked: only to tell the person */
static int nsent = -1;

#ifndef USER_NET
#define PASSES(r) for (int p = R_TCP; p <= R_UDP; p++) if ((r).pass && (r).proto & p) { \
        ADD("  meta l4proto %s ct original proto-dst %d", p == R_TCP ? "tcp" : "udp", (r).lo); \
        if ((r).hi > (r).lo) ADD("-%d", (r).hi); \
        ADD(" ct mark set %u accept\n", mark); \
    }
static int list_passes(const struct rule *r, int n) { int k = 0; for (int i = 0; i < n; i++) k += r[i].pass; return k; }
/* the chains of it, and "chain forward". Both ways are looked up by who began
 * it, so what goes on after the rules changed does not wait for the friend. */
static size_t passage_nft(char *b, size_t cap, size_t n, uint32_t mark, const struct guest *g, int ng, const struct list *l)
{
    int some = passage_open || list_passes(rules, nrules);
    for (int i = 0; i < MAX_LISTS; i++) some |= l[i].n && list_passes(l[i].r, l[i].n);
    if (some) {
        for (int i = 0; i < MAX_LISTS; i++) if (l[i].n && list_passes(l[i].r, l[i].n)) {
            ADD(" chain pass%d {\n", i);
            for (int k = 0; k < l[i].n; k++) PASSES(l[i].r[k])
            ADD(" }\n");
        }
        ADD(" chain passing {\n  ct mark %u accept\n", mark), guests_by = "ct original ";
        for (int i = 0; i < MAX_LISTS; i++) if (l[i].n && list_passes(l[i].r, l[i].n)) {
            char to[24];
            snprintf(to, sizeof to, "jump pass%d", i), n = guests_in(b, cap, n, g, ng, i, to);
        }
        n = guests_in(b, cap, n, g, ng, -1, "drop"), guests_by = "";
        for (int i = 0; i < nrules; i++) PASSES(rules[i])
        if (passage_open) ADD("  ct mark set %u accept\n", mark);
        ADD(" }\n");
    }
    ADD(" chain forward { type filter hook forward priority filter - 10; policy accept;\n");
    for (int six = 0; six < 2 && some; six++) for (int back = 0; back < 2; back++)
        ADD("  %s \"" IF_NET "\" ct direction %s ct status dnat ct original %s daddr %s jump passing\n", back ? "oifname" : "iifname", back ? "reply" : "original", six ? "ip6" : "ip", six ? ip6s(my_id) : ip4s(my_ip));
    ADD("  iifname { \"" IF_NET "\", \"" IF_WG "\" } drop\n  oifname { \"" IF_NET "\", \"" IF_WG "\" } drop\n }\n");
    return n;
}
static size_t passage_room(const struct guest *g, int ng, const struct list *l)
{
    size_t n = 1200 + 200 * MAX_RULES;
    for (int i = 0; i < ng; i++) n += 80 * (size_t)(1 + __builtin_popcountll(g[i].lists));
    for (int i = 0; i < MAX_LISTS; i++) n += 140 + 200 * (size_t)l[i].n;
    return n;
}
#endif

#ifndef USER_NET
/* "80", "80-90", "{ 80, 443 }" or "map { 80 : 172.17.0.2 . 80, ... }", after "dport" */
static void sent_ports(const char *s, int proto)
{
    int many = 0;
    if (!strncmp(s, "map ", 4)) s += 4;
    if (*s == '{') many = 1, s += 1 + (s[1] == ' ');
    for (;;) {
        char *e;
        long lo = strtol(s, &e, 10), hi = lo;
        if (e == s || lo < 1 || lo > 65535) return;
        if (*e == '-') s = e + 1, hi = strtol(s, &e, 10);
        if (hi < lo || hi > 65535) return;
        list_add(sent_on, &nsent, 32, (struct rule){(uint8_t)proto, (uint16_t)lo, (uint16_t)hi, 0});
        if (!many || !(s = strpbrk(e, ",}")) || *s == '}') return;
        s += 1 + (s[1] == ' ');
    }
}
/* One line of what "nft list ruleset" says. A rule for another address of this
 * PC is not about friends. */
static void sent_line(const char *l)
{
    const char *to = strstr(l, "dnat"), *d;
    if (!to || strstr(l, "ct status")) return;
    if ((d = strstr(l, "ip daddr ")) && d[9] >= '0' && d[9] <= '9' && d < to) {
        const char *mine = ip4s(my_ip);
        size_t n = strlen(mine);
        if (strncmp(d + 9, mine, n) || (d[9 + n] != ' ' && d[9 + n] != '/')) return;
    }
    if ((d = strstr(l, "tcp dport "))) sent_ports(d + 10, R_TCP);
    if ((d = strstr(l, "udp dport "))) sent_ports(d + 10, R_UDP);
}
static void passage_look(void)
{
    nsent = 0;
    FILE *f = popen("PATH=/usr/sbin:/usr/bin:/sbin:/bin nft -n list ruleset 2>/dev/null", "re");
    char *l = 0;
    size_t cap = 0;
    while (f && getline(&l, &cap, f) > 0) sent_line(l);
    free(l);
    if (f) pclose(f);
}
#else
static void passage_look(void) { nsent = 0; }
#endif

/* "open" | "shut" | "look" | 0 or 1 PORTS [WHO]: these ports, that were allowed already */
static const char *passage_order(char *l)
{
    struct rule r[MAX_RULES], old[MAX_RULES];
    uint8_t who[32];
    int had = passage_open, n, net = 0, some = 0;
    if (!strcmp(l, "look")) return passage_look(), NULL;
    memcpy(old, rules, sizeof old), memcpy(grants_old, grants, sizeof grants);
    if (!strcmp(l, "open") || !strcmp(l, "shut")) passage_open = *l == 'o';
    else {
        if ((*l != '0' && *l != '1') || l[1] != ' ') return "command";
        char *to = strchr(l + 2, ' ');
        if (to) *to++ = 0;
        if ((n = parse_rules(l + 2, r)) < 0) return "port";
        const char *err = to ? access_to(to, who, &net) : 0;
        struct grant *g = to && !err ? grant_of(who, net) : 0;
        if (err || (to && !g)) return err ? err : "gone";
        struct rule *of = g ? g->l.r : rules;
        for (int i = 0; i < n; i++) for (int k = 0; k < (g ? g->l.n : nrules); k++) if (of[k].lo == r[i].lo && of[k].hi == r[i].hi && of[k].proto & r[i].proto) of[k].pass = *l == '1', some = 1;
        if (!some) return "gone";
    }
    if (is_on && firewall()) {
        passage_open = had, memcpy(rules, old, sizeof old), memcpy(grants, grants_old, sizeof grants);
        return firewall(), "firewall";
    }
    return save_state() ? "save" : NULL;
}
static void passage_save(FILE *f) { if (passage_open) fputs("passage 1\n", f); } /* the ports are with their own lines */
static int passage_load(const char *l) { return !strncmp(l, "passage ", 8) ? passage_open = l[8] == '1', 1 : 0; }
static void passes_json(const char *name, const struct rule *r, int k, int all, char *b, size_t cap, size_t *at)
{
    size_t n = *at;
    char t[24];
    int some = 0;
    ADD(",\"%s\":[", name);
    for (int i = 0; i < k; i++) if (all || r[i].pass) rule_text(t, r[i]), ADD("%s\"%s\"", some++ ? "," : "", t);
    ADD("]"), *at = n;
}
static void passage_json(char *b, size_t cap, size_t *at)
{
    size_t n = *at;
    ADD(",\"passage\":{\"open\":%s", passage_open ? "true" : "false");
    passes_json("ports", rules, nrules, 0, b, cap, &n);
    if (nsent >= 0) passes_json("sent", sent_on, nsent, 1, b, cap, &n);
    ADD("}"), *at = n;
}
