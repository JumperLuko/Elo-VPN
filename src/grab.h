/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What the window says to enlace-grab, which reads the pictures that the desktop
 * leaves on the graphics card. They go through a socket that keeps each message
 * whole; the points through memory that both see. */
#pragma once
#include <stdint.h>
enum { GRAB_MEMORY = 8192 * 4352 * 4, GRAB_WAYS = 64 };
/* a picture of all_w x all_h, 4 bytes for each point, in the buffer that came with
 * it: what counts begins at x, y and is w x h */
struct grab_ask { uint64_t way; uint32_t all_w, all_h, offset, row, x, y, w, h; };
/* 'F' the first one, when it is ready: how the points may lie in the buffers
 * 'D' it is in the memory, rows of w * 4 bytes; turned: red and blue the other way round
 * 'X' this card does not do it; why: the line of grab.c, and what the driver or the system said */
struct grab_say { uint32_t what, turned, n, why, error; uint64_t ways[GRAB_WAYS]; };
