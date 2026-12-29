/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The plugin Access: whatever a friend sends, no port opens, and what Elo gets
 * from it is a page or a line that it can take. */
#define main access_main
#include "../plugins/access/access.c"
#undef main
static uint32_t seed = 1;
static uint32_t any(uint32_t n) { return seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5, seed % n; }
static void must(int ok, const char *what)
{
    if (ok) return;
    fprintf(stderr, "FAIL access: %s\n", what), exit(1);
}
int main(void)
{
    static const char *const words[] = {"1a ", "1c ", "1y ", "1n ", "1o ", "tcp/", "udp/", "both/", "22", "65535", "65536", "0", "-", ",", " ", ";", "@", "60", "10080", "99999999999999999999", "\n", "|", "%s%n", "x", "\xc3\xa9", "1"};
    static struct rule r[AT_ONCE];
    char dir[] = "/tmp/elo-access.XXXXXX", l[4100], key[65] = "";
    int out = dup(1), none = open("/dev/null", O_WRONLY);
    must(mkdtemp(dir) && !chdir(dir) && dup2(none, 1) == 1, "a folder");
    for (int i = 0; i < 64; i++) strcat(key, "a");
    must(parse(" 22, 7000 - 7010;80", TCP, r) == 3 && r[1].lo == 7000 && r[1].hi == 7010 && r[2].lo == 80 && r[2].proto == TCP, "ports as people write them");
    static const char *const wrong[] = {"", "0", "65536", "5-2", "1-2-3", "-5", "80 90 x", "tcp/", "80,,a", "1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17", "99999999999999999999"};
    for (size_t i = 0; i < sizeof wrong / sizeof *wrong; i++) must(parse(wrong[i], BOTH, r) < 0, wrong[i]);
    strcpy(l, "go"), line(l);
    strcpy(l, "friend 1a2b3c4d Bob"), line(l), strcpy(l, "nets 1a2b3c4d 11111111"), line(l);
    snprintf(l, sizeof l, "open friend 1a2b3c4d %s 10.66.1.2 Bob", key), line(l);
    struct mate *m = mate("1a2b3c4d", 0);
    must(m && !strcmp(p.key, key) && !strcmp(p.address, "10.66.1.2") && !strcmp(p.name, "Bob"), "the page of a friend");
    changed = 0;
    for (int i = 0; i < 300000; i++) {
        *l = 0;
        if (any(4)) strcpy(l, words[any(5)]);
        for (int k = (int)any(any(20) ? 9 : 700); k--;) strcat(l, words[any(sizeof words / sizeof *words)]);
        if (!any(8) && *l) l[any((uint32_t)strlen(l))] = (char)(1 + any(255));
        hear(m, l), draw();
        must(!ng && !changed, l);
        must(strlen(m->theirs) < sizeof m->theirs && !strchr(m->theirs, '\n') && !strchr(m->his.ports, '\n') && (!m->his.n || parse(m->his.ports, BOTH, r) > 0), l);
        if (!any(50)) m->mine = (struct ask){.n = 1 + any(99), .state = WAITS, .ports = "tcp/22"};
    }
    /* a yes is only for the request that is on the page */
    hear(m, "1a 7 60 tcp/22"), strcpy(l, "press yes-6"), line(l), must(!ng, "a yes to another request");
    strcpy(l, "press yes-7"), line(l), must(ng == 1 && !g[0].net && g[0].r.lo == 22 && g[0].until && !m->his.n, "a yes");
    changed = 0, save(), ng = 0, load(), must(ng == 1 && g[0].r.lo == 22 && !strcmp(g[0].who, key) && !strcmp(g[0].name, "Bob"), "saved");
    g[0].until = now() - 1, save(), ng = 0, load(), must(!ng, "what ended while it was off");
    hear(m, "1a 8 0 tcp/23"), strcpy(l, "press no-8"), line(l), hear(m, "1a 9 0 tcp/23"), must(!ng && !m->his.n, "a no lasts for a while");
    /* it does not go over what it holds */
    for (int i = 1; i < 90; i++) r[0] = (struct rule){TCP, i, i}, must(give(1, "11111111", "11111111", "Net", r, 1, 0) == (i <= MOST), "64 ports");
    p.open = 1, draw(), lend(), tell_open(m), must(ng == MOST, "all of them");
    unlink("ports"), must(!chdir("/") && !rmdir(dir), "the folder is left clean");
    dprintf(out, "PASS access: 300000 messages of a friend open nothing\n");
    return 0;
}
