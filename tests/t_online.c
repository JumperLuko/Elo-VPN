/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* When a friend that comes online is announced, with a clock of its own. */
#define main elod_main
#include "../src/elod.c"
#undef main
static int bad, tv[2];
static char said[4096];
static const char *run(int64_t ms) /* what the tray hears while that time goes by */
{
    int64_t end = now + ms;
    *said = 0;
    while (now < end) {
        int64_t next = online_tick();
        now = next < end ? next > now ? next : now + 1 : end;
        if (now == end) online_tick();
    }
    ssize_t n = recv(tv[1], said, sizeof said - 1, MSG_DONTWAIT);
    said[n > 0 ? n : 0] = 0;
    return said;
}
static void ok(const char *what, int v) { bad += !v, printf("%s online: %s  %s\n", v ? "PASS" : "FAIL", what, *said ? said : "-"); }
static void up(int i) { peers[i].state = S_UP, friend_up(&peers[i]); }
static void lost(int i) { peers[i].state = S_SEARCH, peers[i].seen_up = now; }
int main(void)
{
    for (int i = 0; i < MAX_CLIENTS; i++) clients[i].fd = -1;
    socketpair(AF_UNIX, SOCK_STREAM, 0, tv), clients[0].fd = tv[0], clients[0].tray = 1;
    now = 5000000;
    struct net *t = &nets[0];
    t->used = 1, t->state = N_MEMBER, t->n = 5, strcpy(t->name, "Friday");
    for (int i = 0; i < 5; i++) {
        memset(t->m[i], i + 2, 32), memset(peers[i].card.pub, i + 2, 32), memset(peers[i].id, i + 1, 4);
        peers[i].used = 1, snprintf(peers[i].card.name, NAME_MAX_LEN, "p%d", i);
    }
    run(1000), is_on = have4 = 1, run(3000), up(0), up(1), ok("quiet after connecting", !*run(5000));
    run(60000), up(2), ok("one", !strcmp(run(5000), "online 1 1 03030303\tp2\tFriday\n"));
    lost(2), run(90000), up(2), ok("back within two minutes: nothing", !*run(5000));
    lost(2), run(130000), up(2), ok("back later: again", !!*run(5000));
    for (int i = 0; i < 5; i++) lost(i);
    run(200000);
    for (int i = 0; i < 5; i++) up(i), run(200);
    ok("five in a moment: one notice", !strcmp(run(9000), "online 1 5 05050505\tp0, p1, p2…\t\n"));
    lost(3), run(200000), up(3), run(300), lost(3), ok("gone before it was said: nothing", !*run(5000));
    have4 = 0, run(1000), lost(4), run(200000), have4 = 1, run(1000), up(4), ok("quiet after the Internet came back", !*run(5000));
    run(100000), lost(4), now += 3600000, online_tick(), up(4), ok("quiet after this PC slept", !*run(5000));
    run(100000), lost(4), run(130000), tell_online = 0, up(4), ok("turned off: only for the sound", !strcmp(run(5000), "online 0 1 05050505\tp4\tFriday\n"));
    tell_online = 1, t->mute = 1, run(100000), lost(4), run(130000), up(4), ok("a network without notices", !*run(5000));
    struct net *o = &nets[1];
    o->used = 1, o->state = N_MEMBER, o->n = 1, strcpy(o->name, "Work"), memcpy(o->m[0], peers[4].card.pub, 32);
    run(100000), lost(4), lost(3), run(130000), up(4), up(3), ok("who is in another one too: with its name", !strcmp(run(5000), "online 1 1 05050505\tp4\tWork\n"));
    o->used = t->mute = 0;
    is_on = 0, run(1000), is_on = 1, run(1000), lost(1), run(20000), up(1), ok("quiet after connecting again", !*run(5000));
    /* every friend shows a screen: the state has room for them */
    char g[2400];
    for (int i = 0; i < MAX_PEERS; i++) peers[i].used = 1, peers[i].seat_flags = G_SHARE | (i < 8 ? G_CALL : 0), peers[i].seat_until = now + 9999, memcpy(peers[i].seat_net, t->id, 8);
    *said = 0;
    int n = group_status(t, g, sizeof g), k = 0;
    for (char *c = g; (c = strstr(c, "\"key\"")); c++) k++;
    ok("sixteen screens at most in the state, and it fits", n < (int)sizeof g && (int)strlen(g) == n && k == GROUP_SCREENS && !strcmp(g + n - 2, "]}"));
    /* Properties follow the tunnel, not the last attempted address. */
    struct peer *p = &peers[0];
    port = 28000, p->state = S_UP, p->cur_kind = K_MAPPED;
    ep_parse(&p->cur, "192.0.2.20", 40000), p->w_ep = p->cur;
    ep_parse(&mapped, "192.0.2.10", 32100), strcpy(map_how, "PCP");
    struct path_info path = path_info(p);
    ok("mapped destination alone says nothing about our router", !strcmp(path.method, "mapped") && !*path.mapping);
    p->outside = mapped, p->cur_kind = K_PREDICT, path = path_info(p);
    ok("predicted port and matching local mapping", !strcmp(path.method, "predict") && !strcmp(path.mapping, "PCP") && path.observed == 32100);
    p->alt = 42000, p->alt_ep = p->cur, path = path_info(p);
    ok("alternate port", path.local == 42000 && path.remote == 40000 && !strcmp(path.method, "multi"));
    p->w_ep.port++, path = path_info(p);
    ok("roaming clears old method and ports", !strcmp(path.method, "roam") && path.local == port && path.remote == 40001 && !path.observed && !*path.mapping);
    ep_parse(&p->w_ep, "2001:db8::1", 500), path = path_info(p);
    ok("IPv6 port 500", !strcmp(path.method, "ipv6-500") && path.remote == 500);
    p->state = S_TRY, p->moving = 1, path = path_info(p);
    ok("unconfirmed path has no ports", !strcmp(path.method, "checking") && !path.local && !path.remote);
    return bad;
}
