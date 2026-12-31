/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c. Invitations that are one text, for whoever has it.
 *
 * Elo invites one code of one friend: the friend sends it, and gets the
 * invitation back. Here the text goes first, and nothing comes back but the
 * request to get in, which the person of this PC accepts or not, as always.
 *
 * The text is C_OPEN, the invitation of Elo before 0.13.0, that every Elo still
 * takes. In that one was the secret of the network. In this one is a secret made
 * for this invitation, that ends with it: a ticket. Only this PC knows its
 * tickets, and who has one can ask, not get in.
 *
 * It can have a PIN of four digits, that the friend hears in another way. Then
 * the text begins with "enlace-", and Elo cannot use it. The PIN is not in the
 * text, and does not close it: whoever has the text could try the ten thousand
 * PINs at home in no time. This PC is the one that looks at it, with each request,
 * and after some wrong ones the invitation is over. So the PIN says who can ask.
 * It does not hide the address of this PC, which is in the text. */
enum { TICKETS = 16, TICKETS_NET = 4, TICKET_ASKS = 4, TICKET_HOME = 2, TICKET_LATE = 3600, TICKET_MOST = 7 * 24 * 60, TICKET_TRIES = 10, TICKET_TRIES_MANY = 30 };
enum { C_TREE = 10, C_TREE_PIN, C_TREE_CODE }; /* of a network of organic.h: as C_OPEN, as that with a PIN, and as C_INVITE. Always after "enlace-" */
enum { TK_MANY = 1, TK_PIN = 2, TK_USED = 4, TK_SHUT = 8, TICKET_TOR = 16 }; /* for more than one person; with a PIN; who it was for is in; too many wrong PINs; over Tor, see onion.h */
struct ticket;
static void onion_text(const struct net *t, const struct ticket *k, char out[CODE_MAX]);
static int own_tor(void); /* there is a tor in this PC */
static struct ticket { uint8_t net[8], secret[16]; int used, how, pin, nwrong; int64_t until; uint32_t wrong[TICKET_TRIES_MANY]; } tickets[TICKETS]; /* until: seconds since 1970 */

/* The end of the secret says that an Enlace made it: that one can hear of my
 * photo and answer, as with the other invitations. An old Elo cannot. */
static void ticket_mark(const uint8_t secret[16], const struct net *t, uint8_t o[4]) { crypto_blake2b_keyed(o, 4, secret, 12, t->npub, 32); }
static int own_ticket(const struct net *t)
{
    uint8_t o[4];
    ticket_mark(t->secret, t, o);
    return !memcmp(o, t->secret + 12, 4);
}
/* What the guest shows for the PIN, in place of its code: 16 bytes that are new
 * each time, and 16 that only who has the text and the PIN comes to. It is of this
 * PC only, so nobody else can send it again as its own. */
static void ticket_proof(const uint8_t secret[16], int pin, const uint8_t who[32], uint8_t tag[32])
{
    uint8_t m[4 + 16 + 32];
    put32(m, (uint32_t)pin), memcpy(m + 4, tag, 16), memcpy(m + 20, who, 32);
    crypto_blake2b_keyed(tag + 16, 16, secret, 16, m, sizeof m);
}
static int ticket_open(const struct ticket *k) { return k->used && !(k->how & TK_USED) && wall() / 1000 < k->until; }
static int ticket_live(const struct ticket *k) { return ticket_open(k) && !(k->how & TK_SHUT); }
static struct net *ticket_net(const struct ticket *k)
{
    for (int i = 0; i < MAX_NETS; i++) if (nets[i].used && !memcmp(nets[i].id, k->net, 8)) return &nets[i];
    return 0;
}
/* the one that this request came by: its messages are sealed with that secret */
static struct ticket *ticket_of(const struct net *t, const uint8_t key_[32])
{
    uint8_t k[32];
    for (int i = 0; i < TICKETS; i++) if (tickets[i].used && !memcmp(tickets[i].net, t->id, 8)) {
        seal_key(tickets[i].secret, t, k);
        if (!crypto_verify32(k, key_)) return &tickets[i];
    }
    return 0;
}
static void ticket_end(struct ticket *k)
{
    struct net *t = ticket_net(k);
    for (int i = 0; t && i < MAX_ASK; i++) if (t->ask[i].used && ticket_of(t, t->ask[i].key) == k) ask_clear(&t->ask[i]);
    crypto_wipe(k, sizeof *k), dirty = 1, save_soon();
}
static void own_reinvite(const struct net *t)
{
    for (int i = 0; i < TICKETS; i++) if (tickets[i].used && !memcmp(tickets[i].net, t->id, 8)) ticket_end(&tickets[i]);
}
/* A request to get in that came by a ticket. It is as the others, or as the
 * ones before 0.13.0, without the code and the photo. After its time it only
 * goes on for who asked before, so that the two PCs still find each other. */
static int own_unseal(const struct net *t, struct card *c, uint8_t face[16], uint8_t k[32], const uint8_t *b, int n)
{
    uint8_t o[16 + CARD_MAX];
    if (n < 49 || n > SEAL_MAX || memcmp(b, t->id, 8)) return 0;
    for (int i = 0; i < TICKETS; i++) if (tickets[i].used && !memcmp(tickets[i].net, t->id, 8)) {
        seal_key(tickets[i].secret, t, k);
        for (int h = 40, face_n = 16; h >= 8; h -= 32, face_n -= 16) {
            int m = n - h - 40;
            if (m <= face_n || m > face_n + CARD_MAX || crypto_aead_unlock(o, b + h + 24, k, b + h, b, (size_t)h, b + h + 40, (size_t)m)) continue;
            if (card_unpack(c, o + face_n, m - face_n)) return 0;
            memcpy(face, face_n ? o : no_photo, 16);
            return ticket_open(&tickets[i]) || member(t, c->pub) >= 0 || ask_of((struct net *)t, c->pub);
        }
    }
    return 0;
}
/* The answer to a wrong PIN goes in the message that says that a request came,
 * in two bits that no photo has a part for. */
enum { PIN_WRONG = 1u << 30, PIN_SHUT = 1u << 31 };
static void ticket_tell(const struct net *t, const struct card *c, const uint8_t key_[32], const uint8_t tag[32], const struct ep *from, uint32_t what)
{
    uint8_t d[20] = {0}, b[1 + KNOCK_HEAD + sizeof d] = {'K'};
    struct peer *p = by_pub(c->pub);
    put32(d + 16, what);
    int n = knock(t, tag, key_, 4, d, sizeof d, b + 1);
    if (p && p->state == S_UP) ctl_send(p, b, (size_t)n + 1);
    if (from) raw_send(from, b + 1, (size_t)n);
}
/* A request that arrived by itself. With a wrong PIN it is not shown to anybody.
 * The guest repeats it, and that is still one try. A reply code that the person
 * of this PC pastes does not come here: it was given by hand.
 *
 * And the text can go from hand to hand, and each hand can make up as many people
 * as it likes. A few of them wait at a time, and few from one address. */
static int own_shut_out(struct net *t, const uint8_t key_[32], const uint8_t tag[32], const struct card *c, const struct ep *from)
{
    struct ticket *k = ticket_of(t, key_);
    uint8_t want[32];
    int all = 0, same = 0, seen = 0;
    if (!k) return 0;
    if (k->how & TK_PIN) {
        memcpy(want, tag, 16), ticket_proof(k->secret, k->pin, c->pub, want);
        int right = !crypto_verify32(want, tag);
        if (!right && !(k->how & TK_SHUT)) {
            for (int i = 0; i < k->nwrong; i++) seen |= k->wrong[i] == get32(tag + 16);
            if (!seen) k->wrong[k->nwrong++] = get32(tag + 16), save_soon();
            if (k->nwrong >= (k->how & TK_MANY ? TICKET_TRIES_MANY : TICKET_TRIES)) k->how |= TK_SHUT, dirty = 1;
        }
        if (!right || k->how & TK_SHUT) return ticket_tell(t, c, key_, tag, from, k->how & TK_SHUT ? PIN_SHUT : PIN_WRONG), 1;
    }
    for (int i = 0; i < MAX_ASK; i++) if (t->ask[i].used && !t->ask[i].refused && ticket_of(t, t->ask[i].key) == k) all++, same += from && t->ask[i].from.port && ep_same_ip(&t->ask[i].from, from);
    return all >= TICKET_ASKS || same >= TICKET_HOME;
}
/* the side of the guest: what the other PC said of the PIN that is in use now */
static struct { uint8_t tag[32]; uint32_t what; } pin_said[MAX_NETS];
static uint32_t pin_told(const struct net *t) { return t->state == N_JOIN && !memcmp(pin_said[t - nets].tag, t->tag, 32) ? pin_said[t - nets].what : 0; }
static int own_told(struct net *t, uint32_t what)
{
    what &= PIN_WRONG | PIN_SHUT;
    if (what && pin_told(t) != what) memcpy(pin_said[t - nets].tag, t->tag, 32), pin_said[t - nets].what = what, dirty = 1;
    return what != 0;
}
static int pin_read(const char *s) { return strspn(s, "0123456789") == 4 && (!s[4] || s[4] == ' ') ? atoi(s) : -1; }
static void pin_use(struct net *t, int pin)
{
    rnd(t->tag, 16), ticket_proof(t->secret, pin, pub, t->tag);
    t->tagged = 1, t->heard = 0, t->since = now, t->next_ask = 0, dirty = 1, save_soon();
}
static const char *ticket_use(const char *l)
{
    static char code[2000];
    uint8_t b[BLOB_MAX];
    const char *text = l;
    int pin = pin_read(l);
    while (*text && strncasecmp(text, "enlace-", 7)) text++;
    if (!*text) return "text";
    snprintf(code, sizeof code, "elo-%s", text + 7);
    if (code_read(b, code) < 51 || b[0] != C_OPEN) return "text";
    if (pin < 0) return "pin";
    const char *err = paste(code);
    if (!err) pin_use(net_by_key(b + 1), pin);
    return err;
}
/* accepted: a ticket for one person is used up, and the others that came by it go */
static void own_let_in(struct net *t, const struct ask *a)
{
    struct ticket *k = ticket_of(t, a->key);
    if (!k || k->how & TK_MANY) return;
    k->how |= TK_USED;
    for (int i = 0; i < MAX_ASK; i++) if (&t->ask[i] != a && t->ask[i].used && ticket_of(t, t->ask[i].key) == k) ask_clear(&t->ask[i]);
}
static const char *ticket_text(const struct net *t, const struct ticket *k, char out[CODE_MAX])
{
    uint8_t b[50 + NAME_MAX_LEN + CARD_MAX] = {(uint8_t)(!own_saves(t) ? C_OPEN : k->how & TK_PIN ? C_TREE_PIN : C_TREE)};
    int nl = (int)strlen(t->name);
    if (!ready || !have_card) return "starting";
    if (k->how & TICKET_TOR) {
        onion_text(t, k, out), memmove(out + 7, out + 4, strlen(out) - 3), memcpy(out, "enlace-", 7);
        if (k->how & TK_PIN) snprintf(out + strlen(out), 6, " %04d", k->pin);
        return 0;
    }
    memcpy(b + 1, t->npub, 32), memcpy(b + 33, k->secret, 16);
    b[49] = (uint8_t)nl, memcpy(b + 50, t->name, (size_t)nl);
    code_write(b, 50 + nl + card_pack(&me, b + 50 + nl), out);
    if (k->how & TK_PIN || own_saves(t)) { /* another beginning, so that Elo says that it does not know this */
        size_t n = strlen(out);
        memmove(out + 7, out + 4, n - 3), memcpy(out, "enlace-", 7);
        if (k->how & TK_PIN) snprintf(out + n + 3, 6, " %04d", k->pin);
    }
    return 0;
}
static void ticket_id(const struct ticket *k, char o[9])
{
    uint8_t h[4];
    crypto_blake2b(h, 4, k->secret, 16);
    snprintf(o, 9, "%02x%02x%02x%02x", h[0], h[1], h[2], h[3]);
}
/* ticket new NET MINUTES 0..3 | ticket text NET ID | ticket end NET ID
 * The first two answer with the text, and the PIN after it.
 * ticket use PIN INVITATION | ticket pin NET PIN: of the guest */
static const char *ticket_order(char *l, char *out)
{
    char what[8], net_[9], id[9], o[9];
    int minutes, how, live = 0;
    struct ticket *k = 0;
    if (!strncmp(l, "use ", 4)) return ticket_use(l + 4);
    if (sscanf(l, "%7s %8s", what, net_) != 2) return "command";
    struct net *t = net_by_id(net_);
    if (!t) return "unknown";
    if (!strcmp(what, "pin")) {
        int pin = strlen(l) > 13 ? pin_read(l + 13) : -1;
        return pin < 0 ? "pin" : t->state != N_JOIN ? "unknown" : (pin_use(t, pin), NULL);
    }
    if (!own_host(t)) return "not_owner";
    if (!strcmp(what, "new")) {
        if (sscanf(l, "%*s %*s %d %d", &minutes, &how) != 2 || minutes < 1 || minutes > TICKET_MOST || how & ~(TK_MANY | TK_PIN | TICKET_TOR)) return "command";
        if (how & TICKET_TOR && !own_tor()) return "tor";
        if (t->state == N_PAUSED) return "paused";
        if (!ready || !have_card) return "starting";
        for (int i = 0; i < TICKETS; i++) if (!tickets[i].used) k = &tickets[i];
        else live += ticket_open(&tickets[i]) && !memcmp(tickets[i].net, t->id, 8);
        if (!k || live >= TICKETS_NET) return "tickets";
        uint32_t pin;
        memcpy(k->net, t->id, 8), rnd(k->secret, 12), ticket_mark(k->secret, t, k->secret + 12), rnd(&pin, 4);
        if (how & TK_PIN) k->pin = (int)(pin % 10000);
        k->used = 1, k->how = how, k->until = wall() / 1000 + minutes * 60;
        save_soon();
        return ticket_text(t, k, out);
    }
    if (sscanf(l, "%*s %*s %8s", id) != 1) return "command";
    for (int i = 0; i < TICKETS; i++) if (tickets[i].used && !memcmp(tickets[i].net, t->id, 8) && (ticket_id(&tickets[i], o), !strcmp(id, o))) k = &tickets[i];
    if (!k || !ticket_open(k)) return "unknown";
    if (!strcmp(what, "text")) return k->how & TK_SHUT ? "pin_shut" : ticket_text(t, k, out);
    return strcmp(what, "end") ? "command" : (ticket_end(k), NULL);
}
static int64_t tickets_tick(void)
{
    int64_t next = INT64_MAX, w = wall() / 1000;
    static int alive;
    int n = 0;
    for (int i = 0; i < TICKETS; i++) if (tickets[i].used) {
        struct net *t = ticket_net(&tickets[i]);
        if (!t || !own_host(t) || w >= tickets[i].until + TICKET_LATE || tickets[i].until > w + TICKET_MOST * 60) { ticket_end(&tickets[i]); continue; }
        n += ticket_live(&tickets[i]);
        int64_t left = (ticket_live(&tickets[i]) ? tickets[i].until : tickets[i].until + TICKET_LATE) - w;
        if (now + left * 1000 < next) next = now + left * 1000;
    }
    if (n != alive) alive = n, dirty = 1;
    return next;
}
static void tickets_save(FILE *f)
{
    for (int i = 0; i < TICKETS; i++) if (tickets[i].used) fputs("ticket ", f), hex(f, tickets[i].net, 8), hex(f, tickets[i].secret, 16), fprintf(f, "%d %lld %d %d\n", tickets[i].how, (long long)tickets[i].until, tickets[i].pin, tickets[i].nwrong);
}
static int ticket_load(const char *l)
{
    if (strncmp(l, "ticket ", 7)) return 0;
    struct ticket k = {.used = 1};
    long long until;
    l += 7;
    if (unhex(&l, k.net, 8) != 8 || unhex(&l, k.secret, 16) != 16 || sscanf(l, "%d %lld %d %d", &k.how, &until, &k.pin, &k.nwrong) != 4 || k.nwrong < 0 || (k.nwrong >= TICKET_TRIES_MANY && !(k.how & TK_SHUT))) return 1;
    k.until = until;
    for (int i = 0; i < TICKETS; i++) if (!tickets[i].used) return tickets[i] = k, 1;
    return 1;
}
static void tickets_json(const struct net *t, char *b, size_t cap, size_t *at)
{
    size_t n = *at;
    char id[9];
    int f = 1;
    for (int i = 0; i < TICKETS; i++) if (ticket_open(&tickets[i]) && !memcmp(tickets[i].net, t->id, 8)) {
        ticket_id(&tickets[i], id);
        ADD("%s{\"id\":\"%s\",\"many\":%s,\"until\":%lld", f ? ",\"tickets\":[" : ",", id, tickets[i].how & TK_MANY ? "true" : "false", (long long)tickets[i].until), f = 0;
        if (tickets[i].how & TICKET_TOR) ADD(",\"tor\":true");
        if (tickets[i].how & TK_PIN) ADD(",\"pin\":\"%04d\"", tickets[i].pin);
        ADD(tickets[i].how & TK_SHUT ? ",\"shut\":true}" : "}");
    }
    if (!f) ADD("]");
    if (pin_told(t)) ADD(",\"pin\":\"%s\"", pin_told(t) == PIN_SHUT ? "shut" : "wrong");
    *at = n;
}
