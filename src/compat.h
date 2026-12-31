/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c. What one Enlace says to another, and Elo never hears.
 *
 * Friends with Elo and with Enlace are in the same networks. So the messages of
 * Elo stay as they are, down to the bits that it does not use yet: it may give
 * them a meaning later. All that is only of Enlace goes in one message that Elo
 * does not know and skips:
 *   '~' 'V' how knows "1.0.0"    this is an Enlace; how: 1 = say yours too;
 *                                knows: what it has that Elo does not, below
 *   '~' 's' key[32]              the key that this PC signs with, see manager.h
 *   '~' and a message of access_ask.h, council.h, manager.h, organic.h or
 *   domain.h
 * A friend that never says the first gets nothing else. */
enum { KIN_ASK = 1, KIN_OPENS = 1, KIN_COUNCIL = 2, KIN_MANAGE = 4, KIN_ORGANIC = 8, KIN_DOMAIN = 16, KIN_ONION = 32 /* it is on there: see onion.h */, KIN_TRIES = 7, KIN_HEARD = 80 /* messages of one friend in 10 seconds */ };
#ifdef _WIN32
enum { KIN_ALL = KIN_OPENS };
#else
enum { KIN_ALL = KIN_OPENS | KIN_COUNCIL | KIN_MANAGE | KIN_ORGANIC | KIN_DOMAIN };
#endif
static struct kin {
    uint8_t id[4];
    char ver[12];       /* "" = it is Elo, or it did not say yet */
    int knows, tries, heard, signs;
    uint8_t sign[32];
    int64_t next, since;
} kins[MAX_PEERS];

static void talk_in(struct peer *p, const uint8_t *b, int n), talk_up(struct peer *p); /* access_ask.h */
static void council_in(struct peer *p, const uint8_t *b, int n), councils_up(struct peer *p); /* council.h */
static void org_in(struct peer *p, const uint8_t *b, int n), orgs_up(struct peer *p); /* organic.h */
static void domain_in(struct peer *p, const uint8_t *b, int n), domain_up(struct peer *p), domains_again(void); /* domain.h */
static int org_host(const struct net *t);
static int onion_on;
static void onion_knows(const struct peer *p, int on); /* onion.h */
static const uint8_t *my_seal(uint8_t open[32]);
static struct kin *kin_of(const struct peer *p)
{
    struct kin *k = &kins[p - peers];
    if (memcmp(k->id, p->id, 4)) memset(k, 0, sizeof *k), memcpy(k->id, p->id, 4); /* another friend has this place now */
    return k;
}
static int kin_opens(const struct peer *p) { return kin_of(p)->knows & KIN_OPENS; }
static void kin_send(struct peer *p, const uint8_t *b, size_t n)
{
    uint8_t m[1200] = {'~'};
    if (n < sizeof m) memcpy(m + 1, b, n), ctl_send(p, m, n + 1);
}
static void kin_hello(struct peer *p, int how)
{
    uint8_t b[] = "V??" ENLACE_VERSION;
    b[1] = (uint8_t)how, b[2] = (uint8_t)(KIN_ALL | (onion_on ? KIN_ONION : 0));
    kin_send(p, b, sizeof b - 1);
}
/* a friend connected: it may have started again, as another version or as Elo */
static void kin_up(struct peer *p)
{
    struct kin *k = kin_of(p);
    if (*k->ver) dirty = 1;
    *k->ver = 0, k->knows = 0, k->signs = 0, k->tries = 0, k->next = now;
}
static void kins_again(void) { for (int i = 0; i < MAX_PEERS; i++) if (peers[i].used && online(&peers[i])) kin_of(&peers[i])->tries = 0, kins[i].next = now; } /* what this PC has changed */
static int64_t kins_tick(void)
{
    int64_t next = INT64_MAX;
    for (int i = 0; i < MAX_PEERS; i++) if (peers[i].used && kin_of(&peers[i])->next) {
        struct kin *k = &kins[i];
        if (!online(&peers[i])) { k->next = 0; continue; }
        if (now >= k->next) kin_hello(&peers[i], KIN_ASK), k->next = ++k->tries < KIN_TRIES ? now + (400 << k->tries) : 0; /* half a minute: then it is Elo */
        if (k->next && k->next < next) next = k->next;
    }
    return next;
}
static void kin_in(struct peer *p, const uint8_t *b, int n)
{
    struct kin *k = kin_of(p);
    char v[sizeof k->ver] = "";
    if (n < 1 || !online(p)) return;
    if (now - k->since > 10000) k->since = now, k->heard = 0;
    if (++k->heard > KIN_HEARD) return;
    if (b[0] == 'b' || b[0] == 'B' || b[0] == 'p' || b[0] == 'P' || b[0] == 'k') return council_in(p, b, n);
    if (b[0] == 'n' || b[0] == 'N' || b[0] == 'f' || b[0] == 'w') return org_in(p, b, n);
    if (b[0] == 'd' || b[0] == 'D') return domain_in(p, b, n);
    if (b[0] == 's' && n == 33) { k->signs = 1, memcpy(k->sign, b + 1, 32), dirty = 1; return; }
    if (b[0] != 'V') return talk_in(p, b, n);
    if (n < 4 || n - 3 >= (int)sizeof v) return;
    for (int i = 3; i < n; i++) { /* text from somebody else: only digits and dots get in */
        if (!isdigit(b[i]) && b[i] != '.') return;
        v[i - 3] = (char)b[i];
    }
    int opened = k->knows & KIN_OPENS, council = k->knows & KIN_COUNCIL, organic = k->knows & KIN_ORGANIC, domain = k->knows & KIN_DOMAIN;
    if (strcmp(k->ver, v) || k->knows != b[2]) strcpy(k->ver, v), k->knows = b[2], dirty = 1;
    onion_knows(p, !!(k->knows & KIN_ONION));
    if (!opened && k->knows & KIN_OPENS) talk_up(p);
    if (!council && k->knows & KIN_COUNCIL) councils_up(p);
    if (!organic && k->knows & KIN_ALL & KIN_ORGANIC) orgs_up(p);
    if (!domain && k->knows & KIN_ALL & KIN_DOMAIN) domain_up(p);
    if (k->knows & KIN_ALL & KIN_MANAGE) { uint8_t s[33] = {'s'}; my_seal(s + 1), kin_send(p, s, sizeof s); }
    if (b[1] & KIN_ASK) kin_hello(p, 0);
    else k->next = 0; /* that was the answer: it has mine */
}
