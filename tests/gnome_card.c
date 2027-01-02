/* SPDX-License-Identifier: GPL-3.0-or-later */
/* For grab.sh: GNOME leaves no picture on a card that is only pretended, and it knows
 * one by its name. With this in LD_PRELOAD it does. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <string.h>
const unsigned char *glGetString(unsigned what)
{
    static const unsigned char *(*real)(unsigned);
    if (!real) *(void **)&real = dlsym(RTLD_NEXT, "glGetString");
    const unsigned char *s = real(what);
    return what == 0x1F01 /* GL_RENDERER */ && s && !strncmp((const char *)s, "llvmpipe", 8) ? (const unsigned char *)"pretended" : s;
}
