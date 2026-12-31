/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "video.h"
#include <memory>

// What compresses the picture of a shared screen, and what opens it. It is the
// VP9 of video.h, as every Elo has, and between two Enlaces also AV1, HEVC or
// H.264 made by the graphics card, which takes that work off the processor.
//
// Who shows starts with VP9 and, if there is a card here, asks what the other
// side opens: a message 'E' with one letter, '0' + the codecs of card.h. An Elo
// does not know that message and goes on with VP9. An Enlace answers with one
// letter of the same kind, and may say it again: that asks for a full picture,
// and without a codec in it that one is not used any more. A picture of the
// card comes with a head of five bytes, which no VP9 begins with:
//   codec, with CARD_FULL when it is a full picture   width[2]   height[2]
// The size is there because some cards only make AV1 with a few rows more. Its
// shades go from 0 to 255 (BT.601), and not from 16 to 235 as those of VP9:
// the grays of a desktop come out closer.
//
// The picture may be on the card from the start (card_picture.h). Then elo-card
// takes it from there, and nothing of it passes through this program.
//
// The card is worked by elo-card, a program of its own. When it fails, VP9 goes
// on from the same picture; when the other side cannot open what came, it says
// so. Nothing of this is ever a reason to end the connection.
enum { CARD_FULL = 64 };

class Beside; // the other program, and the memory that both see
struct Lines; // three planes
class ScreenEncoder {
public:
    ScreenEncoder();
    ~ScreenEncoder();
    static bool use(int on = -1);  // the choice of the person; false: only VP9
    static bool here();            // this PC has a card, and the program for it
    static bool possible();        // it makes sense to ask the other side
    void opens(int codecs);        // what everybody who watches opens
    int codec() const;             // that goes out now, as in card.h; 0: VP9
    // as in VideoEncoder. Here width() is 0 when the next picture has to be a new one, not the last one again
    void goal(int height, int fps, int kbit);
    void rate(int kbit);
    void restart();
    bool encode(const Picture &p, int64_t ms, std::vector<uint8_t> &out, bool &full);
    bool again(int64_t ms, std::vector<uint8_t> &out, bool &full);
    int width() const, height() const;
    // A picture that is on the card, read by it into memory and made w x h: for
    // VP9, and for the small one that who shows sees. It lasts until the next
    // call of anything here. False: it could not, and the desktop was told so
    bool bring(Picture &p, int w, int h);
private:
    struct State;
    std::unique_ptr<State> s;
};
class ScreenDecoder {
public:
    // quick: somebody uses that PC, and every millisecond counts: the processor
    // is a little faster than the card. To only watch, the card does it, if it can
    explicit ScreenDecoder(bool quick = false);
    ~ScreenDecoder();
    void asked();                  // an 'E' came
    char says();                   // what the other side has to hear now; 0: nothing
    int codec() const;             // of the last picture; 0: VP9
    bool on_card() const;          // the card opens it here
    bool decode(const uint8_t *data, size_t n);
    int width() const, height() const;
    bool draw(uint8_t *out, int stride, int w, int h) const;
private:
    struct State;
    std::unique_ptr<State> s;
};
inline const char *codec_name(int codec) { return codec == 1 ? "AV1" : codec == 2 ? "HEVC" : codec == 4 ? "H.264" : "VP9"; }
