/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The same plugin on several PCs, for the parts plugin_windows of tests/lab2.py
 * and tests/plugins.sh. It greets who connects, and "send" makes it send that
 * many MB to everybody. The setting "do": talk, rude (never waits), crash. */
#include "../plugins/kit/elo_plugin.h"
#include <stdlib.h>

static struct { uint8_t id[4]; char name[80]; int here, full, greeted; uint32_t to_send, sent, got, bad; } f[8];
static char how[40] = "talk";
static int at(const uint8_t *id)
{
    for (int i = 0; i < 8; i++) if (f[i].here && !memcmp(f[i].id, id, 4)) return i;
    return -1;
}
static void tell(void)
{
    char l[500] = "note";
    for (int i = 0; i < 8; i++) if (f[i].here && f[i].greeted)
        snprintf(l + strlen(l), sizeof l - strlen(l), " %s:%u%s", f[i].name, f[i].got, f[i].bad ? "!" : "");
    elo_say(strlen(l) > 4 ? l : "note alone");
}
enum { PIECES = 17 }; /* of 60 kB: about 1 MB */
static void send_some(void)
{
    static uint8_t b[60000];
    for (int i = 0; i < 8; i++) while (f[i].here && (!f[i].full || !strcmp(how, "rude")) && f[i].sent < f[i].to_send) {
        b[0] = 'd';
        for (uint32_t k = 1; k < sizeof b; k++) b[k] = (uint8_t)(k * 7 + f[i].sent);
        elo_give(f[i].id, b, sizeof b), f[i].sent++;
        if (strcmp(how, "rude")) break; /* one, and look what came */
    }
}
static int busy(void)
{
    for (int i = 0; i < 8; i++) if (f[i].here && !f[i].full && f[i].sent < f[i].to_send) return 1;
    return 0;
}
#include <poll.h>
int main(void)
{
    static uint8_t b[ELO_PIECE + 1];
    uint8_t id[4];
    size_t n;
    for (int kind;;) {
        struct pollfd p = {0, POLLIN, 0};
        if (busy() && !poll(&p, 1, 0)) { send_some(); continue; }
        if (!(kind = elo_next(b, &n))) return 0;
        const char *l = (const char *)b;
        if (kind == 'D') {
            int i = at(b);
            if (i < 0) continue;
            if (b[4] == 'h') f[i].greeted = 1, elo_give(b, "r", 1), tell();
            else if (b[4] == 'd') {
                for (size_t k = 1; k < n - 4; k++) if (b[4 + k] != (uint8_t)(k * 7 + f[i].got)) f[i].bad = 1;
                if (n != 60004) f[i].bad = 1;
                if (!(++f[i].got % PIECES)) tell();
            }
        } else if (kind != 'T') continue;
        else if (!strncmp(l, "set do ", 7)) snprintf(how, sizeof how, "%.30s", l + 7);
        else if (!strncmp(l, "set send ", 9)) { for (int i = 0; i < 8; i++) f[i].to_send = f[i].sent + (uint32_t)atoi(l + 9) * PIECES; }
        else if (!strncmp(l, "friend ", 7) && elo_id(id, l + 7)) {
            if (!strcmp(how, "crash")) abort();
            int i = at(id);
            for (int k = 0; i < 0 && k < 8; k++) if (!f[k].here) i = k;
            if (i < 0) continue;
            memset(&f[i], 0, sizeof f[i]), memcpy(f[i].id, id, 4), f[i].here = 1, snprintf(f[i].name, sizeof f[i].name, "%.70s", l + 16);
            elo_give(id, "h", 1), tell();
        } else if (!strncmp(l, "gone ", 5) && elo_id(id, l + 5) && at(id) >= 0) f[at(id)].here = 0, tell();
        else if (!strncmp(l, "full ", 5) && elo_id(id, l + 5) && at(id) >= 0) f[at(id)].full = 1;
        else if (!strncmp(l, "room ", 5) && elo_id(id, l + 5) && at(id) >= 0) f[at(id)].full = 0;
        else if (!strcmp(l, "go")) elo_say("ready"), tell();
    }
}
