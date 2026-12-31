/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <functional>
#include <unistd.h>

// A picture that the desktop left on the graphics card, instead of in plain
// memory: a dmabuf whose rows have no pattern, 4 bytes for each point. Only
// elo-card can look into it. The desktop gets the buffer back when this goes.
struct CardPicture {
    int fd = -1;                          // of its own
    int all_w = 0, all_h = 0, row = 0, offset = 0, x = 0, y = 0; // what counts begins at x, y; how large it is says Picture
    std::function<void()> back, refuse;   // refuse: the card cannot use it here. From now on they come in plain memory
    CardPicture() = default;
    CardPicture(const CardPicture &) = delete;
    ~CardPicture() { if (fd >= 0) ::close(fd); if (back) back(); }
};
