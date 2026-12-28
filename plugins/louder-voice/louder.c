/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Louder voice: makes a quiet microphone louder. Also the smallest plugin that
 * is complete, to start another one from. */
#include "../kit/elo_plugin.h"

static float more = 2.5f, now = 1; /* what was asked for, and what the last sample had */

static void louder(int16_t *pcm)
{
    int top = 1;
    for (int i = 0; i < ELO_SAMPLES; i++) if (pcm[i] > top || -pcm[i] > top) top = pcm[i] < 0 ? -pcm[i] : pcm[i];
    float to = more * (float)top > 30000 ? 30000 / (float)top : more; /* as much as fits */
    if (now > to) now = to;                                           /* down at once, up slowly */
    for (int i = 0; i < ELO_SAMPLES; i++) {
        now += (to - now) / 1600;
        pcm[i] = (int16_t)((float)pcm[i] * now);
    }
}
int main(void)
{
    static uint8_t b[ELO_PIECE + 1];
    struct elo_voice v;
    size_t n;
    for (int kind; (kind = elo_next(b, &n));) {
        const char *line = (const char *)b;
        if (kind == 'V' && n == sizeof v) memcpy(&v, b, n), louder(v.pcm), elo_send('V', &v, sizeof v);
        else if (kind != 'T') continue;
        else if (!strcmp(line, "go")) elo_say("ready");
        else if (!strncmp(line, "set more ", 9)) more = !strcmp(line + 9, "little") ? 1.5f : !strcmp(line + 9, "most") ? 4 : 2.5f;
    }
    return 0;
}
