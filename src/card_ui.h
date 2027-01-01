/* SPDX-License-Identifier: GPL-3.0-or-later */

// The graphics card in the sharing of a screen: what screen_ui.h asks and says
// about it, and the switch in the settings. The codecs are in screen_codec.h.
#include "screen_codec.h"

// What one who watches opens, as it said.
struct Opens {
    std::atomic<int> said{-1};      // -1: nothing yet, or it is an Elo
    std::atomic<bool> news{false};  // and now it needs a full picture
    bool asked = false;
    bool hears(char c) { if (c < '0' || c > '7') return false; said = c - '0', news = true; return true; }
    template <class Out> void ask(Out &out) { if (!asked) asked = true, out.tell('E', QByteArray(1, '7')); }
    // A codec of the card goes out already and somebody new comes: a moment to
    // hear what it opens, or everybody would change twice
    bool wait(int codec, qint64 now) { if (!since) since = now; return codec && asked && said < 0 && now - since < 700; }
private:
    qint64 since = 0;
};
static void card_choice() // before any screen
{
    // the desktop may be gone in a second, with this window: it has to be on the disk
    static const bool told = (ScreenEncoder::stuck = [](bool on) { QSettings s("enlace", "enlace"); s.setValue("screen/card", !on), s.setValue("screen/stuck", on), s.sync(); }, true);
    (void)told;
    static const bool once = (ScreenEncoder::use(QSettings("enlace", "enlace").value("screen/card", true).toBool()), true);
    (void)once;
}
// after the size and the speed: with what it goes, and who opens it here
template <class Job> static QString card_note(const Job &j) { return j.w ? QString("  ·  ") + codec_name(j.codec & 7) : QString(); }
static QString card_title() { return T("Graphics card for screens", "Placa de vídeo nas telas"); }
static QString card_text() { return QSettings("enlace", "enlace").value("screen/stuck").toBool() ? T("Off, because the card stopped answering in the middle of a screen. Turn it on to try again.", "Desligada, porque a placa parou de responder no meio de uma tela. Ligue para tentar de novo.") : T("Sharing a screen weighs much less on the processor. Between two Enlaces.", "Compartilhar a tela pesa bem menos no processador. Entre dois Enlaces."); }
static Switch *card_switch() // none: this PC has no card that Enlace can use
{
    card_choice();
    if (!ScreenEncoder::here()) return nullptr;
    auto *on = new Switch;
    on->setObjectName("card"), on->setAccessibleName(card_title()), on->set(ScreenEncoder::use());
    QObject::connect(on, &QAbstractButton::clicked, on, [on] { QSettings s("enlace", "enlace"); s.setValue("screen/card", !on->isChecked()), s.remove("screen/stuck"), on->set(ScreenEncoder::use(!on->isChecked())); });
    return on;
}
