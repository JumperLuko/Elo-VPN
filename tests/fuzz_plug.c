/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What friends can send about the plugins, and nonsense from the window: any
 * bytes, also from somebody who was not admitted. Built with the sanitizers. */
#include <unistd.h>
#define main elod_main
#define fork() 1 /* no firewall here */
#include "../src/elod.c"
#undef main
#undef fork
#include <assert.h>
static int found, lost, opened, s[2];
static uint8_t knows[256][256]; /* what the window knows: tag, friend */
static void hear(void)          /* every line has to be news */
{
    static char b[65536];
    ssize_t k = read(s[1], b, sizeof b - 1);
    if (k <= 0) return;
    assert(k < (ssize_t)sizeof b - 1 && b[k - 1] == '\n'), b[k] = 0;
    for (char *l = strtok(b, "\n"); l; l = strtok(0, "\n")) {
        unsigned t, id, has, first;
        if (!strncmp(l, "door ", 5)) { assert(sscanf(l + 5, "%2x%*14s %2x", &t, &id) == 2 && knows[t][id]), opened++; continue; }
        assert(sscanf(l, "plug %2x%*14s %2x%*6s %u %u", &t, &id, &has, &first) == 4 && knows[t][id] != has);
        knows[t][id] = (uint8_t)has, *(has ? &found : &lost) += 1;
    }
}
int main(void)
{
    static uint8_t b[2048];
    srand(7), signal(SIGPIPE, SIG_IGN);
    for (int i = 0; i < MAX_CLIENTS; i++) clients[i].fd = -1;
    now = 100000, is_on = 1;
    memset(pub, 1, 32), memset(my_id, 3, 4), strcpy(my_name, "me");
    for (int i = 0; i < 4; i++) { /* the last one was not admitted */
        peers[i].used = 1, peers[i].state = S_UP, peers[i].group = 1, peers[i].admitted = i < 3;
        memset(peers[i].card.pub, i + 2, 32), memset(peers[i].id, i * 2 + 1, 4), snprintf(peers[i].card.name, NAME_MAX_LEN, "p%d", i);
    }
    assert(!socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, s));
    struct client *w = &clients[0];
    w->fd = s[0], w->watch = 1;
    for (int n = 0; n < 2000000; n++) {
        assert(w->fd == s[0]);
        struct peer *p = &peers[rand() % 4];
        int len = rand() % 4 ? 4 + 8 * (rand() % 5) : rand() % 300;
        for (int i = 0; i < len; i++) b[i] = (uint8_t)(rand() % 3 ? rand() % 4 : rand());
        b[0] = rand() % 4 ? 'Q' : 'q';
        for (int k = 0; 12 + 8 * k <= len; k++) memset(b + 4 + 8 * k, rand() % 6, 8); /* a few tags, so that they meet */
        if (b[0] == 'q' && rand() % 4) len = 27, memset(b + 1, rand() % 6, 8);
        if (b[0] == 'Q' && rand() % 20) b[3] = (uint8_t)((len - 4) / 8), b[2] = rand() % 2 ? plug.number : b[2];
        uint8_t *c = malloc((size_t)len + 1); /* a read past the end is seen */
        memcpy(c, b, (size_t)len);
        if (len) plug_in(p, c, len);
        if (p == &peers[3]) assert(!plugs[3].has);
        free(c);
        now += rand() % 900;
        if (!(n % 5)) plug_tick();
        if (!(n % 50)) { /* the window */
            char l[400] = "";
            if (rand() % 3) {
                for (int i = rand() % 5, from = rand(); i; i--) { uint8_t t[8]; char h[17]; memset(t, (from % 6 + i) % 6, 8), plug_hex(h, t, 8), sprintf(l + strlen(l), "%s%s", *l ? " " : "", h); }
                if (*l && !(rand() % 9)) l[rand() % (int)strlen(l)] = "xX,/\n"[rand() % 5];
                hear();
                if (!plug_list(w, l)) for (int t = 0; t < 256; t++) { /* what it turned off, it forgets */
                    int on = 0;
                    for (int i = 0; i < plug.n; i++) on |= plug.tag[i][0] == t;
                    if (!on) memset(knows[t], 0, sizeof knows[t]);
                }
            } else {
                snprintf(l, sizeof l, "0%d0%d0%d0%d0%d0%d0%d0%d 0%d0%d0%d0%d %d abababababababababababababababab", 1, 1, 1, 1, 1, 1, 1, 1, 5, 5, 5, 5, rand() % 70000);
                if (!(rand() % 9)) l[rand() % (int)strlen(l)] = (char)(rand() % 90 + 33);
                plug_door(w, l);
            }
            if (!(rand() % 40)) hear(), plug_client_gone(w), memset(knows, 0, sizeof knows);
        }
        if (!(rand() % 300)) peers[rand() % 3].used ^= 1;                                           /* friends come and go */
        if (!(rand() % 300)) { int i = rand() % 3; peers[i].id[0] ^= 8; }                           /* and another one takes the place */
        hear();
    }
    printf("plugins: 2000000 packets, %d meetings, %d goodbyes, %d doors\n", found, lost, opened);
    assert(found && lost && opened);
    /* a friend that hears nothing for a long time is still asked now and then,
     * and no longer once nothing is on here */
    plug_client_gone(w), memset(plugs, 0, sizeof plugs), peers[0].used = 1;
    assert(!plug_list(w, "0101010101010101"));
    for (int i = 0; i < 1200; i++) now += 500, plug_tick();
    assert(plugs[0].known && plugs[0].next > now && plugs[0].next <= now + 60000);
    assert(!plug_list(w, ""));
    for (int i = 0; i < 1200; i++) now += 500, plug_tick();
    assert(!plugs[0].known && !plugs[0].next);
    return 0;
}
