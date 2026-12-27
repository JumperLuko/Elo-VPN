/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* os.h: the system under the programs in C. Linux is the native one; for
 * Windows, win/port.h gives the same names. First of all the includes. */
#ifndef ELO_OS_H
#define ELO_OS_H
#ifdef _WIN32
#include "win/port.h"
#define USER_NET 1 /* tunnel.c carries the traffic, not the kernel */
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#define sys_error(r) strerror(-(r))
#endif
#endif
