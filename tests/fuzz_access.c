/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Who reaches which port, and what friends can send about it: any bytes, also
 * from somebody who was not admitted, orders of the window, saved lines, and
 * the clock. Nothing may open without a yes. Built with the sanitizers. */
#include <unistd.h>
#define main elod_main
#define fork() 1 /* no firewall here */
#include "../src/elod.c"
#undef main
#undef fork
#include <assert.h>
static uint64_t sum(void) /* of all that is open */
{
    uint8_t h[8];
    crypto_blake2b(h, 8, (const uint8_t *)grants, sizeof grants);
    uint64_t v;
    memcpy(&v, h, 8);
    return v;
}
static void sane(void)
{
    static char b[1 << 20];
    for (int i = 0; i < MAX_LISTS; i++) {
        const struct grant *g = &grants[i];
        assert(!g->used || g->l.n || g->f.n || g->shut || g->blocked), assert(g->l.n >= 0 && g->l.n <= LEASES);
        for (int k = 0; g->used && k < g->l.n; k++) {
            assert(g->l.r[k].proto >= R_TCP && g->l.r[k].proto <= R_BOTH && g->l.r[k].lo && g->l.r[k].hi >= g->l.r[k].lo);
            for (int m = 0; m < k; m++) assert(g->l.r[m].lo != g->l.r[k].lo || g->l.r[m].hi != g->l.r[k].hi || !(g->l.r[m].proto & g->l.r[k].proto)); /* one end for each */
        }
    }
    for (int i = 0; i < 4; i++) {
        size_t n = 0;
        *b = 0, access_json(grant_of(peers[i].card.pub, 0), b, 700, &n), assert(n < 700);
        n = 0, reach_json(&peers[i], b, 1500, &n), assert(n < 1500);
        n = 0, talk_json(&peers[i], b, 3000, &n), assert(n < 3000);
    }
}
static const char *ports(void)
{
    static char b[200];
    int n = snprintf(b, sizeof b, "%s", ((const char *[]){"tcp/", "udp/", "both/", "", "x/"})[rand() % 40 ? rand() % 4 : 4]);
    for (int i = rand() % 4; i >= 0; i--) {
        int lo = rand() % 30 ? 1 + rand() % 40 : rand() % 70000;
        n += snprintf(b + n, sizeof b - (size_t)n, "%d", lo);
        if (!(rand() % 3)) n += snprintf(b + n, sizeof b - (size_t)n, "-%d", lo + rand() % 5);
        if (i) b[n++] = ',', b[n] = 0;
    }
    if (rand() % 2) snprintf(b + n, sizeof b - (size_t)n, "@%d", rand() % 50 ? 1 + rand() % 9 : rand() % 100000);
    return b;
}
static void people(void)
{
    for (int i = 0; i < 4; i++) { /* the last one was not admitted */
        peers[i] = (struct peer){.used = 1, .state = S_UP, .admitted = i < 3, .relay = -1, .tc = -1};
        memset(peers[i].card.pub, i + 2, 32), memset(peers[i].id, i * 2 + 1, 4), snprintf(peers[i].card.name, NAME_MAX_LEN, "p%d", i);
        kin_of(&peers[i])->knows = KIN_OPENS;
    }
}
/* A conversation in a broken file: what comes back is whole lines, each message once and never too much. See history.h */
static void broken_history(void)
{
    char path[] = "/tmp/fuzz_history.XXXXXX", line[400];
    int fd = mkstemp(path), some = 0;
    assert(fd >= 0), close(fd);
    for (int n = 0; n < 3000; n++) {
        FILE *f = fopen(path, "w");
        int lines = rand() % 1200;
        for (int i = 0; i < lines; i++) {
            int group = rand() % 2, at = group ? snprintf(line, sizeof line, "{\"net\":\"00000001\",\"key\":\"%016x\",\"peer\":\"0000000%d\",\"mine\":true,\"text\":\"", rand() % 900, rand() % 3)
                                               : snprintf(line, sizeof line, "{\"peer\":\"00000001\",\"key\":\"%016x\",\"mine\":true,\"state\":\"sent\",\"text\":\"", rand() % 900);
            for (int k = rand() % 200; k--;) line[at++] = "ab \\\"{}:,key"[rand() % 13];
            strcpy(line + at, "\"}\n"), at += 3;
            if (!(rand() % 4)) for (int k = 1 + rand() % 3; k--;) line[rand() % at] = (char)(rand() % 256);
            fwrite(line, 1, (size_t)(rand() % 9 ? at : rand() % at), f);
        }
        fclose(f);
        size_t len = 0, seen = 0;
        char *b = past_read(path, "past ", &len);
        for (char *s = b, *e; b && s < b + len; s = e + 1, seen++) assert((e = memchr(s, '\n', len - (size_t)(s - b))) && !strncmp(s, "past {", 6) && e[-1] == '}' && !memchr(s, 0, (size_t)(e - s)));
        assert(seen <= PAST_LINES && len <= PAST_BYTES + 1), some += !!seen, free(b);
    }
    unlink(path), assert(some > 2000), printf("history: 3000 broken files\n");
}
int main(void)
{
    static uint8_t b[2048];
    int yes = 0, no = 0, ended = 0, asked = 0, told = 0;
    srand(7), signal(SIGPIPE, SIG_IGN);
    for (int i = 0; i < MAX_CLIENTS; i++) clients[i].fd = -1;
    now = 100000, is_on = 0; /* no nft: the rules themselves are for the lab and t_wg */
    snprintf(state_path, sizeof state_path, "/dev/null/x");
    memset(pub, 1, 32), memset(my_id, 3, 4), strcpy(my_name, "me");
    for (int i = 0; i < 2; i++) {
        struct net *t = &nets[i];
        t->used = 1, t->state = N_MEMBER, t->n = 4 - i, memset(t->id, 0x10 + i, 8), snprintf(t->name, sizeof t->name, "n%d", i), memset(t->m[0], 1, 32);
        for (int k = 1; k < t->n; k++) memset(t->m[k], k + 1, 32);
    }
    people();
    if (!freopen("/dev/null", "w", stderr)) return 1; /* it cannot save, and says so */
    for (int n = 0; n < 400000; n++) {
        struct peer *p = &peers[rand() % 4];
        struct talk *a = talk_of(p);
        uint64_t was = n % 8 ? 0 : sum();
        int count = 0, before = 0, len = rand() % 200;
        for (int i = 0; i < MAX_LISTS; i++) before += grants[i].used * (1 + grants[i].l.n);
        for (int i = 0; i < len; i++) b[i] = (uint8_t)(rand() % 3 ? rand() % 4 : rand());
        b[0] = (uint8_t)"OoUu"[rand() % 4];
        if (rand() % 8) { /* one that is right */
            int k = rand() % 9;
            if (b[0] == 'u') len = 3, b[1] = rand() % 4 ? a->mine_no : b[1], b[2] = (uint8_t)(rand() % 3);
            else if (b[0] == 'o') len = 2, b[1] = rand() % 2 ? a->number : b[1];
            else {
                int head = b[0] == 'O' ? 4 : 5, each = b[0] == 'O' ? 7 : 5;
                len = head + each * k, b[head - 1] = (uint8_t)k;
                for (int i = 0; i < k; i++) rule_put(b + head + each * i, (struct rule){(uint8_t)(1 + rand() % 3), (uint16_t)(1 + rand() % 40), (uint16_t)(41 + rand() % 9), 0});
            }
        }
        uint8_t *c = malloc((size_t)len + 1); /* a read past the end is seen */
        memcpy(c, b, (size_t)len);
        if (len) kin_in(p, c, len);
        if (!(rand() % 40)) { /* what it says about itself */
            uint8_t v[20] = {'V', (uint8_t)rand(), (uint8_t)rand(), (uint8_t)(rand() % 4), '1', '.', '0'};
            if (rand() % 2) v[4 + rand() % 16] = (uint8_t)rand();
            kin_in(p, v, rand() % 21);
            const struct kin *k = kin_of(p);
            assert(strlen(k->ver) < sizeof k->ver && strspn(k->ver, "0123456789.") == strlen(k->ver));
            if (rand() % 3) kin_of(p)->knows = KIN_OPENS;
        }
        free(c);
        assert(n % 8 || sum() == was); /* no message opens anything */
        if (p == &peers[3]) assert(!a->his.n && !a->known);
        now += rand() % 900;
        if (!(n % 5)) talks_stale |= !(rand() % 9), kins_tick(), talks_tick();
        if (!(n % 7)) {
            char l[300];
            int what = rand() % 8, to = rand() % 5;
            const char *who = to < 4 ? peers[to].card.name : nets[rand() % 2].name;
            if (what < 2) snprintf(l, sizeof l, "allow %s %s", ports(), who);
            else if (what == 2) snprintf(l, sizeof l, "deny %s %s", ports(), who);
            else if (what == 3) snprintf(l, sizeof l, "%s %d %s", rand() % 40 ? "everybody" : "block", rand() % 2, who);
            else if (what == 4) snprintf(l, sizeof l, "ask %s %s", ports(), who);
            else if (what == 5) snprintf(l, sizeof l, "unask - %s", who);
            else snprintf(l, sizeof l, "%s %d %s", what == 6 ? "yes" : "no", talks[to % 4].seq - !(rand() % 6), who);
            if (!(rand() % 30)) l[rand() % (int)strlen(l)] = (char)(33 + rand() % 90);
            const char *e = access_order(l);
            if (what == 3) people(); /* one that was blocked is gone: again as before */
            if (what == 4 && !e) asked++;
            if (what == 6 && !e) yes++;
            if (what == 7 && !e) no++;
        }
        if (!(n % 11)) { /* time goes by for the ports too */
            for (int i = 0; i < MAX_LISTS; i++) for (int k = 0; grants[i].used && k < grants[i].l.n; k++) if (grants[i].until[k]) grants[i].until[k] -= rand() % 200000;
            before = 0;
            for (int i = 0; i < MAX_LISTS; i++) before += grants[i].used * (1 + grants[i].l.n);
            grants_tick();
            for (int i = 0; i < MAX_LISTS; i++) count += grants[i].used * (1 + grants[i].l.n);
            ended += count < before;
        }
        if (!(n % 1000)) { /* saved and read again it is the same */
            static struct grant old[MAX_LISTS];
            FILE *f = tmpfile();
            char l[300];
            memcpy(old, grants, sizeof old), grants_save(f), rewind(f), memset(grants, 0, sizeof grants), grant_read = 0;
            while (fgets(l, sizeof l, f)) { l[strcspn(l, "\n")] = 0; if (!strncmp(l, "access ", 7)) grant_load(l + 7); else assert(!strncmp(l, "lease ", 6)), lease_load(l + 6); }
            fclose(f);
            for (int i = 0; i < MAX_LISTS; i++) if (old[i].used) {
                const struct grant *g = grant_of(old[i].who, old[i].net);
                assert(g && g->shut == old[i].shut && g->blocked == old[i].blocked);
                for (int k = 0, m = 0; k < old[i].l.n; k++) if (!old[i].until[k] || old[i].until[k] > wall() + 1000) { while (m < g->l.n && !same_rule(g->l.r[m], old[i].l.r[k])) m++; assert(m < g->l.n && g->until[m] == old[i].until[k]); }
            }
            for (int i = rand() % 90; i; i--) { for (int k = 0; k < 60; k++) l[k] = "pn01 9-abcf"[rand() % 11]; l[rand() % 60] = 0; grant_load(l), lease_load(l); }
            for (int i = 0; i < MAX_LISTS; i++) if (grants[i].used && !grants[i].l.n) grant_tidy(&grants[i]);
        }
        if (!(rand() % 300)) peers[rand() % 3].state ^= S_UP;            /* friends come and go */
        if (!(rand() % 3000)) nets[1].n = 5 - nets[1].n, grants_sync(); /* and leave a network */
        told += talks[0].known;
        if (!(n % 50)) sane();
    }
    broken_history();
    printf("access: 400000 packets, %d requests, %d yes, %d no, %d ends\n", asked, yes, no, ended);
    assert(asked && yes && no && ended && told);
    return 0;
}
