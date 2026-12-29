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
 *   'D'  to or from a friend (API 2): its id (4 bytes) and at most ELO_DATA
 *        bytes. It arrives whole, in order and once, as long as the friend stays.
 *   'P'  a page, to Elo (API 3): see below
 *   'O'  the ports that are open now, to Elo (API 3): see below
 *
 * Lines from Elo                        Lines from the plugin
 *   elo API VERSION LANGUAGE  first       ready          it can start
 *   set KEY VALUE   a setting, also       note TEXT      shown under its name
 *                   when it changes       trouble TEXT   the same, as an error
 *   go              all settings came
 *   friend ID NAME  this friend has the same plugin on, and is connected
 *   gone ID         no longer
 *   full ID         too much waits for this friend: send nothing more until
 *   room ID         there is room again
 *
 * A plugin uses "voice" (API 1) and lives as long as a call, or "friends"
 * (API 2 or 3) and lives as long as it is on. An ID in a line has 8 hex digits.
 * What a friend sends can be anything: check it as what comes from the Internet.
 *
 * API 3 adds windows, drawn by Elo, and ports of this PC for some friends.
 *
 * "pages" of plugin.json has the name of the ones there are: "friend" and "net"
 * are lines in the right click of a friend and of a network, and "all" is a
 * button in the settings. One is open at a time.
 *   open friend ID KEY ADDRESS NAME      Lines from Elo. KEY has 64 hex digits
 *   open net ID NAME                     and is always the same person; ID is
 *   open all                             what the pieces 'D' have.
 *   value KEY TEXT                       what each control of the page has, and
 *   press KEY                            then which one was pressed
 *   closed
 * The answer is a piece 'P', also whenever something changes: "friend ID", "net
 * ID" or "all", and then these, one in each line. A KEY is like in the settings.
 *   card TEXT             a new box, with a title
 *   hint TEXT             an explanation beside that title
 *   text TEXT             error TEXT      the same, in red
 *   row KEY UNTIL TEXT    an item, and a button that takes it away. UNTIL is
 *                         when it ends, in seconds since 1970, or 0
 *   switch KEY 0|1 TEXT   pressed as soon as it changes
 *   tabs KEY N A|B|C      also this one, above the boxes. N counts from 0
 *   pick KEY N A|B|C      the others wait for a button
 *   field KEY HINT|TEXT
 *   button KEY TEXT       beside the field or the button before it
 *   main KEY TEXT         the same, for what one usually wants
 * After "press" the controls take what the page says; until then what the
 * person typed stays.
 *
 *   notice friend ID TEXT       line to Elo: a friend that is connected wants
 *                               something. Shown until its page is opened;
 *                               without TEXT it is over.
 *
 * With "ports" in "uses", a piece 'O' says all that is open, and takes the place
 * of the one before:
 *   friend KEY tcp/22,8000-8010      net ID both/3389
 * one in each line. A port is only open while the plugin runs, and only for
 * friends who have the same plugin on. Closing one ends what was using it. For that Elo also says, after "friend",
 *   nets ID NET NET...               the networks that both are in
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

enum { ELO_API = 3, ELO_SAMPLES = 320, ELO_PIECE = 65536, ELO_DATA = ELO_PIECE - 4 };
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
/* n bytes for one friend; the other side gets them as one piece */
static inline int elo_give(const uint8_t id[4], const void *data, size_t n)
{
    uint8_t h[8] = {(uint8_t)(n + 4), (uint8_t)((n + 4) >> 8), (uint8_t)((n + 4) >> 16), 'D', id[0], id[1], id[2], id[3]};
    return n && n <= ELO_DATA && elo_all(h, 8, 1) && elo_all((void *)(uintptr_t)data, n, 1);
}
/* a page or the ports, of any size up to ELO_PIECE */
static inline int elo_put(int kind, const char *text)
{
    size_t n = strlen(text);
    uint8_t h[4] = {(uint8_t)n, (uint8_t)(n >> 8), (uint8_t)(n >> 16), (uint8_t)kind};
    return n <= ELO_PIECE && elo_all(h, 4, 1) && elo_all((void *)(uintptr_t)text, n, 1);
}
/* the ID of a line as the 4 bytes of a piece */
static inline int elo_id(uint8_t id[4], const char *hex)
{
    for (int i = 0; i < 8; i++) {
        int c = hex[i], v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (v < 0) return 0;
        id[i / 2] = (uint8_t)(i % 2 ? id[i / 2] | v : v << 4);
    }
    return 1;
}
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
