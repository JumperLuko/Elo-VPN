/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Networks that belong to nobody: seven PCs in one process, that connect and
 * disconnect at random while each lets others in, leaves, and changes who it
 * connects with. Whatever happened, who can reach each other has to agree in
 * the end; and an address never goes to who its person did not allow. After
 * that a member that sends anything it wants. Built with the sanitizers. */
#include <unistd.h>
#include <sys/socket.h>
#include <sys/random.h>
#include <time.h>
static int sim_clock(clockid_t c, struct timespec *t);
static ssize_t sim_random(void *b, size_t n, unsigned f);
static long sim_send(int fd, const void *b, unsigned long n, int f, const struct sockaddr *a, unsigned al);
#define main elod_main
#define fork() 1
#define usleep(x) 0
#define sendto sim_send
#define clock_gettime sim_clock
#define getrandom sim_random
#include "../src/elod.c"
#undef main
#undef fork
#undef sendto
#define PCS 7
#define KEEP 10
#define DIE(...) (printf("FAIL organic: round %d, step %d: ", round_, step), printf(__VA_ARGS__), puts(""), exit(1))
#define CHECK(x, ...) ((x) ? (void)0 : DIE(__VA_ARGS__))
static struct pc { uint8_t key[32], pub[32], id[4]; struct card card; struct net net; struct organic o; struct peer peers[KEEP]; struct kin kins[KEEP]; struct card *spare; int no, nspare; } pcs[PCS];
static struct mail { int from, to, n; uint8_t b[1300]; } *box;
static int nbox, at = -1, round_, step, link_[PCS][PCS], lose, may_reach[PCS][PCS], cards, sent;

static int sim_clock(clockid_t c, struct timespec *t)
{
    int64_t ms = now + (c == CLOCK_REALTIME ? 1700000000000 : 0);
    return t->tv_sec = ms / 1000, t->tv_nsec = ms % 1000 * 1000000, 0;
}
static ssize_t sim_random(void *b, size_t n, unsigned f)
{
    for (size_t i = 0; i < n; i++) ((uint8_t *)b)[i] = (uint8_t)(rand() >> 7);
    return (void)f, (ssize_t)n;
}
static void go(int i) /* this process is PC i now */
{
    if (at == i) return;
    if (at >= 0) {
        struct pc *o = &pcs[at];
        o->net = nets[0], o->o = organics[0], o->no = norganics, o->spare = spare, o->nspare = nspare;
        memcpy(o->peers, peers, sizeof o->peers), memcpy(o->kins, kins, sizeof o->kins);
    }
    struct pc *w = &pcs[at = i];
    nets[0] = w->net, organics[0] = w->o, norganics = w->no, spare = w->spare, nspare = w->nspare;
    memcpy(peers, w->peers, sizeof w->peers), memcpy(kins, w->kins, sizeof w->kins);
    memcpy(key, w->key, 32), memcpy(pub, w->pub, 32), memcpy(my_id, w->id, 4), me = w->card, strcpy(my_name, me.name);
    save_at = 0;
}
static int who_has(const uint8_t k[32]) { for (int i = 0; i < PCS; i++) if (!memcmp(pcs[i].pub, k, 32)) return i; return -1; }
static long sim_send(int fd, const void *b, unsigned long n, int f, const struct sockaddr *a, unsigned al)
{
    (void)fd, (void)f, (void)al;
    uint32_t u = ntohl(((const struct sockaddr_in *)a)->sin_addr.s_addr);
    for (int i = 0; i < KEEP; i++) if (peers[i].used && peers[i].under == u) {
        int to = who_has(peers[i].card.pub);
        struct card c;
        if (*(const char *)b == 'M' && !card_proved(&c, (const uint8_t *)b + 1, (int)n - 1)) { /* the address of somebody else */
            int of = who_has(c.pub);
            cards++;
            if (!may_reach[of][to]) DIE("PC %d gave the address of %d to %d", at, of, to);
        }
        if (n > sizeof box->b || nbox == 6000) DIE("too much mail");
        if (to < 0 || !link_[at][to] || (lose && !(rand() % lose))) return (long)n;
        box[nbox] = (struct mail){.from = at, .to = to, .n = (int)n}, memcpy(box[nbox++].b, b, n), sent++;
    }
    return (long)n;
}
static void note_wish(void) /* whoever it wanted once may have its address */
{
    if (nets[0].used && organics[0].used) for (int i = 0; i < PCS; i++) if (org_lets(&organics[0], pcs[i].pub)) may_reach[at][i] = 1;
}
static struct peer *peer_at(int i, int k) { for (int m = 0; m < KEEP; m++) if (pcs[i].peers[m].used && !memcmp(pcs[i].peers[m].card.pub, pcs[k].pub, 32)) return &pcs[i].peers[m]; return 0; }
static void meet_all(void) /* connected: each has the other as a friend, one of them an address, and there is a way */
{
    for (int i = 0; i < PCS; i++) {
        go(i), note_wish();
        for (int k = 0; k < KEEP; k++) if (peers[k].used) {
            int to = who_has(peers[k].card.pub);
            const struct peer *it = peer_at(to, i);
            int up = it && link_[i][to] && (peers[k].card.n || it->card.n);
            if (up && peers[k].state != S_UP) peers[k].state = S_UP, peers[k].up_at = now, peers[k].bye = 0, kin_up(&peers[k]), sync_with(&peers[k]);
            else if (!up) peers[k].state = S_SEARCH;
        }
    }
    go(0);
}
static void post(void)
{
    static struct mail m;
    while (nbox) {
        m = box[0], nbox--, memmove(box, box + 1, (size_t)nbox * sizeof *box);
        go(m.to);
        struct peer *p = by_pub(pcs[m.from].pub);
        if (nets[0].used && p && p->state == S_UP) ctl_in(p->under, m.b, m.n);
    }
}
static void run(int ms)
{
    for (int64_t end = now + ms; now < end; now += 100) {
        post(), meet_all();
        for (int i = 0; i < PCS; i++) {
            go(i);
            if (!nets[0].used) continue;
            own_tick();
            for (int k = 0; k < KEEP; k++) if (peers[k].used && peers[k].state == S_UP && peers[k].ask_at && now >= peers[k].ask_at) about(&peers[k], ASK), peers[k].ask_gap *= 2, peers[k].ask_at = peers[k].ask_gap < 60000 ? now + peers[k].ask_gap : 0;
        }
        post();
    }
}
static int in_list(int i) { return member(&nets[0], pcs[i].pub) >= 0; }
static int is_in_(void) { return nets[0].used && nets[0].state == N_MEMBER && !organics[0].leaving; }
static const char *order(const char *what, const char *rest)
{
    char l[200], net[9];
    const char *err = 0;
    snprintf(net, 9, "%02x%02x%02x%02x", nets[0].id[0], nets[0].id[1], nets[0].id[2], nets[0].id[3]);
    if (!strcmp(what, "who") || !strcmp(what, "let")) snprintf(l, sizeof l, "%s %s %s", what, net, rest), what = "organic";
    else snprintf(l, sizeof l, "%s%s%s", net, *rest ? " " : "", rest);
    if (!own_order(what, l, &err)) return "elo";
    note_wish();
    return err;
}
static char *id_of(int i, const char *more)
{
    static char o[20];
    snprintf(o, sizeof o, "%02x%02x%02x%02x%s", pcs[i].id[0], pcs[i].id[1], pcs[i].id[2], pcs[i].id[3], more);
    return o;
}
static const char *let_in(int i, int some) /* the PC that is here accepts PC i */
{
    int me_ = at;
    uint8_t npub[32];
    memcpy(npub, nets[0].npub, 32);
    for (int k = 0; k < MAX_ASK; k++) if (!nets[0].ask[k].used) { nets[0].ask[k] = (struct ask){.used = 1, .card = pcs[i].card}; break; }
    may_reach[i][at] = 1;
    const char *err = order("admit", id_of(i, ""));
    for (int k = 0; k < MAX_ASK; k++) ask_clear(&nets[0].ask[k]);
    if (err) return err;
    go(i); /* it has the invitation, with the address */
    if (!is_in_()) {
        if (nets[0].used) net_leave(&nets[0]);
        nets[0] = (struct net){.used = 1, .state = N_JOIN}, memcpy(nets[0].npub, npub, 32), memcpy(nets[0].owner, pcs[me_].pub, 32), net_ids(&nets[0]);
        struct organic *o = org_new(npub);
        o->some = some, org_let(o, pcs[me_].pub, 1), org_shut(&nets[0]), o->next = now, peers_sync(), by_pub(pcs[me_].pub)->card = pcs[me_].card, note_wish();
        may_reach[me_][i] = 1;
    }
    return go(me_), NULL;
}
static void begin(int n)
{
    memset(link_, 0, sizeof link_), nbox = 0, lose = 0;
    for (int i = 0; i < PCS; i++) {
        go(i);
        if (nets[0].used) net_leave(&nets[0]);
        CHECK(!norganics && !organics[0].used, "lines without a network");
        for (int k = 0; k < KEEP; k++) if (peers[k].used) DIE("a friend without a network");
        memset(kins, 0, sizeof *kins * KEEP), nets[0] = (struct net){0}, nspare = 0;
        struct pc *w = &pcs[i];
        uint32_t ip, under;
        rnd(w->key, 32), crypto_x25519_public_key(w->pub, w->key), derive(w->pub, w->id, &ip, &under, my_mac);
        w->card = (struct card){.stamp = 1, .n = 1, .port = 1000}, w->card.c[0].kind = K_V4, w->card.c[0].e.port = 1000, w->card.c[0].e.a[0] = 9, w->card.c[0].e.a[3] = (uint8_t)(i + 1);
        memcpy(w->card.pub, w->pub, 32), snprintf(w->card.name, sizeof w->card.name, "p%d", i), card_sign(&w->card, w->key);
        at = -1, w->net = nets[0], w->o = organics[0], w->no = 0, w->spare = spare, w->nspare = 0;
        memcpy(w->peers, peers, sizeof w->peers), memcpy(w->kins, kins, sizeof w->kins);
    }
    nbox = 0, memset(may_reach, 0, sizeof may_reach);
    for (int i = 0; i < PCS; i++) for (int k = 0; k < PCS; k++) link_[i][k] = 1;
    go(0), CHECK(!org_begin("Praia"), "it does not begin");
    for (int i = 1; i < n; i++) go(0), CHECK(!let_in(i, 0), "not in"), run(400);
    run(1500);
}
static void show(void)
{
    for (int i = 0; i < PCS; i++) {
        go(i), printf("  %d state %d lines %d %02x%02x some %d list ", i, nets[0].used ? nets[0].state : -1, organics[0].count, organics[0].sum[0], organics[0].sum[1], organics[0].some);
        for (int k = 0; k < PCS; k++) printf("%s", in_list(k) ? (char[]){(char)('0' + k), 0} : "-");
        printf(" lets "); for (int k = 0; k < PCS; k++) printf("%d", organics[0].used && org_lets(&organics[0], pcs[k].pub));
        printf(" up "); for (int k = 0; k < PCS; k++) { struct peer *p = by_pub(pcs[k].pub); printf("%s", !p ? "-" : p->state == S_UP ? "u" : p->card.n ? "a" : "."); }
        printf(" links "); for (int k = 0; k < PCS; k++) printf("%d", link_[i][k]);
        puts("");
    }
}
static int halves;
static void agree(const char *when)
{
    unsigned seen = 0;
    if (getenv("TELL") && atoi(getenv("TELL")) == round_) printf("%s:\n", when), show();
    for (int first = 0; first < PCS; first++) {
        go(first);
        if (seen >> first & 1 || !is_in_()) continue;
        unsigned group = 1u << first; /* who can reach each other over friends */
        for (int r = 0; r < PCS; r++) for (int i = 0; i < PCS; i++) if (group >> i & 1) { go(i); for (int k = 0; k < PCS; k++) { const struct peer *p = by_pub(pcs[k].pub); if (p && p->state == S_UP) group |= 1u << k; } }
        if (seen) halves++;
        seen |= group;
        go(first);
        uint8_t sum[8];
        memcpy(sum, organics[0].sum, 8);
        for (int i = 0; i < PCS; i++) if (group >> i & 1) {
            go(i);
            if (!is_in_()) DIE("%s: %d is not in, state %d", when, i, nets[0].used ? nets[0].state : -1);
            if (memcmp(sum, organics[0].sum, 8)) show(), DIE("%s: %d and %d have other lines", when, first, i);
            for (int k = 0; k < nets[0].n; k++) for (int m = 0; m < k; m++) if (!memcmp(nets[0].m[k], nets[0].m[m], 32)) DIE("%s: somebody twice", when);
            if (!in_list(i)) DIE("%s: %d is not in its own list", when, i);
            for (int k = 0; k < PCS; k++) if (k != i && group >> k & 1) { /* both want it, and somebody could tell them: connected */
                go(k);
                int he = org_lets(&organics[0], pcs[i].pub), direct = 0;
                go(i);
                int both = he && org_lets(&organics[0], pcs[k].pub), up = by_pub(pcs[k].pub) && by_pub(pcs[k].pub)->state == S_UP;
                for (int f = 0; f < PCS; f++) if (f != i && f != k) direct |= peer_at(f, i) && peer_at(f, i)->state == S_UP && peer_at(f, k) && peer_at(f, k)->state == S_UP;
                if (up && !both) DIE("%s: %d and %d are connected and one does not want it", when, i, k);
                if (!up && both && direct) show(), DIE("%s: %d and %d did not find each other", when, i, k);
            }
        }
    }
    go(0);
}
static void all_meet(void) { for (int i = 0; i < PCS; i++) for (int k = 0; k < PCS; k++) link_[i][k] = 1; lose = 0, run(60000); }
static void alone_(int i) { for (int k = 0; k < PCS; k++) link_[i][k] = link_[k][i] = 0; }
static void with_(int a, int b) { link_[a][b] = link_[b][a] = 1; }

/* a line as another PC would sign it: by = who signs the entry, -1 = nonsense */
static int make(uint8_t l[BRANCH_MAX], int who, int no, int depth, int says, int by, int by_out, int says2, int by2)
{
    uint8_t x[200];
    int was = at, mid;
    struct organic *o = &organics[0], o2 = *o;
    memset(l, 0, BRANCH_MAX), memcpy(l, pcs[who].pub, 32), l[32] = (uint8_t)(no >> 8), l[33] = (uint8_t)no, l[34] = (uint8_t)depth;
    l[35] = depth ? 2 : 0, memcpy(l + 36, pcs[says].pub, 32), memcpy(l + 132, pcs[who].card.name, l[35]), mid = 132 + l[35];
    if (depth) memcpy(key, pcs[by].key, 32), org_sign(l + 68, x, line_text(x, 'I', &o2, l));
    if (no > 2) memcpy(key, pcs[by_out].key, 32), org_sign(l + mid, x, line_text(x, 'O', &o2, l));
    if (no > 3 && !(no & 1)) memcpy(l + mid + 64, pcs[says2].pub, 32), memcpy(key, pcs[by2].key, 32), org_sign(l + mid + 96, x, line_text(x, 'R', &o2, l));
    memcpy(key, pcs[was].key, 32);
    return line_len(l);
}

static void keep(uint8_t to[BRANCH_MAX], int i) { const uint8_t *l = org_line(&organics[0], pcs[i].pub); memset(to, 0, BRANCH_MAX), memcpy(to, l, (size_t)line_len(l)); }
int main(void)
{
    static uint8_t m[1300], l[BRANCH_MAX], old[BRANCH_MAX], x[200];
    int did[6] = {0};
    box = malloc(6000 * sizeof *box), srand(getenv("SEED") ? (unsigned)atoi(getenv("SEED")) : 5), signal(SIGPIPE, SIG_IGN);
    for (int i = 0; i < MAX_CLIENTS; i++) clients[i].fd = -1;
    now = 100000, is_on = 0, ctl = 5, have_card = 1, snprintf(state_path, sizeof state_path, "/dev/null/x"), strcpy(my_name, "me");
    if (!getenv("LOUD") && !freopen("/dev/null", "w", stderr)) return 1;

    /* the signature: with the key of the PC, and of nothing else */
    for (int i = 0; i < 300; i++) {
        uint8_t sig[64], other[32];
        size_t n = (size_t)rand() % sizeof x;
        rnd(key, 32), key[0] &= 248, key[31] = (key[31] & 127) | 64, crypto_x25519_public_key(pub, key), rnd(x, sizeof x), org_sign(sig, x, n);
        CHECK(!org_check(sig, pub, x, n), "a good signature is refused");
        rnd(other, 32), CHECK(org_check(sig, other, x, n), "of somebody else");
        sig[rand() % 64] ^= (uint8_t)(1 << rand() % 8), CHECK(org_check(sig, pub, x, n), "a changed one");
        if (n) org_sign(sig, x, n), x[rand() % (int)n] ^= 1, CHECK(org_check(sig, pub, x, n), "of something else");
    }

    /* 1: everybody finds everybody, and each lets others in */
    begin(4), agree("four"), go(3), CHECK(nets[0].n == 4 && !nets[0].mine && own_host(&nets[0]) && nets[0].mute && !strcmp(nets[0].name, "Praia"), "3 has %d", nets[0].n);
    CHECK(!strcmp(order("kick", id_of(1, "")), "organic") && !strcmp(order("rename", "Rua"), "organic"), "somebody is the owner");
    go(3), CHECK(!let_in(4, 0), "3 cannot"), run(8000), agree("five"), go(1), CHECK(in_list(4) && by_pub(pcs[4].pub)->state == S_UP, "1 and 4 did not meet");

    /* 2: only who it allows. Its address does not go to the others, who still see it */
    go(4), CHECK(!let_in(5, 1), "4 cannot"), run(20000), agree("one that is careful"), go(1), CHECK(in_list(5) && by_pub(pcs[5].pub)->state != S_UP && !by_pub(pcs[5].pub)->card.n, "1 has the address of 5");
    go(5), CHECK(in_list(1) && !by_pub(pcs[1].pub) && by_pub(pcs[4].pub)->state == S_UP, "5 connects with 1");
    CHECK(!may_reach[5][1], "it was allowed"), CHECK(!order("let", id_of(1, " 1")), "allow"), run(20000), agree("allowed one"), CHECK(may_reach[5][1] && !may_reach[5][2], "the wrong one");
    go(5), CHECK(by_pub(pcs[1].pub) && by_pub(pcs[1].pub)->state == S_UP, "5 and 1 did not meet"), CHECK(!order("let", id_of(1, " 0")), "not any more"), run(3000), agree("not allowed"), go(1), CHECK(by_pub(pcs[5].pub)->state != S_UP, "still connected");
    go(5), CHECK(!order("who", "0"), "all"), run(20000), agree("everybody again"), go(2), CHECK(by_pub(pcs[5].pub)->state == S_UP, "2 and 5 did not meet");

    /* 3: two groups that do not see each other go on, and join */
    begin(4), alone_(0), alone_(1), alone_(2), alone_(3), with_(0, 1), with_(2, 3), with_(1, 4), with_(3, 5), with_(0, 4), run(500);
    go(1), CHECK(!let_in(4, 0), "4"), go(3), CHECK(!let_in(5, 0), "5"), run(6000), go(2), CHECK(!order("leave", ""), "2 leaves"), run(6000), CHECK(!nets[0].used, "2 did not leave");
    all_meet(), agree("two groups"), go(0), CHECK(in_list(4) && in_list(5) && !in_list(2) && nets[0].n == 5, "0 has %d", nets[0].n);
    /* who began it leaves, and it goes on; and who left comes back by another one */
    go(0), CHECK(!order("leave", ""), "0 leaves"), run(6000), agree("without who began it"), go(5), CHECK(!in_list(0) && !let_in(0, 0), "5 lets in 0"), run(9000), agree("back"), go(0), CHECK(is_in_() && nets[0].n == 5, "0 is not back");
    /* 1 comes back by 2, that 1 had let in: who is new hears both */
    begin(2), go(1), let_in(2, 0), run(6000), go(1), CHECK(!order("leave", ""), "1 leaves"), run(6000), go(2), CHECK(!let_in(1, 0), "2 lets in 1"), run(9000), go(0), CHECK(!let_in(3, 0), "3"), run(9000), agree("each stands on the other"), go(3), CHECK(is_in_() && nets[0].n == 4, "3 has %d", nets[0].n);
    begin(4), go(5), go(0), let_in(4, 0), run(3000), go(3), CHECK(!let_in(5, 0), "5"), run(9000), go(0), order("leave", ""), run(6000), go(5), CHECK(!let_in(0, 0), "5 lets in 0"), run(9000), agree("back, by one that is far");
    /* leaving with nobody to hear it is said */
    alone_(4), run(300), go(4), CHECK(!strcmp(order("leave", ""), "alone") && nets[0].used, "it left without a word"), CHECK(!order("leave", "now") && !nets[0].used, "by force");
    /* the last one ends it */
    begin(2), go(0), CHECK(!order("leave", ""), "0"), run(5000), go(1), CHECK(nets[0].n == 1, "1 is not alone"), CHECK(!order("leave", ""), "1"), CHECK(!nets[0].used && !norganics, "it goes on with nobody");
    /* off for some time, and on again */
    begin(4), go(3), order("pause", ""), nets[0].state = N_PAUSED, peers_sync(), run(500), go(1), let_in(5, 0), go(2), order("leave", ""), run(9000), go(3), CHECK(in_list(2) && !in_list(5), "off, and it hears");
    order("pause", ""), nets[0].state = N_MEMBER, peers_sync(), run(20000), agree("on again"), go(3), CHECK(!in_list(2) && in_list(5), "it did not hear");

    /* 4: written and read again */
    go(1);
    FILE *f = tmpfile();
    uint8_t sum[8], npub[32];
    char *line = 0;
    size_t cap = 0;
    int n = nets[0].n;
    CHECK(!order("who", "1") && !order("let", id_of(5, " 0")), "orders");
    memcpy(sum, organics[0].sum, 8), memcpy(npub, nets[0].npub, 32), orgs_save(f), rewind(f), net_leave(&nets[0]), CHECK(!norganics, "still there");
    while (getline(&line, &cap, f) > 0) line[strcspn(line, "\n")] = 0, CHECK(org_load(line), "not read: %s", line);
    fclose(f), CHECK(nets[0].used && nets[0].state == N_MEMBER && !memcmp(nets[0].npub, npub, 32) && nets[0].n == n && nets[0].mute && !strcmp(nets[0].name, "Praia") && !memcmp(sum, organics[0].sum, 8) && organics[0].some && !org_lets(&organics[0], pcs[5].pub) && org_lets(&organics[0], pcs[0].pub), "not the same");
    for (int i = 0; i < 3000; i++) { char bad[900]; f = tmpfile(), orgs_save(f), rewind(f); int skip = rand() % 6; while (skip-- >= 0 && getline(&line, &cap, f) > 0) {} fclose(f); snprintf(bad, sizeof bad, "%s", line); int k = rand() % (int)(strlen(bad) - 1); bad[k] = (char)(33 + rand() % 90); if (!(rand() % 4)) bad[k] = 0; org_load(bad); if (nets[1].used) nets[1].used = 0, orgs_sync(); } /* a damaged file ends nothing */
    free(line), peers_sync();

    /* 5: a member that lies. 2 is one, 6 is nobody */
    begin(5), go(0);
    struct organic *o = &organics[0];
    struct peer *p = by_pub(pcs[2].pub);
#define LIE(i) (kin_of(p)->heard = 0, m[0] = 'N', memcpy(m + 1, nets[0].id, 8), memcpy(m + 9, l, (size_t)(i)), kin_in(p, m, 9 + (i)), nbox = 0, memcmp(sum, o->sum, 8) || nets[0].n != 5)
    memcpy(sum, o->sum, 8);
    CHECK(!LIE(make(l, 3, 3, 1, 0, 0, 2, 0, 0)), "2 took out 3");
    CHECK(!LIE(make(l, 3, 5, 1, 0, 0, 2, 0, 0)), "and with a higher number");
    CHECK(!LIE(make(l, 0, 3, 0, 0, 0, 2, 0, 0)), "and 0");
    CHECK(!LIE(make(l, 6, 2, 2, 1, 2, 0, 0, 0)), "2 let somebody in as 1");
    CHECK(!LIE(make(l, 6, 2, 2, 5, 5, 0, 0, 0)), "5, that is not in, lets in");
    CHECK(!LIE(make(l, 6, 2, 1, 2, 2, 0, 0, 0)), "as near as who let it in");
    CHECK(!LIE(make(l, 6, 2, 0, 6, 6, 0, 0, 0)), "6 began it too");
    CHECK(!LIE(make(l, 6, 4, 2, 2, 2, 2, 2, 2)), "back without having left");
    CHECK(!LIE(make(l, 3, 4, 1, 0, 0, 2, 2, 2)), "a number that is not its own");
    CHECK(!LIE(make(l, 3, 2, 2, 2, 2, 0, 0, 0)), "a way that is longer");
    { int k = make(l, 6, 2, 2, 2, 2, 0, 0, 0); for (int i = 0; i < k; i++) if (i != 35) { l[i] ^= 4, CHECK(!LIE(k), "a changed byte, %d", i), l[i] ^= 4; } for (int i = 0; i < k; i++) CHECK(!LIE(i), "a part of it"); }
    /* the entry of before does not undo that 3 left, and the exit of before not that it is back */
    keep(old, 3), go(3), CHECK(!order("leave", ""), "3"), run(6000), go(0), p = by_pub(pcs[2].pub), CHECK(!in_list(3), "3 is in");
    memcpy(sum, o->sum, 8), memcpy(l, old, BRANCH_MAX), nets[0].n++, CHECK(!LIE(line_len(l)), "3 is back without wanting it"), nets[0].n--, CHECK(!in_list(3), "3 is there");
    keep(old, 3), go(1), CHECK(!let_in(3, 0), "3 again"), run(9000), agree("3 again"), go(0), CHECK(in_list(3), "3 is not back"), memcpy(sum, o->sum, 8), memcpy(l, old, BRANCH_MAX), CHECK(!LIE(line_len(l)), "3 is out again");
    /* what is good is taken: the same way, so that the tests above are worth something */
    { int k = make(l, 6, 2, 2, 2, 2, 0, 0, 0); CHECK(LIE(k) && in_list(6) && nets[0].n == 6, "a good one is refused"); }
    /* who is not in the network says nothing about it */
    begin(4), go(0), memcpy(sum, o->sum, 8), go(3), order("leave", ""), run(6000), go(0), memcpy(sum, o->sum, 8), CHECK(!by_pub(pcs[3].pub), "3 is a friend");
    peer_new(pcs[3].pub, 1), p = by_pub(pcs[3].pub), p->state = S_UP, p->admitted = 1, kin_of(p)->knows = KIN_ALL, p->up_at = now;
    { int k = make(l, 6, 2, 2, 3, 3, 0, 0, 0); LIE(k), CHECK(!memcmp(sum, o->sum, 8) && nets[0].n == 3, "from who left"); }
    m[0] = 'n', memset(m + 9, 0, 21), m[9] = 3, m[26] = m[27] = m[28] = m[29] = 255, kin_in(p, m, 30), CHECK(!nbox, "who left hears who is in"), peer_drop(p);

    /* 6: anything at all */
    begin(5), go(0), p = by_pub(pcs[2].pub), memcpy(sum, o->sum, 8);
    static uint8_t real[8][1300];
    int rn[8] = {0}, nr = 0, took = 0;
    go(2), organics[0].tries = 0, org_digest(&organics[0], &nets[0], by_pub(pcs[0].pub), 3), org_wish(&organics[0], &nets[0], by_pub(pcs[0].pub)), org_lines(&organics[0], &nets[0], by_pub(pcs[0].pub), 0, 0, 0, 0xffffffff);
    for (int i = 0; i < nbox && nr < 7; i++) if (box[i].b[0] == '~') memcpy(real[nr], box[i].b + 1, (size_t)box[i].n - 1), rn[nr++] = box[i].n - 1;
    real[nr][0] = 'f', memcpy(real[nr] + 1, nets[0].id, 8), memcpy(real[nr] + 9, organics[0].began, (size_t)organics[0].began_n), rn[nr++] = 9 + organics[0].began_n;
    for (int i = 0; i < 40000; i++) {
        int k = rand() % nr, len = rn[k];
        go(0), memcpy(m, real[k], sizeof m);
        for (int j = rand() % 4; j--;) m[9 + rand() % (len - 9)] = (uint8_t)rand();
        if (!(rand() % 5)) len = rand() % (len + 1);
        if (!(rand() % 9)) rnd(m + 9, sizeof m - 9), len = 9 + rand() % 1190;
        kin_of(p)->heard = 0, kin_in(p, m, len), nbox = 0;
        if (i % 500 == 0) now += 100, own_tick(), nbox = 0;
        took += memcmp(sum, o->sum, 8) || nets[0].n != 5 || !by_pub(pcs[1].pub);
    }
    CHECK(!took, "it changed something, %d times", took), all_meet(), agree("after all that");

    /* 7: full. One lets 32 in, and the network has 255 */
    begin(1), go(0);
    const char *err = 0;
    int in = 0;
    for (; in < 40 && !err; in += !err) {
        struct card c = {.stamp = 1, .n = 1};
        rnd(c.pub, 32), strcpy(c.name, "x"), nets[0].ask[0] = (struct ask){.used = 1, .card = c};
        char id[9]; uint8_t h[32];
        crypto_blake2b(h, 32, c.pub, 32), snprintf(id, 9, "%02x%02x%02x%02x", h[0], h[1], h[2], h[3]);
        err = order("admit", id), memset(peers, 0, sizeof *peers * KEEP), nbox = 0;
    }
    CHECK(in == TREE_MINE && err && !strcmp(err, "yours"), "%d of one person: %s", in, err ? err : "");
    for (int k = 0; k < 7; k++) memcpy(pcs[k].pub, k ? pcs[k].pub : pub, 32); /* and lines that arrive, up to the end */
    uint8_t *k_ = pcs[1].key;
    make(l, 1, 2, 1, 0, 0, 0, 0, 0), CHECK(org_add(o, l, line_len(l), 0) == 1, "1");
    for (in = 0; in < 500; in++) { rnd(k_ = pcs[2].key, 32), crypto_x25519_public_key(pcs[2].pub, k_), make(l, 2, 2, 2, 1, 1, 0, 0, 0); if (org_add(o, l, line_len(l), 0) != 1) break; }
    CHECK(o->count == TREE_LINES, "%d lines", o->count), org_change(o), org_follow(o, &nets[0]), CHECK(nets[0].n == MAX_MEMBERS && !memcmp(nets[0].m[0], pub, 32), "%d members", nets[0].n);
    for (int i = 1; i < o->count; i++) { const uint8_t *q = o->b; for (int k = 1; k < i; k++) q += line_len(q); CHECK(memcmp(q, q + line_len(q), 32) < 0, "not in order"); }
    { nets[0].ask[0] = (struct ask){.used = 1, .card = pcs[5].card}; CHECK(!strcmp(order("admit", id_of(5, "")), "full"), "one more"); }
    static char big[400000]; size_t bn = 0;
    org_json(&nets[0], big, 60 + org_room(&nets[0]), &bn), CHECK(bn < org_room(&nets[0]) && big[bn - 1] == '}', "the status does not fit");
    at = -1, memset(nets, 0, sizeof *nets), org_drop(o), memset(peers, 0, sizeof *peers * KEEP);
    for (int i = 0; i < PCS; i++) pcs[i].net.used = pcs[i].o.used = pcs[i].no = 0, memset(pcs[i].peers, 0, sizeof pcs[i].peers);

    /* 8: at random */
    int rounds = getenv("ROUNDS") ? atoi(getenv("ROUNDS")) : 60;
    for (round_ = 1; round_ <= rounds; round_++) {
        begin(2 + rand() % 3);
        for (step = 1; step <= 16; step++) {
            lose = rand() % 3 ? 0 : 6;
            for (int i = 0; i < PCS; i++) for (int k = 0; k < i; k++) if (!(rand() % 3)) link_[i][k] = link_[k][i] = rand() % 2;
            run(rand() % 3 ? 200 : 6000);
            int who = rand() % PCS, to = rand() % PCS, what = rand() % 10;
            go(who);
            if (!is_in_() || to == who) continue;
            if (what < 5) { int was; go(to), was = is_in_(), go(who); if (!was && !in_list(to)) did[0] += !let_in(to, !(rand() % 3)); }
            else if (what == 5) did[1] += !order("leave", nets[0].n > 2 ? "" : "now");
            else if (what == 6) did[2] += !order("who", rand() % 2 ? "1" : "0");
            else did[3] += in_list(to) && !order("let", id_of(to, rand() % 2 ? " 1" : " 0"));
        }
        all_meet(), agree("at random");
    }
    printf("PASS organic: %d rounds: %d let in, %d left, %d said who, %d let or not, %d times in halves, %d addresses told, %d messages\n", rounds, did[0], did[1], did[2], did[3], halves, cards, sent);
    return 0;
}
