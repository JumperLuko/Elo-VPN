/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What comes from other people: codes and cards. Built with the sanitizers. */
#include "../src/elo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void)
{
    struct card c = {.port = 24601, .n = 3, .stamp = 7}, d;
    char code[CODE_MAX], t[CODE_MAX + 80];
    uint8_t b[CARD_MAX];
    int bad = 0;
    srand(1);
    strcpy(c.name, "Zé 🐟");
    c.c[0].kind = K_LAN, ep_parse(&c.c[0].e, "192.168.0.9", 24601);
    c.c[1].kind = K_V6, ep_parse(&c.c[1].e, "2804:14c::9", 24601);
    c.c[2].kind = K_V4, ep_parse(&c.c[2].e, "8.8.4.4", 555);
    uint8_t raw[BLOB_MAX], back[BLOB_MAX];
    int rn = card_pack(&c, raw);
    code_write(raw, rn, code);
    snprintf(t, sizeof t, "meu codigo: `%s`\n valeu amigo", code);
    bad += code_read(back, t) != rn || card_unpack(&d, back, rn) || strcmp(d.name, c.name) || !ep_eq(&d.c[2].e, &c.c[2].e);
    snprintf(t, sizeof t, "%.40s\n%s oi tudo bem", code, code + 40);
    bad += code_read(back, t) != rn;
    int accepted = 0;
    for (size_t i = 4; i < strlen(code); i++) { /* any wrong letter is noticed */
        strcpy(t, code), t[i] = t[i] == 'a' ? 'b' : 'a';
        if (strcmp(t, code) && code_read(back, t) >= 0) accepted++;
    }
    bad += accepted > 0;
    int n = card_pack(&c, b), ok = 0;
    for (int i = 0; i < 3000000; i++) {
        uint8_t *x = malloc((size_t)n);
        memcpy(x, b, (size_t)n);
        for (int k = rand() % 6; k >= 0; k--) x[rand() % n] = (uint8_t)rand();
        ok += !card_unpack(&d, x, rand() % 4 ? n : rand() % n);
        free(x);
    }
    char *nm[] = {"\xe2\x80\xae" "evil", "a\nb\x1b[31m", "\xff\xfe\xc0\x80", "\xf4\x90\x80\x80x", "ok"};
    for (int i = 0; i < 5; i++) {
        char s[64];
        strcpy(s, nm[i]), name_clean(s);
        for (char *p = s; *p; p++) bad += (unsigned char)*p < 32;
        printf("name %d -> \"%s\"\n", i, s);
    }
    printf("%s: %d damaged cards still well formed, %d damaged codes accepted\n", bad ? "FAIL" : "PASS", ok, accepted);
    return bad;
}
