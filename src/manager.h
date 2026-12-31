/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c, after council.h. The managers of a network.
 *
 * A manager helps the administrators without having the key of the network. An
 * administrator says who is one and what each may do, invite or remove, and can
 * take it back. The PC of a manager signs with a key of its own.
 *
 * What a manager decides is a slip: this person is in, or out. An administrator
 * that is online writes it in the list at once, without a question, and for Elo
 * nothing is different. While there is none, the friends with Enlace follow the
 * slip as it is: they add this person to the list, or leave it out, and say
 * that it waits for an administrator. Friends with Elo only see the list.
 *
 * All of it travels as one more paper, beside the book of council.h, that
 * begins with who the managers are, signed with the key of the network. A slip
 * says the number that the person gets in the book, so it is worth something
 * only once: when the book has that number, or a higher one, it is thrown away.
 * It is also thrown away when who wrote it is not a manager any more.
 *
 * A manager lets in only who never was there: who was taken out comes back by
 * an administrator. And it does not take out an administrator or a manager. */
enum { MAY_INVITE = 1, MAY_REMOVE = 2, POSTS = 32, WAITS = 20, SLIPS = 64 };

static const uint8_t *posts_of(const struct council *c, int *n)
{
    const uint8_t *b = c->paper[DESK].b;
    *n = b ? (b[0] << 8 | b[1]) - 97 : 0;
    return b ? b + 35 : 0;
}
static const uint8_t *slips_of(const struct council *c, int *n)
{
    const struct paper *w = &c->paper[DESK];
    int at = w->b ? 2 + (w->b[0] << 8 | w->b[1]) : 0;
    *n = w->b ? (w->n - at) / SLIP : 0;
    return w->b ? w->b + at : 0;
}
static const uint8_t *post_in(const uint8_t *l, int n, const uint8_t who[32])
{
    for (int i = 0; i < n; i += POST_LINE) if (!memcmp(l + i, who, 32)) return l + i;
    return 0;
}
/* what this person may do as a manager. Who left is none, and an administrator needs it not */
static int may(const struct council *c, const uint8_t who[32])
{
    int n;
    const uint8_t *l = posts_of(c, &n), *b = council_line(c, who);
    l = post_in(l, n, who);
    return l && is_in(b) && !has_chair(b) ? l[34] & (MAY_INVITE | MAY_REMOVE) : 0;
}
/* this PC can invite and accept in this network */
static int own_host(const struct net *t)
{
    if (own_saves(t)) return org_host(t);
    const struct council *c = t->mine || t->state != N_MEMBER ? 0 : council_of(t);
    return t->mine || (c && may(c, pub) & MAY_INVITE);
}
/* The key that this PC signs with comes from the one that it has: nothing more to keep. */
static const uint8_t *my_seal(uint8_t open[32])
{
    static uint8_t of[32], is[64], seen[32];
    if (memcmp(of, pub, 32)) {
        uint8_t seed[32];
        crypto_blake2b_keyed(seed, 32, key, 32, (const uint8_t *)"enlace signs 1", 14);
        crypto_eddsa_key_pair(is, seen, seed), memcpy(of, pub, 32);
    }
    if (open) memcpy(open, seen, 32);
    return is;
}
/* The invitations of a manager are of this manager only: another PC cannot
 * open the answers. They end as the ones of an administrator do. */
static int own_secret(const struct net *t, const uint8_t tag[32], uint8_t out[16])
{
    const struct council *c = t->mine ? 0 : council_of(t);
    crypto_blake2b_ctx h;
    uint8_t turn[4];
    if (!c) return 0;
    int at = NAME_AT + c->paper[BOOK].b[NAME_AT - 1];
    crypto_blake2b_keyed_init(&h, 16, my_seal(0), 64);
    put32(turn, c->turn), crypto_blake2b_update(&h, turn, 4), crypto_blake2b_update(&h, t->npub, 32), crypto_blake2b_update(&h, tag, 32);
    crypto_blake2b_update(&h, c->paper[BOOK].b + 37, 4);
    for (const uint8_t *l = c->paper[BOOK].b + at; l < c->paper[BOOK].b + c->paper[BOOK].n - 64; l += BOOK_LINE) if (!is_in(l)) crypto_blake2b_update(&h, l, 34);
    crypto_blake2b_final(&h, out);
    return 1;
}
static void slip_text(uint8_t o[99], const uint8_t npub[32], const uint8_t *s) { o[0] = 'D', memcpy(o + 1, npub, 32), memcpy(o + 33, s, 66); }
/* does it still say something, and may who wrote it say it? */
static int slip_good(const struct council *c, const uint8_t *s)
{
    uint8_t o[99];
    int number = s[32] << 8 | s[33], can = may(c, s + 34), n;
    const uint8_t *l = council_line(c, s), *posts = posts_of(c, &n);
    if (!can || !memcmp(s, s + 34, 32)) return 0;
    if (number & 1 ? !(can & MAY_REMOVE) || !is_in(l) || has_chair(l) || half(l, 0) + 1 != number || may(c, s) : !(can & MAY_INVITE) || l || number != 2) return 0;
    slip_text(o, c->npub, s);
    return !crypto_eddsa_check(s + 66, post_in(posts, n, s + 34) + 35, o, sizeof o);
}
/* the paper again, with the slips that are still good; 1 when it is another one now */
static int desk_write(struct council *c, const uint8_t *posts, int pl, const uint8_t *slips, int k)
{
    static uint8_t b[DESK_MAX], in_[SLIPS * SLIP];
    int n = 0;
    k = k > SLIPS ? SLIPS : k;
    memmove(in_, slips, (size_t)k * SLIP); /* both may be parts of the paper that goes away */
    b[0] = (uint8_t)(pl >> 8), b[1] = (uint8_t)pl, memmove(b + 2, posts, (size_t)pl);
    uint32_t had = c->paper[DESK].sum;
    if (!c->paper[DESK].b || c->paper[DESK].n < 2 + pl || memcmp(c->paper[DESK].b, b, (size_t)pl + 2)) if (paper_put(c, DESK, b, 2 + pl)) return 0;
    for (int i = 0; i < k; i++) {
        const uint8_t *s = in_ + i * SLIP;
        int of = 0; /* of the same manager: more than that is not listened to */
        for (int q = 0; q < n; q++) of += !memcmp(b + 2 + pl + q * SLIP + 34, s + 34, 32);
        if (of < WAITS && slip_good(c, s)) memcpy(b + 2 + pl + n++ * SLIP, s, SLIP);
    }
    if (council_sum(b, 2 + pl + n * SLIP) != c->paper[DESK].sum) paper_put(c, DESK, b, 2 + pl + n * SLIP);
    return had != c->paper[DESK].sum;
}
static int posts_sign(const struct net *t, const uint8_t *l, int n, uint8_t o[33 + POSTS_MAX + 64])
{
    o[0] = 'M', memcpy(o + 1, t->npub, 32), memmove(o + 33, l, (size_t)n);
    crypto_eddsa_sign(o + 33 + n, t->nsec, o, (size_t)n + 33);
    return n + 97;
}
/* The book has another decision. A manager that left, or that is an
 * administrator now, is no manager, also if it comes back one day. */
static void desk_new_book(struct council *c, struct net *t)
{
    static uint8_t l[POSTS_MAX], o[33 + POSTS_MAX + 64];
    int n, k, out = 0;
    const uint8_t *posts = posts_of(c, &n), *slips = slips_of(c, &k);
    if (!posts) return;
    memcpy(l, posts, (size_t)n);
    for (uint8_t *x = l; t->mine && x < l + n; x += POST_LINE) if (x[34]) {
        const uint8_t *b = council_line(c, x);
        if (is_in(b) && !has_chair(b)) continue;
        x[34] = 0, x[33]++, x[32] = (uint8_t)(x[32] + !x[33]), out = 1;
    }
    if (out) desk_write(c, o, posts_sign(t, l, n, o), slips, k), c->next = now + 1;
    else if (desk_write(c, posts - 33, n + 97, slips, k)) c->next = now + 1;
    c->due = 1;
}
/* Who goes out hears it from the list, that an administrator who is here signs
 * now: so the slip alone is followed some seconds later, or at once when there
 * is none. */
static int out_later(struct council *c, const struct net *t)
{
    int here = 0;
    if (c->out_at) return now < c->out_at;
    for (int i = 0; i < MAX_PEERS; i++) here |= sits(t, &peers[i]) && kin_of(&peers[i])->knows & KIN_MANAGE && has_chair(council_line(c, peers[i].card.pub));
    if (here) c->out_at = now + 3000;
    return here;
}
/* The members: the list, and what the managers decided that is not in it yet.
 * An administrator has only the list, because it writes it. */
static void own_extra(struct net *t)
{
    struct council *c = t->mine || !t->rn ? 0 : council_of(t);
    int k, nl = t->ros[37];
    const uint8_t *s = c ? slips_of(c, &k) : 0;
    if (!s) return;
    int over = c->out_over;
    c->out_over = 0;
    t->n = t->ros[38 + nl], memcpy(t->m, t->ros + 39 + nl, (size_t)t->n * 32);
    for (int i = 0; i < k; i++, s += SLIP) {
        int at = member(t, s);
        if (!(s[33] & 1)) { if (at < 0 && t->n < MAX_MEMBERS && !same_address(t, s)) memcpy(t->m[t->n++], s, 32); }
        else if (at >= 0 && (over || !out_later(c, t))) memmove(t->m[at], t->m[at + 1], (size_t)(t->n - 1 - at) * 32), t->n--;
    }
}
static int in_list_only(const struct net *t, const uint8_t who[32]) /* in the signed one */
{
    int nl = t->ros[37];
    for (int i = 0; t->rn && i < t->ros[38 + nl]; i++) if (!memcmp(t->ros + 39 + nl + i * 32, who, 32)) return 1;
    return 0;
}
/* Who a manager let in does not get a list where it is not yet: it would think
 * that it was taken out. With Enlace it gets it after the slip that says why. */
static int own_quiet(const struct peer *p, const struct net *t)
{
    if (own_saves(t)) return 1; /* there is none */
    struct council *c = t->mine ? 0 : council_of(t);
    if (!c || !c->paper[DESK].b || member(t, p->card.pub) < 0 || in_list_only(t, p->card.pub)) return 0;
    const struct mate *a = mate_of(c, p);
    return !(kin_of(p)->knows & KIN_MANAGE) || a->has[BOOK].sum != c->paper[BOOK].sum || a->has[DESK].sum != c->paper[DESK].sum;
}
/* what the slips say happens: an administrator signs it, the others follow it */
static void desk_effect(struct council *c, struct net *t)
{
    static uint8_t was[MAX_MEMBERS][32], s[SLIPS * SLIP];
    static struct minutes m;
    int k, had = t->n, changed = 0, no = 0;
    const uint8_t *of = slips_of(c, &k);
    if (!of || t->state != N_MEMBER || c->leaving) return;
    memcpy(was, t->m, (size_t)had * 32), memcpy(s, of, (size_t)k * SLIP);
    if (!t->mine) {
        own_extra(t);
        for (int i = 0; i < had; i++) if (member(t, was[i]) < 0) {
            struct peer *x = by_pub(was[i]);
            changed = 1;
            if (x && online(x) && kin_of(x)->knows & KIN_MANAGE) council_push(c, t, x, DESK), let_out(x); /* it sees why: a slip that takes it out, or one that is not good any more */
        }
        if (!changed && t->n == had) return;
        if (member(t, pub) < 0) t->state = N_OUT, t->n = 0, say("%s: this PC is no longer a member", t->name);
        peers_sync(), save_soon();
        for (int i = 0; i < MAX_PEERS; i++) if (peers[i].used && peers[i].state == S_UP && member(t, peers[i].card.pub) >= 0) ask_soon(&peers[i]); /* where the new one is */
        return;
    }
    minutes_read(&m, c->paper[BOOK].b, c->paper[BOOK].n);
    for (int i = 0; i < k; i++) {
        const uint8_t *who = s + i * SLIP;
        int at = member(t, who);
        if (who[33] & 1) { if (at > 0) memmove(t->m[at], t->m[at + 1], (size_t)(t->n - 1 - at) * 32), t->n--, changed = 1; }
        else if (at < 0 && t->n < MAX_MEMBERS && !same_address(t, who)) memcpy(t->m[t->n++], who, 32), changed = 1;
        else if (at < 0) no = 1, decide(&m, who, 0, 0); /* no room for it, now or ever: that is an answer too */
    }
    if (no) council_seal(c, t, &m), desk_new_book(c, t), save_soon();
    if (changed) roster_sign(t), council_spread(t, was, had);
}
/* the paper of a friend */
static void desk_take(struct peer *p, struct council *c, struct net *t, const uint8_t *b, int n)
{
    static uint8_t l[POSTS_MAX], o[33 + POSTS_MAX + 64], u[2 * SLIPS * SLIP];
    int k = rust_desk_slips(b, (size_t)n), pl = k < 0 ? 0 : b[0] << 8 | b[1], mn, mk, uk = 0, i = 0, q = 0;
    if (k < 0 || c->leaving || memcmp(b + 3, t->npub, 32) || crypto_eddsa_check(b + 2 + pl - 64, t->npub, b + 2, (size_t)pl - 64)) return;
    uint32_t had = c->paper[DESK].sum;
    int could = may(c, pub);
    const uint8_t *mine = posts_of(c, &mn), *ms = slips_of(c, &mk), *posts = b + 2, *hs = b + 2 + pl;
    if (mine) {
        int len = rust_posts_join(mine, (size_t)mn, b + 35, (size_t)pl - 97, l, sizeof l);
        if (len < 0) return;
        if (len == mn && !memcmp(l, mine, (size_t)len)) posts = mine - 33, pl = mn + 97;
        else if (len == pl - 97 && !memcmp(l, b + 35, (size_t)len)) {}
        else if (t->mine) pl = posts_sign(t, l, len, o), posts = o;
        else posts = mine - 33, pl = mn + 97; /* each has something of its own: an administrator joins them */
    }
    while (i < mk || q < k) {
        int d = i == mk ? 1 : q == k ? -1 : memcmp(ms + i * SLIP, hs + q * SLIP, 66);
        memcpy(u + uk++ * SLIP, d > 0 ? hs + q * SLIP : ms + i * SLIP, SLIP);
        i += d <= 0, q += d >= 0;
    }
    int good = 0; /* there may be more than fit, but not of the ones that count */
    for (i = 0; i < uk; i++) memmove(u + good * SLIP, u + i * SLIP, SLIP), good += uk <= SLIPS || slip_good(c, u + i * SLIP);
    desk_write(c, posts, pl, u, good);
    council_told(c, t, p, DESK, council_sum(b, n));
    if (c->paper[DESK].sum == had) return;
    c->due = 1, c->next = now + 1, save_soon(), dirty = 1;
    if (!could && may(c, pub)) {
        char e[200];
        snprintf(e, sizeof e, "post %02x%02x%02x%02x\t%s\t%s\n", p->id[0], p->id[1], p->id[2], p->id[3], p->card.name, t->name);
        clients_event(e), say("%s: this PC is a manager", t->name);
    }
}

/* ---- orders of the window */
/* an administrator: "ID 0..3", what this person may do as a manager, 0 = no manager any more */
static const char *manager_set(struct net *t, const char *arg)
{
    static uint8_t l[POSTS_MAX], o[33 + POSTS_MAX + 64], none[SLIP];
    const char *w = strchr(arg, ' ');
    char id[9] = "";
    int i = 0, n, k, some = 0;
    if (!t) return "unknown";
    if (!t->mine) return "not_owner";
    if (t->state != N_MEMBER) return "paused";
    if (!w || w - arg != 8 || w[1] < '0' || w[1] > '3' || w[2]) return "command";
    int can = w[1] - '0';
    memcpy(id, arg, 8);
    while (i < t->n && !id_is(t->m[i], id)) i++;
    if (i == t->n || !memcmp(t->m[i], pub, 32)) return "unknown";
    struct peer *p = by_pub(t->m[i]);
    const struct kin *his = p && online(p) ? kin_of(p) : 0;
    struct council *c = council_begin(t);
    if (!c) return "full";
    if (has_chair(council_line(c, t->m[i]))) return "chair";
    const uint8_t *posts = posts_of(c, &n), *slips = slips_of(c, &k), *had = post_in(posts, n, t->m[i]);
    if (can && !(his && his->signs) && !(had && had[34])) return !his ? "not_up" : "no_manager"; /* its key comes from its PC */
    if (had ? had[34] == can : !can) return 0;
    for (int q = 0; q < n; q += POST_LINE) some += posts[q + 34] != 0;
    if (can && some >= POSTS && !(had && had[34])) return "full";
    uint8_t one[POST_LINE];
    int number = had ? (had[32] << 8 | had[33]) + 1 : 1;
    if (number > 65535) return "full";
    memcpy(one, t->m[i], 32), one[32] = (uint8_t)(number >> 8), one[33] = (uint8_t)number, one[34] = (uint8_t)can;
    memcpy(one + 35, his && his->signs ? his->sign : had + 35, 32);
    n = rust_posts_join(posts ? posts : none, (size_t)n, one, sizeof one, l, sizeof l);
    if (n < 0) return "full";
    desk_write(c, o, posts_sign(t, l, n, o), slips ? slips : none, k);
    c->due = 1, c->next = now + 1, c->tries = 0, save_state();
    return 0;
}
static int slip_add(struct council *c, struct net *t, const uint8_t who[32], int number)
{
    static uint8_t u[(SLIPS + 1) * SLIP];
    uint8_t s[SLIP], o[99];
    int n, k, at = 0, of = 0;
    const uint8_t *posts = posts_of(c, &n), *slips = slips_of(c, &k);
    for (int i = 0; i < k; i++) of += !memcmp(slips + i * SLIP + 34, pub, 32);
    if (k >= SLIPS || of >= WAITS) return -1;
    memcpy(s, who, 32), s[32] = (uint8_t)(number >> 8), s[33] = (uint8_t)number, memcpy(s + 34, pub, 32);
    slip_text(o, t->npub, s), crypto_eddsa_sign(s + 66, my_seal(0), o, sizeof o);
    while (at < k && memcmp(slips + at * SLIP, s, 66) < 0) at++;
    memcpy(u, slips, (size_t)at * SLIP), memcpy(u + at * SLIP, s, SLIP), memcpy(u + (at + 1) * SLIP, slips + at * SLIP, (size_t)(k - at) * SLIP);
    if (!desk_write(c, posts - 33, n + 97, u, k + 1)) return -1;
    c->next = now + 1, c->tries = 0;
    return 0;
}
/* the orders of Elo for an owner, when this PC is a manager; 0 = it goes on as in Elo */
static int manager_order(struct council *c, struct net *t, const char *what, const char *arg, const char **err)
{
    int can = t->state == N_MEMBER ? may(c, pub) : 0;
    if (!can) return 0;
    if (!strcmp(what, "rename") || !strcmp(what, "confirm")) return *err = "not_owner", 1;
    if (!strcmp(what, "kick")) {
        int i = 0;
        while (i < t->n && !id_is(t->m[i], arg)) i++;
        const uint8_t *l = i < t->n ? council_line(c, t->m[i]) : 0;
        if (!(can & MAY_REMOVE)) return *err = "not_owner", 1;
        if (i == t->n || !memcmp(t->m[i], pub, 32)) return *err = "unknown", 1;
        if (has_chair(l)) return *err = "chair", 1;
        if (may(c, t->m[i])) return *err = "post", 1;
        if (!l) return *err = "waits", 1; /* it is not in the list yet */
        if (slip_add(c, t, t->m[i], half(l, 0) + 1)) return *err = "many", 1;
        desk_effect(c, t), save_state();
        return *err = 0, 1;
    }
    if (!(can & MAY_INVITE)) return 0;
    if (!strcmp(what, "reinvite")) {
        for (int i = 0; i < MAX_ASK; i++) ask_clear(&t->ask[i]);
        return c->turn++, save_state(), *err = 0, 1;
    }
    if (strcmp(what, "admit")) return 0;
    for (int i = 0; i < MAX_ASK; i++) if (t->ask[i].used && id_is(t->ask[i].card.pub, arg)) {
        struct ask k = t->ask[i];
        if (member(t, k.card.pub) < 0) {
            if (council_line(c, k.card.pub)) return *err = "was_out", 1;
            if (t->n >= MAX_MEMBERS) return *err = "full", 1;
            if (same_address(t, k.card.pub)) return *err = "clash", 1;
            if (slip_add(c, t, k.card.pub, 2)) return *err = "many", 1;
            own_extra(t);
        }
        return *err = admit(t, &k.card, k.from.port ? &k.from : 0), 1; /* it is in, so nothing is signed: only the rest */
    }
    return *err = "unknown", 1;
}

/* ---- and the rest */
static void desk_save(const struct council *c, FILE *f)
{
    if (!c->paper[DESK].b) return;
    uint8_t turn[4];
    put32(turn, c->turn);
    fputs("desk ", f), hex(f, c->npub, 32), hex(f, turn, 4), hex(f, c->paper[DESK].b, c->paper[DESK].n), fputs("\n", f);
}
static void desk_load(struct council *c, const char *l)
{
    static uint8_t b[DESK_MAX];
    uint8_t turn[4];
    if (unhex(&l, turn, 4) != 4) return;
    int n = unhex(&l, b, sizeof b), k = rust_desk_slips(b, (size_t)n), pl = k < 0 ? 0 : b[0] << 8 | b[1];
    if (k < 0 || memcmp(b + 3, c->npub, 32) || crypto_eddsa_check(b + 2 + pl - 64, c->npub, b + 2, (size_t)pl - 64)) return;
    c->turn = get32(turn), c->due = 1;
    desk_write(c, b + 2, pl, b + 2 + pl, k);
}
static void desk_json(const struct council *c, const struct net *t, char *b, size_t cap, size_t *at)
{
    size_t n = *at;
    int k;
    const uint8_t *s = slips_of(c, &k);
    if (!s) return;
    ADD(",\"post\":%d,\"managers\":[", may(c, pub));
    for (int i = 0, q = 0; i < t->n; i++) {
        const struct peer *p = by_pub(t->m[i]);
        int can = p ? may(c, t->m[i]) : 0;
        if (can) ADD("%s{\"id\":\"%02x%02x%02x%02x\",\"can\":%d}", q++ ? "," : "", p->id[0], p->id[1], p->id[2], p->id[3], can);
    }
    ADD("],\"waits\":[");
    for (int i = 0, q = 0; i < t->n && !t->mine; i++) {
        const struct peer *p = in_list_only(t, t->m[i]) ? 0 : by_pub(t->m[i]);
        if (p) ADD("%s\"%02x%02x%02x%02x\"", q++ ? "," : "", p->id[0], p->id[1], p->id[2], p->id[3]);
    }
    ADD("]"), *at = n;
}
