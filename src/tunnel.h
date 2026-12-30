/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* tunnel.h: the network of friends where the kernel does not carry it.
 *
 * tunnel.c does what nl.c asks of the Linux kernel, under the same names
 * (nl_* in elo.h), plus the calls below. */
#ifndef ELO_TUNNEL_H
#define ELO_TUNNEL_H
#include "elo.h"

/* Local socket used by a WireGuard endpoint (ep.via). */
#define VIA_IKE 1
#define VIA_ALT 2

int tun_news(void);                                            /* a socket that wakes up the main loop */
void tun_heard(void);                                          /* it did; now both of these, until they return -1 */
void tun_again(void);                                          /* or stop before that, and be woken up once more */
int tun_raw(uint8_t *b, int cap, struct ep *from);             /* what came to the port and is not WireGuard */
int tun_ctl(uint8_t *b, int cap, uint32_t *under);             /* messages of friends */
int tun_send(const struct ep *to, const void *b, int n);       /* from the port of WireGuard */
void tun_ctl_send(uint32_t under, const void *b, int n);
int tun_alt(int fd, struct ep *to);                            /* this friend is reached from this other socket */
void tun_alts(uint64_t in_use);                                /* which of those are still needed */
void tun_rules(int open, int lan, const struct rule *r, int n);
void tun_guests(const struct guest *g, int n, const struct list lists[MAX_LISTS]); /* before tun_rules */
void tun_door(uint32_t from, uint16_t port, int64_t until);    /* this friend may call this TCP port until then */
void tun_shout(const uint8_t *ip, int n);                      /* a packet of this PC for all friends; any thread */

/* the network card of the system: win/net.c, or a TUN device of Linux in the tests */
int card_open(uint32_t ip, uint32_t mtu);
void card_close(void);
int card_up(uint32_t ip, uint32_t mtu);
int card_addr6(const uint8_t ip[16]);         /* may fail: IPv6 can be turned off */
void card_games(int on);                      /* searches for games on the whole network also go to friends */
uint8_t *card_take(int *n);                   /* the next packet of this PC, or 0 */
void card_done(uint8_t *b);
void card_give(const uint8_t *b, int n);      /* a packet of a friend */
void card_wait(int64_t ms);
void card_wake(void);
#endif
