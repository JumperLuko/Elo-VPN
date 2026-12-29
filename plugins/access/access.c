/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Access: ports of this PC for one friend or one network, for good or for some
 * hours, and a way to ask a friend for them. It is between people who both have
 * it on: with anybody else, Elo opens nothing. Elo also draws the pages; what is
 * kept here is who has what, in the file "ports".
 *
 * Between friends, as text, a version and a letter first:
 *   1a N MINUTES PORTS   I ask; N is the number of the request, 0 minutes: for good
 *   1c N                 I do not ask any more
 *   1y N   1n N          yes and no
 *   1o PORT@MINUTES...   what is open for you here
 * A request only shows a line and a page here. What opens a port is a press of
 * the person, on a page that had that same request. */
#include "../kit/elo_plugin.h"
#include <fcntl.h>
#include <poll.h>
#include <stdarg.h>
#include <stdlib.h>
#include <sys/syscall.h>
#include <time.h>

enum { TCP = 1, UDP, BOTH, MOST = 64, FRIENDS = 64, AT_ONCE = 16, HUSH = 600, WEEK = 10080 };
struct rule { int proto, lo, hi; };
static struct grant { int net; char who[65], id[9], name[100]; struct rule r; int64_t until; } g[MOST]; /* who: the key of a friend, or the id of a network */
static int ng, pt, changed;
struct ask { unsigned n; int minutes, state; char ports[220]; }; /* 16 times "65535-65535," */
enum { NONE, WAITS, YES, NO };
static struct mate {
    char id[9], name[100], nets[600], theirs[700]; /* theirs: what is open for me there */
    int here;
    struct ask mine, his; /* what I asked, what it asked */
    int64_t deaf;         /* it was told no: its requests wait for this time */
} f[FRIENDS];
static struct { int open, there; char kind[8], id[9], key[65], address[48], name[100], wrong[200], typed[310], asked[310]; int proto, time, aproto, atime; } p; /* the page */
static const int minutes[] = {0, 60, 240, 1440, WEEK};

#define T(en, br) (pt ? br : en)
static int64_t now(void) { struct timespec t; return clock_gettime(CLOCK_REALTIME, &t), t.tv_sec; }

/* --------------------------------------------------------------- the ports */
/* "tcp/80,7000-7010"; people may write spaces and ; too. How many, or -1 */
static int parse(const char *s, int proto, struct rule r[AT_ONCE])
{
    int n = 0;
    if (!strncmp(s, "tcp/", 4)) proto = TCP, s += 4;
    else if (!strncmp(s, "udp/", 4)) proto = UDP, s += 4;
    else if (!strncmp(s, "both/", 5)) proto = BOTH, s += 5;
    for (;;) {
        long v[2];
        while (*s == ' ' || *s == ',' || *s == ';') s++;
        if (!*s) return n ? n : -1;
        for (int i = 0; i < 2; i++) {
            char *e;
            if (*s < '0' || *s > '9') return -1;
            v[i] = strtol(s, &e, 10), s = e;
            while (*s == ' ' && (s[1] == '-' || s[1] == ' ')) s++;
            if (i) break;
            if (*s != '-') { v[1] = v[0]; break; }
            for (s++; *s == ' ';) s++;
        }
        if ((*s && !strchr(" ,;", *s)) || v[0] < 1 || v[1] < v[0] || v[1] > 65535 || n == AT_ONCE) return -1;
        r[n++] = (struct rule){proto, (int)v[0], (int)v[1]};
    }
}
static const char *span(const struct rule *r)
{
    static char b[4][16];
    static int i;
    i = (i + 1) & 3;
    snprintf(b[i], sizeof b[i], r->hi > r->lo ? "%d-%d" : "%d", r->lo, r->hi);
    return b[i];
}
static const char *kind(int proto) { return proto == TCP ? "tcp" : proto == UDP ? "udp" : "both"; }
static const char *shown(int proto) { return proto == TCP ? "TCP" : proto == UDP ? "UDP" : "TCP + UDP"; }
static void add(char *b, size_t cap, const char *how, ...) __attribute__((format(printf, 3, 4)));
static void add(char *b, size_t cap, const char *how, ...)
{
    size_t n = strlen(b);
    va_list a;
    va_start(a, how), vsnprintf(b + n, cap - n, how, a), va_end(a);
}
/* rules of one protocol as "tcp/80,90" */
static void wire(char *b, size_t cap, const struct rule *r, int n)
{
    *b = 0;
    for (int i = 0; i < n; i++) add(b, cap, "%s%s%s", i ? "," : kind(r->proto), i ? "" : "/", span(&r[i]));
}
static int by_time(int64_t until) { return until && until <= now(); }
static void take(int i) { memmove(g + i, g + i + 1, (size_t)(--ng - i) * sizeof *g); }
/* what was given last is what counts */
static int give(int net, const char *who, const char *id, const char *name, const struct rule *r, int n, int min)
{
    struct grant had[MOST];
    int was = ng;
    memcpy(had, g, sizeof had);
    for (int i = 0; i < n; i++) {
        struct grant x = {.net = net, .r = r[i], .until = min ? now() + min * 60 : 0};
        snprintf(x.who, sizeof x.who, "%s", who), snprintf(x.id, sizeof x.id, "%s", id), snprintf(x.name, sizeof x.name, "%s", name);
        for (int k = ng; k--;) if (g[k].net == net && !strcmp(g[k].who, who) && g[k].r.lo == x.r.lo && g[k].r.hi == x.r.hi) {
            if (g[k].until == x.until) x.r.proto |= g[k].r.proto;
            if (!(g[k].r.proto &= ~x.r.proto)) take(k);
        }
        if (ng == MOST) return memcpy(g, had, sizeof g), ng = was, 0;
        g[ng++] = x;
    }
    return changed = 1;
}
static void save(void)
{
    char b[16384] = "";
    for (int i = 0; i < ng; i++) add(b, sizeof b, "%d %s %s %d %d %d %lld %s\n", g[i].net, g[i].who, g[i].id, g[i].r.proto, g[i].r.lo, g[i].r.hi, (long long)g[i].until, g[i].name);
    int d = open("ports.new", O_WRONLY | O_CREAT | O_TRUNC, 0600), ok = d >= 0 && write(d, b, strlen(b)) == (ssize_t)strlen(b) && !fsync(d);
    if (d >= 0) close(d);
    if (!ok || syscall(SYS_renameat2, AT_FDCWD, "ports.new", AT_FDCWD, "ports", 0)) elo_say(T("trouble It could not save the ports.", "trouble Não deu para salvar as portas."));
}
static void load(void)
{
    static char b[32768];
    int d = open("ports", O_RDONLY);
    ssize_t n = d < 0 ? 0 : read(d, b, sizeof b - 1);
    if (d >= 0) close(d);
    for (char *l = strtok(b, "\n"); n > 0 && l && ng < MOST; l = strtok(0, "\n")) {
        struct grant x = {0};
        long long until;
        int at = 0;
        if (sscanf(l, "%d %64s %8s %d %d %d %lld %n", &x.net, x.who, x.id, &x.r.proto, &x.r.lo, &x.r.hi, &until, &at) < 7 || !at) continue;
        if (x.r.proto < TCP || x.r.proto > BOTH || x.r.lo < 1 || x.r.hi < x.r.lo || x.r.hi > 65535) continue;
        x.until = until, snprintf(x.name, sizeof x.name, "%s", l + at);
        if (!by_time(x.until)) g[ng++] = x;
    }
}
static void lend(void)
{
    char b[8192] = "";
    for (int i = 0; i < ng; i++) add(b, sizeof b, "%s %s %s/%s\n", g[i].net ? "net" : "friend", g[i].who, kind(g[i].r.proto), span(&g[i].r));
    elo_put('O', b);
}

/* ------------------------------------------------------------- the friends */
static struct mate *mate(const char *id, int new)
{
    struct mate *free = 0;
    for (int i = 0; i < FRIENDS; i++) {
        if (!strcmp(f[i].id, id)) return &f[i];
        if (!f[i].here && (!free || (*free->id && !*f[i].id))) free = &f[i];
    }
    if (!new || !free) return 0;
    *free = (struct mate){0}, snprintf(free->id, sizeof free->id, "%s", id);
    return free;
}
static void say(const struct mate *m, const char *text)
{
    uint8_t id[4];
    if (m->here && elo_id(id, m->id)) elo_give(id, text, strlen(text));
}
static void tell_open(const struct mate *m)
{
    char b[2400] = "1o";
    for (int i = 0; i < ng; i++) if (g[i].net ? strstr(m->nets, g[i].id) != 0 : !strcmp(g[i].id, m->id))
        add(b, sizeof b, " %s/%s@%lld", kind(g[i].r.proto), span(&g[i].r), g[i].until ? (long long)(g[i].until - now() + 59) / 60 : 0);
    say(m, b);
}
static const char *lasting(long m) /* "1 day", "2 h 5 min" */
{
    static char b[4][40];
    static int i;
    char *t = b[i = (i + 1) & 3];
    if (!m) snprintf(t, sizeof *b, "%s", T("no time limit", "sem prazo"));
    else if (m % 1440 == 0) snprintf(t, sizeof *b, "%ld %s", m / 1440, m > 1440 ? T("days", "dias") : T("day", "dia"));
    else if (m < 60) snprintf(t, sizeof *b, "%ld min", m);
    else snprintf(t, sizeof *b, m % 60 ? "%ld h %ld min" : "%ld h", m / 60, m % 60);
    return t;
}
static const char *for_how_long(int m)
{
    static char b[60];
    return snprintf(b, sizeof b, "%s%s", m ? T("for ", "por ") : "", lasting(m)), b;
}
/* "tcp/80,90" as "TCP 80, 90" */
static const char *readable(const char *ports)
{
    static char b[2][300];
    static int i;
    struct rule r[AT_ONCE];
    char *t = b[i = !i];
    int n = parse(ports, BOTH, r);
    *t = 0;
    for (int k = 0; k < n; k++) add(t, sizeof *b, "%s%s%s", k ? ", " : shown(r->proto), k ? "" : " ", span(&r[k]));
    return t;
}
static void ask(struct mate *m)
{
    char b[260];
    snprintf(b, sizeof b, "1a %u %d %s", m->mine.n, m->mine.minutes, m->mine.ports), say(m, b);
}
static void answer(struct mate *m, char what, unsigned n)
{
    char b[24];
    snprintf(b, sizeof b, "1%c %u", what, n), say(m, b);
}
static void over(struct mate *m) /* nothing asked from there any more */
{
    char l[40];
    m->his = (struct ask){0}, snprintf(l, sizeof l, "notice friend %s", m->id), elo_say(l);
}
/* what a friend says: it can be anything */
static void hear(struct mate *m, const char *s)
{
    struct rule r[AT_ONCE];
    unsigned n = 0;
    int min = 0, at = 0, k;
    char ports[220];
    if (s[0] != '1' || !s[1]) return;
    if (s[1] == 'a' && sscanf(s + 2, " %u %d %219s", &n, &min, ports) == 3 && n && min >= 0 && min <= WEEK && (k = parse(ports, BOTH, r)) > 0) {
        if (m->his.n == n) return;
        if (now() < m->deaf) return answer(m, 'n', n);
        char l[330];
        m->his = (struct ask){.n = n, .minutes = min, .state = WAITS};
        wire(m->his.ports, sizeof m->his.ports, r, k); /* written again here, so only ports are in it */
        snprintf(l, sizeof l, "notice friend %s %s%s", m->id, T("asks for ", "pede "), readable(m->his.ports)), elo_say(l);
    } else if (s[1] == 'c' && sscanf(s + 2, " %u", &n) == 1 && n && n == m->his.n) over(m);
    else if ((s[1] == 'y' || s[1] == 'n') && sscanf(s + 2, " %u", &n) == 1 && n == m->mine.n && m->mine.state == WAITS) m->mine.state = s[1] == 'y' ? YES : NO;
    else if (s[1] == 'o') {
        *m->theirs = 0, s += 2;
        for (char one[40]; sscanf(s, " %39s%n", one, &at) == 1; s += at) {
            char *t = strchr(one, '@');
            long left = t ? strtol(t + 1, 0, 10) : 0;
            if (t) *t = 0;
            if (parse(one, BOTH, r) != 1 || left < 0 || left > WEEK || strlen(m->theirs) > sizeof m->theirs - 80) continue;
            add(m->theirs, sizeof m->theirs, "%s%s %s", *m->theirs ? ", " : "", shown(r->proto), span(r));
            if (left) add(m->theirs, sizeof m->theirs, " (%s)", lasting(left));
        }
    }
}

/* ---------------------------------------------------------------- the page */
static const char *form(char *b, size_t cap, int proto, int time_, const char *typed, const char *pre, const char *key, const char *verb)
{
    add(b, cap, "pick %sproto %d TCP + UDP|TCP|UDP\n", pre, proto);
    add(b, cap, "pick %stime %d %s|%s|%s|%s|%s\n", pre, time_, T("No time limit", "Sem prazo"), T("For 1 hour", "Por 1 hora"), T("For 4 hours", "Por 4 horas"), T("For 1 day", "Por 1 dia"), T("For 7 days", "Por 7 dias"));
    add(b, cap, "field %sports %s|%s\nbutton %s %s\n", pre, T("Ports, like 25565, 7777-7780", "Portas, como 25565, 7777-7780"), typed, key, verb);
    return b;
}
static void draw(void)
{
    static char b[32768];
    struct mate *m = !strcmp(p.kind, "friend") ? mate(p.id, 0) : 0;
    const int one = !strcmp(p.kind, "friend"), all = !strcmp(p.kind, "all");
    int some = 0;
    if (!p.open) return;
    snprintf(b, sizeof b, all ? "%s\n" : "%s %s\n", p.kind, p.id);
    if (m && m->his.n) {
        add(b, sizeof b, "card %s\ntext %s, %s.\n", T("Asks for access to this PC", "Pede acesso a este PC"), readable(m->his.ports), for_how_long(m->his.minutes));
        add(b, sizeof b, "button no-%u %s\nmain yes-%u %s\n", m->his.n, T("Refuse", "Recusar"), m->his.n, T("Allow", "Liberar"));
    }
    if (one) add(b, sizeof b, "tabs side %d %s|%s\n", p.there, T("This PC", "Este PC"), T("The other PC", "O outro PC"));
    if (!p.there) {
        add(b, sizeof b, "card %s\nhint %s\n", T("Open on this PC", "Aberto neste PC"),
            T("Ports that only this friend, or this network, reaches, on top of the ones in the settings of Elo, which are for everybody. They are open while both of you have Elo running with this plugin on. Closing one ends what was using it.",
              "Portas que só este amigo, ou esta rede, alcança, além das que estão nas configurações do Elo, que são para todos. Ficam abertas enquanto os dois lados estão com o Elo rodando e este plugin ligado. Fechar uma derruba o que estava usando ela."));
        for (int i = 0; i < ng; i++) if (all || (g[i].net != one && !strcmp(g[i].who, one ? p.key : p.id))) {
            add(b, sizeof b, "row del-%d-%d-%d-%d-%s %lld %s %s", g[i].net, g[i].r.proto, g[i].r.lo, g[i].r.hi, g[i].id, (long long)g[i].until, shown(g[i].r.proto), span(&g[i].r));
            add(b, sizeof b, all ? "  ·  %s\n" : "\n", g[i].name), some = 1;
        }
        if (one && !(m && m->here)) add(b, sizeof b, "text %s\n", T("Your friend does not have this plugin on now. A port opens when both of you have it.", "O seu amigo não está com este plugin ligado agora. Uma porta só abre quando os dois têm."));
        else if (!some) add(b, sizeof b, "text %s\n", all ? T("Nothing. To open a port, right click a friend or a network and choose Access.", "Nada. Para abrir uma porta, clique com o botão direito em um amigo ou em uma rede e escolha Acesso.") : T("Nothing yet.", "Nada ainda."));
        if (!all) form(b, sizeof b, p.proto, p.time, p.typed, "", "add", T("Open", "Abrir"));
    } else {
        add(b, sizeof b, "card %s\ntext %s\n", T("Open for you there", "Aberto para você lá"), !m || !m->here ? T("Not known now.", "Não dá para saber agora.") : *m->theirs ? m->theirs : T("Nothing.", "Nada."));
        if (m && m->here && *m->theirs) add(b, sizeof b, "text %s %s\n", T("Use the address", "Use o endereço"), p.address);
        add(b, sizeof b, "card %s\n", T("Ask for access", "Pedir acesso"));
        if (m && m->mine.state == WAITS) add(b, sizeof b, "text %s, %s. %s\nbutton cancel %s\n", readable(m->mine.ports), for_how_long(m->mine.minutes), T("Waiting for the answer.", "Esperando a resposta."), T("Cancel", "Cancelar"));
        else if (!m || !m->here) add(b, sizeof b, "text %s\n", T("Your friend has to be online with this plugin turned on.", "O seu amigo precisa estar online com este plugin ligado."));
        else {
            if (m->mine.state) add(b, sizeof b, m->mine.state == YES ? "text %s\n" : "error %s\n", m->mine.state == YES ? T("The last request was accepted.", "O último pedido foi aceito.") : T("The last request was refused.", "O último pedido foi recusado."));
            form(b, sizeof b, p.aproto, p.atime, p.asked, "a", "ask", T("Ask", "Pedir"));
        }
    }
    if (*p.wrong) add(b, sizeof b, "error %s\n", p.wrong);
    elo_put('P', b);
}
static int clamp(const char *v, int most) { int n = atoi(v); return n < 0 || n > most ? 0 : n; }
static void value(const char *l)
{
    char key[40];
    int at = 0;
    if (sscanf(l, "%39s %n", key, &at) != 1 || !at) return;
    l += at;
    if (!strcmp(key, "side")) p.there = *l == '1';
    else if (!strcmp(key, "proto")) p.proto = clamp(l, 2);
    else if (!strcmp(key, "time")) p.time = clamp(l, 4);
    else if (!strcmp(key, "aproto")) p.aproto = clamp(l, 2);
    else if (!strcmp(key, "atime")) p.atime = clamp(l, 4);
    else if (!strcmp(key, "ports")) snprintf(p.typed, sizeof p.typed, "%s", l);
    else if (!strcmp(key, "aports")) snprintf(p.asked, sizeof p.asked, "%s", l);
}
static void press(const char *key)
{
    static const int protos[] = {BOTH, TCP, UDP};
    struct mate *m = !strcmp(p.kind, "friend") ? mate(p.id, 0) : 0;
    struct rule r[AT_ONCE];
    struct grant x;
    int n;
    const char *bad = T("Write ports from 1 to 65535, at most 16 at a time. A range is like 7777-7780.", "Escreva portas de 1 a 65535, no máximo 16 de cada vez. Um intervalo é assim: 7777-7780."), *full = T("There is no more room: 64 ports in all.", "Não cabe mais: são 64 portas ao todo.");
    *p.wrong = 0;
    if (!strcmp(key, "add") && *p.key) {
        if ((n = parse(p.typed, protos[p.proto], r)) < 0) snprintf(p.wrong, sizeof p.wrong, "%s", bad);
        else if (!give(strcmp(p.kind, "friend") != 0, p.key, p.id, p.name, r, n, minutes[p.time])) snprintf(p.wrong, sizeof p.wrong, "%s", full);
        else *p.typed = 0;
    } else if (sscanf(key, "del-%d-%d-%d-%d-%8s", &x.net, &x.r.proto, &x.r.lo, &x.r.hi, x.id) == 5) {
        for (int i = ng; i--;) if (g[i].net == x.net && !memcmp(&g[i].r, &x.r, sizeof x.r) && !strcmp(g[i].id, x.id)) take(i), changed = 1;
    } else if (!m) return;
    else if (!strncmp(key, "yes-", 4) && m->his.n && strtoul(key + 4, 0, 10) == m->his.n) {
        n = parse(m->his.ports, BOTH, r);
        if (n < 0 || !give(0, p.key, p.id, p.name, r, n, m->his.minutes)) snprintf(p.wrong, sizeof p.wrong, "%s", full);
        else answer(m, 'y', m->his.n), over(m);
    } else if (!strncmp(key, "no-", 3) && m->his.n && strtoul(key + 3, 0, 10) == m->his.n) answer(m, 'n', m->his.n), over(m), m->deaf = now() + HUSH;
    else if (!strcmp(key, "ask") && m->here) {
        static unsigned number;
        if (!number) number = (unsigned)now();
        if ((n = parse(p.asked, protos[p.aproto], r)) < 0) snprintf(p.wrong, sizeof p.wrong, "%s", bad);
        else m->mine = (struct ask){.n = ++number, .minutes = minutes[p.atime], .state = WAITS}, wire(m->mine.ports, sizeof m->mine.ports, r, n), *p.asked = 0, ask(m);
    } else if (!strcmp(key, "cancel") && m->mine.n) answer(m, 'c', m->mine.n), m->mine = (struct ask){0};
}
static void line(char *l)
{
    char id[9];
    int at = 0;
    struct mate *m;
    if (!strncmp(l, "elo ", 4)) pt = strstr(l, " pt") != 0;
    else if (!strcmp(l, "go")) load(), changed = 1, elo_say("ready");
    else if (sscanf(l, "friend %8s %n", id, &at) == 1 && at && (m = mate(id, 1))) {
        m->here = 1, *m->nets = *m->theirs = 0, snprintf(m->name, sizeof m->name, "%s", l + at);
        if (m->mine.state == WAITS) ask(m);
    } else if (sscanf(l, "nets %8s %n", id, &at) == 1 && at && (m = mate(id, 0))) snprintf(m->nets, sizeof m->nets, "%s", l + at), tell_open(m);
    else if (sscanf(l, "gone %8s", id) == 1 && (m = mate(id, 0))) {
        m->here = 0;
        if (m->his.n) over(m); /* it asks again when it is back */
    } else if (!strncmp(l, "open ", 5)) {
        memset(&p, 0, sizeof p), p.open = 1;
        if (sscanf(l, "open %7s %8s %n", p.kind, p.id, &at) == 2 && at) snprintf(p.name, sizeof p.name, "%s", l + at), snprintf(p.key, sizeof p.key, "%s", p.id);
        if (!strcmp(p.kind, "friend") && (at = 0, sscanf(l, "open friend %8s %64s %47s %n", p.id, p.key, p.address, &at) == 3) && at) snprintf(p.name, sizeof p.name, "%s", l + at);
        for (int i = 0; i < ng; i++) if (*p.key && !strcmp(g[i].who, p.key)) snprintf(g[i].name, sizeof g[i].name, "%s", p.name);
    } else if (!strncmp(l, "value ", 6)) return value(l + 6);
    else if (!strncmp(l, "press ", 6)) press(l + 6);
    else if (!strcmp(l, "closed")) p.open = 0;
    else return;
    draw();
}
int main(void)
{
    static uint8_t b[ELO_PIECE + 1];
    for (;;) {
        int64_t next = 60; /* the clock may change, and the PC may sleep: looked at once a minute, only while something has an end */
        int ends = 0;
        size_t n;
        for (int i = ng; i--;) if (by_time(g[i].until)) take(i), changed = 1;
        if (changed) {
            changed = 0, save(), lend(), draw();
            for (int i = 0; i < FRIENDS; i++) if (f[i].here) tell_open(&f[i]);
        }
        for (int i = 0; i < ng; i++) if (g[i].until && (ends = 1) && g[i].until - now() < next) next = g[i].until - now();
        struct pollfd w = {0, POLLIN, 0};
        if (ends && !poll(&w, 1, next < 1 ? 100 : (int)next * 1000)) continue;
        const int what = elo_next(b, &n);
        if (!what) return 0;
        if (what == 'T') line((char *)b);
        else if (what == 'D' && n > 4) {
            char id[9];
            struct mate *m;
            snprintf(id, sizeof id, "%02x%02x%02x%02x", b[0], b[1], b[2], b[3]);
            if ((m = mate(id, 0)) && m->here && n < 4000 && strlen((char *)b + 4) == n - 4) hear(m, (char *)b + 4), draw();
        }
    }
}
