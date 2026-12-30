/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elo.c. The tray icon of Enlace is the one of Elo: the texts stay
 * there as Elo writes them, and get the name of this program here, on their way
 * out. What friends write is not touched. */
#include "enlace.h"
static void notify(const char *summary, const char *text);
static int parts(char *b, char **p, int most), play(const char *name);

/* "Open Elo" is "Open Enlace"; "Elo 0.6.0" is a version of Elo, and stays */
static const char *own(const char *s)
{
    static char ring[4][160];
    static unsigned turn;
    char *b = ring[turn & 3];
    unsigned n = 0, found = 0;
    for (const char *p = s; *p; ) {
        if ((p == s || p[-1] == ' ') && p[0] == 'E' && p[1] == 'l' && p[2] == 'o' && (!p[3] || p[3] == '.' || p[3] == ',' || (p[3] == ' ' && !(p[4] >= '0' && p[4] <= '9')))) {
            for (const char *e = ENLACE_NAME; *e; e++) if (n < sizeof ring[0] - 1) b[n++] = *e;
            p += 3, found = 1;
        } else if (n < sizeof ring[0] - 1) b[n++] = *p++;
        else return s;
    }
    b[n] = 0;
    return found ? turn++, b : s;
}
#undef T
#define T(en, por) own(pt ? (por) : (en))
/* and the name alone, where the program writes it itself */
#define OWN(s) (__builtin_constant_p(s) ? own(s) : (s))
#define dw_str(w, s) (dw_str)(w, OWN(s))
#define dw_var_s(w, s) (dw_var_s)(w, OWN(s))

/* "voice-0m12s.opus": see spoken_ui.h */
static int is_spoken(const char *s)
{
    for (const char *p = "voice-0m00s"; *p; p++, s++) if (*p == '0' ? *s < '0' || *s > '9' : *s != *p) return 0;
    return *s == '.' || *s == ' ';
}
/* a line of the service that only Enlace sends: PEER, name and ports of a friend who asks for a port, or answered; or the network where I am an administrator or a manager now */
static int own_line(const char *l)
{
    if (!rt_startswith(l, "wants ") && !rt_startswith(l, "given ") && !rt_startswith(l, "denied ") && !rt_startswith(l, "chair ") && !rt_startswith(l, "post ")) return 0;
    char b[600], t[100], x[500], *p[3];
    struct rt_sb s, y;
    path_join(b, sizeof b, l + (*l == 'd' ? 7 : *l == 'p' ? 5 : 6), "");
    if (parts(b, p, 3) != 3 || rt_strlen(p[0]) != 8) return 1;
    sb_init(&s, t, sizeof t), sb_init(&y, x, sizeof x);
    if (*l == 'p') { /* it may come from any friend, so no name of who did it */
        sb_add(&s, T("You are a manager now", "Agora você é gerente")), sb_add(&y, p[2]);
        return notify(t, x), play("message"), 1;
    }
    sb_add(&s, p[1]);
    sb_add(&s, *l == 'w' ? T(" asks for a port", " pede uma porta") : *l == 'g' ? T(" opened a port for you", " liberou uma porta") : *l == 'c' ? T(" made you an administrator", " tornou você administrador") : T(" said no", " recusou"));
    sb_add(&y, p[2]), sb_add(&y, *l == 'w' ? T("  ·  Open Elo to answer.", "  ·  Abra o Elo para responder.") : "");
    return notify(t, x), play("message"), 1;
}
