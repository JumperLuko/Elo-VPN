/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c, after access.h. Ports of this PC that go on to another.
 *
 * Nothing passes through this PC to another network: see firewall(). Here the
 * person says one port and one place where it goes, and who may use it:
 *   - friends: everybody, one of them, or a network. It listens on the address
 *     of Enlace, and the firewall lets in exactly who the rule says;
 *   - the PCs of another network of this one, as 192.168.0.0/24: the home, the
 *     one of containers, the one of Elo. It listens on the address that this PC
 *     has there, and on no other, and only who is in that network gets in: the
 *     card of a server has the whole Internet behind it. In another house, with
 *     other numbers, it waits.
 * The connection ends here and another one begins, so this PC routes nothing,
 * and whoever is at the other end only sees this PC.
 *
 * The bytes go through a process for each rule: this same program once more,
 * without the key and without permissions, in rust/src/forward.rs. The sockets
 * that listen are opened here, before the firewall opens: when the port is of
 * another program the rule does not work, and that one is not opened to anybody.
 * Without a rule that is on, nothing of this runs. Friends need nothing new. */
enum { FORWARDS = 16, FWD_PORTS = 64, FWD_LOW = 1024, FWD_USERS = 64, T_FORWARD = 97 /* only wakes the service, as T_LOOK */ };
enum { FWD_OFF, FWD_WAIT, FWD_BUSY, FWD_FAIL, FWD_RUN };
static struct fwd {
    int used, id, on, inside; /* inside: the person knows that it is a port that only this PC reaches */
    char from;                /* 'a' all friends, 'p' a friend, 'n' a network of friends, 'c' another network of this PC */
    uint8_t who[32];
    uint32_t net, mask;       /* of 'c' */
    struct rule r;
    uint32_t ip;
    uint16_t port;
    int64_t until;            /* by the clock on the wall; 0 = it does not end */
    int mins;                 /* the limit that was chosen: the same again when it is turned on again */
    /* and now */
    int state, fd, last, n;
    pid_t pid;
    uint32_t at;              /* the address where it listens */
    int64_t again;
    struct { uint32_t ip; int n; } by[FWD_USERS];
} fwds[FORWARDS];
static int nfwds, fwd_stale; /* the firewall is not what the rules say */
#ifndef _WIN32
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/mman.h>

/* the card with an address in this network, and the address */
static uint32_t fwd_card(uint32_t net, uint32_t mask, char name[IF_NAMESIZE])
{
    struct ifaddrs *all = 0;
    uint32_t at = 0;
    if (getifaddrs(&all)) return 0;
    for (struct ifaddrs *i = all; i && !at; i = i->ifa_next)
        if (i->ifa_addr && i->ifa_netmask && i->ifa_addr->sa_family == AF_INET && i->ifa_flags & IFF_UP && ntohl(((struct sockaddr_in *)i->ifa_netmask)->sin_addr.s_addr) == mask) {
            uint32_t a = ntohl(((struct sockaddr_in *)i->ifa_addr)->sin_addr.s_addr);
            if ((a & mask) == net) at = a, snprintf(name, IF_NAMESIZE, "%s", i->ifa_name);
        }
    return freeifaddrs(all), at;
}
static int fwd_who_there(const struct fwd *f)
{
    if (f->from == 'p') return known_friend(f->who) || blocked(f->who);
    for (int k = 0; k < MAX_NETS && f->from == 'n'; k++) if (nets[k].used && !memcmp(nets[k].id, f->who, 8)) return 1;
    return f->from != 'n';
}
static uint32_t fwd_place(const struct fwd *f, char name[IF_NAMESIZE])
{
    if (f->from == 'c') return fwd_card(f->net, f->mask, name);
    snprintf(name, IF_NAMESIZE, IF_NET);
    return is_on ? my_ip : 0;
}
static int fwd_listen(uint32_t at, const char *card, uint16_t port_, int udp) /* or -1 and errno */
{
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(port_), .sin_addr.s_addr = htonl(at)};
    int one = 1, fd = socket(AF_INET, (udp ? SOCK_DGRAM : SOCK_STREAM) | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0) return -1;
    /* the card too: an address alone also answers who comes by another one */
    if ((!udp && setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one)) || setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, card, (socklen_t)strlen(card)) ||
        bind(fd, (void *)&a, sizeof a) || (!udp && listen(fd, 64))) {
        int e = errno;
        return close(fd), errno = e, -1;
    }
    return fd;
}
static void fwd_stop(struct fwd *f, int state)
{
    if (f->pid > 0) {
        char c;
        ssize_t n = recv(f->fd, &c, 1, MSG_PEEK | MSG_DONTWAIT);
        if (n) kill(f->pid, SIGKILL); /* 0: it ended by itself, and the number may be of somebody else */
        waitpid(f->pid, 0, n ? 0 : WNOHANG), close(f->fd);
        fwd_stale |= f->from != 'c';
    }
    if (f->state != state || f->pid) dirty = 1;
    f->pid = 0, f->fd = -1, f->n = 0, f->last = 0, f->at = 0, f->state = state;
}
static void fwd_start(struct fwd *f)
{
    char card[IF_NAMESIZE] = "", how[96];
    int fd[2 * FWD_PORTS], n = 0, e = 0, say_[2];
    uint32_t at = fwd_place(f, card);
    f->again = now + (f->from == 'c' ? 10000 : 1000);
    if (!at) { fwd_stop(f, FWD_WAIT); return; }
    for (int p = f->r.lo; p <= f->r.hi && !e; p++) for (int udp = 0; udp < 2 && !e; udp++) if (f->r.proto & (udp ? R_UDP : R_TCP)) {
        if ((fd[n] = fwd_listen(at, card, (uint16_t)p, udp)) < 0) e = errno;
        else n++;
    }
    if (!e && socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, say_)) e = errno;
    if (e) {
        while (n) close(fd[--n]);
        if (e == EADDRINUSE) f->again = now + 10000;
        fwd_stop(f, e == EADDRINUSE ? FWD_BUSY : e == EADDRNOTAVAIL || e == ENODEV ? FWD_WAIT : FWD_FAIL);
        return;
    }
    snprintf(how, sizeof how, "--forward=%u:%d:%d:%d:%u:%u", f->ip, f->port, f->r.hi - f->r.lo + 1, f->r.proto, f->from == 'c' ? f->net : 0, f->from == 'c' ? f->mask : 0);
    pid_t pid = fork();
    if (!pid) { /* as in helper_go(): nothing of the service, neither its key nor its two permissions */
        sigset_t none;
        sigemptyset(&none), sigprocmask(SIG_SETMASK, &none, 0), prctl(PR_SET_PDEATHSIG, SIGKILL), explicit_bzero(key, sizeof key);
        prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_CLEAR_ALL, 0, 0, 0);
        int up = 4 + 2 * FWD_PORTS; /* out of the way first: one may have the number that another gets */
        for (int i = -1; i < n; i++) {
            int *x = i < 0 ? &say_[1] : &fd[i];
            if ((*x = fcntl(*x, F_DUPFD, up)) < 0) _exit(127);
        }
        dup2(say_[1], 3);
        for (int i = 0; i < n; i++) dup2(fd[i], 4 + i);
        close_range(4 + (unsigned)n, ~0u, 0);
        execve("/proc/self/exe", (char *[]){(char *)"enlaced", how, 0}, (char *[]){0});
        _exit(127);
    }
    while (n) close(fd[--n]);
    close(say_[1]);
    if (pid < 0) { close(say_[0]), fwd_stop(f, FWD_FAIL); return; }
    f->pid = pid, f->fd = say_[0], f->at = at, f->state = FWD_RUN, f->n = f->last = 0, dirty = 1, fwd_stale |= f->from != 'c';
    watch_fd(f->fd, T_FORWARD, 0, 0);
}
static void fwd_read(struct fwd *f)
{
    uint8_t b[2 + 6 * FWD_USERS + 1];
    for (ssize_t n;;) {
        if ((n = recv(f->fd, b, sizeof b, MSG_DONTWAIT)) < 0 && (errno == EAGAIN || errno == EINTR)) return;
        if (n < 2 || n != 2 + 6 * b[1]) { fwd_stop(f, FWD_FAIL), f->again = now + 2000; return; } /* it ended */
        f->last = b[0], f->n = b[1], dirty = 1;
        for (int i = 0; i < f->n; i++) f->by[i].ip = get32(b + 2 + 6 * i), f->by[i].n = b[6 + 6 * i] << 8 | b[7 + 6 * i];
    }
}
/* the other side of fwd_start, in the new process */
static int fwd_run(const char *how)
{
    unsigned ip, port_, ports, net, mask;
    int protos;
    if (sscanf(how, "%u:%u:%u:%d:%u:%u", &ip, &port_, &ports, &protos, &net, &mask) != 6) return 1;
    void *mem = mmap(0, rust_forward_room(), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) return 1;
    prctl(PR_SET_NAME, "enlace-forward", 0, 0, 0); /* in the list of processes */
    return rust_forward(mem, ip, (uint16_t)port_, (uint16_t)ports, protos, net, mask), 0;
}
#else
static void fwd_stop(struct fwd *f, int state) { f->state = state; }
static void fwd_start(struct fwd *f) { (void)f; }
static void fwd_read(struct fwd *f) { (void)f; }
static uint32_t fwd_place(const struct fwd *f, char *name) { return (void)f, (void)name, 0; }
static int fwd_who_there(const struct fwd *f) { return (void)f, 0; }
#define IF_NAMESIZE 16
#endif

/* ---- what the firewall and the friends are told: only of the ones that run */
static int fwd_open(const struct fwd *f) { return f->used && f->state == FWD_RUN; }
static void fwds_grants(void) /* the lists of a friend and of a network, in access.h */
{
    for (int i = 0; i < MAX_LISTS; i++) grants[i].f.n = 0;
    for (int i = 0; i < FORWARDS; i++) if (fwd_open(&fwds[i]) && (fwds[i].from == 'p' || fwds[i].from == 'n')) {
        struct grant *g = grant_new(fwds[i].who, fwds[i].from == 'n');
        if (g) g->f.r[g->f.n++] = fwds[i].r;
        else fwd_stop(&fwds[i], FWD_FAIL), fwds[i].again = now + 60000;
    }
    for (int i = 0; i < MAX_LISTS; i++) if (grants[i].used) grant_tidy(&grants[i]);
}
static int rules_all(struct rule r[MAX_RULES + FORWARDS]) /* the ports for everybody */
{
    memcpy(r, rules, (size_t)nrules * sizeof *r);
    int n = nrules;
    for (int i = 0; i < FORWARDS; i++) if (fwd_open(&fwds[i]) && fwds[i].from == 'a') list_add(r, &n, MAX_RULES + FORWARDS, fwds[i].r);
    return n;
}
static void fwds_sync(void) /* who is in the networks changed: what was for who left goes too */
{
    for (int i = 0; nfwds && i < FORWARDS; i++) if (fwds[i].used && !fwd_who_there(&fwds[i])) fwd_stop(&fwds[i], FWD_OFF), fwds[i].used = 0, nfwds--, dirty = 1, save_soon();
}
static int64_t fwds_tick(void)
{
    int64_t next = INT64_MAX, t = nfwds ? wall() : 0;
    char card[IF_NAMESIZE];
    if (!nfwds && !fwd_stale) return next;
    for (int i = 0; i < FORWARDS; i++) if (fwds[i].used) {
        struct fwd *f = &fwds[i];
        if (f->pid > 0) fwd_read(f);
        if (f->on && f->until && f->until <= t) f->on = 0, f->until = 0, dirty = 1, save_soon();
        if (!f->on) { if (f->state != FWD_OFF) fwd_stop(f, FWD_OFF); continue; }
        if (f->state == FWD_RUN && (f->from != 'c' ? !is_on : now >= f->again)) { /* is this PC still there? */
            f->again = now + 10000;
            if (fwd_place(f, card) != f->at) fwd_stop(f, FWD_WAIT), f->again = now;
        }
        if (f->state != FWD_RUN && (is_on || f->from == 'c') && now >= f->again) fwd_start(f);
        else if (f->state == FWD_OFF) f->state = FWD_WAIT, dirty = 1;
        if (f->state != FWD_RUN ? is_on || f->from == 'c' : f->from == 'c') next = f->again < next ? f->again : next;
        if (f->until && now + (f->until - t < 60000 ? f->until - t : 60000) < next) next = now + (f->until - t < 60000 ? f->until - t : 60000); /* somebody may set the clock */
    }
    if (fwd_stale) {
        fwds_grants();
        if (is_on && firewall()) next = now + 5000 < next ? now + 5000 : next, fwd_stale = 1;
        else fwd_stale = 0;
    }
    return next;
}

/* ---- orders, and the disk */
static struct fwd *fwd_new(void)
{
    int id = 1;
    for (int i = 0; i < FORWARDS; i++) if (fwds[i].used && fwds[i].id >= id) id = fwds[i].id + 1;
    for (int i = 0; i < FORWARDS; i++) if (!fwds[i].used) return fwds[i] = (struct fwd){.used = 1, .id = id, .fd = -1}, nfwds++, &fwds[i];
    return 0;
}
static int fwd_good(const struct fwd *f, const char **err)
{
    uint32_t a = f->ip >> 24;
    *err = f->r.lo < FWD_LOW ? "fwd_low" : f->r.hi - f->r.lo >= FWD_PORTS ? "fwd_many" : !f->port || f->port + (f->r.hi - f->r.lo) > 65535 ? "port"
        : !a || a >= 224 || f->ip >> 17 == (198u << 24 | 18u << 16) >> 17 || f->ip == my_ip ? "fwd_place" : a == 127 && !f->inside ? "fwd_inside" : 0;
    return !*err;
}
static int fwd_net(const char *s, struct fwd *f) /* 192.168.0.0/24 */
{
    unsigned a, b, c, d, l;
    int end = 0;
    if (sscanf(s, "%u.%u.%u.%u/%u%n", &a, &b, &c, &d, &l, &end) != 5 || s[end] || a > 255 || b > 255 || c > 255 || d > 255 || l < 8 || l > 30) return 0;
    f->mask = ~0u << (32 - l), f->net = (a << 24 | b << 16 | c << 8 | d) & f->mask, f->from = 'c';
    return 1;
}
/* add PORTS[@MINUTES] IP:PORT[!] all|WHO|192.168.0.0/24 */
static const char *fwd_add(char *l)
{
    char *to = strchr(l, ' '), *who = to ? strchr(to + 1, ' ') : 0;
    struct rule r[MAX_RULES];
    struct fwd f = {.on = 1, .fd = -1};
    unsigned a, b, c, d, p;
    long minutes = 0;
    int net = 0, end = 0;
    const char *err = 0;
    if (!who) return "command";
    *to++ = 0, *who++ = 0;
    if (minutes_of(l, &minutes)) return "command";
    if (parse_rules(l, r) != 1) return "port";
    if (sscanf(to, "%u.%u.%u.%u:%u%n", &a, &b, &c, &d, &p, &end) != 5 || a > 255 || b > 255 || c > 255 || d > 255 || p > 65535 || (to[end] && strcmp(to + end, "!"))) return "fwd_place";
    f.r = r[0], f.ip = a << 24 | b << 16 | c << 8 | d, f.port = (uint16_t)p, f.inside = to[end] == '!', f.mins = (int)minutes, f.until = minutes ? wall() + minutes * 60000 : 0;
    if (!fwd_good(&f, &err)) return err;
    if (!strcmp(who, "all")) f.from = 'a';
    else if (fwd_net(who, &f)) { if (!((f.net ^ my_ip) & f.mask) || f.net >> 24 == 127) return "fwd_place"; }
    else if ((err = access_to(who, f.who, &net))) return err;
    else f.from = net ? 'n' : 'p';
    struct fwd *x = fwd_new();
    if (!x) return "fwd_full";
    f.used = 1, f.id = x->id, *x = f, fwds_tick();
    if (x->state == FWD_BUSY) return fwd_stop(x, FWD_OFF), x->used = 0, nfwds--, "fwd_busy";
    return save_state(), dirty = 1, NULL;
}
/* forward add ... | on ID [MINUTES] | off ID | del ID */
static const char *fwd_order(char *l)
{
    if (!strncmp(l, "add ", 4)) return fwd_add(l + 4);
    char what[8];
    int id;
    long minutes = -1;
    if (sscanf(l, "%7s %d %ld", what, &id, &minutes) < 2 || (minutes < 0 && minutes != -1) || minutes > 65535) return "command";
    for (int i = 0; i < FORWARDS; i++) if (fwds[i].used && fwds[i].id == id) {
        struct fwd *f = &fwds[i];
        if (!strcmp(what, "on")) minutes = f->mins = minutes < 0 ? f->mins : (int)minutes, f->on = 1, f->again = 0, f->until = minutes ? wall() + minutes * 60000 : 0;
        else if (!strcmp(what, "off")) f->on = 0, f->until = 0;
        else if (!strcmp(what, "del")) fwd_stop(f, FWD_OFF), f->used = 0, nfwds--;
        else return "command";
        fwds_tick(), save_state(), dirty = 1;
        if (f->used && f->on && f->state == FWD_BUSY) return "fwd_busy"; /* it is tried again by itself */
        return NULL;
    }
    return "unknown";
}
static void fwds_save(FILE *f)
{
    for (int i = 0; i < FORWARDS; i++) if (fwds[i].used) {
        const struct fwd *x = &fwds[i];
        fprintf(f, "forward %d %d %c %d %d %d %u %d %lld %d %d ", x->id, x->on, x->from, x->r.proto, x->r.lo, x->r.hi, x->ip, x->port, (long long)x->until, x->mins, x->inside);
        if (x->from == 'c') fprintf(f, "%u %u", x->net, x->mask);
        else if (x->from != 'a') hex(f, x->who, 32);
        fputs("\n", f);
    }
}
static int fwd_load(const char *l)
{
    struct fwd f = {.used = 1, .fd = -1};
    int at = 0, proto, lo, hi, port_;
    long long until;
    const char *err;
    if (strncmp(l, "forward ", 8)) return 0;
    l += 8;
    if (sscanf(l, "%d %d %c %d %d %d %u %d %lld %d %d %n", &f.id, &f.on, &f.from, &proto, &lo, &hi, &f.ip, &port_, &until, &f.mins, &f.inside, &at) != 11 || f.mins < 0 || f.mins > 65535 || !at || proto < R_TCP || proto > R_BOTH || lo < 1 || hi < lo || hi > 65535 || port_ < 1 || port_ > 65535) return 1;
    l += at, f.r = (struct rule){(uint8_t)proto, (uint16_t)lo, (uint16_t)hi, 0}, f.port = (uint16_t)port_, f.until = until, f.on = f.on == 1;
    if (f.from == 'c' ? sscanf(l, "%u %u", &f.net, &f.mask) != 2 : f.from == 'p' || f.from == 'n' ? unhex(&l, f.who, 32) != 32 : f.from != 'a') return 1;
    if (!fwd_good(&f, &err)) return 1;
    struct fwd *x = fwd_new();
    if (x) *x = f;
    return 1;
}
static size_t fwds_room(void) { return 40 + (size_t)nfwds * (300 + FWD_USERS * 40); }
static void fwds_json(char *b, size_t cap, size_t *at)
{
    static const char *const states[] = {"off", "wait", "busy", "fail", "run"};
    size_t n = *at;
    char t[24];
    ADD(",\"forwards\":[");
    for (int i = 0, k = 0; i < FORWARDS; i++) if (fwds[i].used) {
        const struct fwd *f = &fwds[i];
        rule_text(t, f->r);
        ADD("%s{\"id\":%d,\"on\":%s,\"state\":\"%s\",\"ports\":\"%s\",\"to\":\"%s\",\"port\":%d,\"from\":\"%s\",\"who\":\"", k++ ? "," : "", f->id, f->on ? "true" : "false", states[f->state], t, ip4s(f->ip), f->port,
            f->from == 'a' ? "all" : f->from == 'p' ? "friend" : f->from == 'n' ? "net" : "card");
        if (f->from == 'c') ADD("%s/%d", ip4s(f->net), __builtin_popcount(f->mask));
        else if (f->from == 'n') for (int m = 0; m < 8; m++) ADD("%02x", f->who[m]);
        else if (f->from == 'p') {
            uint8_t h[32];
            crypto_blake2b(h, 32, f->who, 32), ADD("%02x%02x%02x%02x", h[0], h[1], h[2], h[3]);
        }
        ADD("\",\"at\":\"%s\",\"until\":%lld,\"answers\":%s,\"by\":[", f->at ? ip4s(f->at) : "", (long long)f->until / 1000, f->last == 1 ? "true" : f->last ? "false" : "null");
        for (int m = 0; m < f->n; m++) ADD("%s{\"ip\":\"%s\",\"n\":%d}", m ? "," : "", ip4s(f->by[m].ip), f->by[m].n);
        ADD("]}");
    }
    ADD("]"), *at = n;
}
