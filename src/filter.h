/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* filter.h: which packets of friends this PC takes, where there is no nftables. */
#ifndef ELO_FILTER_H
#define ELO_FILTER_H
#include "elo.h"
/* the caller holds a lock; all: sent to everybody; now in milliseconds */
void filter_rules(int open, int lan, const struct rule *r, int n);
void filter_guests(const struct guest *g, int n, const struct list lists[MAX_LISTS]);
void filter_door(uint32_t from, uint16_t port, int64_t until); /* a TCP port for one friend, IPv4 */
void filter_out(const uint8_t *ip, int n, int all, int64_t now);
int filter_in(const uint8_t *ip, int n, int all, int64_t now);
int filter_noise(const uint8_t *ip, int n);
void filter_forget(void);
#endif
