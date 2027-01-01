/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elo.h. Ports that only some friends reach: the list of a person
 * or of a network, and the friends for whom there is one. See access.h. */
#define MAX_LISTS 64
#define LIST_PORTS 32  /* 16 that the person gave, and the ones of forward.h */
#define MAX_GUESTS 512
struct list { int n; struct rule r[LIST_PORTS]; };
struct guest { uint32_t ip, id; uint64_t lists; int shut; }; /* id: the end of its IPv6 address; lists: a bit for each; shut: not the ports for everybody */
#define KEPT_MARK 0xE1066    /* Linux: a connection of a friend that goes on without a rule, see firewall() */
#define OPEN_MARK 0xE100000  /* and one that the rules of now let in, with a number of them */
