/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c. The service of Enlace is the one of Elo, with these
 * places where it asks for more. Each is one line there, away from the ends of
 * the lists where Elo adds its own, so that a new Elo comes in without a
 * conflict. A new function of Enlace goes in a file of its own, and is called
 * from own_svc.h: not from one more place in elod.c.
 *
 * The ports of each friend (access.h) also touch the firewall and who is a
 * friend, and there it is not one line: look for "blocked" and "guest". A
 * network with several administrators is in council.h, and its
 * managers in manager.h. The invitations that are one text are in ticket.h. A
 * network that belongs to nobody is in organic.h. A name of the Internet as a
 * place to meet is in domain.h, and the network of Tor as one in onion.h. Ports
 * that go on to another PC are in forward.h, what the system sends on by
 * itself in passage.h, the conversations that stay on this one in history.h,
 * and the profile that only talks inside Tor in ultra.h. */
#ifndef OWN_H
#define OWN_H
#include <stdio.h>
#include "enlace.h"
#include "rust.h"
static int ultra;                                     /* this is the mode Ultra, see ultra.h: everything inside Tor */
struct peer; struct net; struct ask; struct card; struct client; struct ep;

static void own_save(FILE *f);                       /* the state is written: lines that Elo skips */
static int own_load(const char *l);                  /* one of these lines */
static int own_order(const char *what, char *arg, const char **err); /* an order of the window; err = 0 when it went well */
static const char *own_paste(char *arg);              /* what the person pasted, before the service of Elo reads it */
static int64_t own_tick(void);                       /* when to be called again */
static size_t own_room(void);                        /* how much status the next two write, at most */
static int own_text(struct client *c);                /* the answer of that order was not "ok" */
static void own_net_json(const struct net *t, char *b, size_t cap, size_t *at);
static void own_json(char *b, size_t cap, size_t *at); /* of this PC */
static void own_peer_json(const struct peer *p, char *b, size_t cap, size_t *at);
static int own_send(const struct ep *to, const void *data, size_t n), own_seen(struct peer *p, const struct ep *e); /* onion.h: a packet for who is at the other end of a stream of Tor; 1 = this address is one */
static const struct card *own_face(const struct net *t); /* the card that goes with a request to get in there */
static void own_way(struct peer *p, int c), ultra_pick(void), ultra_start(void), ultra_end(char **argv); /* ultra.h: this friend came by this connection; before and after the state is read, and the last thing */
static const char *ultra_no(const char *what, const char *arg); static int ultra_deaf(uint8_t kind); /* an order, and a message of a friend, that are not for that mode */
static int own_option(const char *o);                /* of the command line */
static void kin_in(struct peer *p, const uint8_t *b, int n), kin_up(struct peer *p); /* compat.h: a message that Elo does not know; the friend connected */
static void own_signing(struct net *t), own_signed(struct net *t); /* council.h: this PC signs a list of members */
static int own_list(struct net *t, const struct peer *p, const uint8_t *b, int n), own_keeps(const struct net *t); /* a newer one arrived: 1 = it was seen to; the key is not for Elo */
static const struct net *own_first(const struct net *t);
static const uint8_t *own_saved(const struct net *t);
static int own_host(const struct net *t), own_secret(const struct net *t, const uint8_t tag[32], uint8_t out[16]), own_quiet(const struct peer *p, const struct net *t); /* manager.h: this PC may invite; the secret of its invitations; no list for this friend yet */
static void own_extra(struct net *t);                /* a list was read: and what the managers decided */
static int own_unseal(const struct net *t, struct card *c, uint8_t face[16], uint8_t k[32], const uint8_t *b, int n); /* ticket.h: 1 = a request that came by a ticket of mine */
static int own_saves(const struct net *t), own_apart(const struct net *t, const uint8_t who[32]), own_hush(const struct peer *to, const struct peer *x); /* organic.h: it is written with my lines; a member that this PC does not connect with; this friend does not get the address of that one */
static int own_shut_out(struct net *t, const uint8_t key_[32], const uint8_t tag[32], const struct card *c, const struct ep *from), own_told(struct net *t, uint32_t what); /* this request has the wrong PIN, or there are too many; the PIN that I gave is wrong */
static void own_let_in(struct net *t, const struct ask *k), own_reinvite(const struct net *t); /* this one was accepted; no invitation is good any more */
#define OWN_USAGE \
    "            admin add NET ID | admin pass NET ID   one more administrator, for good; pass: and leave when it has the key\n" \
    "            manager NET ID 0..3                    a manager: 1 may invite and accept, 2 may remove, 3 both, 0 not any more\n" \
    "            ticket new NET MINUTES HOW | ticket text NET ID | ticket end NET ID\n" \
    "                an invitation for whoever has the text: 1 for many, 2 with a PIN, that comes after it,\n" \
    "                16 over Tor, without the address of this PC, or the sum of them\n" \
    "            ticket use PIN INVITATION | ticket pin NET PIN     join with one that has a PIN; try another PIN\n" \
    "            organic new NAME                       a network that belongs to nobody: each member lets others in\n" \
    "            organic join 0|1 PIN|- INVITATION      0: connect with everybody in it; 1: only with who invited me and who I allow\n" \
    "            organic who NET 0|1 | organic let NET ID 0|1     change that; allow a member, or not any more\n" \
    "            domain set NAME | domain off | domain check     where friends find this PC when its address changed\n" \
    "            tor on | tor off                       friends that have it on too are found there when both addresses changed\n" \
    "            ultra on [NAME] | ultra off            another profile, NAME in it, where everything goes over Tor\n" \
    "            passage open|shut | passage 0|1 PORTS [WHO]   what this PC sends on to a network inside of it, as containers\n" \
    "            history on|off|erase | history clear WHO   conversations stay on this PC; WHO: a friend or a network\n" \
    "            forward add PORTS[@MINUTES] IP:PORT[!] WHO     what comes to these ports of this PC goes on to that place. WHO:\n" \
    "                all, a friend, a network, or another network of this PC, as 192.168.0.0/24; !: also to this PC itself\n" \
    "            forward on ID [MINUTES, 0 = no limit] | forward off ID | forward del ID\n" \
    "            access allow tcp/22 WHO | access allow tcp/22@60 WHO | access deny tcp/22 WHO | access everybody 0|1 WHO\n" \
    "                ports of a friend or a network, here for 60 minutes; everybody: the ports that are for all\n" \
    "            access block 0|1 WHO\n" \
    "            access ask tcp/22@60 WHO | access unask - WHO | access yes SEQ WHO | access no SEQ WHO      may I? and the answer\n"
#endif
