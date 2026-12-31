/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c, after compat.h. A network with several administrators.
 *
 * In Elo who has the key of the network is its owner: it alone signs the list
 * of members. Here a member can be made an administrator: it gets that key too,
 * and does all that the owner did. For Elo it is the same network as always,
 * since it takes a list from anybody as long as the signature is good.
 *
 * With two pens, two lists can be written at the same time, and the newer one
 * would undo the other. So the administrators also keep a book of what was
 * decided about each person, see rust/src/book.rs, that joins with any other in
 * any order. It is signed with the key of the network, and every friend with
 * Enlace carries it: who was away hears of it from whoever is there.
 *
 * The book says up to which version of the list it goes. A newer list has
 * decisions that this PC does not know yet. Brought by a friend with Elo it is
 * taken as it is, and nothing is corrected until the book that explains it
 * arrives, or until a person here decides something on top of it. But when it
 * lacks somebody that the book has, and a friend is there who may know why, it
 * waits some seconds for that: who hears that it is out does not come back
 * without another invitation, and maybe the other administrator only did not
 * know yet that this one let somebody in.
 *
 *   'b' network[8] sum[4] flags             the book that I have, 0 = none
 *   'B' network[8] sum[4] at all piece...   my book, in pieces
 *   'k' network[8] key[64] secret[16]       you are an administrator
 *   'p' and 'P'                             the same as 'b' and 'B', for the paper of manager.h
 *
 * An administrator is not taken out by another one: only by itself. That is a
 * rule of this program and not of the signature, and the window says so. */
enum { CHAIRS = 32, MATE_ASK = 1, MATE_KEY = 2, TELLINGS = 7, COUNCIL_PIECE = 1100, NAME_AT = 44, HOLD = 10000 };
enum { BOOK, DESK }; /* the two papers that friends pass on: this one, and the one of manager.h */
struct paper { uint8_t *b, *part, from[4]; int n, all, ends; uint32_t sum, part_sum, have; int64_t part_at; }; /* part: one that comes in pieces */
struct mate { uint8_t id[4], key; struct { uint8_t heard; uint32_t sum; } has[2]; }; /* what a friend has: heard: it said so; key: also the key */
static struct council {
    int used, nsure, due, out_over, look, tries, pass, held_n, held_by, sure_now;
    uint8_t npub[32], nsec[64], base[16]; /* nsec: only until the network is there; base: the secret of the invitations while nobody was removed */
    uint8_t sure[CHAIRS][32], heir[32];   /* who has the key, for certain; who gets it before I leave */
    struct paper paper[2];
    uint8_t *held;                        /* a list that waits for a book */
    uint32_t held_sum, turn;              /* turn: how many times this manager cancelled its invitations */
    int64_t next, back_at, leaving, held_at, out_at; /* out_at: when a slip that takes somebody out is followed */
    struct mate *mates;
} councils[MAX_NETS];
static void desk_new_book(struct council *c, struct net *t), desk_effect(struct council *c, struct net *t), desk_take(struct peer *p, struct council *c, struct net *t, const uint8_t *b, int n); /* manager.h */
static void desk_save(const struct council *c, FILE *f), desk_load(struct council *c, const char *l), desk_json(const struct council *c, const struct net *t, char *b, size_t cap, size_t *at);
static int manager_order(struct council *c, struct net *t, const char *what, const char *arg, const char **err);
static const char *manager_set(struct net *t, const char *arg);
static int ncouncils; /* 0 for almost everybody: then none of this is looked at */
/* the same, open to be written */
struct minutes { uint32_t ver, epoch; int name_n, n; char name[NAME_MAX_LEN + 1]; uint8_t l[BOOK_MAX]; };

static int half(const uint8_t *l, int at) { return l[32 + at] << 8 | l[33 + at]; }
static int has_chair(const uint8_t *l) { return l && l[35] & 1; }
static int is_in(const uint8_t *l) { return l && (!(l[33] & 1) || has_chair(l)); }
static struct council *council_of(const struct net *t)
{
    for (int i = 0; ncouncils && i < MAX_NETS; i++) if (councils[i].used && !memcmp(councils[i].npub, t->npub, 32)) return &councils[i];
    return 0;
}
static const uint8_t *line_in(const uint8_t *l, int n, const uint8_t who[32])
{
    for (int i = 0; i < n; i += BOOK_LINE) if (!memcmp(l + i, who, 32)) return l + i;
    return 0;
}
static const uint8_t *council_line(const struct council *c, const uint8_t who[32])
{
    int at = NAME_AT + c->paper[BOOK].b[NAME_AT - 1];
    return line_in(c->paper[BOOK].b + at, c->paper[BOOK].n - 64 - at, who);
}
static void minutes_read(struct minutes *m, const uint8_t *b, int n)
{
    int nl = b[NAME_AT - 1];
    m->ver = get32(b + 33), m->epoch = get32(b + 37), m->name_n = b[41] << 8 | b[42];
    memcpy(m->name, b + NAME_AT, (size_t)nl), m->name[nl] = 0;
    m->n = n - 64 - NAME_AT - nl, memcpy(m->l, b + NAME_AT + nl, (size_t)m->n);
}
static int minutes_write(const struct minutes *m, const uint8_t npub[32], uint8_t b[COUNCIL_MAX]) /* without the signature */
{
    int nl = (int)strlen(m->name);
    b[0] = 'B', memcpy(b + 1, npub, 32), put32(b + 33, m->ver), put32(b + 37, m->epoch);
    b[41] = (uint8_t)(m->name_n >> 8), b[42] = (uint8_t)m->name_n, b[43] = (uint8_t)nl;
    memcpy(b + NAME_AT, m->name, (size_t)nl), memcpy(b + NAME_AT + nl, m->l, (size_t)m->n);
    return NAME_AT + nl + m->n;
}
/* what is decided about somebody; it changes nothing when the book says it already */
static int decide(struct minutes *m, const uint8_t who[32], int in, int chair)
{
    static uint8_t o[BOOK_MAX];
    const uint8_t *l = line_in(m->l, m->n, who);
    int a = l ? half(l, 0) : 0, s = l ? half(l, 2) : 0;
    a = !in ? a | 1 : a ? (a + 1) & ~1 : 2, s = chair ? s | 1 : (s + 1) & ~1;
    if (a > 65535 || s > 65535) return -1;
    uint8_t one[BOOK_LINE] = {[32] = (uint8_t)(a >> 8), (uint8_t)a, (uint8_t)(s >> 8), (uint8_t)s};
    memcpy(one, who, 32);
    int n = rust_book_join(m->l, (size_t)m->n, one, sizeof one, o, sizeof o);
    if (n < 0) return -1;
    memcpy(m->l, o, (size_t)n), m->n = n;
    return 0;
}
static uint32_t council_sum(const uint8_t *b, int n)
{
    uint8_t h[4];
    crypto_blake2b(h, 4, b, (size_t)n);
    return get32(h) ? get32(h) : 1;
}
/* The invitations of all administrators come from one secret, that nobody has
 * to send around: each one gets to it from the book. It changes when somebody
 * is removed, as in Elo, or when the invitations are cancelled. */
static void council_secret(const struct council *c, struct net *t)
{
    crypto_blake2b_ctx h;
    int at = NAME_AT + c->paper[BOOK].b[NAME_AT - 1], out = 0;
    crypto_blake2b_keyed_init(&h, 16, t->nsec, 64);
    crypto_blake2b_update(&h, c->base, 16), crypto_blake2b_update(&h, c->paper[BOOK].b + 37, 4);
    for (const uint8_t *l = c->paper[BOOK].b + at; l < c->paper[BOOK].b + c->paper[BOOK].n - 64; l += BOOK_LINE) if (!is_in(l)) crypto_blake2b_update(&h, l, 34), out = 1;
    crypto_blake2b_final(&h, t->secret);
    if (!out && !get32(c->paper[BOOK].b + 37)) memcpy(t->secret, c->base, 16);
}
static int paper_put(struct council *c, int which, const uint8_t *b, int n)
{
    struct paper *w = &c->paper[which];
    uint8_t *to = realloc(w->b, (size_t)n);
    if (!to) return -1;
    memcpy(to, b, (size_t)n), w->b = to, w->n = n, w->sum = council_sum(b, n), c->tries = 0, dirty = 1;
    return 0;
}
static void council_seal(struct council *c, struct net *t, const struct minutes *m)
{
    static uint8_t b[COUNCIL_MAX];
    int n = minutes_write(m, t->npub, b);
    crypto_eddsa_sign(b + n, t->nsec, b, (size_t)n);
    if (paper_put(c, BOOK, b, n + 64)) return;
    council_secret(c, t), c->next = now + 1;
}
static void council_drop(struct council *c) { ncouncils--, free(c->paper[BOOK].b), free(c->paper[BOOK].part), free(c->paper[DESK].b), free(c->paper[DESK].part), free(c->held), free(c->mates), crypto_wipe(c, sizeof *c); }
static struct council *council_new(const uint8_t npub[32])
{
    for (int i = 0; i < MAX_NETS; i++) if (!councils[i].used) {
        struct council *c = &councils[i];
        memset(c, 0, sizeof *c), memcpy(c->npub, npub, 32);
        return (c->mates = calloc(MAX_PEERS, sizeof *c->mates)) ? c->used = 1, ncouncils++, c : NULL;
    }
    return 0;
}
/* the administrators that have the key, without this PC: the network goes on with them */
static int council_heirs(const struct council *c)
{
    int n = 0;
    for (int i = 0; i < c->nsure; i++) n += has_chair(council_line(c, c->sure[i]));
    return n;
}
/* The key of a network with others who have it is written where Elo does not
 * look. Going back to Elo this PC is a member like the others: there, an owner
 * that leaves ends the network for everybody. */
static int own_keeps(const struct net *t)
{
    const struct council *c = t->mine ? council_of(t) : 0;
    return c && council_heirs(c);
}

static struct mate *mate_of(struct council *c, const struct peer *p)
{
    struct mate *a = &c->mates[p - peers];
    if (memcmp(a->id, p->id, 4)) memset(a, 0, sizeof *a), memcpy(a->id, p->id, 4); /* another friend has this place now */
    return a;
}
/* a friend that is here and understands all this */
static int sits(const struct net *t, const struct peer *p)
{
    if (!p->used || !online(p) || !(kin_of(p)->knows & KIN_COUNCIL)) return 0;
    if (t->state == N_JOIN) return !memcmp(t->owner, p->card.pub, 32); /* a manager let me in, and the list does not say so yet */
    return p->admitted && t->state == N_MEMBER && member(t, p->card.pub) >= 0;
}

/* ---- the list of members and the book */
static void council_push(const struct council *c, const struct net *t, struct peer *p, int which);
/* who is out hears why, before the list that says so */
static void council_bye(const struct council *c, const struct net *t, const uint8_t who[32])
{
    struct peer *p = by_pub(who);
    if (p && online(p) && kin_of(p)->knows & KIN_COUNCIL) council_push(c, t, p, BOOK);
}
/* A list is signed here. What is different from the one before was decided in
 * this PC, and goes in the book. What was different already, in a list that is
 * not explained, stays as it is in both: the books of others will tell. What a
 * person decides against the book takes two steps: there is a decision of
 * somebody else between, that is not known here yet. */
static struct { int n, book; char name[NAME_MAX_LEN + 1]; uint8_t m[MAX_MEMBERS][32]; } before;
static void own_signing(struct net *t)
{
    int at = member(t, pub);
    if (!t->mine || !council_of(t)) return;
    /* Elo tells the first of the list when it leaves: the one that signed last is there to hear it */
    if (at > 0) memcpy(t->m[at], t->m[0], 32), memcpy(t->m[0], pub, 32);
    if (at >= 0) memcpy(t->owner, pub, 32);
    int nl = t->ros[37];
    before.n = t->ros[38 + nl], memcpy(before.m, t->ros + 39 + nl, (size_t)before.n * 32);
    memcpy(before.name, t->ros + 38, (size_t)nl), before.name[nl] = 0, name_clean(before.name);
}
static int was_in(const uint8_t who[32])
{
    for (int i = 0; i < before.n; i++) if (!memcmp(before.m[i], who, 32)) return 1;
    return 0;
}
static void own_signed(struct net *t)
{
    static struct minutes m;
    struct council *c = t->mine ? council_of(t) : 0;
    if (!c) return;
    minutes_read(&m, c->paper[BOOK].b, c->paper[BOOK].n);
    for (int i = 0; i < before.n && !before.book; i++) if (member(t, before.m[i]) < 0) decide(&m, before.m[i], 1, has_chair(line_in(m.l, m.n, before.m[i]))), decide(&m, before.m[i], 0, 0);
    for (int i = 0; i < t->n; i++) {
        const uint8_t *l = line_in(m.l, m.n, t->m[i]);
        int me_ = !memcmp(t->m[i], pub, 32);
        int came = !before.book && !was_in(t->m[i]);
        if (came && l) decide(&m, t->m[i], 0, 0), l = line_in(m.l, m.n, t->m[i]);
        if (!l || came || me_) decide(&m, t->m[i], 1, has_chair(l) || me_);
    }
    if (strcmp(t->name, before.name) && strcmp(t->name, m.name)) strcpy(m.name, t->name), m.name_n += m.name_n < 65535;
    m.ver = t->ver;
    council_seal(c, t, &m), desk_new_book(c, t);
    for (int i = 0; i < before.n; i++) if (member(t, before.m[i]) < 0 && memcmp(before.m[i], pub, 32)) council_bye(c, t, before.m[i]);
}
/* and it is an administrator also when this PC leaves, or did not sign yet */
static int council_first(struct net *t, const uint8_t *l, int n)
{
    uint8_t x[32];
    int i = 0, moved;
    while (i < t->n && !has_chair(line_in(l, n, t->m[i]))) i++;
    moved = i > 0 && i < t->n;
    if (moved) memcpy(x, t->m[i], 32), memcpy(t->m[i], t->m[0], 32), memcpy(t->m[0], x, 32);
    memcpy(t->owner, t->m[0], 32);
    return moved;
}
static int same_address(const struct net *t, const uint8_t who[32])
{
    uint8_t a[4], b[4], mac[6];
    uint32_t ip, other, under;
    derive(who, a, &ip, &under, mac);
    for (int i = 0; i < t->n; i++) if (derive(t->m[i], b, &other, &under, mac), ip == other || !memcmp(a, b, 4)) return 1;
    return 0;
}
/* a new list was signed here: who is out hears it, and the others */
static void council_spread(struct net *t, uint8_t was[][32], int had)
{
    for (int i = 0; i < had; i++) {
        struct peer *x = member(t, was[i]) < 0 ? by_pub(was[i]) : 0;
        if (x && x->state == S_UP) send_roster(x, t), let_out(x);
    }
    tell_roster(t, 0), peers_sync(), save_soon();
}
/* The list says what the book says, or this administrator signs one that does.
 * from: a newer list than mine, that goes in as well. */
static void council_look(struct council *c, struct net *t, const struct net *from)
{
    static struct minutes m;
    static uint8_t was[MAX_MEMBERS][32], base[MAX_MEMBERS][32];
    int had = t->n, n = from ? from->n : t->n, changed = 0;
    if (!t->mine || t->state != N_MEMBER || c->leaving) return;
    minutes_read(&m, c->paper[BOOK].b, c->paper[BOOK].n);
    if (m.ver < t->ver) return;
    memcpy(was, t->m, (size_t)had * 32), memcpy(base, from ? from->m : t->m, (size_t)n * 32), t->n = 0;
    for (int i = 0; i < n; i++) {
        const uint8_t *l = line_in(m.l, m.n, base[i]);
        if (!l || is_in(l) || !memcmp(base[i], pub, 32)) memcpy(t->m[t->n++], base[i], 32);
        else changed = 1;
    }
    for (int i = 0; i < m.n; i += BOOK_LINE)
        if (is_in(m.l + i) && member(t, m.l + i) < 0 && t->n < MAX_MEMBERS && !same_address(t, m.l + i)) memcpy(t->m[t->n++], m.l + i, 32), changed = 1;
    if (strcmp(t->name, m.name)) strcpy(t->name, m.name), changed = 1;
    if (council_first(t, m.l, m.n)) changed = 1;
    if (!changed && !from) return;
    if (m.ver > t->ver) t->ver = m.ver;
    if (from && from->ver > t->ver) t->ver = from->ver;
    before.book = 1, roster_sign(t), before.book = 0;
    council_spread(t, was, had);
}
/* Is there a friend with another book than mine, or one that arrived now and did not say yet what it is? */
static int may_know(struct council *c, const struct net *t)
{
    for (int i = 0; i < MAX_PEERS; i++) if (peers[i].used && online(&peers[i]) && member(t, peers[i].card.pub) >= 0) {
        const struct mate *a = mate_of(c, &peers[i]);
        if (sits(t, &peers[i]) ? !a->has[BOOK].heard || a->has[BOOK].sum != c->paper[BOOK].sum : !*kin_of(&peers[i])->ver && now - peers[i].up_at < 3000) return 1;
    }
    return 0;
}
/* A newer list arrived. 0: it is taken, as in Elo. */
static int own_list(struct net *t, const struct peer *p, const uint8_t *b, int n)
{
    static struct net x;
    static struct minutes m;
    struct council *c = council_of(t);
    int lost = 0, extra = 0;
    if (own_saves(t)) return 1;
    if (!c || (t->state != N_MEMBER && !t->mine)) return 0;
    if (c->leaving) return 1;
    memset(&x, 0, sizeof x), memcpy(x.npub, t->npub, 32);
    if (roster_read(&x, b, n)) return 1;
    minutes_read(&m, c->paper[BOOK].b, c->paper[BOOK].n);
    for (int i = 0; i < m.n; i += BOOK_LINE) if (is_in(m.l + i) && member(&x, m.l + i) < 0) lost = 1;
    for (int i = 0; i < x.n; i++) extra |= !is_in(line_in(m.l, m.n, x.m[i]));
    if (m.ver >= x.ver) { /* all that led to it is in the book: written by who did not know something that is there too */
        if (!lost && (!t->mine || (!extra && !strcmp(x.name, m.name)))) return 0;
        if (t->mine) return council_look(c, t, &x), 1; /* some administrator does this at once */
        if (c->sure_now) return member(&x, pub) < 0;
    } else if (!lost) return 0;
    if (!c->sure_now && (m.ver >= x.ver || may_know(c, t))) {
        uint8_t *to = realloc(c->held, (size_t)n);
        if (!to) return 1;
        if (!c->held_at) c->held_at = now + HOLD;
        memcpy(to, b, (size_t)n), c->held = to, c->held_sum = c->paper[BOOK].sum, c->held_n = n, c->held_by = (int)(p - peers);
        if (!c->next) c->next = now + 1, c->tries = 0;
        return 1;
    }
    if (!t->mine || member(&x, pub) >= 0) return 0;
    /* without this administrator, that did not leave: it is taken, and this PC
     * goes back in with all the others that the list did not know */
    if (x.n == MAX_MEMBERS || (c->back_at && now - c->back_at < HOLD)) return 1;
    c->back_at = now;
    say("%s: a list without this administrator, back in", t->name);
    m.ver = x.ver, council_seal(c, t, &m), council_look(c, t, &x);
    return 1;
}
/* the book changed, or nobody could say anything */
static void council_held(struct council *c, struct net *t)
{
    uint8_t *b = c->held;
    int over = b && (now >= c->held_at || (get32(c->paper[BOOK].b + 33) < get32(b + 33) && !may_know(c, t)));
    if (!b || (!over && c->paper[BOOK].sum == c->held_sum)) return;
    c->held = 0, c->sure_now = over;
    on_roster(&peers[c->held_by], b, c->held_n);
    free(b);
    if (!(c = council_of(t))) return;
    c->sure_now = 0;
    if (!c->held) c->held_at = 0;
}
/* the same list and version, with somebody else at the beginning */
static int list_with(const struct net *t, const uint8_t first[32], uint8_t b[ROSTER_MAX])
{
    int at = member(t, first);
    if (at < 0) return -1;
    uint8_t *m = b + 39 + t->ros[37];
    memcpy(b, t->ros, (size_t)t->rn), memcpy(m, first, 32), memcpy(m + at * 32, t->m[0], 32);
    crypto_eddsa_sign(b + t->rn - 64, t->nsec, b, (size_t)t->rn - 64);
    return 0;
}
/* Elo takes the confirmation code only with a list that begins with who made the invitation */
static const struct net *own_first(const struct net *t)
{
    static struct net x;
    if (!t || !t->mine || !council_of(t) || !memcmp(t->m[0], pub, 32)) return t;
    memset(&x, 0, sizeof x), memcpy(x.npub, t->npub, 32);
    if (list_with(t, pub, x.ros) || roster_read(&x, x.ros, t->rn)) return t;
    x.used = x.mine = 1, x.state = t->state, memcpy(x.id, t->id, 8);
    return &x;
}
/* What is saved begins with another administrator: if this PC goes back to Elo
 * and leaves the network there, it tells that one, and not itself. */
static const uint8_t *own_saved(const struct net *t)
{
    static uint8_t b[ROSTER_MAX];
    const struct council *c = own_keeps(t) && !memcmp(t->m[0], pub, 32) ? council_of(t) : 0;
    for (int i = 0; c && i < c->nsure; i++) if (has_chair(council_line(c, c->sure[i])) && !list_with(t, c->sure[i], b)) return b;
    return t->ros;
}

/* ---- what friends hear */
static void council_digest(const struct council *c, const struct net *t, struct peer *p, int which, int how)
{
    uint8_t b[14] = {which == DESK ? 'p' : 'b'};
    memcpy(b + 1, t->id, 8), put32(b + 9, c ? c->paper[which].sum : 0), b[13] = (uint8_t)(how | (c && t->mine ? MATE_KEY : 0));
    kin_send(p, b, sizeof b);
}
static void council_push(const struct council *c, const struct net *t, struct peer *p, int which)
{
    const struct paper *w = &c->paper[which];
    uint8_t b[15 + COUNCIL_PIECE] = {which == DESK ? 'P' : 'B'};
    int all = (w->n + COUNCIL_PIECE - 1) / COUNCIL_PIECE;
    memcpy(b + 1, t->id, 8), put32(b + 9, w->sum), b[14] = (uint8_t)all;
    for (int i = 0; i < all; i++) {
        int n = i < all - 1 ? COUNCIL_PIECE : w->n - i * COUNCIL_PIECE;
        b[13] = (uint8_t)i, memcpy(b + 15, w->b + i * COUNCIL_PIECE, (size_t)n);
        kin_send(p, b, (size_t)n + 15);
    }
}
static void council_key(const struct council *c, const struct net *t, struct peer *p)
{
    uint8_t b[89] = {'k'};
    memcpy(b + 1, t->id, 8), memcpy(b + 9, t->nsec, 64), memcpy(b + 73, c->base, 16);
    kin_send(p, b, sizeof b), crypto_wipe(b, sizeof b);
}
/* A friend that did not say what it has is asked. One with another book gets
 * mine, and a new administrator the key, when it already has the book that says
 * so. Until each one answered, or for a minute. */
static void council_tell(struct council *c, const struct net *t)
{
    int busy = 0;
    for (int i = 0; i < MAX_PEERS; i++) if (sits(t, &peers[i])) {
        struct peer *p = &peers[i];
        struct mate *a = mate_of(c, p);
        if (!a->has[BOOK].heard) council_digest(c, t, p, BOOK, MATE_ASK), busy = 1;
        else if (a->has[BOOK].sum != c->paper[BOOK].sum) council_push(c, t, p, BOOK), busy = 1;
        if (kin_of(p)->knows & KIN_MANAGE && a->has[BOOK].sum && c->paper[DESK].sum) { /* it needs a book to put this next to */
            if (!a->has[DESK].heard) council_digest(c, t, p, DESK, MATE_ASK), busy = 1;
            else if (a->has[DESK].sum != c->paper[DESK].sum) council_push(c, t, p, DESK), busy = 1;
        }
        if (a->has[BOOK].sum == c->paper[BOOK].sum && t->mine && !a->key && !c->leaving && has_chair(council_line(c, p->card.pub))) council_key(c, t, p), busy = 1;
    }
    c->next = busy && ++c->tries < TELLINGS ? now + (400 << c->tries) : 0;
}
static void councils_up(struct peer *p) /* a friend that knows about this connected */
{
    for (int i = 0; ncouncils && i < MAX_NETS; i++) if (councils[i].used) {
        struct mate *a = mate_of(&councils[i], p);
        a->key = 0, a->has[BOOK].heard = a->has[DESK].heard = 0, councils[i].tries = 0, councils[i].next = now + 1;
    }
}
/* The last two administrators leave at the same moment, each one counting on the other: then this one stays */
static void council_both(struct council *c, struct net *t, const struct minutes *his)
{
    int others = 0;
    for (int i = 0; i < t->n; i++) {
        const uint8_t *l = line_in(his->l, his->n, t->m[i]);
        others |= has_chair(council_line(c, t->m[i])) && !(l && half(l, 2) > half(council_line(c, t->m[i]), 2) && !has_chair(l));
    }
    if (others || t->n == MAX_MEMBERS) return;
    c->leaving = 0, memcpy(t->m[t->n++], pub, 32), roster_sign(t);
    say("%s: the other administrators left too, so this one stays", t->name);
    tell_roster(t, 0), peers_sync(), save_soon();
}
/* a friend sent the paper that it has, and what was new in it is in mine now */
static void council_told(struct council *c, const struct net *t, struct peer *p, int which, uint32_t sum)
{
    struct mate *a = mate_of(c, p);
    int old = a->has[which].heard && a->has[which].sum == sum;
    a->has[which].heard = 1, a->has[which].sum = sum;
    if (sum == c->paper[which].sum) { /* the others may have it already: they are asked, and not told */
        for (int i = 0; i < MAX_PEERS; i++) if (&peers[i] != p && c->mates[i].has[which].sum != sum) c->mates[i].has[which].heard = 0;
        council_digest(c, t, p, which, 0);
        if (!c->next) c->next = now + 2000 + my_id[0] * 4;
    } else if (!old) c->next = now + 1;
}
/* A whole book. Who is no administrator cannot sign two as one: when each has
 * something that the other does not, it keeps its own and tells it, until an
 * administrator joins them. */
static void council_take(struct peer *p, struct net *t, const uint8_t *b, int n)
{
    static struct minutes his, mine;
    static uint8_t j[BOOK_MAX], x[COUNCIL_MAX];
    struct council *c = council_of(t);
    char name[NAME_MAX_LEN + 1];
    uint32_t had = c ? c->paper[BOOK].sum : 0;
    if (rust_council_book(b, (size_t)n) < 0 || memcmp(b + 1, t->npub, 32) || crypto_eddsa_check(b + n - 64, t->npub, b, (size_t)n - 64)) return;
    minutes_read(&his, b, n);
    strcpy(name, his.name), name_clean(name);
    if (strcmp(name, his.name)) return;
    if (c && c->leaving) return council_both(c, t, &his);
    if (!c) {
        if (!(c = council_new(t->npub))) return;
        if (paper_put(c, BOOK, b, n)) return council_drop(c);
        if (t->mine) memcpy(c->base, t->secret, 16);
    } else if (c->paper[BOOK].sum != council_sum(b, n)) {
        minutes_read(&mine, c->paper[BOOK].b, c->paper[BOOK].n);
        int len = rust_book_join(mine.l, (size_t)mine.n, his.l, (size_t)his.n, j, sizeof j);
        if (len < 0) return;
        if (his.name_n > mine.name_n || (his.name_n == mine.name_n && strcmp(his.name, mine.name) > 0)) mine.name_n = his.name_n, strcpy(mine.name, his.name);
        if (his.ver > mine.ver) mine.ver = his.ver;
        if (his.epoch > mine.epoch) mine.epoch = his.epoch;
        memcpy(mine.l, j, (size_t)len), mine.n = len, len = minutes_write(&mine, t->npub, x);
        int his_all = len == n - 64 && !memcmp(x, b, (size_t)len), my_all = len == c->paper[BOOK].n - 64 && !memcmp(x, c->paper[BOOK].b, (size_t)len);
        if (his_all) paper_put(c, BOOK, b, n);
        else if (!my_all && t->mine) council_seal(c, t, &mine);
    }
    if (t->mine) council_secret(c, t);
    council_told(c, t, p, BOOK, council_sum(b, n));
    if (c->paper[BOOK].sum == had) return;
    c->look = t->state != N_MEMBER, save_soon();
    desk_new_book(c, t);
    if (!c->look) council_look(c, t, 0); /* now: nobody decides anything on top of a list that is behind the book */
}
static const char *council_leave(struct council *c, struct net *t, int anyway);
static void council_in(struct peer *p, const uint8_t *b, int n)
{
    struct net *t = 0;
    if (n < 14 || !(kin_of(p)->knows & KIN_COUNCIL)) return;
    for (int i = 0; i < MAX_NETS; i++) if (nets[i].used && !memcmp(nets[i].id, b + 1, 8)) t = &nets[i];
    if (!t || !sits(t, p)) return;
    struct council *c = council_of(t);
    int which = b[0] == 'p' || b[0] == 'P' ? DESK : BOOK;
    if ((b[0] == 'b' || b[0] == 'p') && n == 14) {
        if (b[13] & MATE_ASK) council_digest(c, t, p, which, 0);
        if (!c) return;
        struct mate *a = mate_of(c, p);
        uint32_t sum = get32(b + 9);
        int key_ = !!(b[13] & MATE_KEY), old = a->has[which].heard && a->has[which].sum == sum && a->key == key_;
        a->has[which].heard = 1, a->has[which].sum = sum, a->key = (uint8_t)key_;
        if (key_ && has_chair(council_line(c, p->card.pub))) {
            int i = 0;
            while (i < c->nsure && memcmp(c->sure[i], p->card.pub, 32)) i++;
            if (i == c->nsure && i == CHAIRS) for (i = 0; i < CHAIRS - 1 && has_chair(council_line(c, c->sure[i])); i++) {} /* one that left makes room */
            if (i == c->nsure) c->nsure++;
            if (memcmp(c->sure[i], p->card.pub, 32)) memcpy(c->sure[i], p->card.pub, 32), save_soon(), dirty = 1;
            if (c->pass && !memcmp(c->heir, p->card.pub, 32)) c->pass = 0, council_leave(c, t, 1);
        }
        if (!old) c->tries *= c->next != 0, c->next = now + 1;
    } else if ((b[0] == 'B' || b[0] == 'P') && n > 15) {
        uint32_t sum = get32(b + 9);
        int at = b[13], all = b[14];
        b += 15, n -= 15;
        if ((c && c->paper[which].sum == sum) || at >= all || all > 31 || (at < all - 1 ? n != COUNCIL_PIECE : n > COUNCIL_PIECE) || at * COUNCIL_PIECE + n > COUNCIL_MAX) return;
        if (!c && which == DESK) return;
        if (all == 1) return which == DESK ? desk_take(p, c, t, b, n) : council_take(p, t, b, n);
        if (!c) { /* nothing is kept for a network without a book but this */
            static uint8_t whole[COUNCIL_MAX], of[8], from[4];
            static uint32_t is, have;
            if (is != sum || memcmp(of, t->id, 8) || memcmp(from, p->id, 4)) is = sum, have = 0, memcpy(of, t->id, 8), memcpy(from, p->id, 4);
            memcpy(whole + at * COUNCIL_PIECE, b, (size_t)n), have |= 1u << at;
            if (at == all - 1 && have == (1u << all) - 1) have = 0, council_take(p, t, whole, at * COUNCIL_PIECE + n);
            return;
        }
        struct paper *w = &c->paper[which];
        if (w->part_sum != sum || w->all != all || memcmp(w->from, p->id, 4)) {
            if (w->part && w->have && now - w->part_at < 3000) return; /* one at a time */
            w->part_sum = sum, w->all = all, w->have = 0, memcpy(w->from, p->id, 4);
        }
        if (!w->part && !(w->part = malloc(COUNCIL_MAX))) return;
        memcpy(w->part + at * COUNCIL_PIECE, b, (size_t)n), w->have |= 1u << at, w->part_at = now;
        if (at == all - 1) w->ends = at * COUNCIL_PIECE + n;
        if (w->have != (1u << all) - 1) return;
        uint8_t *whole = w->part;
        w->part = 0, w->have = 0;
        if (which == DESK) desk_take(p, c, t, whole, w->ends);
        else council_take(p, t, whole, w->ends);
        free(whole);
    } else if (b[0] == 'k' && n == 89) {
        uint8_t seed[32], is[64], of[32];
        if (!c || !has_chair(council_line(c, pub))) return; /* the book first */
        memcpy(seed, b + 9, 32), crypto_eddsa_key_pair(is, of, seed);
        if (!t->mine && !memcmp(of, t->npub, 32) && !memcmp(is, b + 9, 64)) {
            char l[200];
            t->mine = 1, memcpy(t->nsec, is, 64), memcpy(c->base, b + 73, 16);
            council_secret(c, t), save_state(), dirty = 1, c->look = 1;
            snprintf(l, sizeof l, "chair %02x%02x%02x%02x\t%s\t%s\n", p->id[0], p->id[1], p->id[2], p->id[3], p->card.name, t->name);
            clients_event(l), say("%s: this PC is an administrator", t->name);
        }
        crypto_wipe(is, sizeof is);
        council_digest(c, t, p, BOOK, 0);
    }
}

/* ---- orders of the window */
/* the first time that anybody gets a place next to the owner: the book begins with who is in now */
static struct council *council_begin(struct net *t)
{
    static struct minutes m;
    struct council *c = council_of(t);
    if (c) return c;
    if (!(c = council_new(t->npub))) return 0;
    memcpy(c->base, t->secret, 16);
    m = (struct minutes){.ver = t->ver, .name_n = 1}, strcpy(m.name, t->name);
    for (int k = 0; k < t->n; k++) decide(&m, t->m[k], 1, !memcmp(t->m[k], pub, 32));
    council_seal(c, t, &m);
    if (!c->paper[BOOK].b) return council_drop(c), NULL;
    return c;
}
static const char *council_add(struct net *t, const char *id, int pass)
{
    static struct minutes m;
    int i = 0, chairs = 0;
    if (!t) return "unknown";
    if (!t->mine) return "not_owner";
    if (t->state != N_MEMBER) return "paused";
    while (i < t->n && !id_is(t->m[i], id)) i++;
    struct peer *p = i < t->n ? by_pub(t->m[i]) : 0;
    if (!p) return "unknown";
    if (!online(p)) return "not_up";
    if (!sits(t, p)) return "no_council";
    struct council *c = council_begin(t);
    if (!c) return "full";
    minutes_read(&m, c->paper[BOOK].b, c->paper[BOOK].n);
    for (int k = 0; k < m.n; k += BOOK_LINE) chairs += has_chair(m.l + k);
    if (!has_chair(line_in(m.l, m.n, p->card.pub))) {
        if (chairs >= CHAIRS || decide(&m, p->card.pub, 1, 1)) return "full";
        council_seal(c, t, &m), desk_new_book(c, t);
    }
    c->next = now + 1, c->tries = 0;
    if (pass) {
        c->pass = 1, memcpy(c->heir, p->card.pub, 32);
        for (int k = 0; k < c->nsure; k++) if (c->pass && !memcmp(c->sure[k], c->heir, 32)) c->pass = 0, council_leave(c, t, 1);
    }
    save_state();
    return 0;
}
/* An administrator leaves and the network goes on. The others hear it first:
 * nobody else can take an administrator out of the book. */
static const char *council_leave(struct council *c, struct net *t, int anyway)
{
    int at = member(t, pub), some = 0;
    for (int i = 0; i < MAX_PEERS; i++) some |= sits(t, &peers[i]);
    if (!some && !anyway) return "alone";
    if (c->leaving) return 0;
    c->leaving = now + (some ? 4000 : 1);
    if (at >= 0) memmove(t->m[at], t->m[at + 1], (size_t)(t->n - 1 - at) * 32), t->n--;
    int l = NAME_AT + c->paper[BOOK].b[NAME_AT - 1];
    council_first(t, c->paper[BOOK].b + l, c->paper[BOOK].n - 64 - l);
    roster_sign(t); /* and the book, without this PC */
    return 0;
}
static void council_gone(struct council *c, struct net *t)
{
    tell_roster(t, 0), usleep(30000);
    c->leaving = 0, t->mine = 0, crypto_wipe(t->nsec, 64);
    net_leave(t);
}
/* the orders of Elo that are different here; 0 = it goes on as in Elo */
static int council_order(const char *what, const char *arg, const char **err)
{
    struct net *t = net_by_id(!strcmp(what, "admin") ? arg + 4 * (!strncmp(arg, "add ", 4)) + 5 * (!strncmp(arg, "pass ", 5)) : arg);
    const char *rest = strchr(arg, ' ');
    if (!strcmp(what, "admin")) {
        const char *who = rest ? strchr(rest + 1, ' ') : 0;
        return *err = !who || (strncmp(arg, "add ", 4) && strncmp(arg, "pass ", 5)) ? "command" : council_add(t, who + 1, *arg == 'p'), 1;
    }
    if (!strcmp(what, "manager")) return *err = manager_set(t, rest ? rest + 1 : ""), 1;
    struct council *c = t ? council_of(t) : 0;
    if (!c) return 0;
    if (!t->mine) { /* a member that leaves: Elo tells the first administrator, that may be off */
        uint8_t b[33] = {'L'};
        memcpy(b + 1, t->npub, 32);
        for (int i = 0; i < MAX_PEERS && !strcmp(what, "leave"); i++)
            if (sits(t, &peers[i]) && has_chair(council_line(c, peers[i].card.pub)) && memcmp(peers[i].card.pub, t->owner, 32)) ctl_send(&peers[i], b, sizeof b);
        return manager_order(c, t, what, rest ? rest + 1 : "", err);
    }
    if (!strcmp(what, "leave")) {
        int others = 0;
        for (int i = 0; i < t->n; i++) others |= has_chair(council_line(c, t->m[i])) && memcmp(t->m[i], pub, 32);
        if (!others) return 0; /* the last one: the network ends */
        if (!council_heirs(c)) return *err = "no_key", 1; /* another one was named, and nobody knows whether it has the key */
        return *err = council_leave(c, t, rest && !strcmp(rest, " now")), 1;
    }
    if (c->leaving) return 0;
    if (!strcmp(what, "kick")) {
        for (int i = 0; rest && i < t->n; i++) if (id_is(t->m[i], rest + 1) && has_chair(council_line(c, t->m[i]))) return *err = "chair", 1;
    } else if (!strcmp(what, "admit")) {
        for (int i = 0; rest && i < MAX_ASK; i++) if (t->ask[i].used && id_is(t->ask[i].card.pub, rest + 1) && !council_line(c, t->ask[i].card.pub) && c->paper[BOOK].n - 64 - NAME_AT - c->paper[BOOK].b[NAME_AT - 1] >= BOOK_MAX) return *err = "full", 1;
    } else if (!strcmp(what, "reinvite")) {
        static struct minutes m;
        for (int i = 0; i < MAX_ASK; i++) ask_clear(&t->ask[i]);
        minutes_read(&m, c->paper[BOOK].b, c->paper[BOOK].n), m.epoch++, council_seal(c, t, &m), save_state();
        return *err = 0, 1;
    }
    return 0;
}

/* ---- and the rest */
static void councils_sync(void) /* a network was left, came back, or has another list */
{
    for (int i = 0; ncouncils && i < MAX_NETS; i++) if (councils[i].used) {
        static const uint8_t none[64];
        struct council *c = &councils[i];
        struct net *t = net_by_key(c->npub);
        if (!t || t->state == N_OUT) { council_drop(c); continue; }
        if (memcmp(c->nsec, none, 64)) t->mine = 1, memcpy(t->nsec, c->nsec, 64), crypto_wipe(c->nsec, 64);
        if (!c->next) c->next = now + 1, c->tries = 0;
    }
}
static int64_t councils_tick(void)
{
    int64_t next = INT64_MAX;
    for (int i = 0; ncouncils && i < MAX_NETS; i++) if (councils[i].used) {
        struct council *c = &councils[i];
        struct net *t = net_by_key(c->npub);
        if (!t) continue;
        if (c->look && t->state == N_MEMBER) c->look = 0, council_look(c, t, 0);
        if (c->held) council_held(c, t);
        if (!c->used) continue;
        if (c->out_at && now >= c->out_at) c->out_at = 0, c->out_over = 1, c->due = 1;
        if (c->due && t->state == N_MEMBER) c->due = 0, desk_effect(c, t);
        if (!c->used) continue;
        if (c->next && now >= c->next) council_tell(c, t);
        if (c->leaving) {
            int heard = 0;
            for (int k = 0; k < MAX_PEERS; k++) heard |= sits(t, &peers[k]) && mate_of(c, &peers[k])->has[BOOK].heard && mate_of(c, &peers[k])->has[BOOK].sum == c->paper[BOOK].sum;
            if (heard || now >= c->leaving) { council_gone(c, t); continue; }
            if (c->leaving < next) next = c->leaving;
        }
        if (c->held && now + 500 < next) next = now + 500;
        if ((c->look || c->due) && t->state == N_MEMBER) next = now;
        if (c->next && c->next < next) next = c->next;
        if (c->out_at && c->out_at < next) next = c->out_at;
    }
    return next;
}
static void councils_save(FILE *f)
{
    for (int i = 0; i < MAX_NETS; i++) if (councils[i].used && councils[i].paper[BOOK].b) {
        const struct council *c = &councils[i];
        const struct net *t = net_by_key(c->npub);
        fputs("council ", f), hex(f, c->paper[BOOK].b, c->paper[BOOK].n), fputs("\n", f);
        desk_save(c, f);
        if (!t || !t->mine) continue;
        fputs("chair ", f), hex(f, c->npub, 32), hex(f, t->nsec, own_keeps(t) ? 64 : 0), hex(f, c->base, 16);
        for (int k = 0; k < c->nsure; k++) hex(f, c->sure[k], 32);
        fputs("\n", f);
    }
}
static int council_load(const char *l)
{
    static uint8_t b[COUNCIL_MAX];
    struct council *c = 0;
    if (!strncmp(l, "council ", 8)) {
        l += 8;
        int n = unhex(&l, b, sizeof b);
        if (rust_council_book(b, (size_t)n) >= 0 && !crypto_eddsa_check(b + n - 64, b + 1, b, (size_t)n - 64) && (c = council_new(b + 1)) && paper_put(c, BOOK, b, n)) council_drop(c);
        return 1;
    }
    int post = !strncmp(l, "desk ", 5);
    if (!post && strncmp(l, "chair ", 6)) return 0;
    l += 6 - post;
    if (unhex(&l, b, 32) != 32) return 1;
    for (int i = 0; i < MAX_NETS; i++) if (councils[i].used && !memcmp(councils[i].npub, b, 32)) c = &councils[i];
    if (c && post) return desk_load(c, l), 1;
    if (!c || (unhex(&l, c->nsec, 64) | 64) != 64 || unhex(&l, c->base, 16) != 16) return 1;
    while (c->nsure < CHAIRS && unhex(&l, c->sure[c->nsure], 32) == 32) c->nsure++;
    return 1;
}
static void council_json(const struct net *t, char *b, size_t cap, size_t *at)
{
    size_t n = *at;
    const struct council *c = t->state == N_MEMBER || t->state == N_PAUSED ? council_of(t) : 0;
    if (!c) return;
    ADD(",\"heirs\":%d,\"admins\":[", council_heirs(c));
    for (int i = 0, k = 0; i < t->n; i++) {
        const struct peer *p = has_chair(council_line(c, t->m[i])) ? by_pub(t->m[i]) : 0;
        if (p) ADD("%s\"%02x%02x%02x%02x\"", k++ ? "," : "", p->id[0], p->id[1], p->id[2], p->id[3]);
    }
    ADD("]"), desk_json(c, t, b, cap, &n), *at = n;
}
