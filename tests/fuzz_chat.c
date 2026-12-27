/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The chat of the service against a friend with a hostile program, and against
 * a window that says nonsense. Built with the sanitizers:
 * cc -g -fsanitize=address,undefined -o build/fuzz_chat tests/fuzz_chat.c src/chat.c src/code.c vendor/monocypher.c */
#include "../src/chat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int64_t t = 1000;
static int bad, lines, sent, up = 1;
static uint8_t last[1100];
static int last_n;
static void line(const char *l)
{
    size_t n = strlen(l);
    int quote = 0;
    lines++;
    if (!n || l[n - 1] != '\n' || strchr(l, '\n') != l + n - 1) bad++, printf("FAIL line: %s\n", l);
    for (const char *c = l; *c; c++) if (*c == '\\') c++; else quote += *c == '"';
    if (quote & 1) bad++, printf("FAIL quotes: %s\n", l);
}
int chat_send(const uint8_t id[4], const void *b, size_t n) { (void)id; if (!up) return -1; if (n) memcpy(last, b, n), last_n = (int)n, sent++; return 0; }
int chat_door(const uint8_t id[4], uint16_t port) { (void)id; return !port; }
void chat_tell(int client, const char *l) { (void)client; line(l); }
void chat_notice(const char *l) { if (strchr(l, '\n') != l + strlen(l) - 1 || strlen(l) > 400) bad++, printf("FAIL notice: %s\n", l); }
void chat_random(void *p, size_t n) { for (uint8_t *b = p; n--;) *b++ = (uint8_t)rand(); }
int64_t chat_mono(void) { return t; }
int64_t chat_clock(void) { return t; }
void chat_changed(void) {}
int main(int argc, char **argv)
{
    long rounds = argc > 1 ? atol(argv[1]) : 400000;
    static const char *const what[] = {"say", "offer", "share", "take", "drop", "filed", "path", "x"};
    static const char kinds[] = "TOSAXZ";
    srand(7);
    for (long k = 0; k < rounds; k++) {
        uint8_t id[4] = {(uint8_t)(rand() % 3)}, b[1300];
        int n = rand() % 8 ? rand() % 60 : rand() % 1300;
        t += rand() % 200, up = rand() % 50 > 0;
        chat_random(b, (size_t)n);
        if (rand() % 3) for (int i = 10; i < n; i++) b[i] = (uint8_t)"aé\n\"\\/.: 😄"[rand() % 15];
        if (rand() % 20) b[0] = rand() % 4 ? 'C' : 'c';
        if (n > 9) b[9] = (uint8_t)kinds[rand() % 6], memset(b + 1, rand() % 40, 8);
        if (n > 18 && rand() % 2) memset(b + 10, rand() % 40, 8);
        if (n > 26 && b[9] == 'A') n = 36;
        if (n > 19 && b[9] == 'X') n = 19;
        uint8_t *exact = malloc((size_t)n + !n); /* so that one byte too far is seen */
        memcpy(exact, b, (size_t)n), chat_in(id, "Zé\"\\", exact, n), free(exact);
        if (last_n > 8 && rand() % 2) last[0] = 'c', chat_in(id, "Zé", last, 9);
        char arg[4096], key[17];
        for (int i = 0, v = rand() % 40; i < 8; i++) snprintf(key + 2 * i, 3, "%02x", v);
        switch (rand() % 8) {
        case 6: snprintf(arg, sizeof arg, "%s /ho\"me\\é/%.*d.mp4", key, rand() % 1100, 7); break;
        case 5: snprintf(arg, sizeof arg, "%s %d", key, rand() % 5); break;
        case 0: snprintf(arg, sizeof arg, "%s %d ../a/b\\\"%c.zip", key, rand(), rand() % 26 + 'a'); break;
        case 1: snprintf(arg, sizeof arg, "%s %d abababababababababababababababab", key, rand() % 70000); break;
        case 2: snprintf(arg, sizeof arg, "%s 1", key); break;
        case 3: memset(arg, "\\n a"[rand() % 4], 3000), arg[3000 - rand() % 2999] = 0; break;
        case 4: for (int i = 0; i < 40; i++) arg[i] = (char)(rand() % 255 + 1); arg[40] = 0; break;
        default: *arg = 0;
        }
        chat_command(rand() % 8, what[rand() % 8], id, "Zé", arg);
        if (!(rand() % 9)) chat_tick(t);
        if (!(rand() % 60)) chat_reading(rand() % 9, rand() % 2 ? id : 0);
        if (!(rand() % 400)) chat_all(rand() % 8);
        if (!(rand() % 90)) chat_client_gone(rand() % 8);
        if (!(rand() % 300)) chat_left(id);
        if (!(rand() % 5000)) chat_forget(id);
        if (chat_unread(id) < 0) bad++;
    }
    for (uint8_t i = 0; i < 3; i++) chat_forget((uint8_t[4]){i});
    printf("%s fuzz chat: %ld rounds, %d lines, %d packets\n", bad ? "FAIL" : "PASS", rounds, lines, sent);
    return !!bad;
}
