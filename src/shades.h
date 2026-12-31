/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "video.h"
// The points of a picture as brightness and color, for the encoder. libyuv does
// it with 7 bits, and what is almost gray comes back a little green: (250, 250,
// 251) as (250, 252, 251). A desktop is mostly made of such grays. This one
// rounds to the nearest, in about the same time.
//   step 1: U and V apart; 2: together, as NV12 (v is u + 1)
//   full: 0 to 255, for the codecs of the card; else 16 to 235, as every Elo
//   opens the VP9
// w and h are even. u and v have one point for each four.
void exact_shades(const Picture &p, int w, int h, uint8_t *y, int row, uint8_t *u, uint8_t *v, int uv_row, int step, bool full);
