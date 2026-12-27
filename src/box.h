/* Included by elod.c: who asked to get into my networks, and what I decided.
 *
 * An invitation is for one PC: the first that asks with it takes it. After a
 * yes or a no it is spent, and nobody asks with it again, not even after a
 * restart, until I say so. So there are never more notices than invitations.
 *
 * Lines of the state file, after the "net" that they belong to. A version
 * that does not know them skips them:
 *   ask AT SEEN CODE CARD     waits for my answer; SEEN: when it asked for the last time
 *   spent CODE                an invitation that was used
 *   until CODE TIME           an invitation that only takes requests before that
 *   past WHAT AT NET CODE ID NAME <tab> NETWORK
 * What is over keeps no address of anybody. */
enum { PAST_MAX = 60, SPENT_MAX = 1000 };
enum { P_IN, P_NO, P_LATE };
static struct past { int what; int64_t at; uint8_t net[8], tag[32], id[4]; char name[NAME_MAX_LEN + 1], in[NAME_MAX_LEN + 1]; } past[PAST_MAX];
static int npast;
static unsigned past_news = 1;   /* tells the window that there is something new to ask for */

/* -1: that one has no end */
static int term_at(const struct net *t, const uint8_t tag[32])
{
    for (int i = 0; i < t->nterms; i++) if (!memcmp(t->terms[i].tag, tag, 32)) return i;
    return -1;
}
static void term_drop(struct net *t, const uint8_t tag[32])
{
    int i = term_at(t, tag);
    if (i >= 0) t->terms[i] = t->terms[--t->nterms];
}
/* until: 0 for ever. An end that nobody remembers would be none, so no list that is full. */
static const char *term_set(struct net *t, const uint8_t tag[32], int64_t until)
{
    term_drop(t, tag);
    if (!until) return 0;
    void *more = t->nterms < SPENT_MAX ? realloc(t->terms, (size_t)(t->nterms + 1) * sizeof *t->terms) : 0;
    if (!more) return "full";
    t->terms = more, memcpy(t->terms[t->nterms].tag, tag, 32), t->terms[t->nterms++].until = until;
    return 0;
}
/* who already asked is not late: that one waits for me, for as long as it takes */
static int term_over(struct net *t, const uint8_t tag[32], const uint8_t who[32])
{
    int i = term_at(t, tag);
    return i >= 0 && wall() > t->terms[i].until && !ask_of(t, who);
}

static int spent_at(const struct net *t, const uint8_t tag[32])
{
    for (int i = 0; i < t->nspent; i++) if (!memcmp(t->spent[i], tag, 32)) return i;
    return -1;
}
static void spend(struct net *t, const uint8_t tag[32])
{
    term_drop(t, tag);
    if (spent_at(t, tag) >= 0) return;
    if (t->nspent == SPENT_MAX) memmove(t->spent, t->spent + 1, (size_t)(--t->nspent) * 32);
    void *more = realloc(t->spent, (size_t)(t->nspent + 1) * 32);
    if (more) t->spent = more, memcpy(t->spent[t->nspent++], tag, 32);
}
static void unspend(struct net *t, const uint8_t tag[32])
{
    int i = spent_at(t, tag);
    if (i >= 0) memmove(t->spent + i, t->spent + i + 1, (size_t)(--t->nspent - i) * 32);
}
/* the secret of the network changed: no invitation of before works */
static void spent_forget(struct net *t) { free(t->spent), free(t->terms), t->spent = 0, t->terms = 0, t->nspent = t->nterms = 0; }
static int spent_by_other(struct net *t, const uint8_t tag[32], const uint8_t who[32])
{
    if (spent_at(t, tag) >= 0) return 1;
    for (int i = 0; i < MAX_ASK; i++) if (t->ask[i].used && !memcmp(t->ask[i].tag, tag, 32) && memcmp(t->ask[i].card.pub, who, 32)) return 1;
    return 0;
}

static void past_put(const struct past *p)
{
    if (npast == PAST_MAX) memmove(past, past + 1, (size_t)(--npast) * sizeof *past);
    past[npast++] = *p, past_news++, dirty = 1;
}
static void past_add(int what, const struct net *t, const struct ask *k)
{
    struct past p = {.what = what, .at = wall()};
    uint8_t h[32];
    crypto_blake2b(h, 32, k->card.pub, 32);
    memcpy(p.id, h, 4), memcpy(p.net, t->id, 8), memcpy(p.tag, k->tag, 32);
    strcpy(p.name, k->card.name), strcpy(p.in, t->name);
    past_put(&p);
}
/* a no that can still be taken back: the PC may ask again with the same invitation */
static struct net *past_open(const struct past *p)
{
    for (int i = 0; i < MAX_NETS && p->what == P_NO; i++)
        if (nets[i].used && nets[i].mine && !memcmp(nets[i].id, p->net, 8)) return spent_at(&nets[i], p->tag) >= 0 ? &nets[i] : 0;
    return 0;
}
static void ask_refuse(struct net *t, struct ask *k) { past_add(P_NO, t, k), spend(t, k->tag), ask_clear(k), save_state(); }
/* who does not ask any more is not kept for ever */
static int ask_late(struct net *t, struct ask *k)
{
    if (!ask_days || wall() - k->seen < ask_days * 86400000LL) return 0;
    past_add(P_LATE, t, k), ask_clear(k), save_soon();
    return 1;
}
static const char *past_again(const char *arg) /* "NET ID" */
{
    struct net *t = net_by_id(arg);
    char id[9];
    for (int i = npast; i-- && t;) {
        snprintf(id, sizeof id, "%02x%02x%02x%02x", past[i].id[0], past[i].id[1], past[i].id[2], past[i].id[3]);
        if (past_open(&past[i]) != t || strlen(arg) != 17 || strcmp(arg + 9, id)) continue;
        unspend(t, past[i].tag), memmove(past + i, past + i + 1, (size_t)(--npast - i) * sizeof *past);
        past_news++, dirty = 1, save_state();
        return 0;
    }
    return "unknown";
}
static char *past_list(void) /* the newest first */
{
    static char b[16 + PAST_MAX * (2 * 6 * NAME_MAX_LEN + 160)];
    size_t cap = sizeof b, n = 0;
    ADD("old [");
    for (int i = npast; i--;) {
        const struct past *p = &past[i];
        ADD("%s{\"what\":\"%s\",\"at\":%lld,\"again\":%s,\"net\":\"%02x%02x%02x%02x\",\"id\":\"%02x%02x%02x%02x\",\"name\":\"", i == npast - 1 ? "" : ",",
            p->what == P_IN ? "in" : p->what == P_NO ? "no" : "late", (long long)p->at, past_open(p) ? "true" : "false",
            p->net[0], p->net[1], p->net[2], p->net[3], p->id[0], p->id[1], p->id[2], p->id[3]);
        jstr(b, cap, &n, p->name);
        ADD("\",\"in\":\""), jstr(b, cap, &n, p->in), ADD("\"}");
    }
    ADD("]\n");
    return b;
}

static void box_save(FILE *f, struct net *t)
{
    uint8_t b[CARD_MAX];
    for (int i = 0; i < t->nspent; i++) fputs("spent ", f), hex(f, t->spent[i], 32), fputs("\n", f);
    for (int i = 0; i < t->nterms; i++) fputs("until ", f), hex(f, t->terms[i].tag, 32), fprintf(f, "%lld\n", (long long)t->terms[i].until);
    for (int i = 0; i < MAX_ASK; i++) if (t->ask[i].used) {
        struct ask *k = &t->ask[i];
        k->saved = k->seen;
        fprintf(f, "ask %lld %lld ", (long long)k->at, (long long)k->seen);
        hex(f, k->tag, 32), hex(f, b, card_pack(&k->card, b)), fputs("\n", f);
    }
}
static void past_save(FILE *f)
{
    for (int i = 0; i < npast; i++) {
        fprintf(f, "past %d %lld ", past[i].what, (long long)past[i].at);
        hex(f, past[i].net, 8), hex(f, past[i].tag, 32), hex(f, past[i].id, 4), fprintf(f, "%s\t%s\n", past[i].name, past[i].in);
    }
}
static void load_ask(const char *l, struct net *t)
{
    uint8_t tag[32], b[CARD_MAX], g[16];
    struct ask k = {.used = 1};
    long long at, seen;
    int n = 0;
    if (!t || !t->mine || sscanf(l, "%lld %lld%n", &at, &seen, &n) != 2) return;
    l += n;
    if (unhex(&l, tag, 32) != 32 || card_unpack(&k.card, b, unhex(&l, b, sizeof b)) || !memcmp(k.card.pub, pub, 32)) return;
    k.at = at, k.seen = k.saved = seen < wall() ? seen : wall();
    memcpy(k.tag, tag, 32), guest_secret(t, tag, g), seal_key(g, t, k.key), crypto_wipe(g, 16);
    for (int i = 0; i < MAX_ASK; i++) if (!t->ask[i].used) { t->ask[i] = k; return; }
}
static void load_spent(const char *l, struct net *t)
{
    uint8_t tag[32];
    if (t && t->mine && unhex(&l, tag, 32) == 32) spend(t, tag);
}
static void load_until(const char *l, struct net *t)
{
    uint8_t tag[32];
    if (t && t->mine && unhex(&l, tag, 32) == 32 && atoll(l) > 0) term_set(t, tag, atoll(l));
}
static void load_past(const char *l)
{
    struct past p = {0};
    long long at;
    int n = 0;
    if (sscanf(l, "%d %lld%n", &p.what, &at, &n) != 2 || p.what < P_IN || p.what > P_LATE) return;
    l += n, p.at = at;
    if (unhex(&l, p.net, 8) != 8 || unhex(&l, p.tag, 32) != 32 || unhex(&l, p.id, 4) != 4 || *l++ != ' ') return;
    const char *in = strchr(l, '\t');
    if (!in) return;
    snprintf(p.name, sizeof p.name, "%.*s", (int)(in - l), l), snprintf(p.in, sizeof p.in, "%s", in + 1);
    name_clean(p.name), name_clean(p.in), past_put(&p);
}
