/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c, after passage.h and after onion.h. The mode Ultra: all
 * that goes between the friends goes inside the network of Tor, and nobody in a
 * network learns the address of this PC, the friends included.
 *
 * It is another profile, with a key, a name, a photo and networks of its own, in
 * a state file of its own ("<state>.ultra"). Only one is in use, and a file
 * beside them ("<state>.mode") says which. Changing it starts the service again
 * in the same process, so nothing of one is in the memory of the other.
 *
 * The way to a friend is the one over TCP that elod.c has for networks without
 * UDP, and the stream comes from tor: each pair of friends has a place inside
 * Tor, see onion_pair(). One waits there, the other one calls. When tor ends the
 * friends are gone, and nothing else is tried. Two locks see to that:
 *
 *   Here: no datagram, no call over TCP and no question to DNS leaves, and
 *   WireGuard only gets addresses of this very PC.
 *   In the firewall: what comes from the port of WireGuard, and what this service
 *   sends that is not TCP (tor is TCP), is thrown away when it is for outside.
 *   The same for packets of friends to another address of this PC, and for what
 *   this PC sends to them from another address: it would say which one it has.
 *
 * What cannot keep the promise, or is too slow in there, is off: see ultra_no().
 * It does not hide that this PC uses Tor, and it is not a promise of anonymity. */
#ifndef ULTRA_LOCKS
#define ULTRA_LOCKS
#ifndef USER_NET
#define ULTRA_ROOM 2600
static size_t ultra_nft(char *b, size_t cap, size_t n)
{
    uint8_t a[16];
    if (!ultra) return n;
    addr6(my_id, a);
    ADD(" chain ultra_out { type filter hook output priority filter + 20; policy accept;\n"
        "  oifname \"lo\" accept\n"
        "  udp sport %d drop\n  tcp sport %d drop\n", port, port);
    if (geteuid()) ADD("  oifname != { \"" IF_NET "\", \"" IF_WG "\" } meta skuid %u meta l4proto != tcp drop\n", (unsigned)geteuid()); /* root has other programs too */
    /* names of this PC go out by themselves, as the ones of Avahi, and would tell the friends who this is */
    ADD("  oifname \"" IF_NET "\" fib daddr type { broadcast, multicast } drop\n"
        "  oifname \"" IF_NET "\" ip saddr != %s drop\n"
        "  oifname \"" IF_NET "\" ip6 saddr != %s drop\n }\n", ip4s(my_ip), ip6s(my_id));
    ADD(" chain ultra_in { type filter hook input priority filter - 20; policy accept;\n"
        "  iifname \"lo\" accept\n"
        "  udp dport %d drop\n  tcp dport %d drop\n"
        "  iifname \"" IF_NET "\" ip daddr != %s drop\n"
        "  iifname \"" IF_NET "\" ip6 daddr != %s drop\n", port, port, ip4s(my_ip), ip6s(my_id));
    ADD("  iifname != \"" IF_NET "\" ip daddr %s drop\n"
        "  iifname != \"" IF_NET "\" ip6 daddr %s drop\n }\n"
        " chain ultra_on { type filter hook forward priority filter - 20; policy accept;\n"
        "  iifname \"" IF_NET "\" drop\n  oifname \"" IF_NET "\" drop\n }\n", ip4s(my_ip), ip6s(my_id));
    return n;
}
#endif
#else
static char ultra_home[512]; /* the state file of the other profile, the common one */
static int ultra_again, ultra_had;
static void ultra_file(char *o, size_t n, const char *what) { snprintf(o, n, "%s.%s", ultra_home, what); }
/* before the state is read */
static void ultra_pick(void)
{
    char f[540];
    snprintf(ultra_home, sizeof ultra_home, "%.500s", state_path), ultra_file(f, sizeof f, "mode");
    ultra = !access(f, F_OK);
    if (!ultra && errno != ENOENT) say("cannot read %s: %s", f, strerror(errno)), exit(1); /* not the common one in its place */
    ultra_file(f, sizeof f, "ultra"), ultra_had = !access(f, F_OK);
    if (ultra) snprintf(state_path, sizeof state_path, "%.511s", f);
}
/* and after that: whatever the file says */
static void ultra_start(void)
{
    if (!ultra) return;
    lan_on = meet_on = carry_on = door_on = onion_on = past_on = passage_open = 0;
    say("Ultra: everything goes over Tor");
}
static int ultra_write(const char *what, const char *text)
{
    char f[540], tmp[560];
    ultra_file(f, sizeof f, what), snprintf(tmp, sizeof tmp, "%s.new", f);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600), bad = fd < 0;
    size_t n = strlen(text);
    if (!bad) bad = write(fd, text, n) != (ssize_t)n || fsync(fd), bad |= close(fd);
    return bad || rename(tmp, f) ? -1 : 0;
}
/* ultra on [NAME] | ultra off. The name is for the first time: the one of every day would say who this is */
static const char *ultra_order(const char *l)
{
    int on = !strncmp(l, "on", 2) && (!l[2] || l[2] == ' ');
    char f[540], name[200] = "", text[240];
    if (!on && strcmp(l, "off")) return "command";
    if (on == ultra) return NULL;
    if (on && !tor_exe()) return "tor";
    if (on && !ultra_had) {
        if (l[2]) snprintf(name, sizeof name, "%.190s", l + 3), name_clean(name);
        if (!*name) return "name";
        snprintf(text, sizeof text, "on 1\nname %s\n", name);
        if (ultra_write("ultra", text)) return "save";
        ultra_had = 1;
    }
    ultra_file(f, sizeof f, "mode");
    if (on ? ultra_write("mode", "ultra\n") : unlink(f)) return "save";
    ultra_again = quitting = 1;
    return NULL;
}
/* The service begins again, as another profile: the same process, and the same
 * socket when it is the one of systemd. */
static void ultra_end(char **argv)
{
    if (!ultra_again) return;
    int fd;
    while ((fd = open("/dev/null", O_RDWR)) >= 0 && fd < 3) {} /* 0, 1 and 2 are of nobody else */
    if (fd > 2) close(fd);
    tor_down();
    if (lsock == 3 && getenv("LISTEN_FDS")) fcntl(3, F_SETFD, 0);
    execv("/proc/self/exe", argv);
    say("cannot start again: %s", strerror(errno)), exit(1);
}
/* The orders that do not go with this mode: what gets out by another way, what
 * stays written, and what does not work with half a second to the friend and
 * back. 0: this one does. */
static const char *ultra_no(const char *what, const char *arg)
{
    static const char *const off[] = {"invite", "confirm", "finish", "domain", "tor", "forward", "passage", "relay_max", "share", "control", "voice", "gcall", "gshare", "plugin", "plugins", 0},
                      *const on[] = {"lan", "meet", "relay", "router", "trust", 0}; /* turning them off is fine */
    if (!ultra) return 0;
    for (int i = 0; off[i]; i++) if (!strcmp(what, off[i])) return "ultra";
    for (int i = 0; on[i]; i++) if (!strcmp(what, on[i]) && strcmp(arg, "0")) return "ultra";
    return !strcmp(what, "history") && !strcmp(arg, "on") ? "ultra" : 0;
}
/* a message of a friend that is for one of them */
static int ultra_deaf(uint8_t kind) { return ultra && strchr("TQqXYWw", kind) && kind; }

/* ---- the way to each friend. A missing one is called again and again, less often with time */
static int64_t ultra_rest(const struct peer *p)
{
    int64_t gone = now - olost[p - peers].since;
    return !p->admitted ? 30000 : gone < 600000 ? ONION_AGAIN : gone < ONION_DAY ? 60000 : 180000;
}
static int ultra_plan(int64_t *next)
{
    static const uint8_t none[8];
    int missing = 0;
    for (int i = 0; i < MAX_PEERS; i++) if (peers[i].used) {
        struct peer *p = &peers[i];
        struct olost *o = &olost[i];
        if (memcmp(o->id, p->id, 4)) *o = (struct olost){0}, memcpy(o->id, p->id, 4);
        if (!p->admitted && !onion_asks(p)) continue;
        if (onion_waits(p)) { uint8_t id[17] = {3}; memcpy(id + 1, p->id, 4), ohost_want(id, p->kp, p); continue; } /* also while it is here: it may have to call again */
        int has = 0;
        for (int k = 0; k < MAX_TCP; k++) has |= tcps[k].fd >= 0 && tcps[k].peer == i;
        if (online(p)) { o->since = o->dial = 0, o->tries = 0; continue; }
        if (!o->since) o->since = now;
        missing = 1;
        if (tor.state != TOR_READY || !ready || !have_card || has || ostream_of(p->id, none)) continue;
        uint8_t k[64], at[32];
        onion_pair(p, k, at), crypto_wipe(k, 64), onion_call(&o->dial, &o->tries, at, p->id, 0);
    }
    if (missing && now + 1000 < *next) *next = now + 1000;
    return 1; /* and tor stays, for the ones that call */
}
/* tor got to the place where this friend waits: from here on it is a way as any over TCP */
static int ultra_take(struct ostream *s, struct peer *p)
{
    if (!ultra || !p || memcmp(s->net, (uint8_t[8]){0}, 8)) return 0;
    int c = s->len ? -1 : tcp_slot(s->fd, (int)(p - peers));
    if (s->len) close(s->fd);
    s->stage = 0, s->since = 0, s->uid++, olost[p - peers].dial = now + ultra_rest(p);
    if (c >= 0) tcp_events(c, 1), dbg("%s: a way inside Tor", p->card.name);
    return 1;
}
static void ultra_accept(void)
{
    int strange = 0;
    for (int i = 0; i < MAX_TCP; i++) strange += tcps[i].fd >= 0 && tcps[i].peer < 0;
    for (int fd; tor.way >= 0 && (fd = accept4(tor.way, 0, 0, SOCK_CLOEXEC | SOCK_NONBLOCK)) >= 0;) {
        int c = strange++ < 8 ? tcp_slot(fd, -1) : (close(fd), -1);
        if (c >= 0) tcp_events(c, 0);
    }
}
/* A friend that lost its way calls again before this side knows: the new one takes over. */
static void own_way(struct peer *p, int c)
{
    int was = p->tc;
    if (!ultra || !p->over_tcp || was < 0 || was == c || tcps[c].dialed) return;
    p->tc = c, tcps[c].up = 1, tcp_close(was);
}
static void ultra_json(char *b, size_t cap, size_t *at)
{
    size_t n = *at;
    ADD(",\"ultra\":{\"on\":%s,\"had\":%s}", ultra ? "true" : "false", ultra_had ? "true" : "false"), *at = n;
}
#endif
