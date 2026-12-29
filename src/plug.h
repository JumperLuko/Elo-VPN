/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c. The same plugin on two PCs finds itself.
 *
 * The window says which of its plugins may talk to friends ("plugins TAG..."),
 * and only then this PC says anything about them. A tag is the start of the
 * hash of the name of a plugin. Connected friends of a shared network tell each
 * other their lists, and the window hears who has the same one:
 *   plug TAG FRIEND 1|0 FIRST      FIRST: this PC opens the door, not the other
 * The door is a TCP port of the window, as for a file (chat.h): only that
 * friend may call it, and it has to know the token. What the plugins say to
 * each other goes from window to window and never through here.
 *   door TAG FRIEND PORT TOKEN     the friend opened one for that plugin
 *
 *   'Q' mine yours n tag[8]...     my list, its number, and the last of yours
 *                                  that I have: asked again until it is right
 *   'q' tag[8] port[2] token[16]   the window asks again when nobody calls
 * Older versions skip both. Who has nothing turned on answers nothing. */
enum { PLUG_MOST = 16, PLUG_ASKS = 12, PLUG_HEARD = 40 /* messages of one friend in 10 seconds */ };
static struct {
    uint8_t tag[PLUG_MOST][8], number; /* the number changes with the list, and is never 0 */
    int n;
    struct client *owner;
} plug;
static struct plug_friend {
    uint8_t id[4], theirs, mine, known, asked; /* the number of its list, and of the one of mine that it has; whether it heard of any */
    uint32_t has;      /* which of mine it has too */
    int64_t next;      /* when to tell again, 0 = no need */
    int64_t since;     /* a friend that says too much is not heard for a moment: */
    int heard;         /* each message can be a line for the window */
} plugs[MAX_PEERS];

static void plug_hex(char *to, const uint8_t *b, int n) { for (int i = 0; i < n; i++) snprintf(to + 2 * i, 3, "%02x", b[i]); }
static void plug_event(const uint8_t who[4], int which, int has)
{
    char l[64], tag[17], id[9];
    if (!plug.owner) return;
    plug_hex(tag, plug.tag[which], 8), plug_hex(id, who, 4);
    snprintf(l, sizeof l, "plug %s %s %d %d\n", tag, id, has, memcmp(my_id, who, 4) < 0);
    client_send(plug.owner, l);
}
static void plug_has(struct plug_friend *f, uint32_t has)
{
    uint32_t news = f->has ^ has;
    f->has = has;
    for (int i = 0; i < plug.n; i++) if (news >> i & 1) plug_event(f->id, i, has >> i & 1);
}
static struct plug_friend *plug_of(const struct peer *p)
{
    struct plug_friend *f = &plugs[p - peers];
    if (memcmp(f->id, p->id, 4)) plug_has(f, 0), memset(f, 0, sizeof *f), memcpy(f->id, p->id, 4); /* another friend has this place now */
    return f;
}
static void plug_say(struct peer *p, struct plug_friend *f)
{
    uint8_t b[4 + 8 * PLUG_MOST] = {'Q', plug.number, f->theirs, (uint8_t)plug.n};
    memcpy(b + 4, plug.tag, (size_t)plug.n * 8);
    f->known = 1;
    ctl_send(p, b, 4 + (size_t)plug.n * 8);
}
static void plug_soon(struct plug_friend *f) { f->asked = 0, f->next = now; }
/* a friend connected: it may have started again, and forgotten */
static void plug_up(struct peer *p)
{
    struct plug_friend *f = plug_of(p);
    f->mine = 0;
    if (plug.n) plug_soon(f);
}
static void plug_in(struct peer *p, const uint8_t *b, int n)
{
    struct plug_friend *f = plug_of(p);
    if (!p->admitted || !online(p)) return;
    if (now - f->since > 10000) f->since = now, f->heard = 0;
    if (++f->heard > PLUG_HEARD) return;
    if (b[0] == 'q') {
        char l[96], tag[17], id[9], token[33];
        for (int i = 0; i < plug.n && n == 27 && plug.owner; i++) if (f->has >> i & 1 && !memcmp(plug.tag[i], b + 1, 8) && memcmp(p->id, my_id, 4) < 0) {
            plug_hex(tag, b + 1, 8), plug_hex(id, p->id, 4), plug_hex(token, b + 11, 16);
            snprintf(l, sizeof l, "door %s %s %d %s\n", tag, id, b[9] << 8 | b[10], token);
            return client_send(plug.owner, l);
        }
        return;
    }
    if (n < 4 || !b[1] || n != 4 + b[3] * 8) return;
    if (!plug.n && !f->known) return; /* off here, and it never heard otherwise */
    uint32_t has = 0;
    for (int i = 0; i < plug.n; i++) for (int k = 0; k < b[3]; k++) if (!memcmp(plug.tag[i], b + 4 + 8 * k, 8)) has |= 1u << i;
    int news = b[1] != f->theirs;
    f->theirs = b[1], f->mine = b[2];
    if (news || f->mine != plug.number) plug_say(p, f);
    if (f->mine == plug.number) f->next = 0, f->known = plug.n > 0;
    plug_has(f, has);
}
/* "TAG TAG...": what this window has turned on; nothing = off */
static const char *plug_list(struct client *c, const char *s)
{
    uint8_t tag[PLUG_MOST][8];
    int n = 0;
    for (; *s; s += *s == ' ') if (n == PLUG_MOST || unhex(&s, tag[n], 8) != 8 || (*s && *s != ' ')) return "command"; else n++;
    if (!n && plug.owner && plug.owner != c) return 0; /* of another window */
    for (int i = 0; i < MAX_PEERS; i++) { /* what this window knows already is not said again */
        uint32_t had = plug.owner == c ? plugs[i].has : 0;
        plugs[i].has = 0;
        for (int k = 0; had && k < plug.n; k++) for (int m = 0; m < n; m++) if (had >> k & 1 && !memcmp(plug.tag[k], tag[m], 8)) plugs[i].has |= 1u << m;
    }
    plug.owner = n ? c : 0;
    if (n || plug.n) {
        memcpy(plug.tag, tag, (size_t)n * 8), plug.n = n;
        if (!plug.number) rnd(&plug.number, 1);
        if (!++plug.number) plug.number = 1;
        for (int i = 0; i < MAX_PEERS; i++) if (peers[i].used && peers[i].admitted && online(&peers[i])) {
            struct plug_friend *f = plug_of(&peers[i]);
            f->theirs = 0; /* it says its list again */
            if (n || f->known) plug_soon(f);
        }
    }
    return 0;
}
/* "TAG FRIEND PORT TOKEN" */
static const char *plug_door(struct client *c, const char *s)
{
    uint8_t b[27] = {'q'}, id[4];
    char *e;
    if (unhex(&s, b + 1, 8) != 8 || *s++ != ' ' || unhex(&s, id, 4) != 4 || *s++ != ' ') return "command";
    long to = strtol(s, &e, 10);
    s = e + (*e == ' ');
    if (to < 1 || to > 65535 || unhex(&s, b + 11, 16) != 16 || *s) return "command";
    struct peer *p = by_id(id);
    int at = 0;
    while (at < plug.n && memcmp(plug.tag[at], b + 1, 8)) at++;
    if (!p || c != plug.owner || at == plug.n || !online(p) || !(plug_of(p)->has >> at & 1)) return "gone";
    if (chat_door(id, (uint16_t)to)) return "firewall";
    b[9] = (uint8_t)(to >> 8), b[10] = (uint8_t)to;
    ctl_send(p, b, sizeof b);
    return 0;
}
static void plug_client_gone(struct client *c)
{
    if (plug.owner == c) plug.owner = 0, plug_list(0, "");
}
static int64_t plug_tick(void)
{
    int64_t next = INT64_MAX;
    for (int i = 0; i < MAX_PEERS; i++) {
        struct peer *p = &peers[i];
        struct plug_friend *f = &plugs[i];
        if (!f->next && !f->has) continue;
        if (!p->used || memcmp(f->id, p->id, 4) || !p->admitted || !online(p)) {
            plug_has(f, 0), f->next = 0, f->theirs = f->mine = 0;
            continue;
        }
        if (f->next && now >= f->next) {
            if (f->asked == PLUG_ASKS) { /* an older version, nothing on over there, or a bad connection */
                plug_has(f, 0);
                if (!plug.n) { f->next = 0, f->known = 0; continue; }
            }
            plug_say(p, f), f->next = now + (f->asked < 4 ? 500 << f->asked : f->asked < PLUG_ASKS ? 8000 : 60000);
            if (f->asked <= PLUG_ASKS) f->asked++; /* then once a minute, while something is on here */
        }
        if (f->next && f->next < next) next = f->next;
    }
    return next;
}
