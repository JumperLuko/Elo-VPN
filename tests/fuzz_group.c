/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What the friends of a network can send for its group: any bytes, from a
 * member and from somebody who is not one. Built with the sanitizers. */
#include <unistd.h>
#define main elod_main
#define fork() 1 /* no firewall here: whoever waits for the program finds that it went well */
#include "../src/elod.c"
#undef main
#undef fork
#include <assert.h>
int main(void)
{
    static uint8_t b[2048];
    int in = 0;
    srand(7), signal(SIGPIPE, SIG_IGN);
    for (int i = 0; i < MAX_CLIENTS; i++) clients[i].fd = -1;
    now = 100000, is_on = 1;
    memset(pub, 1, 32), memset(my_id, 1, 4), strcpy(my_name, "me");
    struct net *t = &nets[0];
    t->used = 1, t->state = N_MEMBER, t->n = 3, strcpy(t->name, "net");
    for (int i = 0; i < 8; i++) t->id[i] = (uint8_t)(i + 1);
    for (int i = 0; i < 3; i++) memset(t->m[i], i + 1, 32);
    for (int i = 0; i < 3; i++) { /* the last one is not in the list */
        peers[i].used = 1, peers[i].state = S_UP, peers[i].group = 1, peers[i].admitted = 1;
        memset(peers[i].card.pub, i == 2 ? 9 : i + 2, 32), memset(peers[i].id, i + 2, 4), snprintf(peers[i].card.name, NAME_MAX_LEN, "p%d", i);
    }
    struct net *keep = t;
    char l[80];
    int fine[6] = {0};
    for (int n = 0; n < 3000000; n++) {
        struct peer *p = &peers[rand() % 3];
        int len = rand() % 4 ? 18 + rand() % 40 : rand() % 1400;
        static const char ops[] = "TPMAatPTFDXdFDX";
        for (int i = 0; i < len; i++) b[i] = (uint8_t)(rand() % 3 ? rand() % 4 : rand());
        b[0] = 'G', b[1] = rand() % 50 ? (uint8_t)ops[rand() % 15] : (uint8_t)rand();
        if (rand() % 20) memcpy(b + 2, t->id, 8);
        if (strchr("FDXA", b[1]) && b[1]) { /* a few keys, so that they meet */
            memset(b + 10, rand() % 12, 8), memset(b + 18, rand() % 12, 8);
            if (rand() % 4 && b[1] != 'F') len = b[1] == 'X' ? 26 : 36;
        }
        uint8_t *c = malloc((size_t)len + 1); /* a read past the end is seen */
        memcpy(c, b, (size_t)len);
        int before = gtalks ? gtalks->count : 0;
        group_in(p, c, len);
        if (p == &peers[2]) assert((gtalks ? gtalks->count : 0) == before && !p->seat_flags), in++;
        free(c);
        now += rand() % 40;
        if (!(n % 7)) group_tick();
        if (!(n % 1000)) {
            char g[600];
            assert(group_status(keep, g, sizeof g) < (int)sizeof g);
            strcpy(l, "0102030405 x");
            struct client me_ = {.fd = -1, .watch = 1};
            if (rand() % 2) { char a[] = "01020304"; group_command(&me_, "gcall", a); } else group_command(&me_, "gleave", l);
            char s[] = "01020304 oi"; group_command(&me_, "gsay", s);
            here.owner = 0;
        }
        if (!(n % 40)) { /* a window with files, which also says nonsense */
            static const char *const what[] = {"goffer", "gunoffer", "gfetch", "gdrop", "gfiled", "gpath"};
            struct client *w = &clients[rand() % 2];
            char a[1600], where[1200], k16[17];
            int o = rand() % 6, who = rand() % 4;
            w->watch = 1;
            for (int i = 0; i < 8; i++) snprintf(k16 + 2 * i, 3, "%02x", n / 40 % 12);
            memset(where, "/\"\\a"[rand() % 4], sizeof where), where[rand() % 1100] = 0, where[1150] = 0;
            if (!o) snprintf(a, sizeof a, "01020304 %s %d ../x\"%d.mp4", k16, rand(), rand());
            else if (o == 1) snprintf(a, sizeof a, "01020304 %s", k16);
            else if (o == 5) snprintf(a, sizeof a, "01020304 0%d0%d0%d0%d %s %s", who, who, who, who, k16, where);
            else snprintf(a, sizeof a, "01020304 0%d0%d0%d0%d %s %s", who, who, who, who, k16, o == 4 ? rand() % 2 ? "1" : "0" : "4000 abababababababababababababababab");
            if (!(rand() % 9)) a[rand() % (int)strlen(a)] = (char)(rand() % 90 + 33);
            if (!group_command(w, what[o], a)) fine[o]++;
            if (!(rand() % 50)) group_client_gone(w);
            for (struct gitem *i = gtalks ? gtalks->first : 0; i; i = i->next) assert(i->file || (i->state <= G_NONE && !i->size && !i->path && !i->owner));
        }
        if (gtalks) assert(gtalks->count <= GROUP_KEEP && gtalks->outs <= GROUP_OUTS);
    }
    t->used = 0, group_tick(); /* the network goes, and everything it had */
    printf("group: 3000000 packets, %d of a stranger, nothing kept: %s\n", in, gtalks ? "NO" : "yes");
    printf("group files: %d offered, %d taken back, %d fetched, %d dropped, %d filed, %d places\n", fine[0], fine[1], fine[2], fine[3], fine[4], fine[5]);
    for (int i = 0; i < 6; i++) assert(fine[i] > 100);
    return !!gtalks;
}
