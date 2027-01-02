/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c, after the files that it calls. What own.h promises. */
static void own_save(FILE *f) { grants_save(f), councils_save(f), tickets_save(f), orgs_save(f), domains_save(f), onion_save(f), fwds_save(f), past_save(f), passage_save(f); }
static int own_load(const char *l)
{
    if (!strncmp(l, "access ", 7)) return grant_load(l + 7), 1;
    if (!strncmp(l, "lease ", 6)) return lease_load(l + 6), 1;
    return ticket_load(l) || council_load(l) || org_load(l) || domain_load(l) || onion_load(l) || fwd_load(l) || past_load(l) || passage_load(l);
}
static char said[CODE_MAX + 1];
static int own_text(struct client *c)
{
    if (past_out) { client_send(c, past_out), free(past_out), past_out = 0, client_send(c, "ok\n"); return 1; } /* history.h: the ok comes after them */
    if (!*said) return 0;
    client_send(c, strcat(said, "\n")), *said = 0, dirty = 1;
    return 1;
}
static int own_order_(const char *what, char *arg, const char **err);
static int own_order(const char *what, char *arg, const char **err)
{
    int over = !strcmp(what, "ticket") || (!strcmp(what, "organic") && strncmp(arg, "new ", 4)) ? onion_inside(arg) : 0; /* an invitation that goes over Tor has one of these in it */
    if (over < 0) return *err = onion_wrong[-over], 1;
    int mine = own_order_(what, arg, err);
    if (over && !*err) onion_joined();
    return mine;
}
static const char *own_paste(char *arg)
{
    int over = onion_inside(arg);
    const char *err = over < 0 ? onion_wrong[-over] : paste(arg);
    if (over && !err) onion_joined();
    return err;
}
static int own_order_(const char *what, char *arg, const char **err)
{
    if (!strcmp(what, "ultra")) return *err = ultra_order(arg), 1;
    if (!strcmp(what, "tor")) return *err = onion_order(arg), 1;
    if (!strcmp(what, "organic")) return *err = org_order(arg), 1;
    if (!strcmp(what, "forward")) return *err = fwd_order(arg), 1;
    if (!strcmp(what, "passage")) return *err = passage_order(arg), 1;
    if (!strcmp(what, "history")) return *err = past_order(arg), 1;
    if (!strcmp(what, "domain")) return *err = domain_order(arg), 1;
    if (!strcmp(what, "retry")) looks_again(), onion_retry();
    if (org_other(what, arg, said, err)) return 1;
    if (!strcmp(what, "ticket")) return *err = ticket_order(arg, said), 1;
    if (!strcmp(what, "reinvite") && net_by_id(arg) && own_host(net_by_id(arg))) own_reinvite(net_by_id(arg));
    if (strcmp(what, "access")) return council_order(what, arg, err);
    return *err = access_order(arg), 1;
}
static int64_t own_tick(void)
{
    int64_t next = grants_tick(), t;
    if ((t = kins_tick()) < next) next = t;
    if ((t = talks_tick()) < next) next = t;
    if ((t = councils_tick()) < next) next = t;
    if ((t = tickets_tick()) < next) next = t;
    if ((t = orgs_tick()) < next) next = t;
    if (!ultra && (t = domains_tick()) < next) next = t;
    if ((t = onion_tick()) < next) next = t;
    if ((t = fwds_tick()) < next) next = t;
    if ((t = past_tick()) < next) next = t;
    return next;
}
static size_t own_room(void)
{
    size_t n = 2000 + fwds_room() + (size_t)ndnames * (20 + DOMAIN_MAX);
    for (int i = 0; i < MAX_NETS; i++) if (nets[i].used) n += 160 + MAX_LISTS * 110 + CHAIRS * 11 + (council_of(&nets[i]) ? POSTS * 25 + SLIPS * 11 : 0) + TICKETS_NET * 110 + 20 + org_room(&nets[i]);
    for (int i = 0; i < MAX_LISTS; i++) if (grants[i].used) n += 1100;
    for (int i = 0; i < MAX_PEERS; i++) if (peers[i].used) n += (guest_of(&peers[i], &(struct guest){0}) ? 1500 : 0) + (talks_to(&peers[i]) ? 3000 : 0);
    return n;
}
static void own_net_json(const struct net *t, char *b, size_t cap, size_t *at)
{
    size_t n = *at;
    const struct peer *o = t->mine ? 0 : by_pub(t->owner); /* empty: this PC, or a network that I am no longer in */
    ADD(",\"owner\":\"");
    if (o) ADD("%02x%02x%02x%02x", o->id[0], o->id[1], o->id[2], o->id[3]);
    ADD("\",\"blocked\":[");
    for (int k = 0, f = 1; k < t->n && t->state == N_MEMBER; k++) if (blocked(t->m[k])) {
        uint8_t h[32];
        crypto_blake2b(h, 32, t->m[k], 32);
        ADD("%s{\"id\":\"%02x%02x%02x%02x\",\"name\":\"", f ? "" : ",", h[0], h[1], h[2], h[3]), f = 0;
        jstr(b, cap, &n, spare_name(t->m[k])), ADD("\"}");
    }
    ADD("]");
    access_json(grant_of(t->id, 1), b, cap, &n), council_json(t, b, cap, &n), tickets_json(t, b, cap, &n), org_json(t, b, cap, &n), onion_net_json(t, b, cap, &n), *at = n;
}
static void own_json(char *b, size_t cap, size_t *at) { domain_json(b, cap, at), onion_json(b, cap, at), fwds_json(b, cap, at), past_json(b, cap, at), passage_json(b, cap, at), ultra_json(b, cap, at); }
static void own_peer_json(const struct peer *p, char *b, size_t cap, size_t *at)
{
    access_json(grant_of(p->card.pub, 0), b, cap, at), reach_json(p, b, cap, at), talk_json(p, b, cap, at), domain_of_json(p, b, cap, at), onion_peer_json(p, b, cap, at);
    if (online(p) && kin_of(p)->knows & KIN_COUNCIL && *at + 40 < cap) *at += (size_t)snprintf(b + *at, cap - *at, ",\"council\":true%s", kin_of(p)->signs ? ",\"manager\":true" : "");
}
static int own_option(const char *o)
{
    if (!strcmp(o, "--version")) return puts("enlace " ENLACE_VERSION), 1;
#ifndef _WIN32 /* no Rust there */
    if (!strncmp(o, "--forward=", 10)) exit(fwd_run(o + 10)); /* forward.h: this is not the service */
    if (!strcmp(o, "--check")) {
        if (!rust_check()) puts("the part in Rust does not work"), exit(1);
        return puts("ok"), 1;
    }
#endif
    return 0;
}
