/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c. A friend with Enlace is told what access.h gives it, and
 * can ask. All of these go inside the message of compat.h.
 *
 *   'O' number every n {proto lo[2] hi[2] minutes[2]}...   what you reach here; every: all of it; minutes: 0 = it does not end
 *   'o' number                                             I have that list
 *   'U' number minutes[2] n {proto lo[2] hi[2]}...         may I? With n = 0: never mind
 *   'u' number answer                                      A_WAIT, A_YES or A_NO
 * All of it only between friends that say they know it (KIN_OPENS). A list is
 * sent again until the friend has it. A request is repeated for as long as
 * somebody waits for it, and when it is not, it is gone here. Nothing opens by
 * itself: the person at this PC says yes, to what was on the screen, and after
 * a no the friend is not heard about it for some minutes. */
enum { A_WAIT, A_YES, A_NO };
enum { ASK_MOST = 8, LETS_MOST = 64, TELLS = 10, ASK_AGAIN = 20000, ASK_GONE = 70000, ASK_LONG = 3600000, ASK_DEAF = 600000 };
struct wish { struct rule r[ASK_MOST]; int n, minutes; };
static struct talk {
    uint8_t id[4], number, sum[8], every, known; /* the list that I told, and a hash of it; what the friend told: known, every */
    int tells, n;
    int64_t next;                                /* when to tell again, 0 = no need */
    struct rule r[LETS_MOST];
    int64_t until[LETS_MOST];
    struct wish mine, his;
    uint8_t mine_no, mine_got, mine_is, his_no, his_is;
    int64_t mine_at, mine_next, mine_gap, his_at, his_told, deaf;
    int seq;                                     /* which request of the friend is on the screen */
} talks[MAX_PEERS];

static int same_rule(struct rule a, struct rule b) { return a.proto == b.proto && a.lo == b.lo && a.hi == b.hi; }
static int same_wish(const struct wish *a, const struct wish *b)
{
    int same = a->n == b->n && a->minutes == b->minutes;
    for (int i = 0; i < a->n && same; i++) same = same_rule(a->r[i], b->r[i]);
    return same;
}
static struct talk *talk_of(const struct peer *p)
{
    struct talk *a = &talks[p - peers];
    if (memcmp(a->id, p->id, 4)) memset(a, 0, sizeof *a), memcpy(a->id, p->id, 4), rnd(&a->mine_no, 1); /* another friend has this place now */
    return a;
}
static int talks_to(const struct peer *p) { return p->used && p->admitted && online(p) && kin_opens(p); }
/* what this friend reaches here; returns how many */
static int reach_of(const struct peer *p, struct rule r[LETS_MOST], int64_t until[LETS_MOST], int *every)
{
    struct guest g = {0};
    int n = 0;
    guest_of(p, &g), *every = !g.shut && fw_open;
    if (!g.shut) n = rules_all(r), memset(until, 0, (size_t)n * sizeof *until);
    for (int i = 0; i < MAX_LISTS; i++) if (g.lists >> i & 1) for (int k = 0; k < grants[i].l.n + grants[i].f.n; k++) {
        int at = 0, his = k - grants[i].l.n; /* the ones of forward.h come after */
        const struct rule *x = his < 0 ? &grants[i].l.r[k] : &grants[i].f.r[his];
        int64_t end = his < 0 ? grants[i].until[k] : 0;
        while (at < n && !same_rule(r[at], *x)) at++;
        if (at == n && n < LETS_MOST) r[n] = *x, until[n++] = end;
        else if (at < n && until[at] && (!end || end > until[at])) until[at] = end;
    }
    return n;
}
static uint8_t *rule_put(uint8_t *b, struct rule r)
{
    b[0] = r.proto, b[1] = (uint8_t)(r.lo >> 8), b[2] = (uint8_t)r.lo, b[3] = (uint8_t)(r.hi >> 8), b[4] = (uint8_t)r.hi;
    return b + 5;
}
static int rule_get(struct rule *r, const uint8_t *b)
{
    *r = (struct rule){b[0], (uint16_t)(b[1] << 8 | b[2]), (uint16_t)(b[3] << 8 | b[4]), 0};
    return r->proto >= R_TCP && r->proto <= R_BOTH && r->lo && r->hi >= r->lo;
}
static void talk_tell(struct peer *p, struct talk *a, int again)
{
    struct rule r[LETS_MOST];
    int64_t until[LETS_MOST], t = wall();
    uint8_t b[4 + 7 * LETS_MOST] = {'O'}, *at = b + 4, sum[8], key_[13 * LETS_MOST + 1], *k = key_;
    int every, n = reach_of(p, r, until, &every);
    *k++ = (uint8_t)every;
    for (int i = 0; i < n; i++) {
        int64_t left = until[i] ? (until[i] - t + 59999) / 60000 : 0;
        left = until[i] && left < 1 ? 1 : left > 65535 ? 65535 : left;
        at = rule_put(at, r[i]), *at++ = (uint8_t)(left >> 8), *at++ = (uint8_t)left;
        k = rule_put(k, r[i]), memcpy(k, &until[i], 8), k += 8;
    }
    crypto_blake2b(sum, 8, key_, (size_t)(k - key_));
    if (memcmp(sum, a->sum, 8) || !a->number) memcpy(a->sum, sum, 8), a->number = (uint8_t)(a->number % 255 + 1), again = 1, a->tells = 0;
    if (!again) return;
    b[1] = a->number, b[2] = (uint8_t)every, b[3] = (uint8_t)n;
    kin_send(p, b, (size_t)(at - b));
    a->next = now + (a->tells < 4 ? 500 << a->tells : a->tells < TELLS ? 8000 : 60000), a->tells++;
}
static void talk_ask(struct peer *p, struct talk *a)
{
    uint8_t b[5 + 5 * ASK_MOST] = {'U', a->mine_no, (uint8_t)(a->mine.minutes >> 8), (uint8_t)a->mine.minutes, (uint8_t)a->mine.n}, *at = b + 5;
    for (int i = 0; i < a->mine.n; i++) at = rule_put(at, a->mine.r[i]);
    kin_send(p, b, (size_t)(at - b));
}
/* a friend connected: it may have started again, and forgotten */
static void talk_up(struct peer *p)
{
    struct talk *a = talk_of(p);
    a->tells = 0, a->next = now, a->mine_got = 0, a->mine_gap = 0, a->mine_next = now;
}
/* "TCP 22, UDP 80-90": the same in every language */
static void wish_words(char *b, size_t cap, const struct wish *w)
{
    size_t n = 0;
    *b = 0;
    for (int i = 0; i < w->n; i++) {
        ADD("%s%s %d", i ? ", " : "", w->r[i].proto == R_BOTH ? "TCP + UDP" : w->r[i].proto == R_TCP ? "TCP" : "UDP", w->r[i].lo);
        if (w->r[i].hi > w->r[i].lo) ADD("-%d", w->r[i].hi);
    }
}
/* "wants", "given" or "denied", for the icon near the clock */
static void talk_notice(const struct peer *p, const char *what, const struct wish *w)
{
    char t[200], l[300]; /* the icon takes lines of up to 511 bytes */
    wish_words(t, sizeof t, w);
    snprintf(l, sizeof l, "%s %02x%02x%02x%02x\t%s\t%s\n", what, p->id[0], p->id[1], p->id[2], p->id[3], p->card.name, t);
    clients_event(l);
}
static void talk_answer(struct peer *p, const struct talk *a) { kin_send(p, (uint8_t[3]){'u', a->his_no, a->his_is}, 3); }
static void talk_in(struct peer *p, const uint8_t *b, int n)
{
    struct talk *a = talk_of(p);
    if (!p->admitted || !kin_opens(p) || n < 2) return;
    if (b[0] == 'o') {
        if (b[1] == a->number) a->next = 0;
    } else if (b[0] == 'O') {
        int64_t t = wall();
        if (n < 4 || b[3] > LETS_MOST || n != 4 + 7 * b[3]) return;
        a->every = b[2] & 1, a->known = 1, a->n = 0;
        for (int i = 0; i < b[3]; i++) if (rule_get(&a->r[a->n], b + 4 + 7 * i)) {
            int left = b[9 + 7 * i] << 8 | b[10 + 7 * i];
            a->until[a->n++] = left ? t + left * 60000LL : 0;
        }
        kin_send(p, (uint8_t[2]){'o', b[1]}, 2), dirty = 1;
    } else if (b[0] == 'u') {
        if (n != 3 || !a->mine.n || b[1] != a->mine_no || a->mine_is != A_WAIT || b[2] > A_NO) return;
        a->mine_got = 1, a->mine_is = b[2], a->mine_next = now + ASK_AGAIN;
        if (b[2] == A_WAIT) return;
        talk_notice(p, b[2] == A_YES ? "given" : "denied", &a->mine), dirty = 1;
        if (b[2] == A_YES) a->mine.n = 0;
        else a->mine_at = now;
    } else if (b[0] == 'U') {
        struct wish w = {.minutes = n > 4 ? b[2] << 8 | b[3] : 0};
        if (n < 5 || b[4] > ASK_MOST || n != 5 + 5 * b[4]) return;
        for (int i = 0; i < b[4]; i++) if (!rule_get(&w.r[w.n++], b + 5 + 5 * i)) return;
        if (!w.n) { /* never mind */
            if (a->his.n && a->his_is == A_WAIT) a->his.n = 0, dirty = 1;
            return;
        }
        if (b[1] != a->his_no || !same_wish(&w, &a->his)) {
            a->his_no = b[1], a->his = w, a->seq++, a->his_is = now < a->deaf ? A_NO : A_WAIT;
            if (a->his_is == A_WAIT) {
                dirty = 1;
                if (!muted(p) && (!a->his_told || now - a->his_told > 30000)) a->his_told = now, talk_notice(p, "wants", &w);
            }
        }
        a->his_at = now, talk_answer(p, a);
    }
}
static int64_t talks_tick(void)
{
    int64_t next = INT64_MAX;
    int stale = talks_stale;
    talks_stale = 0;
    for (int i = 0; i < MAX_PEERS; i++) {
        struct peer *p = &peers[i];
        if (!p->used) continue;
        struct talk *a = talk_of(p);
        if (a->his.n && a->his_is == A_WAIT && now - a->his_at > ASK_GONE) a->his.n = 0, dirty = 1;
        if (a->mine.n && now - a->mine_at > (a->mine_is == A_WAIT ? ASK_LONG : ASK_DEAF)) a->mine.n = 0, dirty = 1;
        if (a->mine.n) next = next < now + 5000 ? next : now + 5000;
        if (a->his.n && a->his_is == A_WAIT) next = next < now + 5000 ? next : now + 5000;
        if (!talks_to(p)) continue;
        if (stale || (a->next && now >= a->next)) talk_tell(p, a, a->next && now >= a->next);
        if (a->mine.n && a->mine_is == A_WAIT && now >= a->mine_next) {
            talk_ask(p, a), a->mine_gap = a->mine_got ? ASK_AGAIN : !a->mine_gap ? 700 : a->mine_gap < 8000 ? a->mine_gap * 2 : 8000, a->mine_next = now + a->mine_gap;
        }
        if (a->next && a->next < next) next = a->next;
        if (a->mine.n && a->mine_is == A_WAIT && a->mine_next < next) next = a->mine_next;
    }
    return next;
}
/* "ask PORTS WHO", or PORTS@MINUTES; "unask - WHO"; "yes SEQ WHO" and "no SEQ WHO" for what the friend asked */
static const char *talk_order(const char *what, char *v, const char *who)
{
    struct peer *p = peer_find(who);
    if (!p) return "unknown";
    struct talk *a = talk_of(p);
    if (!strcmp(what, "unask")) {
        if (a->mine.n && a->mine_is == A_WAIT) a->mine.n = 0, talk_ask(p, a);
        return a->mine.n = 0, NULL;
    }
    if (!strcmp(what, "ask")) {
        struct rule r[MAX_RULES];
        long minutes = 0;
        if (minutes_of(v, &minutes)) return "command";
        int k = parse_rules(v, r);
        if (k < 0) return "port";
        if (k > ASK_MOST) return "full";
        if (!talks_to(p)) return online(p) && p->admitted ? "no_access" : "not_up";
        if (a->mine.n && a->mine_is == A_NO) return "refused";
        a->mine = (struct wish){.n = k, .minutes = (int)minutes}, memcpy(a->mine.r, r, (size_t)k * sizeof *r);
        a->mine_no++, a->mine_is = A_WAIT, a->mine_got = 0, a->mine_gap = 0, a->mine_at = a->mine_next = now;
        return 0;
    }
    if (!a->his.n || a->his_is != A_WAIT || atoi(v) != a->seq) return "gone"; /* it changed since the person saw it */
    if (*what == 'y') {
        const char *err = grant_give(p->card.pub, 0, a->his.r, a->his.n, a->his.minutes);
        if (err) return err;
        a->his_is = A_YES;
    } else a->his_is = A_NO, a->deaf = now + ASK_DEAF;
    talk_answer(p, a);
    return 0;
}
static void rules_json(char *b, size_t cap, size_t *at, const struct rule *r, const int64_t *until, int k)
{
    size_t n = *at;
    char t[24];
    ADD("\"ports\":[");
    for (int i = 0; i < k; i++) {
        rule_text(t, r[i]), ADD("%s\"%s", i ? "," : "", t);
        if (until && until[i]) ADD("@%lld", (long long)until[i] / 1000);
        ADD("\"");
    }
    ADD("]"), *at = n;
}
static void talk_json(const struct peer *p, char *b, size_t cap, size_t *at)
{
    const struct talk *a = &talks[p - peers];
    size_t n = *at;
    if (online(p) && *kin_of(p)->ver) ADD(",\"enlace\":\"%s\"", kin_of(p)->ver), *at = n;
    if (!talks_to(p) || memcmp(a->id, p->id, 4)) return;
    ADD(",\"opens\":true");
    if (a->known) ADD(",\"given\":{\"every\":%s,", a->every ? "true" : "false"), rules_json(b, cap, &n, a->r, a->until, a->n), ADD("}");
    if (a->mine.n) ADD(",\"asked\":{\"no\":%s,\"minutes\":%d,", a->mine_is == A_NO ? "true" : "false", a->mine.minutes), rules_json(b, cap, &n, a->mine.r, 0, a->mine.n), ADD("}");
    if (a->his.n && a->his_is == A_WAIT) ADD(",\"wants\":{\"seq\":%d,\"minutes\":%d,", a->seq, a->his.minutes), rules_json(b, cap, &n, a->his.r, 0, a->his.n), ADD("}");
    *at = n;
}
