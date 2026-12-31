/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What the window says to elo-card, the program that talks to the graphics
 * card, and to elo-media when it opens a screen that a friend shows. The window
 * asks on the standard input, each question gets one answer in order on the
 * standard output, and the pictures go through memory that both see: first the
 * compressed one, then, at CARD_BYTES, the open one. */
#pragma once
#include <stdint.h>
enum { CARD_AV1 = 1, CARD_HEVC = 2, CARD_H264 = 4, CARD_CODECS = 7 };
enum { CARD_BYTES = 8 << 20, CARD_POINTS = 8192 * 4352, CARD_MEMORY = CARD_BYTES + CARD_POINTS * 4 };
/* 'O' make pictures of w x h with the first of these codecs that the card has
 * 'E' compress the picture, as w x h; full: a full one
 * 'G' leave the picture in the memory, as w x h, blue first, without a gap
 *     between the rows
 * 'D' open the compressed one, size bytes of this codec */
struct card_ask {
    uint32_t what, codec, w, h, fps, kbit, size, full;
    /* where the picture is. CARD_THERE: a buffer of the card, whose descriptor
     * comes with the question. Its rows have no pattern (linear), 4 bytes for
     * each point, red first when rgb is set. It is all_w x all_h, and what
     * counts is cut_w x cut_h of it, from x, y */
    uint32_t from, rgb, all_w, all_h, row, offset, x, y, cut_w, cut_h;
};
enum { CARD_HERE, CARD_THERE, CARD_SAME }; /* in the memory (NV12, w x h), on the card, or the last one again */
/* 'O' the codec that it is     'E' size bytes, and if it is a full one
 * 'D' a picture of w x h: Y with rows of `row` bytes, then, after h rows, UV
 *     together (nv12) or U and V with rows of half of that
 * 'G' it is there              'N' there is no picture yet
 * 'Y' that buffer cannot be used here (size: how far it got)   'X' it did not work */
struct card_say { uint32_t what, codec, w, h, row, nv12, size, full; };
