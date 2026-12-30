/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Networks of up to six PCs in one process, some with Elo and some with
 * Enlace, that connect and disconnect at random while their administrators
 * decide things at the same time. Whatever happened, when all of them meet
 * they have to agree, and on the right thing. Built with the sanitizers. */
#include <unistd.h>
#include <sys/socket.h>
#include <sys/random.h>
#include <time.h>
static int sim_clock(clockid_t c, struct timespec *t); /* the same each time, and the clocks of the PCs are some seconds apart */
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
#define PCS 6
#define KEEP 8 /* friends of one PC, at most */
#define DIE(...) (printf("FAIL council: round %d, step %d: ", round_, step), printf(__VA_ARGS__), puts(""), exit(1))
static struct pc { uint8_t key[32], pub[32], id[4]; struct net net; struct council c; struct peer peers[KEEP]; struct kin kins[KEEP]; int nc, elo; } pcs[PCS];
static struct mail { int from, to, n; uint8_t b[1300]; } *box;
static int empty, apart, stuck, forgot, stale, nbox, at = -1, round_, step, link_[PCS][PCS], lose;

static int sim_clock(clockid_t c, struct timespec *t)
{
    int64_t ms = now + (c == CLOCK_REALTIME ? 1700000000000 + (at > 0 ? at * 1700 : 0) : 0);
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
        o->net = nets[0], o->c = councils[0], o->nc = ncouncils;
        memcpy(o->peers, peers, sizeof o->peers), memcpy(o->kins, kins, sizeof o->kins);
    }
    struct pc *w = &pcs[at = i];
    nets[0] = w->net, councils[0] = w->c, ncouncils = w->nc;
    memcpy(peers, w->peers, sizeof w->peers), memcpy(kins, w->kins, sizeof w->kins);
    memcpy(key, w->key, 32), memcpy(pub, w->pub, 32), memcpy(my_id, w->id, 4);
    save_at = 0;
}
static int who_has(const uint8_t k[32]) { for (int i = 0; i < PCS; i++) if (!memcmp(pcs[i].pub, k, 32)) return i; return -1; }
static long sim_send(int fd, const void *b, unsigned long n, int f, const struct sockaddr *a, unsigned al)
{
    (void)fd, (void)f, (void)al;
    uint32_t u = ntohl(((const struct sockaddr_in *)a)->sin_addr.s_addr);
    for (int i = 0; i < KEEP; i++) if (peers[i].used && peers[i].under == u) {
        int to = who_has(peers[i].card.pub);
        if (n > sizeof box->b || nbox == 4000) DIE("too much mail");
        if (to < 0 || !link_[at][to] || (lose && !(rand() % lose))) return (long)n;
        box[nbox] = (struct mail){.from = at, .to = to, .n = (int)n}, memcpy(box[nbox++].b, b, n);
    }
    return (long)n;
}
/* who is connected: both have the other as a friend, and there is a way */
static void meet_all(void)
{
    for (int i = 0; i < PCS; i++) {
        go(i);
        for (int k = 0; k < KEEP; k++) if (peers[k].used) {
            int to = who_has(peers[k].card.pub), up = 0;
            for (int m = 0; m < KEEP; m++) up |= pcs[to].peers[m].used && !memcmp(pcs[to].peers[m].card.pub, pub, 32);
            up &= link_[i][to];
            if (up && peers[k].state != S_UP) peers[k].state = S_UP, peers[k].up_at = now, kin_up(&peers[k]), send_roster(&peers[k], &nets[0]);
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
        if (!nets[0].used || !p || p->state != S_UP) continue;
        if (m.b[0] == '~') { if (!pcs[m.to].elo) kin_in(p, m.b + 1, m.n - 1); }
        else if (m.b[0] == 'N') on_roster(p, m.b + 1, m.n - 1);
        else if (m.b[0] == 'P') on_roster_part(p, m.b + 1, m.n - 1);
        else if (m.b[0] == 'L') ctl_in(p->under, m.b, m.n);
    }
}
static void run(int ms)
{
    for (int64_t end = now + ms; now < end; now += 100) {
        post(), meet_all();
        for (int i = 0; i < PCS; i++) if (go(i), nets[0].used && !pcs[i].elo) own_tick();
        post();
        /* what Elo does by itself when a list is lost: each minute they compare the numbers */
        if (!(now / 100 % 30)) for (int i = 0; i < PCS; i++) if (go(i), nets[0].used && nets[0].rn) for (int k = 0; k < KEEP; k++) if (peers[k].used && peers[k].state == S_UP) send_roster(&peers[k], &nets[0]);
    }
}
static int in_list(int i) { return member(&nets[0], pcs[i].pub) >= 0; }
static void name_id(char o[9], int i) { snprintf(o, 9, "%02x%02x%02x%02x", pcs[i].id[0], pcs[i].id[1], pcs[i].id[2], pcs[i].id[3]); }
static const char *order(const char *what, const char *rest)
{
    char l[200], net[9];
    const char *err = 0;
    snprintf(net, 9, "%02x%02x%02x%02x", nets[0].id[0], nets[0].id[1], nets[0].id[2], nets[0].id[3]);
    if (!strncmp(what, "admin", 5)) return snprintf(l, sizeof l, "%s %s %s", what + 6, net, rest), own_order("admin", l, &err), err;
    snprintf(l, sizeof l, "%s%s%s", net, *rest ? " " : "", rest);
    if (own_order(what, l, &err)) return err;
    struct net *t = &nets[0];
    if (!strcmp(what, "kick")) {
        for (int i = 1; i < t->n; i++) if (id_is(t->m[i], rest)) return expel(t, i), NULL;
        return "unknown";
    }
    if (!strcmp(what, "rename")) return strcpy(t->name, rest), roster_sign(t), tell_roster(t, 0), NULL;
    return net_leave(t), NULL;
}
static int let_in(int i) /* the PC that is here accepts PC i */
{
    struct card c = {.stamp = 1};
    memcpy(c.pub, pcs[i].pub, 32), snprintf(c.name, sizeof c.name, "p%d", i);
    uint8_t npub[32], owner[32];
    memcpy(npub, nets[0].npub, 32), memcpy(owner, pub, 32);
    int me_ = at;
    if (admit(&nets[0], &c, 0)) return 0;
    go(i); /* it has the invitation */
    if (!nets[0].used || nets[0].state == N_OUT) {
        if (nets[0].used) net_leave(&nets[0]);
        nets[0] = (struct net){.used = 1, .state = N_JOIN}, memcpy(nets[0].npub, npub, 32), memcpy(nets[0].owner, owner, 32), net_ids(&nets[0]), peers_sync();
    }
    go(me_);
    return 1;
}
static void begin(int n, unsigned elo)
{
    memset(link_, 0, sizeof link_), nbox = 0, lose = 0;
    for (int i = 0; i < PCS; i++) {
        go(i);
        if (nets[0].used) nets[0].mine = 0, net_leave(&nets[0]);
        for (int k = 0; k < MAX_NETS; k++) if (councils[k].used) DIE("a book without a network");
        memset(peers, 0, sizeof *peers * KEEP), memset(kins, 0, sizeof *kins * KEEP), nets[0] = (struct net){0};
        struct pc *w = &pcs[i];
        rnd(w->key, 32), crypto_x25519_public_key(w->pub, w->key);
        uint32_t ip, under;
        derive(w->pub, w->id, &ip, &under, my_mac), w->elo = elo >> i & 1;
        memcpy(key, w->key, 32), memcpy(pub, w->pub, 32), memcpy(my_id, w->id, 4);
    }
    nbox = 0;
    for (int i = 0; i < PCS; i++) for (int k = 0; k < PCS; k++) link_[i][k] = 1;
    go(0), net_create("Casa");
    for (int i = 1; i < n; i++) go(0), let_in(i), run(400);
    run(1500);
}
static int admins(unsigned *set) { int n = 0; *set = 0; for (int i = 0; i < PCS; i++) if (go(i), nets[0].used && nets[0].state == N_MEMBER && nets[0].mine) n++, *set |= 1u << i; return n; }
static void show(void)
{
    for (int i = 0; i < PCS; i++) {
        go(i), printf("  %d%s%s state %d ver %u list ", i, pcs[i].elo ? " Elo" : "", nets[0].mine ? " adm" : "", nets[0].used ? nets[0].state : -1, nets[0].ver);
        for (int k = 0; k < PCS; k++) printf("%s", in_list(k) ? (char[]){(char)('0' + k), 0} : "-");
        printf(" links "); for (int k = 0; k < PCS; k++) printf("%d", link_[i][k]);
        if (councils[0].used) { printf(" book %u:", get32(councils[0].b + 33)); for (int k = 0; k < PCS; k++) { const uint8_t *l = council_line(&councils[0], pcs[k].pub); if (l) printf(" %d=%d/%d", k, half(l, 0), half(l, 2)); } }
        puts("");
    }
}
static int tell; /* a round to be told in full */
static int agree(const char *when)
{
    unsigned is = 0, first = 0, chairs, best = 0;
    if (tell && tell == round_) printf("%s:\n", when), show();
    char name[40] = "";
    uint8_t secret[16];
    int have = 0;
    /* who was taken out while it was away hears it from nobody, also in Elo: only who is in the newest list counts */
    unsigned has[PCS] = {0}, near = 0;
    for (int i = 0; i < PCS; i++) if (go(i), nets[0].used && nets[0].state == N_MEMBER) {
        for (int k = 0; k < PCS; k++) has[i] |= (unsigned)in_list(k) << k;
        if (nets[0].ver > best) best = nets[0].ver, is = has[i], near = 1u << i;
    }
    /* and who is a friend of somebody there: two PCs that each lost all the friends of the other do not meet */
    for (int r = 0; r < PCS; r++) for (int i = 0; i < PCS; i++) for (int k = 0; k < PCS; k++) if (near >> i & 1 && has[i] >> k & 1 && has[k] >> i & 1) near |= 1u << k;
    for (int i = 0; i < PCS; i++) if (is >> i & 1 && has[i] && !(near >> i & 1)) return apart++, go(0), 0;
    for (int i = 0; i < PCS; i++) {
        go(i);
        if (!(is >> i & 1) || !nets[0].used || nets[0].state != N_MEMBER) continue;
        unsigned l = 0;
        for (int k = 0; k < PCS; k++) l |= (unsigned)in_list(k) << k;
        if (nets[0].n != __builtin_popcount(l)) DIE("%s: PC %d has somebody twice", when, i);
        if (!(l >> i & 1)) DIE("%s: PC %d is not in its own list", when, i);
        if (!first) first = 1, strcpy(name, nets[0].name);
        if (l != is || strcmp(name, nets[0].name)) DIE("%s: PC %d has %x %s and not %x %s", when, i, l, nets[0].name, is, name);
        if (nets[0].mine) {
            if (have++ && memcmp(secret, nets[0].secret, 16)) DIE("%s: the invitations of PC %d are of another secret", when, i);
            memcpy(secret, nets[0].secret, 16);
        }
    }
    if (first && !admins(&chairs)) return empty++, go(0), 0; /* two left at once, far from each other: it can happen, but not often */
    for (int i = 0; first && i < PCS; i++) if (is >> i & 1) {
        go(i);
        /* one that waits for a PC that left meanwhile hears nothing: as in Elo */
        if (nets[0].used && nets[0].state != N_OUT) continue;
        /* and one that left may only be there when all who heard of it are out too */
        int gone = !nets[0].used, known = 0;
        for (int k = 0; k < PCS; k++) if (is >> k & 1 && k != i) { go(k); if (nets[0].used && councils[0].used) { const uint8_t *l = council_line(&councils[0], pcs[i].pub); known |= l && !is_in(l); } }
        if (!gone && round_) stuck++; /* one took it out and told it, another one, far away, wanted it in: it needs a new invitation */
        else if (!gone || known) DIE("%s: PC %d is in the list and does not know", when, i);
    }
    return go(0), 1;
}
static void all_meet(void) { for (int i = 0; i < PCS; i++) for (int k = 0; k < PCS; k++) link_[i][k] = 1; lose = 0, run(75000); }
static void alone_(int i) { for (int k = 0; k < PCS; k++) link_[i][k] = link_[k][i] = 0; }
static void with_(int a, int b) { link_[a][b] = link_[b][a] = 1; }
#define CHECK(x, ...) ((x) ? (void)0 : DIE(__VA_ARGS__))

int main(void)
{
    char id[9];
    unsigned set;
    int did[6] = {0};
    tell = getenv("TELL") ? atoi(getenv("TELL")) : 0;
    box = malloc(4000 * sizeof *box), srand(getenv("SEED") ? (unsigned)atoi(getenv("SEED")) : 11), signal(SIGPIPE, SIG_IGN);
    for (int i = 0; i < MAX_CLIENTS; i++) clients[i].fd = -1;
    now = 100000, is_on = 0, ctl = 5, snprintf(state_path, sizeof state_path, "/dev/null/x"), strcpy(my_name, "me");
    if (!getenv("LOUD") && !freopen("/dev/null", "w", stderr)) return 1;

    /* 1: named, two decide apart, the one that takes out is the one that stays */
    begin(5, 1u << 3); /* 3 has Elo */
    go(1), CHECK(!nets[0].mine && !councils[0].used, "a member with a key"), name_id(id, 2);
    CHECK(order("admin add", id) && !councils[0].used, "a member names somebody");
    go(0), name_id(id, 3), CHECK(!strcmp(order("admin add", id), "no_council"), "Elo as an administrator");
    name_id(id, 1), CHECK(!order("admin add", id), "refused"), run(4000);
    go(1), CHECK(nets[0].mine && council_heirs(&councils[0]) == 1, "no key arrived"), go(0), CHECK(council_heirs(&councils[0]) == 1, "not heard"), agree("named");
    name_id(id, 0), go(1), CHECK(!strcmp(order("kick", id), "chair"), "one administrator takes out another");
    alone_(0), run(500);
    go(0), name_id(id, 4), order("kick", id), order("rename", "Rua"); /* only here */
    go(1), CHECK(let_in(5), "apart"), run(3000);
    all_meet(), agree("after two decided apart"), go(3), CHECK(!in_list(4) && in_list(5) && !strcmp(nets[0].name, "Rua"), "something got lost: %d %d %s", in_list(4), in_list(5), nets[0].name);

    /* 2: a list that only Elo carried is not undone by who does not know why */
    begin(5, 1u << 3), go(0), name_id(id, 1), order("admin add", id), run(4000);
    for (int i = 0; i < PCS; i++) alone_(i);
    with_(0, 3), run(300), go(0), name_id(id, 4), order("kick", id), run(1000), alone_(0), with_(1, 3), with_(1, 2), run(9000);
    go(1), CHECK(!in_list(4), "the removed one is back"), CHECK(let_in(5), "5"), run(9000), go(1), CHECK(!in_list(4) && in_list(5), "back with the next change");
    all_meet(), agree("a list carried by Elo"), go(0), CHECK(!in_list(4) && in_list(5), "in the end");

    /* 3: the first owner leaves, the network goes on, and Elo hears of it */
    begin(4, 1u << 3), go(0), name_id(id, 1), order("admin add", id), run(4000), go(0);
    CHECK(!order("leave", ""), "leaving"), run(6000), agree("without the first owner");
    go(0), CHECK(!nets[0].used && !councils[0].used, "it did not go"), go(3), CHECK(!in_list(0) && nets[0].n == 3 && !memcmp(nets[0].owner, pcs[1].pub, 32), "Elo has it still");
    go(1), name_id(id, 3), CHECK(!order("kick", id), "the new one cannot"), run(3000), go(3), CHECK(nets[0].state == N_OUT, "not out");
    go(1), CHECK(!order("leave", ""), "the last one"), run(3000), go(2), CHECK(nets[0].state == N_OUT, "it goes on without anybody");
    /* handed over in one go, and leaving with nobody to hear it */
    begin(4, 1u << 3), go(0), name_id(id, 2), CHECK(!order("admin pass", id), "pass"), run(9000), agree("handed over"), go(0), CHECK(!nets[0].used, "still there"), go(2), CHECK(nets[0].mine && !in_list(0), "nobody took it");
    begin(4, 1u << 3), go(0), name_id(id, 1), order("admin add", id), run(4000), alone_(0), with_(0, 3), run(300), go(0);
    CHECK(!strcmp(order("leave", ""), "alone") && nets[0].used, "nobody could know"), CHECK(!order("leave", "now"), "by force"), run(3000), all_meet(), agree("left without a word"), go(1), CHECK(!in_list(0), "still in the list");

    /* a member that sends anything it wants: messages of before with some bytes changed, the key to somebody
     * that was not named, books signed by itself. Nobody gets the key, and no list and no book changes */
    begin(4, 0), go(0), name_id(id, 1), order("admin add", id), run(6000), go(0);
    static uint8_t real[COUNCIL_MAX], m[1300];
    uint8_t secret[89] = {'k'}, own[64], npub_[32], seed[32];
    int rn = councils[0].n, took = 0;
    uint32_t sum = councils[0].sum, ver = nets[0].ver;
    memcpy(real, councils[0].b, (size_t)rn), memcpy(secret + 1, nets[0].id, 8), memcpy(secret + 9, nets[0].nsec, 64), memcpy(secret + 73, councils[0].base, 16);
    rnd(seed, 32), crypto_eddsa_key_pair(own, npub_, seed);
    for (int i = 0; i < 60000; i++) {
        int to = (int[]){0, 1, 3}[rand() % 3], n = 14, kind = rand() % 5;
        go(to);
        struct peer *p = by_pub(pcs[2].pub);
        memset(m, 0, sizeof m), memcpy(m + 1, nets[0].id, 8);
        if (!kind) n = rand() % 200, rnd(m, (size_t)n), m[0] = (uint8_t)"bBk"[rand() % 3], memcpy(m + 1, nets[0].id, 8);
        else if (kind == 1) m[0] = 'b', rnd(m + 9, 4), m[13] = (uint8_t)rand();
        else if (kind == 2) { n = 89, memcpy(m, secret, 89); if (rand() % 2) m[9 + rand() % 80] ^= (uint8_t)(1 << rand() % 8); }
        else { /* a book of its own, or the real one with a change, also in pieces that do not fit */
            memcpy(m + 15, real, (size_t)rn), m[0] = 'B', m[14] = (uint8_t)(rand() % 4 ? 1 : rand()), m[13] = (uint8_t)(rand() % 4 ? 0 : rand()), n = 15 + rn, rnd(m + 9, 4);
            m[15 + rand() % (rn - 64)] ^= (uint8_t)(1 << rand() % 8);
            if (kind == 4) crypto_eddsa_sign(m + 15 + rn - 64, own, m + 15, (size_t)rn - 64);
            if (!(rand() % 9)) n = 15 + rand() % rn;
        }
        kin_of(p)->heard = 0, kin_in(p, m, n), nbox = 0;
        if (i % 500 == 0) now += 100, own_tick(), nbox = 0;
        took += councils[0].sum != sum || nets[0].ver != ver || nets[0].mine != (to < 2) || nets[0].n != 4;
    }
    CHECK(!took, "a member changed something, %d times", took);
    run(3000), agree("after all that");

    /* the two last ones leave at once */
    begin(3, 0), go(0), name_id(id, 1), order("admin add", id), run(4000), go(0), CHECK(!order("leave", ""), "first"), go(1), CHECK(!order("leave", ""), "second"), run(12000);
    CHECK(admins(&set), "both left"), agree("two at once");

    /* 4: at random */
    int rounds = getenv("ROUNDS") ? atoi(getenv("ROUNDS")) : 120;
    for (round_ = 1; round_ <= rounds; round_++) {
        begin(3 + rand() % 3, (unsigned)rand() & (unsigned)rand() & 62);
        unsigned removed = 0, came = 0;
        for (step = 1; step <= 14; step++) {
            lose = rand() % 3 ? 0 : 6;
            for (int i = 0; i < PCS; i++) for (int k = 0; k < i; k++) if (!(rand() % 3)) link_[i][k] = link_[k][i] = rand() % 2;
            run(rand() % 3 ? 200 : 6000);
            if (!admins(&set)) break;
            int who = rand() % PCS, to = rand() % PCS;
            while (!(set >> who & 1)) who = (who + 1) % PCS;
            go(who), name_id(id, to);
            int what = rand() % 10, n = nets[0].n;
            if (councils[0].used && councils[0].leaving) continue;
            if (tell == round_) {
                printf("step %d: PC %d does %d to %d%s\n", step, who, what, to, lose ? ", losing" : ""), show();
                go(who);
            }
            if (what < 3 && !in_list(to)) { if (let_in(to)) came |= 1u << to, did[0]++; }
            else if (what < 5 && to != who) { if (in_list(to) && !order("kick", id)) removed |= 1u << to, did[1] += n > nets[0].n; }
            else if (what < 8) { if (!order("admin add", id)) did[2]++; }
            else if (what == 8) { snprintf(id, 9, "n%d", step), order("rename", id), did[3]++; }
            else if (nets[0].n > 2 && councils[0].used && council_heirs(&councils[0]) && !order("leave", "")) did[4]++;
        }
        all_meet(), all_meet();
        if (!agree("at random")) continue;
        for (int i = 0; i < PCS; i++) if (removed >> i & 1 && !(came >> i & 1)) { /* taken out, and nobody let it in again */
            unsigned l; if (!admins(&l)) break;
            int there_ = 0, known = 0;
            unsigned now_ = 0;
            for (int k = 0; k < PCS; k++) if (l >> k & 1) { go(k); for (int q = 0; q < PCS; q++) now_ |= (unsigned)in_list(q) << q; break; }
            for (int k = 0; k < PCS; k++) if (k != i && now_ >> k & 1) { /* unless another one named it at the same time */
                go(k);
                if (!nets[0].used || nets[0].state != N_MEMBER) continue;
                const uint8_t *line = councils[0].used ? council_line(&councils[0], pcs[i].pub) : 0;
                there_ |= in_list(i) && !has_chair(line), known |= line && !is_in(line);
            }
            /* it can be there when all who heard of it left, or were taken out too. Or when who wrote it back, without
             * knowing, left with a book that nobody saw: then an administrator has to take it out again */
            if (there_ && known && ++stale > rounds / 200) DIE("PC %d was taken out and is there", i);
            forgot += there_ && !known;
        }
    }
    if (empty > 2 + rounds / 50 || apart > 1 + rounds / 100 || stuck > 1 + rounds / 100 || forgot > 1 + rounds / 100) DIE("%d networks without an administrator, %d in two halves, %d that heard the wrong one, %d back", empty, apart, stuck, forgot);
    printf("PASS council: %d rounds: %d let in, %d taken out, %d named, %d names, %d left, %d without anybody, %d in two halves, %d heard the wrong one, %d back\n", rounds, did[0], did[1], did[2], did[3], did[4], empty, apart, stuck, forgot);
}
