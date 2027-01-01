/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What the window and enlace-media say to each other. The window asks on the
 * standard input, enlace-media answers each one in order on the standard output,
 * and the pictures come in memory that both see. */
#pragma once
#include <stdint.h>
enum { MEDIA_SLOTS = 4, MEDIA_RATE = 48000 };
enum { MEDIA_VIDEO = 1, MEDIA_AUDIO = 2, MEDIA_LOOPS = 4, MEDIA_STILL = 8, MEDIA_ALPHA = 16 };
/* 'V' the next picture that is not before `at`, w x h, into a slot
 * 'A' the next w samples of sound, 48 kHz with two channels
 * 'S' go to `at`; with slot 1 only near it, which is faster */
struct media_ask { uint32_t what, slot, w, h; int64_t at; };
/* 'I' first of all: w x h as it is to be seen, at = how long, flags
 * 'V' a picture of the moment `at`      'e' there are no more, `at` = where it ends
 * 'A' the sound of `at`, size bytes follow   'E' there is no more
 * 'S' done                              'X' this file cannot be shown */
struct media_say { uint32_t what, slot, w, h; int64_t at; uint32_t size, flags; };
