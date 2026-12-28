/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What a plugin and Elo say to each other. A plugin is a program of its own.
 * Elo starts it when it is needed, writes to its standard input and reads its
 * standard output. When the input ends, the plugin ends.
 *
 * Everything is a piece with 4 bytes in front, little endian: the length in the
 * low 24 bits, and the kind in the high 8.
 *
 *   'T'  one line of text, UTF-8, without the end of line
 *   'V'  20 ms of the microphone: a number (4 bytes) and 320 samples, 16 kHz,
 *        signed 16 bits. The answer has the same number, within 8 ms.
 *
 * Lines from Elo                        Lines from the plugin
 *   elo API VERSION LANGUAGE  first       ready          it can start
 *   set KEY VALUE   a setting, also       note TEXT      shown under its name
 *                   when it changes       trouble TEXT   the same, as an error
 *   go              all settings came
 *
 * A line that is not known is skipped, so that both sides can grow. */
#ifndef ELO_PLUGIN_H
#define ELO_PLUGIN_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#define elo_read(b, n) _read(0, b, (unsigned)(n))
#define elo_write(b, n) _write(1, b, (unsigned)(n))
#else
#include <errno.h>
#include <unistd.h>
#define elo_read(b, n) read(0, b, n)
#define elo_write(b, n) write(1, b, n)
#endif

enum { ELO_API = 1, ELO_SAMPLES = 320, ELO_PIECE = 65536 };
struct elo_voice { uint32_t number; int16_t pcm[ELO_SAMPLES]; };

static inline int elo_all(void *b, size_t n, int out)
{
    for (uint8_t *p = b; n;) {
        long k = out ? (long)elo_write(p, n) : (long)elo_read(p, n);
#ifndef _WIN32
        if (k < 0 && errno == EINTR) continue;
#endif
        if (k <= 0) return 0;
        p += k, n -= (size_t)k;
    }
    return 1;
}
static inline int elo_send(int kind, const void *body, size_t n)
{
    uint8_t b[4 + sizeof(struct elo_voice)];
    if (n > sizeof b - 4) return 0;
    b[0] = (uint8_t)n, b[1] = (uint8_t)(n >> 8), b[2] = (uint8_t)(n >> 16), b[3] = (uint8_t)kind;
    memcpy(b + 4, body, n);
    return elo_all(b, n + 4, 1);
}
static inline int elo_say(const char *line) { return elo_send('T', line, strlen(line)); }
/* The next piece, in b, which has room for ELO_PIECE + 1. A line gets a zero at
 * the end. Returns its kind, or 0 when Elo is gone. */
static inline int elo_next(uint8_t *b, size_t *n)
{
    uint8_t h[4];
#ifdef _WIN32
    _setmode(0, _O_BINARY), _setmode(1, _O_BINARY);
#endif
    if (!elo_all(h, 4, 0)) return 0;
    *n = (size_t)h[0] | (size_t)h[1] << 8 | (size_t)h[2] << 16;
    if (*n > ELO_PIECE || !elo_all(b, *n, 0)) return 0;
    b[*n] = 0;
    return h[3];
}
#endif
