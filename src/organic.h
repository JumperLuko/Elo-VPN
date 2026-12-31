/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c, after ticket.h. A network that belongs to nobody.
 *
 * In Elo a network is the list that its owner signs. Here nobody has a key of
 * the network, so nobody can take anybody out, or end it. Each member can let
 * other people in, and only takes itself out. It ends when the last one leaves.
 *
 * What there is instead of the list is a line for each person, signed by who
 * let that person in, up to who began the network; and by the person, when it
 * leaves. See rust/src/tree.rs. A line proves itself, whoever brings it, and
 * two PCs that did not see each other for a month just put theirs together. For
 * the rest of the service it is a network as the others: its members are in
 * t->m, and its key is the sum of how it began, that nobody can sign with.
 *
 * The signature is of the key that the PC has already, the one of its tunnels
 * (XEdDSA, as in Signal). One more key would have to be told by somebody, and
 * who tells it could tell a wrong one and then leave in the name of the other.
 *
 * Friends of friends are strangers. So each person says, in each of these
 * networks, whether this PC connects with everybody in it or only with who the
 * person allows. The PCs that it is connected to hear that, and do not pass its
 * address to who is not allowed. Until a friend said it, its address goes to
 * nobody. The ports that are open for all friends are closed for this network
 * when it begins, and its notices are off.
 *
 * All members need Enlace with this. Elo cannot read the invitations.
 *
 *   'f' network[8] began...                          how the network began
 *   'n' network[8] flags sum[8] wish[4] from[4] to[4], and key[4] sum[4] of each line
 *       from..to are the first bytes of the keys that this message has; wish:
 *       what I know of yours; flags: 1 = answer, 2 = I do not know how it began
 *   'N' network[8] lines...                          what is not there, or is another one
 *   'w' network[8] some, and key id[4] of each       who I connect with */
enum { TREE_LINES = 384, TREE_MINE = 32, TREE_SHOTS = 30, TREE_TELL = 146, TREE_TELLINGS = 7, BEGAN_MAX = 1 + 32 + 16 + 2 * (1 + NAME_MAX_LEN), TREE_LETS = 255 };
struct tmate { uint8_t id[4], sum[8]; int heard, some, nlet; uint32_t mine, wish; uint8_t *let; }; /* a friend: what it has, what it knows of my wish; and its own, 0 = not told */
static struct organic {
    int used, some, nlet, began_n, n, count, tries, nmates;
    uint8_t npub[32], began[BEGAN_MAX], sum[8];
    uint8_t *b;            /* the lines, by the key of the person */
    uint8_t (*let)[32];    /* who I connect with, when it is not everybody */
    struct tmate *mates;
    int64_t next, leaving;
} organics[MAX_NETS];
static int norganics; /* 0 for almost everybody: then none of this is looked at */

static struct organic *org_of(const struct net *t)
{
    for (int i = 0; norganics && i < MAX_NETS; i++) if (organics[i].used && !memcmp(organics[i].npub, t->npub, 32)) return &organics[i];
    return 0;
}
static int own_saves(const struct net *t) { return org_of(t) != 0; }
static int org_host(const struct net *t) { return (t->state == N_MEMBER || t->state == N_PAUSED) && !org_of(t)->leaving; }

/* ---- signed with the key of this PC */
static void org_sign(uint8_t sig[64], const uint8_t *m, size_t n)
{
    static const uint8_t none[32], one[32] = {1}, minus[32] = {0xec, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14, [31] = 0x10};
    uint8_t a[32], k[32], A[32], r[32], h[64], by[32];
    crypto_blake2b_ctx c;
    crypto_eddsa_trim_scalar(k, key), crypto_eddsa_scalarbase(A, k);
    uint8_t odd = (uint8_t)-(A[31] >> 7); /* the friend has half of the point, and takes the even one */
    A[31] &= 0x7f;
    for (int i = 0; i < 32; i++) by[i] = (uint8_t)((one[i] & ~odd) | (minus[i] & odd));
    crypto_eddsa_mul_add(a, by, k, none);
    crypto_blake2b_keyed_init(&c, 64, key, 32), crypto_blake2b_update(&c, (const uint8_t *)"enlace signs 2", 14), crypto_blake2b_update(&c, m, n), crypto_blake2b_final(&c, h);
    crypto_eddsa_reduce(r, h), crypto_eddsa_scalarbase(sig, r);
    crypto_blake2b_init(&c, 64), crypto_blake2b_update(&c, sig, 32), crypto_blake2b_update(&c, A, 32), crypto_blake2b_update(&c, m, n), crypto_blake2b_final(&c, h);
    crypto_eddsa_reduce(k, h), crypto_eddsa_mul_add(sig + 32, k, a, r);
    crypto_wipe(a, 32), crypto_wipe(k, 32), crypto_wipe(r, 32), crypto_wipe(h, 64), crypto_wipe(&c, sizeof c);
}
static int org_check(const uint8_t sig[64], const uint8_t who[32], const uint8_t *m, size_t n)
{
    uint8_t A[32];
    crypto_x25519_to_eddsa(A, who);
    return crypto_eddsa_check(sig, A, m, n);
}

/* ---- the lines */
static int line_no(const uint8_t *l) { return l[32] << 8 | l[33]; }
static int line_len(const uint8_t *l) { int no = line_no(l); return 132 + l[35] + 64 * (no > 2) + 96 * (no > 3 && !(no & 1)); }
static const uint8_t *org_line(const struct organic *o, const uint8_t who[32])
{
    for (const uint8_t *l = o->b, *end = l + o->n; l < end; l += line_len(l)) if (!memcmp(l, who, 32)) return l;
    return 0;
}
static void org_name(const struct organic *o, const uint8_t who[32], char nm[NAME_MAX_LEN + 1]) /* the one that it came with, when nobody told a newer one */
{
    const struct peer *p = by_pub(who);
    const uint8_t *l = org_line(o, who), *b = o->began;
    const char *now_ = !memcmp(who, pub, 32) ? my_name : p && *p->card.name ? p->card.name : spare_name(who);
    snprintf(nm, NAME_MAX_LEN + 1, "%s", now_);
    if (*nm || !l || !o->began_n) return;
    if (l[34]) memcpy(nm, l + 132, l[35]), nm[l[35]] = 0;
    else b += 50 + b[49], memcpy(nm, b + 1, *b), nm[*b] = 0;
    name_clean(nm);
}
/* What each signature is of. I: who let the person in the first time; O: the person, that left; R: who let it in again */
static size_t line_text(uint8_t t[200], int what, const struct organic *o, const uint8_t *l)
{
    int no = line_no(l), mid = 132 + l[35];
    if (what == 'O') no = (no - 1) | 1;
    if (what == 'I') no = 2;
    t[0] = (uint8_t)what, memcpy(t + 1, o->npub, 32), memcpy(t + 33, l, 32), t[65] = (uint8_t)(no >> 8), t[66] = (uint8_t)no;
    if (what == 'O') return 67;
    memcpy(t + 67, what == 'I' ? l + 36 : l + mid + 64, 32);
    if (what == 'R') return 99;
    t[99] = l[34], memcpy(t + 100, l + 132, l[35]);
    return 100 + (size_t)l[35];
}
static int64_t org_now(void) { return now + 50; } /* what comes in one go is told in one */
static void org_change(struct organic *o) { crypto_blake2b(o->sum, 8, o->b, (size_t)o->n), o->tries = 0, o->next = org_now(), dirty = 1; }
/* A line that somebody told. 1: something in it was new, and is in mine now; 0: it was not; -1: it proves nothing. sure: it comes from my own file */
static int org_add(struct organic *o, const uint8_t *l, int n, int sure)
{
    uint8_t j[BRANCH_MAX], t[200], cut[BRANCH_MAX];
    int len = rust_tree_line(l, (size_t)n);
    if (len < 0 || !o->began_n) return -1;
    if (line_no(l) > 3 && !(line_no(l) & 1) && !org_line(o, l + len - 96)) /* let in again by somebody that is not known yet, and that */
        memcpy(cut, l, (size_t)(len -= 96)), cut[32] = (uint8_t)((line_no(l) - 1) >> 8), cut[33] = (uint8_t)(line_no(l) - 1), l = cut; /* may stand on this one: for now it is where it was before, out */
    const uint8_t *had = org_line(o, l), *by;
    int hl = had ? line_len(had) : 0, jl = len;
    memcpy(j, l, (size_t)len);
    if (had && (jl = rust_tree_join(had, (size_t)hl, l, (size_t)len, j, sizeof j)) < 0) return -1;
    if (jl == hl && !memcmp(j, had, (size_t)jl)) return 0;
    int no = line_no(l), mid = 132 + l[35], other = !had || had[35] != j[35] || memcmp(had + 34, j + 34, 98 + (size_t)j[35]);
    if (other && !sure) {
        if (!l[34] ? memcmp(l, o->began + 1, 32) : !(by = org_line(o, l + 36)) || by[34] >= l[34] || org_check(l + 68, l + 36, t, line_text(t, 'I', o, l))) return -1;
    }
    if (no > 2 && (!had || no >= line_no(had)) && !sure) {
        if (org_check(l + mid, l, t, line_text(t, 'O', o, l))) return -1;
        if (!(no & 1) && (org_check(l + mid + 96, l + mid + 64, t, line_text(t, 'R', o, l)))) return -1;
    }
    if (!had && o->count >= TREE_LINES) return -1;
    int at = had ? (int)(had - o->b) : 0;
    while (!had && at < o->n && memcmp(o->b + at, l, 32) < 0) at += line_len(o->b + at);
    if (jl > hl) {
        uint8_t *to = realloc(o->b, (size_t)(o->n + jl - hl));
        if (!to) return -1;
        o->b = to;
    }
    memmove(o->b + at + jl, o->b + at + hl, (size_t)(o->n - at - hl)), memcpy(o->b + at, j, (size_t)jl);
    o->n += jl - hl, o->count += !had;
    return 1;
}

/* ---- who I connect with, and who my friends do */
static int org_named(const struct organic *o, const uint8_t who[32])
{
    for (int i = 0; i < o->nlet; i++) if (!memcmp(o->let[i], who, 32)) return 1;
    return 0;
}
static int org_lets(const struct organic *o, const uint8_t who[32]) { return !o->some || org_named(o, who); }
static int org_let(struct organic *o, const uint8_t who[32], int yes)
{
    int i = 0;
    while (i < o->nlet && memcmp(o->let[i], who, 32)) i++;
    if (!yes) return i < o->nlet && (memcpy(o->let[i], o->let[--o->nlet], 32), 1);
    if (i < o->nlet) return 0;
    void *to = o->nlet < TREE_LETS ? realloc(o->let, (size_t)(o->nlet + 1) * 32) : 0;
    return to ? o->let = to, memcpy(o->let[o->nlet++], who, 32), 1 : -1;
}
/* a member that this PC does not connect with */
static int own_apart(const struct net *t, const uint8_t who[32])
{
    const struct organic *o = org_of(t);
    return o && !org_lets(o, who);
}
static struct tmate *tmate_of(struct organic *o, const struct peer *p, int new_)
{
    for (int i = 0; i < o->nmates; i++) if (!memcmp(o->mates[i].id, p->id, 4)) return &o->mates[i];
    struct tmate *to = 0;
    for (int i = 0; new_ && !to && i < o->nmates; i++) if (!by_id(o->mates[i].id)) to = &o->mates[i], free(to->let); /* not a friend any more */
    if (new_ && !to && (to = realloc(o->mates, (size_t)(o->nmates + 1) * sizeof *to))) o->mates = to, to += o->nmates++;
    if (to) memset(to, 0, sizeof *to), memcpy(to->id, p->id, 4);
    return to;
}
static int wish_has(struct organic *o, const struct peer *p, const struct peer *x)
{
    const struct tmate *m = tmate_of(o, p, 0);
    if (!m || !m->wish) return 0;
    for (int i = 0; i < m->nlet; i++) if (!memcmp(m->let + 4 * i, x->id, 4)) return 1;
    return !m->some;
}
/* The address of x does not go to this friend: the only networks that they
 * share are of this kind, and in none of them both said that they want it. */
static int own_hush(const struct peer *to, const struct peer *x)
{
    for (int i = 0; norganics && i < MAX_NETS; i++) if (nets[i].used && nets[i].state == N_MEMBER && member(&nets[i], to->card.pub) >= 0 && member(&nets[i], x->card.pub) >= 0) {
        struct organic *o = org_of(&nets[i]);
        if (!o || (wish_has(o, to, x) && wish_has(o, x, to))) return 0;
    }
    return norganics != 0;
}
static uint32_t wish_sum(int some, const uint8_t *ids, int n)
{
    uint8_t h[4];
    crypto_blake2b_ctx c;
    crypto_blake2b_init(&c, 4), crypto_blake2b_update(&c, &(uint8_t){(uint8_t)some}, 1), crypto_blake2b_update(&c, ids, (size_t)n * 4), crypto_blake2b_final(&c, h);
    return get32(h) ? get32(h) : 1;
}
static uint32_t my_wish(const struct organic *o, uint8_t ids[4 * TREE_LETS], int *n)
{
    *n = 0;
    for (int i = 0; o->some && i < o->nlet; i++) {
        uint8_t h[32];
        crypto_blake2b(h, 32, o->let[i], 32), memcpy(ids + 4 * (*n)++, h, 4);
    }
    return wish_sum(o->some, ids, *n);
}

/* ---- what friends hear */
static int org_sits(const struct net *t, const struct peer *p)
{
    if (!p->used || !online(p) || !(kin_of(p)->knows & KIN_ORGANIC)) return 0;
    return t->state == N_JOIN ? !memcmp(t->owner, p->card.pub, 32) : t->state == N_MEMBER && p->admitted && member(t, p->card.pub) >= 0;
}
static uint32_t line_sum(const uint8_t *l)
{
    uint8_t h[4];
    crypto_blake2b(h, 4, l, (size_t)line_len(l));
    return get32(h);
}
static void org_digest(struct organic *o, const struct net *t, struct peer *p, int ask)
{
    const struct tmate *m = tmate_of(o, p, 0);
    const uint8_t *l = o->b, *end = l + o->n;
    uint32_t from = 0;
    do {
        uint8_t b[30 + 8 * TREE_TELL] = {'n'};
        int k = 0;
        memcpy(b + 1, t->id, 8), b[9] = (uint8_t)(ask | (o->began_n ? 0 : 2)), memcpy(b + 10, o->sum, 8), put32(b + 18, m ? m->wish : 0), put32(b + 22, from);
        for (; l < end && k < TREE_TELL; l += line_len(l), k++) memcpy(b + 30 + 8 * k, l, 4), put32(b + 34 + 8 * k, line_sum(l));
        from = l < end ? get32(l) : 0xffffffff, put32(b + 26, l < end ? from - 1 : from);
        kin_send(p, b, 30 + 8 * (size_t)k);
    } while (l < end);
}
static void org_wish(struct organic *o, const struct net *t, struct peer *p)
{
    uint8_t b[10 + 4 * TREE_LETS] = {'w'};
    int n;
    my_wish(o, b + 10, &n);
    memcpy(b + 1, t->id, 8), b[9] = (uint8_t)o->some, kin_send(p, b, 10 + 4 * (size_t)n);
}
/* the lines of mine from..to that a friend does not have as they are: who stands on nobody first */
static void org_lines(struct organic *o, const struct net *t, struct peer *p, const uint8_t *has, int k, uint32_t from, uint32_t to)
{
    uint8_t b[1199] = {'N'};
    size_t n = 9;
    int shots = 0, deep = 0;
    memcpy(b + 1, t->id, 8);
    for (int d = 0; d <= deep; d++) for (const uint8_t *l = o->b, *end = l + o->n; l < end; l += line_len(l)) {
        uint32_t id = get32(l);
        int at = 0;
        if (l[34] > deep) deep = l[34];
        if (l[34] != d || id < from || id > to) continue;
        while (at < k && (memcmp(has + 8 * at, l, 4) || get32(has + 8 * at + 4) != line_sum(l))) at++;
        if (at < k) continue;
        if (n + (size_t)line_len(l) > sizeof b) {
            kin_send(p, b, n), n = 9;
            if (++shots == TREE_SHOTS) return; /* the rest when it says what it has now */
        }
        memcpy(b + n, l, (size_t)line_len(l)), n += (size_t)line_len(l);
    }
    if (n > 9) kin_send(p, b, n);
}
static void org_tell(struct organic *o, const struct net *t)
{
    uint8_t ids[4 * TREE_LETS];
    int busy = 0, n;
    uint32_t wish = my_wish(o, ids, &n);
    for (int i = 0; i < MAX_PEERS; i++) if (org_sits(t, &peers[i])) {
        const struct tmate *m = tmate_of(o, &peers[i], 1);
        if (!m || (m->heard && !memcmp(m->sum, o->sum, 8) && m->mine == wish)) continue;
        if (m->mine != wish) org_wish(o, t, &peers[i]);
        org_digest(o, t, &peers[i], 1), busy = 1;
    }
    o->next = t->state == N_JOIN && busy ? now + 3000 : busy && ++o->tries < TREE_TELLINGS ? now + (400 << o->tries) : 0;
}
static void orgs_up(struct peer *p) /* a friend that knows about this connected: what it said before may be old */
{
    for (int i = 0; norganics && i < MAX_NETS; i++) if (organics[i].used) {
        struct tmate *m = tmate_of(&organics[i], p, 0);
        if (m) m->heard = 0, m->mine = 0, m->wish = 0;
        organics[i].tries = 0, organics[i].next = org_now();
    }
}

/* ---- from the lines to the members */
/* the names of who has no address yet, that Elo has in the same place */
static void org_names(const struct organic *o, const struct net *t)
{
    for (int i = 0; i < t->n; i++) {
        struct peer *p = by_pub(t->m[i]);
        if (p && !*p->card.name) org_name(o, t->m[i], p->card.name);
    }
}
static void org_follow(struct organic *o, struct net *t)
{
    const uint8_t *me_ = org_line(o, pub);
    int in = me_ && !(line_no(me_) & 1), was = t->state;
    if (o->leaving || t->state == N_OUT || (t->state == N_JOIN && !in)) return;
    t->n = 0, t->ver = 1, t->rn = 0;
    if (!in) t->state = N_OUT, say("%s: this PC left", t->name);
    else {
        memcpy(t->m[t->n++], pub, 32), memcpy(t->owner, pub, 32); /* Elo has the owner there: nobody is */
        for (const uint8_t *l = o->b, *end = l + o->n; l < end && t->n < MAX_MEMBERS; l += line_len(l)) if (!(line_no(l) & 1) && memcmp(l, pub, 32)) memcpy(t->m[t->n++], l, 32);
        if (was == N_JOIN) t->state = N_MEMBER, rnd(t->secret, 16), t->tagged = 0, say("%s: joined", t->name);
    }
    peers_sync(), save_soon();
    for (int i = 0; i < MAX_PEERS; i++) if (peers[i].used && peers[i].state == S_UP && member(t, peers[i].card.pub) >= 0) ask_soon(&peers[i]); /* where the new ones are */
}
/* a friend said who it connects with: from now on its address goes there, and theirs to it */
static void org_gossip(struct peer *p)
{
    for (int i = 0; i < MAX_PEERS; i++) if (peers[i].used && &peers[i] != p && together(p, &peers[i])) {
        send_card(p, &peers[i]);
        if (peers[i].state == S_UP) send_card(&peers[i], p);
    }
}
static int began_good(const uint8_t *b, int n, const uint8_t npub[32])
{
    uint8_t h[32];
    crypto_blake2b_keyed(h, 32, (const uint8_t *)"enlace organic 1", 16, b, (size_t)n);
    return n >= 52 && n <= BEGAN_MAX && b[0] == 'F' && b[49] && b[49] <= NAME_MAX_LEN && n > 50 + b[49] && b[50 + b[49]] <= NAME_MAX_LEN && n == 51 + b[49] + b[50 + b[49]] && !memcmp(h, npub, 32);
}
static void began_put(struct organic *o, struct net *t, const uint8_t *b, int n)
{
    uint8_t l[132] = {[33] = 2};
    memcpy(o->began, b, (size_t)n), o->began_n = n;
    memcpy(t->name, b + 50, b[49]), t->name[b[49]] = 0, name_clean(t->name);
    memcpy(l, b + 1, 32), memcpy(l + 36, b + 1, 32);
    org_add(o, l, sizeof l, 1), org_change(o);
}
static void org_in(struct peer *p, const uint8_t *b, int n)
{
    struct net *t = 0;
    if (n < 10 || !(kin_of(p)->knows & KIN_ORGANIC)) return;
    for (int i = 0; i < MAX_NETS; i++) if (nets[i].used && !memcmp(nets[i].id, b + 1, 8)) t = &nets[i];
    struct organic *o = t ? org_of(t) : 0;
    struct tmate *m = o && org_sits(t, p) ? tmate_of(o, p, 1) : 0;
    if (!m) return;
    const uint8_t *l;
    if (b[0] == 'f') {
        if (!o->began_n && began_good(b + 9, n - 9, o->npub)) began_put(o, t, b + 9, n - 9), save_soon();
    } else if (b[0] == 'n' && n >= 30 && !((n - 30) % 8)) {
        int same = !memcmp(b + 10, o->sum, 8);
        if (!m->heard || memcmp(m->sum, b + 10, 8) || m->mine != get32(b + 18)) o->tries = 0, o->next = o->next ? o->next : org_now();
        m->heard = 1, memcpy(m->sum, b + 10, 8), m->mine = get32(b + 18);
        if (b[9] & 2 && o->began_n) {
            uint8_t f[9 + BEGAN_MAX] = {'f'};
            memcpy(f + 1, t->id, 8), memcpy(f + 9, o->began, (size_t)o->began_n), kin_send(p, f, 9 + (size_t)o->began_n);
        }
        const uint8_t *me_ = o->leaving ? org_line(o, pub) : 0;
        for (int i = 30; me_ && i < n; i += 8) if (!memcmp(b + i, pub, 4) && get32(b + i + 4) == line_sum(me_)) o->leaving = now; /* it knows that I left, and tells the others */
        if (!same) org_lines(o, t, p, b + 30, (n - 30) / 8, get32(b + 22), get32(b + 26));
        if (b[9] & 1 && !get32(b + 22)) org_digest(o, t, p, 0);
    } else if (b[0] == 'N') {
        int some = 0, len;
        for (b += 9, n -= 9; n > 0 && (len = rust_tree_line(b, (size_t)n)) > 0; b += len, n -= len) some |= org_add(o, b, len, 0) > 0;
        if (some) org_change(o);
        if (some && (l = org_line(o, p->card.pub)) && line_no(l) & 1) org_digest(o, t, p, 0); /* it left: it waits to know that somebody heard */
        if (some) org_follow(o, t);
    } else if (b[0] == 'w' && b[9] < 2 && !((n - 10) % 4)) {
        int k = (n - 10) / 4;
        uint32_t w = wish_sum(b[9], b + 10, k);
        uint8_t *to = k ? malloc((size_t)k * 4) : 0;
        if (k && !to) return;
        if (k) memcpy(to, b + 10, (size_t)k * 4);
        int new_ = m->wish != w;
        free(m->let), m->let = to, m->nlet = k, m->some = b[9], m->wish = w;
        if (new_) org_gossip(p);
        org_digest(o, t, p, 0);
    }
}

/* ---- beginning, joining, letting in and leaving */
static struct organic *org_new(const uint8_t npub[32])
{
    for (int i = 0; i < MAX_NETS; i++) if (!organics[i].used) {
        memset(&organics[i], 0, sizeof *organics), memcpy(organics[i].npub, npub, 32);
        return organics[i].used = 1, norganics++, &organics[i];
    }
    return 0;
}
static void org_drop(struct organic *o)
{
    for (int i = 0; i < o->nmates; i++) free(o->mates[i].let);
    free(o->b), free(o->let), free(o->mates), crypto_wipe(o, sizeof *o), norganics--;
}
/* strangers do not get the ports that are for all friends, and are no news */
static int org_shut(struct net *t)
{
    struct grant *g = grant_new(t->id, 1);
    if (!g) return -1;
    g->shut = 1, t->mute = 1;
    return 0;
}
static const char *org_begin(const char *name)
{
    struct net *t = net_slot();
    uint8_t b[BEGAN_MAX] = {'F'};
    char nm[NAME_MAX_LEN + 1];
    if (!t) return "full";
    snprintf(nm, sizeof nm, "%.32s", name), name_clean(nm);
    if (!*nm) return "name";
    int nl = (int)strlen(nm), ml = (int)strlen(my_name);
    memcpy(b + 1, pub, 32), rnd(b + 33, 16), b[49] = (uint8_t)nl, memcpy(b + 50, nm, (size_t)nl), b[50 + nl] = (uint8_t)ml, memcpy(b + 51 + nl, my_name, (size_t)ml);
    crypto_blake2b_keyed(t->npub, 32, (const uint8_t *)"enlace organic 1", 16, b, 51 + (size_t)nl + (size_t)ml);
    net_ids(t), t->used = 1, t->state = N_MEMBER, rnd(t->secret, 16);
    struct organic *o = org_new(t->npub);
    if (!o || org_shut(t)) return o ? org_drop(o) : (void)0, t->used = 0, "full";
    began_put(o, t, b, 51 + nl + ml), org_follow(o, t), save_state();
    return 0;
}
/* 0|1 PIN|- INVITATION: 1 = only with who I allow. It is asked before, because my address cannot be taken back. */
static const char *org_join(const char *l)
{
    static char code[CODE_MAX];
    uint8_t b[BLOB_MAX];
    if ((*l != '0' && *l != '1') || l[1] != ' ') return "command";
    int some = *l == '1', pin = pin_read(l + 2);
    const char *text = l + 2;
    while (*text && strncasecmp(text, "enlace-", 7)) text++;
    if (!*text) return "text";
    snprintf(code, sizeof code, "elo-%s", text + 7);
    int n = code_read(b, code);
    if (n < 51 || b[0] < C_TREE || b[0] > C_TREE_CODE) return "text";
    if (b[0] == C_TREE_PIN && pin < 0) return "pin";
    if (b[0] != C_TREE_PIN) pin = -1;
    b[0] = b[0] == C_TREE_CODE ? C_INVITE : C_OPEN, code_write(b, n, code);
    const char *err = paste(code);
    if (err) return err;
    struct net *t = 0; /* the one that is asking since now */
    for (int i = 0; i < MAX_NETS; i++) if (nets[i].used && nets[i].state == N_JOIN && nets[i].since == now) t = &nets[i];
    if (!t) return "unknown";
    struct organic *o = org_of(t);
    if (o) org_drop(o);
    if (!(o = org_new(t->npub)) || org_shut(t)) return net_leave(t), "full";
    o->some = some, org_let(o, t->owner, 1), o->next = org_now();
    if (pin >= 0) pin_use(t, pin);
    save_state();
    return 0;
}
static int org_clash(const struct net *t, const uint8_t who[32]) /* as in admit() */
{
    uint8_t id[4], mid[4], mac[6];
    uint32_t ip, mip, under;
    derive(who, id, &ip, &under, mac);
    for (int i = 0; i < t->n; i++) if (derive(t->m[i], mid, &mip, &under, mac), mip == ip || !memcmp(mid, id, 4)) return 1;
    return 0;
}
static const char *org_admit(struct organic *o, struct net *t, const char *id)
{
    uint8_t l[BRANCH_MAX], x[200];
    const uint8_t *me_ = org_line(o, pub), *had;
    int mine = 0;
    for (int i = 0; i < MAX_ASK; i++) if (t->ask[i].used && id_is(t->ask[i].card.pub, id)) {
        struct ask k = t->ask[i];
        const uint8_t *who = k.card.pub;
        if (member(t, who) < 0) {
            if (t->n >= MAX_MEMBERS || !me_ || me_[34] == 255) return "full";
            if (org_clash(t, who)) return "clash";
            for (const uint8_t *q = o->b; q < o->b + o->n; q += line_len(q)) mine += !(line_no(q) & 1) && !memcmp(line_no(q) > 2 ? q + 132 + q[35] + 64 : q + 36, pub, 32) && q[34];
            if (mine >= TREE_MINE) return "yours";
            memset(l, 0, sizeof l);
            if ((had = org_line(o, who))) { /* it was here before */
                int no = line_no(had) + 1, mid = 132 + had[35];
                if (no > 65534) return "full";
                memcpy(l, had, (size_t)line_len(had)), l[32] = (uint8_t)(no >> 8), l[33] = (uint8_t)no;
                memcpy(l + mid + 64, pub, 32), org_sign(l + mid + 96, x, line_text(x, 'R', o, l));
            } else {
                int nl = (int)strlen(k.card.name);
                memcpy(l, who, 32), l[33] = 2, l[34] = (uint8_t)(me_[34] + 1), l[35] = (uint8_t)nl, memcpy(l + 36, pub, 32), memcpy(l + 132, k.card.name, (size_t)nl);
                org_sign(l + 68, x, line_text(x, 'I', o, l));
            }
            if (org_add(o, l, line_len(l), 0) < 1) return "full";
            org_let(o, who, 1), org_change(o), org_follow(o, t);
        }
        return admit(t, &k.card, k.from.port ? &k.from : 0); /* it is in, so nothing is signed: only the rest */
    }
    return "unknown";
}
static const char *org_leave(struct organic *o, struct net *t, int anyway)
{
    uint8_t l[BRANCH_MAX], x[200];
    const uint8_t *me_ = org_line(o, pub);
    int some = 0;
    if (o->leaving) return 0;
    if (!me_ || line_no(me_) & 1 || t->n < 2 || (t->state != N_MEMBER && t->state != N_PAUSED)) return net_leave(t), NULL;
    for (int i = 0; i < MAX_PEERS; i++) some |= org_sits(t, &peers[i]);
    if (!some) return anyway ? net_leave(t), NULL : "alone";
    int no = line_no(me_) + 1;
    memset(l, 0, sizeof l), memcpy(l, me_, 132 + (size_t)me_[35]), l[32] = (uint8_t)(no >> 8), l[33] = (uint8_t)no;
    org_sign(l + 132 + l[35], x, line_text(x, 'O', o, l));
    if (org_add(o, l, line_len(l), 0) < 1) return "full";
    o->leaving = now + 4000, org_change(o);
    return 0;
}
static void org_wishes(struct organic *o) { o->tries = 0, o->next = org_now(), peers_sync(), domains_again(), save_state(); }
/* organic new NAME | join 0|1 PIN|- INVITATION | who NET 0|1 | let NET ID 0|1 */
static const char *org_order(char *l)
{
    char net_[9], id[9], end;
    int yes;
    if (!strncmp(l, "new ", 4)) return org_begin(l + 4);
    if (!strncmp(l, "join ", 5)) return org_join(l + 5);
    if (sscanf(l, "who %8s %d%c", net_, &yes, &end) == 2 && (yes | 1) == 1) {
        struct net *t = net_by_id(net_);
        struct organic *o = t ? org_of(t) : 0;
        if (!o) return "unknown";
        if (o->some != yes) o->some = yes, org_wishes(o);
        return 0;
    }
    if (sscanf(l, "let %8s %8s %d%c", net_, id, &yes, &end) == 3 && (yes | 1) == 1) {
        struct net *t = net_by_id(net_);
        struct organic *o = t ? org_of(t) : 0;
        for (int i = 1; o && i < t->n; i++) if (id_is(t->m[i], id)) {
            uint8_t who[32];
            memcpy(who, t->m[i], 32);
            if (org_let(o, who, yes) < 0) return "full";
            struct peer *p = by_pub(who);
            org_wishes(o);
            if (!p && (p = by_pub(who)) && is_on) search(p, 120000);
            return 0;
        }
        return "unknown";
    }
    return "command";
}
/* the orders of Elo that are different here; 0 = it goes on as in Elo */
static int org_other(const char *what, const char *arg, char *out, const char **err)
{
    struct net *t = norganics ? net_by_id(arg) : 0;
    struct organic *o = t ? org_of(t) : 0;
    const char *rest = strchr(arg, ' ');
    rest = rest ? rest + 1 : "";
    if (!o) return 0;
    if (!strcmp(what, "pause")) { /* on again: what the others know may be another now */
        for (int i = 0; i < o->nmates; i++) o->mates[i].heard = 0, o->mates[i].mine = 0;
        return o->tries = 0, o->next = now + 1000, 0;
    }
    if (!strcmp(what, "leave")) *err = org_leave(o, t, !strcmp(rest, "now"));
    else if (!strcmp(what, "admit")) *err = t->state == N_PAUSED ? "paused" : org_admit(o, t, rest);
    else if (!strcmp(what, "kick") || !strcmp(what, "rename") || !strcmp(what, "confirm") || !strcmp(what, "admin") || !strcmp(what, "manager")) *err = "organic";
    else if (!strcmp(what, "invite")) {
        uint8_t b[BLOB_MAX];
        if (t->state != N_MEMBER) return *err = "paused", 1;
        if ((*err = invite_code(t, rest, out))) return *out = 0, 1;
        int n = code_read(b, out); /* the same, with a beginning that Elo does not take */
        b[0] = C_TREE_CODE, code_write(b, n, out), memmove(out + 7, out + 4, strlen(out) - 3), memcpy(out, "enlace-", 7);
    } else return 0;
    return 1;
}

/* ---- and the rest */
static void orgs_sync(void) /* a network was left, or somebody is new */
{
    for (int i = 0; norganics && i < MAX_NETS; i++) if (organics[i].used) {
        const struct net *t = net_by_key(organics[i].npub);
        if (t) org_names(&organics[i], t);
        else org_drop(&organics[i]);
    }
}
static int64_t orgs_tick(void)
{
    int64_t next = INT64_MAX;
    for (int i = 0; norganics && i < MAX_NETS; i++) if (organics[i].used) {
        struct organic *o = &organics[i];
        struct net *t = net_by_key(o->npub);
        if (!t) { org_drop(o); continue; }
        if (o->next && now >= o->next) org_tell(o, t);
        if (o->leaving && now >= o->leaving) { net_leave(t); continue; }
        if (o->leaving && o->leaving < next) next = o->leaving;
        if (o->next && o->next < next) next = o->next;
    }
    return next;
}
static void orgs_save(FILE *f)
{
    for (int i = 0; i < MAX_NETS; i++) if (organics[i].used) {
        const struct organic *o = &organics[i];
        const struct net *t = net_by_key(o->npub);
        if (!t) continue;
        fprintf(f, "organic %d %d %d ", t->state, t->mute, o->some);
        hex(f, t->npub, 32), hex(f, t->secret, 16), hex(f, t->owner, 32), hex(f, t->tag, t->state == N_JOIN && t->tagged ? 32 : 0), hex(f, o->began, o->began_n), fprintf(f, "%s\n", t->name);
        for (const uint8_t *l = o->b, *end = l + o->n; l < end; l += line_len(l)) fputs("branch ", f), hex(f, l, line_len(l)), fputs("\n", f);
        for (int k = 0; k < o->nlet; k++) fputs("branch_let ", f), hex(f, o->let[k], 32), fputs("\n", f);
    }
}
static struct organic *org_read; /* the one that these lines are of */
static int org_load(const char *l)
{
    if (!strncmp(l, "branch ", 7) || !strncmp(l, "branch_let ", 11)) {
        uint8_t b[BRANCH_MAX];
        const char *h = strchr(l, ' ') + 1;
        int n = unhex(&h, b, sizeof b);
        struct net *t = org_read ? net_by_key(org_read->npub) : 0;
        if (!t) return 1;
        if (l[6] == '_') { if (n == 32) org_let(org_read, b, 1); return 1; }
        if (org_add(org_read, b, n, 1) < 1) return 1;
        org_change(org_read), t->n = 0;
        memcpy(t->m[t->n++], pub, 32);
        for (const uint8_t *q = org_read->b, *end = q + org_read->n; q < end && t->n < MAX_MEMBERS && (t->state == N_MEMBER || t->state == N_PAUSED); q += line_len(q)) if (!(line_no(q) & 1) && memcmp(q, pub, 32)) memcpy(t->m[t->n++], q, 32);
        return 1;
    }
    if (strncmp(l, "organic ", 8)) return 0;
    uint8_t npub[32], secret[16], owner[32], tag[32], began[BEGAN_MAX];
    int state, mute, some, at = 0;
    org_read = 0;
    if (sscanf(l + 8, "%d %d %d %n", &state, &mute, &some, &at) != 3 || !at || state < N_JOIN || state > N_PAUSED) return 1;
    l += 8 + at;
    if (unhex(&l, npub, 32) != 32 || unhex(&l, secret, 16) != 16 || unhex(&l, owner, 32) != 32) return 1;
    int tagged = unhex(&l, tag, 32) == 32, n = unhex(&l, began, sizeof began);
    struct net *t = net_by_key(npub) ? 0 : net_slot();
    struct organic *o = t ? org_new(npub) : 0;
    if (!o) return 1;
    while (*l == ' ') l++;
    snprintf(t->name, sizeof t->name, "%.32s", l), name_clean(t->name);
    memcpy(t->npub, npub, 32), memcpy(t->secret, secret, 16), memcpy(t->owner, owner, 32), net_ids(t);
    t->used = 1, t->state = state, t->mute = mute != 0, t->since = now, t->faces = 8 * PHOTO_PARTS, t->ver = 1, o->some = some != 0;
    if (tagged) t->tagged = 1, memcpy(t->tag, tag, 32);
    if (n > 0 && began_good(began, n, npub)) memcpy(o->began, began, (size_t)n), o->began_n = n;
    org_read = o, o->next = org_now();
    return 1;
}
static size_t org_room(const struct net *t) { const struct organic *o = org_of(t); return o ? 60 + (size_t)t->n * (80 + 4 * NAME_MAX_LEN) : 0; }
static void org_json(const struct net *t, char *b, size_t cap, size_t *at)
{
    const struct organic *o = org_of(t);
    size_t n = *at;
    if (!o) return;
    ADD(",\"organic\":{\"some\":%s,\"people\":[", o->some ? "true" : "false");
    for (int i = 1, f = 1; i < t->n && t->state == N_MEMBER; i++) {
        const uint8_t *l = org_line(o, t->m[i]);
        char nm[NAME_MAX_LEN + 1], by[NAME_MAX_LEN + 1] = "";
        uint8_t h[32];
        if (!l) continue;
        crypto_blake2b(h, 32, t->m[i], 32), org_name(o, t->m[i], nm);
        if (l[34] || line_no(l) > 2) org_name(o, line_no(l) > 2 ? l + 132 + l[35] + 64 : l + 36, by);
        ADD("%s{\"id\":\"%02x%02x%02x%02x\",\"name\":\"", f ? "" : ",", h[0], h[1], h[2], h[3]), f = 0;
        jstr(b, cap, &n, nm), ADD("\",\"by\":\""), jstr(b, cap, &n, by);
        const struct peer *p = by_pub(t->m[i]); /* let: allowed by name; far: not connected, by my choice; dark: nobody gave me its address, for some time */
        ADD("\"%s%s}", org_named(o, t->m[i]) ? ",\"let\":true" : "", !org_lets(o, t->m[i]) ? ",\"far\":true" : p && !p->card.n && !online(p) && now - p->begun > 8000 ? ",\"dark\":true" : "");
    }
    ADD("]}"), *at = n;
}
