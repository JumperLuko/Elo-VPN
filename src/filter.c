/* filter.c: "Protect this PC" where there is no nftables. Every packet of a
 * friend passes here before the system sees it, under the same rules that
 * firewall() of elod.c gives to nftables: the ports that were allowed, answers
 * to what this PC started, ping, and games that look for each other. */
#include "filter.h"
#include <string.h>

enum { ICMP = 1, TCP = 6, UDP = 17, ICMP6 = 58 };
#define SETS 512
#define WAYS 8
/* A friend has one IPv4 and one IPv6 address, and tunnel.c lets nobody use
 * those of another: of an IPv6 address the last 4 bytes say who it is. */
enum { ASKED, OPEN, OVER }; /* how far a TCP connection is */
struct flow { uint32_t ip, until, used; uint16_t his, mine; uint8_t proto, v6, step; };
static struct flow flows[SETS][WAYS]; /* what this PC started */
static struct { uint32_t until; uint16_t port; } asked[32];       /* ports that asked "who is there?" */
static struct { uint32_t src, until, id, turn; uint8_t proto, v6; } parts[32]; /* packets that come in pieces */
static uint32_t turns;
static struct { uint32_t ip, until; uint16_t port; } doors[16];  /* where the window waits for a file */
static struct rule rules[MAX_RULES];
static struct guest guests[MAX_PEERS];                           /* who has a rule that is not for everybody */
static int nrules, nguests, everything, lan = 1;

struct pkt { uint32_t src, dst, id; uint16_t sport, dport; uint8_t proto, v6, more; int at, n; const uint8_t *b; };
static uint16_t be16(const uint8_t *b) { return (uint16_t)(b[0] << 8 | b[1]); }
static uint32_t be32(const uint8_t *b) { return (uint32_t)be16(b) << 16 | be16(b + 2); }

/* the headers of IPv6 follow each other; what is not known here is left as the protocol */
static int parse6(struct pkt *k, const uint8_t *b, int n)
{
    if (n < 40 || 40 + be16(b + 4) > n) return -1;
    int all = 40 + be16(b + 4), h = 40, next = b[6], piece = 0;
    *k = (struct pkt){.v6 = 1, .src = be32(b + 20), .dst = be32(b + 36)};
    for (int i = 0; i < 8 && (next == 0 || next == 43 || next == 44 || next == 60) && !k->at; i++) {
        if (h + 8 > all) return -1;
        int len = next == 44 ? 8 : (b[h + 1] + 1) * 8;
        if (piece) return -1; /* more headers in a piece: the next piece could write over what is behind them */
        if (next == 44) piece = 1, k->at = be16(b + h + 2) & 0xfff8, k->more = b[h + 3] & 1, k->id = be32(b + h + 4);
        next = b[h], h += len;
    }
    if (h > all) return -1;
    k->proto = (uint8_t)next, k->n = all - h, k->b = b + h;
    return 0;
}
static int parse(struct pkt *k, const uint8_t *b, int n)
{
    if (n >= 1 && b[0] >> 4 == 6) {
        if (parse6(k, b, n)) return -1;
    } else {
        if (n < 20 || b[0] >> 4 != 4) return -1;
        int h = (b[0] & 15) * 4, all = be16(b + 2);
        if (h < 20 || all < h || all > n) return -1;
        *k = (struct pkt){.src = be32(b + 12), .dst = be32(b + 16), .id = be16(b + 4), .proto = b[9], .more = b[6] >> 5 & 1,
                          .at = (be16(b + 6) & 0x1fff) * 8, .n = all - h, .b = b + h};
    }
    if (!k->at && k->n >= 4 && (k->proto == TCP || k->proto == UDP)) k->sport = be16(k->b), k->dport = be16(k->b + 2);
    return 0;
}
static struct flow *set_of(uint8_t proto, uint32_t ip, uint16_t his, uint16_t mine)
{ /* v6 is not in it: both kinds share the places */
    uint32_t h = (ip ^ (uint32_t)his << 16 ^ mine ^ proto * 0x9e3779u) * 0x9e3779b1u;
    return flows[h >> 23];
}
static struct flow *find(int v6, uint8_t proto, uint32_t ip, uint16_t his, uint16_t mine, uint32_t t)
{
    struct flow *f = set_of(proto, ip, his, mine);
    for (int i = 0; i < WAYS; i++) if (f[i].until > t && f[i].ip == ip && f[i].his == his && f[i].mine == mine && f[i].proto == proto && f[i].v6 == v6) return f + i;
    return 0;
}
/* a packet of a flow, in or out: it goes on for as long as somebody uses it */
static void use(struct flow *f, int flags, uint32_t t)
{
    if (f->proto == TCP) {
        if (flags & 5) f->step = OVER; /* FIN or RST */
        else if (flags & 2) f->step = ASKED;
        else if (f->step == ASKED) f->step = OPEN;
    }
    f->used = t;
    f->until = t + (f->proto == TCP ? f->step == OPEN ? 86400 : 120 : f->proto == ICMP || f->proto == ICMP6 ? 30 : 180);
}
static int known(int v6, uint8_t proto, uint32_t ip, uint16_t his, uint16_t mine, uint32_t t) { return find(v6, proto, ip, his, mine, t) != 0; }
static void learn(int v6, uint8_t proto, uint32_t ip, uint16_t his, uint16_t mine, int flags, uint32_t t)
{
    struct flow *f = find(v6, proto, ip, his, mine, t);
    if (!f) { /* the place of one that ended; else of the same friend, so that nobody takes those of the others; else the one that rests for longer */
        struct flow *s = set_of(proto, ip, his, mine);
        int best = 9;
        for (int i = 0; i < WAYS; i++) {
            int rank = s[i].until <= t ? 0 : s[i].ip == ip ? 1 : 2;
            if (rank < best || (rank == best && s[i].used < f->used)) best = rank, f = s + i;
        }
        *f = (struct flow){.ip = ip, .his = his, .mine = mine, .proto = proto, .v6 = (uint8_t)v6};
        if (!(flags & 7)) f->step = OPEN; /* it was going on already */
    }
    use(f, flags, t);
}
/* Searches of systems for printers, names and other PCs, and services that no
 * game has: not for friends, and not from them either. */
static int noise(uint16_t p) { return p < 1024 || p == 1900 || p == 3389 || p == 3702 || p == 5353 || p == 5355; }

void filter_rules(int open, int games, const struct rule *r, int n, const struct guest *g, int ng)
{
    everything = open, lan = games, nrules = n, nguests = ng;
    if (ng) memcpy(guests, g, (size_t)ng * sizeof *g);
    memcpy(rules, r, (size_t)n * sizeof *r);
}
void filter_door(uint32_t from, uint16_t port, int64_t until)
{
    int to = 0;
    for (int i = 0; i < 16; i++) if (doors[i].until < doors[to].until) to = i;
    doors[to].ip = from, doors[to].port = port, doors[to].until = (uint32_t)(until / 1000) + 1;
}
void filter_forget(void) { memset(flows, 0, sizeof flows), memset(asked, 0, sizeof asked), memset(parts, 0, sizeof parts), memset(doors, 0, sizeof doors); }

/* Windows itself talks to everybody all the time, to find printers and names:
 * that is not for friends. */
int filter_noise(const uint8_t *b, int n)
{
    struct pkt k;
    return parse(&k, b, n) || (!k.at && (k.proto != UDP || noise(k.dport)));
}
void filter_out(const uint8_t *b, int n, int all, int64_t now)
{
    struct pkt k;
    uint32_t t = (uint32_t)(now / 1000) + 1;
    if (parse(&k, b, n) || k.at) return;
    if (all) {
        int to = 0;
        if (k.proto != UDP) return;
        for (int i = 0; i < 32; i++) {
            if (asked[i].port == k.sport) { to = i; break; }
            if (asked[i].until < asked[to].until) to = i;
        }
        asked[to].port = k.sport, asked[to].until = t + 15;
    } else if (k.proto == TCP || k.proto == UDP) learn(k.v6, k.proto, k.dst, k.dport, k.sport, k.proto == TCP && k.n >= 14 ? k.b[13] : 0, t);
    else if (k.proto != (k.v6 ? ICMP6 : ICMP)) learn(k.v6, k.proto, k.dst, 0, 0, 0, t);
    else if (k.n >= 8 && k.b[0] == (k.v6 ? 128 : 8)) learn(k.v6, k.proto, k.dst, 0, be16(k.b + 4), 0, t);
}
static int allowed(int proto, const struct pkt *k)
{
    for (int i = 0; i < nrules; i++) if (rules[i].proto & proto && k->dport >= rules[i].lo && k->dport <= rules[i].hi) {
        if (rule_all(&rules[i])) return 1;
        for (int j = 0; j < nguests; j++) if ((k->v6 ? guests[j].id : guests[j].ip) == k->src && guests[j].rules >> i & 1) return 1;
    }
    return 0;
}
/* the first piece of a packet, or the whole of it */
static int judge(const struct pkt *k, int all, uint32_t t)
{
    if (k->proto == UDP) {
        if (k->n < 8) return 0;
        if (all) return lan && !noise(k->dport);
        if (allowed(R_UDP, k) || known(k->v6, UDP, k->src, k->sport, k->dport, t)) return 1;
        for (int i = 0; i < 32; i++) if (asked[i].port == k->dport && asked[i].until > t) return 1;
        return 0;
    }
    if (all) return 0;
    if (k->proto == TCP) {
        if (k->n < 20) return 0;
        int opens = (k->b[13] & 0x12) == 2; /* SYN alone: a new connection is never an answer */
        for (int i = 0; i < 16; i++) if (!k->v6 && doors[i].until > t && doors[i].ip == k->src && doors[i].port == k->dport) return 1;
        return allowed(R_TCP, k) || (!opens && known(k->v6, TCP, k->src, k->sport, k->dport, t));
    }
    if (k->proto != (k->v6 ? ICMP6 : ICMP)) return known(k->v6, k->proto, k->src, 0, 0, t);
    if (k->n < 8) return 0;
    if (k->b[0] == (k->v6 ? 128 : 8)) return 1;
    if (k->b[0] == (k->v6 ? 129 : 0)) return known(k->v6, k->proto, k->src, 0, be16(k->b + 4), t);
    /* an error about a packet that this PC sent to this friend, which comes inside */
    const uint8_t *q = k->b + 8;
    if (k->v6) {
        if (k->b[0] < 1 || k->b[0] > 4 || k->n < 8 + 40 + 8 || be32(q + 20) != k->dst || be32(q + 36) != k->src) return 0;
        if (q[6] == TCP || q[6] == UDP) return known(1, q[6], be32(q + 36), be16(q + 42), be16(q + 40), t);
        return q[6] == ICMP6 && known(1, ICMP6, be32(q + 36), 0, be16(q + 44), t);
    }
    if (k->b[0] != 3 && k->b[0] != 11 && k->b[0] != 12) return 0;
    int h = k->n >= 8 + 28 ? (q[0] & 15) * 4 : 0;
    if (h < 20 || k->n < 8 + h + 8 || be32(q + 12) != k->dst || be32(q + 16) != k->src) return 0;
    if (q[9] == TCP || q[9] == UDP) return known(0, q[9], be32(q + 16), be16(q + h + 2), be16(q + h), t);
    return q[9] == ICMP && known(0, ICMP, be32(q + 16), 0, be16(q + h + 4), t);
}
int filter_in(const uint8_t *b, int n, int all, int64_t now)
{
    struct pkt k;
    uint32_t t = (uint32_t)(now / 1000) + 1;
    if (parse(&k, b, n)) return 0;
    /* every address is fixed by key: nobody announces routers or neighbours here */
    if (k.v6 && k.proto == ICMP6 && !k.at && (k.n < 1 || (k.b[0] >= 133 && k.b[0] <= 137))) return 0;
    if (everything) return 1;
    if (k.at) { /* the rest of a packet whose first piece was let in; it cannot write over the header */
        for (int i = 0; i < 32; i++)
            if (parts[i].until > t && parts[i].src == k.src && parts[i].id == k.id && parts[i].proto == k.proto && parts[i].v6 == k.v6) return k.proto != TCP || k.at >= 60;
        return 0;
    }
    if (!judge(&k, all, t)) return 0;
    struct flow *f = all || (k.proto != TCP && k.proto != UDP) ? 0 : find(k.v6, k.proto, k.src, k.sport, k.dport, t);
    if (f) use(f, k.proto == TCP ? k.b[13] : 0, t);
    if (k.more) { /* the place that waits for the longest, or of this friend when it has 8 */
        int to = -1, own = 0;
        for (int i = 0; i < 32; i++) own += parts[i].until > t && parts[i].src == k.src;
        for (int i = 0; i < 32; i++) if ((own < 8 || (parts[i].until > t && parts[i].src == k.src)) && (to < 0 || parts[i].turn < parts[to].turn)) to = i;
        parts[to].src = k.src, parts[to].id = k.id, parts[to].proto = k.proto, parts[to].v6 = k.v6, parts[to].until = t + 15, parts[to].turn = ++turns;
    }
    return 1;
}
