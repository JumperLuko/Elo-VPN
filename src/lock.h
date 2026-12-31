/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c. The text of a ticket, closed with four words.
 *
 * This never runs in the service: the window and enlace-cli open elod for it,
 * and that process ends. It takes 128 MB for a moment, on purpose: who found
 * the text can try words on a computer of their own, and pays that each time.
 * Four words of 2048 are 17 million million tries, and the invitation lasts
 * hours. The program picks them. People pick words that others guess.
 *
 *   elod lock en|pt UNTIL < code         the text, and the words in another line
 *   elod unlock < the text, the words    the code, or "err" and why
 *
 * The text: "enlace-", and then as the codes of Elo: type 1, salt 16, mac 16,
 * and closed: until when it is good 4 (seconds since 1970), and the code. */
#include "../vendor/words.h"
enum { LOCK_TYPE = 'E', LOCK_HEAD = 33, LOCK_WORDS = 4, LOCK_KB = 128 * 1024, LOCK_TEXT = 12 * LOCK_WORDS };
static const char *lock_word(int lang, int at) /* and how long it is, up to the space */
{
    const char *w = words_of[lang];
    while (at--) w = strchr(w, ' ') + 1;
    return w;
}
/* What a person typed, as the program wrote it: no list has an accent, and who
 * hears a word may write one. -1 - N: the word N is in no list; N: there are only N. */
static int lock_read(const char *t, char o[LOCK_TEXT])
{
    int n = 0, at = 0;
    while (*t) {
        char w[12] = " ";
        size_t k = 1;
        for (;;) {
            unsigned char c = (unsigned char)*t;
            char l = '?';
            if ((c | 32) >= 'a' && (c | 32) <= 'z') l = (char)(c | 32), t++;
            else if (c == 0xc3 && t[1]) l = "aaaaaa?ceeeeiiii?nooooo?ouuuuy?y"[t[1] & 31], t += 2;
            else if ((c == 0xcc || c == 0xcd) && t[1] && k > 1) { t += 2; continue; } /* an accent of its own */
            else if (c >= 0x80) t++;
            else break;
            if (k < 10) w[k++] = l;
        }
        if (k == 1) { t += *t != 0; continue; }
        w[k++] = ' ', w[k] = 0;
        int first = !strncmp(words_of[0], w + 1, k - 1) || !strncmp(words_of[1], w + 1, k - 1);
        if (!first && !strstr(words_of[0], w) && !strstr(words_of[1], w)) return -1 - n;
        if (n++ == LOCK_WORDS) return n;
        memcpy(o + at, w + 1, k - 1), at += (int)k - 1;
    }
    return o[at ? at - 1 : 0] = 0, n;
}
static int lock_key(const char *words, const uint8_t salt[16], uint8_t k[32])
{
    void *work = malloc(LOCK_KB * 1024);
    if (!work) return -1;
    crypto_argon2(k, 32, work, (crypto_argon2_config){CRYPTO_ARGON2_ID, LOCK_KB, 3, 1},
                  (crypto_argon2_inputs){(const uint8_t *)words, salt, (uint32_t)strlen(words), 16},
                  (crypto_argon2_extras){0, (const uint8_t *)"enlace words 1", 0, 14});
    free(work);
    return 0;
}
static const char *lock_close(int lang, uint32_t until, const char *text, char out[CODE_MAX], char words[LOCK_TEXT])
{
    uint8_t p[4 + BLOB_MAX], b[BLOB_MAX] = {LOCK_TYPE}, k[32];
    uint16_t pick[LOCK_WORDS];
    int n = code_read(p + 4, text), at = 0;
    if (n < 0 || p[4] != C_OPEN || n > 512) return "code";
    put32(p, until), rnd(b + 1, 16), rnd(pick, sizeof pick);
    for (int i = 0; i < LOCK_WORDS; i++) {
        const char *w = lock_word(lang, pick[i] & 2047);
        int l = (int)strcspn(w, " ") + 1;
        memcpy(words + at, w, (size_t)l), at += l;
    }
    words[at - 1] = 0;
    if (lock_key(words, b + 1, k)) return "memory";
    crypto_aead_lock(b + LOCK_HEAD, b + 17, k, no_nonce, b, 17, p, (size_t)n + 4); /* each key is used once: the salt is new */
    code_write(b, LOCK_HEAD + 4 + n, out);
    return 0;
}
static const char *lock_open(const char *text, const char *typed, char out[CODE_MAX])
{
    static char bad[20];
    uint8_t b[BLOB_MAX], p[BLOB_MAX], k[32];
    char words[LOCK_TEXT];
    const char *t = text;
    while (*t && strncasecmp(t, "enlace-", 7)) t++;
    if (!*t) return "code";
    char *copy = strdup(t + 3); /* "ace-" */
    if (!copy) return "memory";
    memcpy(copy, "elo-", 4);
    int n = code_read(b, copy), m = n - LOCK_HEAD;
    free(copy);
    if (n < 0) return "code";
    if (b[0] != LOCK_TYPE || m < 4 + 50 || m > 4 + 512) return "newer";
    int got = lock_read(typed, words);
    if (got < 0) return snprintf(bad, sizeof bad, "word %d", -got), bad;
    if (got != LOCK_WORDS) return "words";
    if (lock_key(words, b + 1, k)) return "memory";
    if (crypto_aead_unlock(p, b + 17, k, no_nonce, b, 17, b + LOCK_HEAD, (size_t)m)) return "wrong_words";
    if (wall() / 1000 > (int64_t)get32(p) + 300) return "late"; /* the clocks of two PCs are never the same */
    code_write(p + 4, m - 4, out);
    return 0;
}
static int lock_main(int argc, char **argv)
{
    static char in[CODE_MAX + 600], out[CODE_MAX], words[LOCK_TEXT];
    const char *err;
    int open_ = !strcmp(argv[0], "unlock");
    size_t n = fread(in, 1, sizeof in - 1, stdin);
    in[n] = 0;
    if (open_) {
        char *nl = strrchr(in, '\n');
        if (nl && !nl[1]) *nl = 0, nl = strrchr(in, '\n'); /* the last line has the words */
        if (nl) *nl = 0;
        err = nl ? lock_open(in, nl + 1, out) : "words";
    } else err = argc != 3 ? "command" : lock_close(!strcmp(argv[1], "pt"), (uint32_t)strtoul(argv[2], 0, 10), in, out, words);
    if (err) return printf("err %s\n", err), 1;
    if (open_) puts(out);
    else printf("enlace-%s\n%s\n", out + 4, words);
    return 0;
}
