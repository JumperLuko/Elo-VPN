/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c. One call at a time. Only an authenticated tunnel
 * peer sharing a network may ring. Only the accepting/dialling local
 * window can exchange audio. No raw microphone data enters the service.
 *
 * T, operation, random call id[8], then (only for M) sequence[4] and Opus.
 * I invite, Y accepted/heartbeat, D decline, B busy, H hang up.
 * Invitations and heartbeats repeat. Late audio is never retransmitted. */
enum { VOICE_OUT, VOICE_IN, VOICE_LIVE };
static struct {
    struct peer *peer;
    struct client *owner;
    uint8_t token[8];
    char tag[17];
    int state;
    int64_t until, next, budget_at;
    int frames;
} voice;

static void voice_event(struct client *to, const char *event)
{
    struct peer *p = voice.peer;
    char l[80];
    snprintf(l, sizeof l, "voice %s %02x%02x%02x%02x %s\n", event,
             p->id[0], p->id[1], p->id[2], p->id[3], voice.tag);
    if (to) client_send(to, l);
    else chat_tell(-1, l);
}
/* the icon stops ringing: answered, declined, given up */
static void voice_hush(void) { if (voice.state == VOICE_IN) clients_event("hush\n"); }
static void voice_signal(struct peer *p, uint8_t op, const uint8_t *token)
{
    uint8_t b[10] = {'T', op};
    memcpy(b + 2, token, 8);
    ctl_send(p, b, sizeof b);
}
static void voice_begin(struct peer *p, struct client *owner, const uint8_t *token)
{
    voice.peer = p, voice.owner = owner;
    voice.state = owner ? VOICE_OUT : VOICE_IN;
    voice.until = now + 40000;
    voice.next = owner ? now : voice.until;
    if (token) memcpy(voice.token, token, 8);
    else rnd(voice.token, 8);
    for (int i = 0; i < 8; i++) snprintf(voice.tag + i * 2, 3, "%02x", voice.token[i]);
    voice_event(owner, owner ? "calling" : "incoming");
}
static void voice_end(const char *why, char send_op)
{
    struct peer *p = voice.peer;
    if (!p) return;
    memcpy(p->last_call, voice.token, 8);
    p->last_call_until = now + 45000;
    if (send_op) for (int i = 0; i < 3; i++) voice_signal(p, send_op, voice.token);
    voice_hush();
    voice.owner = NULL; /* client_send may itself close the window */
    voice_event(NULL, why);
    memset(&voice, 0, sizeof voice);
    dirty = 1; /* the tray icon shows the call */
}
static void voice_live(struct client *owner)
{
    voice_hush();
    voice.owner = owner;
    voice.state = VOICE_LIVE, dirty = 1;
    voice.until = now + 15000, voice.next = now;
    voice_event(owner, "live");
}
static void voice_receive(struct peer *p, const uint8_t *b, int n)
{
    if (n < 10 || !p->admitted || !p->voice || p->state != S_UP) return;
    uint8_t op = b[1];
    const uint8_t *token = b + 2;
    if (op != 'M' && n != 10) return;
    int same = voice.peer == p && !memcmp(token, voice.token, 8);
    if (op == 'I') {
        if (same) {
            if (voice.state == VOICE_LIVE) voice_signal(p, 'Y', token);
            return;
        }
        if (p->last_call_until > now && !memcmp(p->last_call, token, 8))
            return voice_signal(p, 'H', token);
        if (voice.peer || group_busy()) return voice_signal(p, 'B', token);
        if (p->ring_at > now) return;
        p->ring_at = now + 1500;
        voice_begin(p, NULL, token);
        char line[96];
        snprintf(line, sizeof line, "ring %02x%02x%02x%02x\t%s\n",
                 p->id[0], p->id[1], p->id[2], p->id[3], p->card.name);
        clients_event(line);
        return;
    }
    if (!same) {
        if (op == 'Y') voice_signal(p, 'H', token); /* lost hangup */
        if (op == 'H' && !voice.peer) memcpy(p->last_call, token, 8), p->last_call_until = now + 45000;
        return;
    }
    if (op == 'H' || op == 'D' || op == 'B')
        return voice_end(op == 'D' ? "declined" : op == 'B' ? "busy" : "ended", 0);
    if (op == 'Y' && voice.state != VOICE_IN) {
        voice.until = now + 15000;
        if (voice.state == VOICE_OUT) voice_live(voice.owner);
        return;
    }
    if (op != 'M' || voice.state != VOICE_LIVE || n <= 14 || n > 14 + VOICE_MAX) return;
    if (now >= voice.budget_at) voice.budget_at = now + 1000, voice.frames = 0;
    if (voice.frames >= 80) return;
    voice.frames++;
    char l[64 + 2 * VOICE_MAX];
    int off = snprintf(l, sizeof l, "audio %s ", voice.tag);
    static const char digits[] = "0123456789abcdef";
    for (int i = 10; i < n; i++) l[off++] = digits[b[i] >> 4], l[off++] = digits[b[i] & 15];
    l[off++] = '\n', l[off] = 0;
    client_send(voice.owner, l);
}
/* Audio on local IPC is one-way. It never consumes a command reply. */
static void voice_frame(struct client *c, const char *s)
{
    if (voice.owner != c || voice.state != VOICE_LIVE || voice.peer->state != S_UP ||
        strncmp(s, voice.tag, 16) || s[16] != ' ') return;
    uint8_t b[14 + VOICE_MAX] = {'T', 'M'};
    memcpy(b + 2, voice.token, 8);
    s += 17;
    int n = unhex(&s, b + 10, 4 + VOICE_MAX);
    if (n > 4 && !*s) ctl_send(voice.peer, b, 10 + (size_t)n);
}
static const char *voice_command(struct client *c, const char *arg)
{
    if (!c->watch) return "command";
    if (!strncmp(arg, "dial ", 5)) {
        struct peer *p = peer_find(arg + 5);
        if (voice.peer || group_busy()) return "busy";
        if (!p || !p->admitted || p->state != S_UP) return "not_up";
        if (!p->voice) return "no_voice";
        voice_begin(p, c, NULL);
        return NULL;
    }
    const char *tag = strchr(arg, ' ');
    if (!voice.peer || !tag || strcmp(tag + 1, voice.tag)) return "gone";
    if (!strncmp(arg, "answer ", 7) && voice.state == VOICE_IN) {
        voice_live(c);
        if (voice.peer) for (int i = 0; i < MAX_CLIENTS; i++)
            if (clients[i].fd >= 0 && clients[i].watch && &clients[i] != c) voice_event(&clients[i], "ended");
    } else if (!strncmp(arg, "end ", 4) && (!voice.owner || voice.owner == c))
        voice_end("ended", voice.state == VOICE_IN ? 'D' : 'H');
    else return "gone";
    return NULL;
}
static int64_t voice_tick(void)
{
    if (!voice.peer) return now + 3600000;
    if (!voice.peer->admitted || !voice.peer->voice || now >= voice.until) {
        voice_end(voice.state == VOICE_LIVE ? "lost" : "missed", 'H');
        return now + 3600000;
    }
    if (voice.state != VOICE_IN && now >= voice.next) {
        voice_signal(voice.peer, voice.state == VOICE_OUT ? 'I' : 'Y', voice.token);
        voice.next = now + (voice.state == VOICE_OUT ? 900 : 2000);
    }
    return voice.next < voice.until ? voice.next : voice.until;
}
