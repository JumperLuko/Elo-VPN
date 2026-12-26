/* What the friends of a network can send for its group: any bytes, from a
 * member and from somebody who is not one. Built with the sanitizers. */
#define main elod_main
#include "../src/elod.c"
#undef main
#include <assert.h>
int main(void)
{
    static uint8_t b[2048];
    int in = 0;
    srand(7);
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
    for (int n = 0; n < 3000000; n++) {
        struct peer *p = &peers[rand() % 3];
        int len = rand() % 4 ? 18 + rand() % 40 : rand() % 1400;
        static const char ops[] = "TPMAatPT";
        for (int i = 0; i < len; i++) b[i] = (uint8_t)(rand() % 3 ? rand() % 4 : rand());
        b[0] = 'G', b[1] = rand() % 50 ? (uint8_t)ops[rand() % 8] : (uint8_t)rand();
        if (rand() % 20) memcpy(b + 2, t->id, 8);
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
        if (gtalks) assert(gtalks->count <= GROUP_KEEP && gtalks->outs <= GROUP_OUTS);
    }
    t->used = 0, group_tick(); /* the network goes, and everything it had */
    printf("group: 3000000 packets, %d of a stranger, nothing kept: %s\n", in, gtalks ? "NO" : "yes");
    return !!gtalks;
}
