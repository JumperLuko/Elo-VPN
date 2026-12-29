// SPDX-License-Identifier: GPL-3.0-or-later
//
// Voice messages in the chat. One is a small Opus file with a name of its own,
// "voice-0m12s.opus", and travels like any other file, so an older Elo shows it
// as a song. Here it is a button that plays: pressing it is the yes, and the
// file goes to the folder of Elo that is emptied by itself.
// Included by chat_ui.h.
struct Spoken {
    enum { Most = 1500000, Longest = VoiceNote::Longest };
    static QString name(int seconds) { return QString("voice-%1m%2s.opus").arg(seconds / 60).arg(seconds % 60, 2, 10, QChar('0')); }
    // how many seconds it says to have; -1: another kind of file
    static int seconds(const QString &file, qint64 size)
    {
        static const QRegularExpression r("^voice-([0-5])m([0-5][0-9])s( \\([0-9]{1,3}\\))?\\.opus$");
        auto m = r.match(file);
        return m.hasMatch() && size > 0 && size <= Most && show_media() ? m.captured(1).toInt() * 60 + m.captured(2).toInt() : -1;
    }
    // All of its sound, one channel at 48 kHz. elo-media opens it, as every file
    // that came from outside; nothing of what that says is believed.
    Helper helper;
    std::vector<int16_t> pcm;
    std::atomic<bool> stop{false};
    bool read(const QString &path)
    {
        const uint32_t n = MEDIA_RATE / 10;
        media_say s;
        Shared mem(size_t(64) * 64 * 4 * MEDIA_SLOTS);
        std::vector<int16_t> b(n * 2);
        if (!mem.map || !helper.open(path, mem) || !helper.hear(s) || s.what != 'I' || !(s.flags & MEDIA_AUDIO)) return false;
        for (int k = 0; !stop && k < Longest * 20 && pcm.size() < size_t(Longest + 1) * MEDIA_RATE; k++) {
            if (!helper.ask({'A', 0, n, 0, 0}, s) || (s.what != 'A' && s.what != 'E')) return false;
            if (s.what == 'E') break;
            if (s.w > n || s.size != s.w * 4 || (s.w && !helper.read(b.data(), s.size))) return false;
            for (uint32_t i = 0; i < s.w; i++) pcm.push_back(int16_t((b[i * 2] + b[i * 2 + 1]) / 2));
        }
        return !stop && !pcm.empty();
    }
    // then: in the interface, with nothing when it does not open
    static std::shared_ptr<Spoken> open(const QString &path, std::function<void(std::vector<int16_t>)> then)
    {
        auto x = std::make_shared<Spoken>();
        std::thread([x, path, then = std::move(then)] {
            bool ok = x->read(path);
            x->helper.close();
            if (auto *a = QCoreApplication::instance()) QMetaObject::invokeMethod(a, [x, ok, then] { if (!x->stop) then(ok ? std::move(x->pcm) : std::vector<int16_t>()); }, Qt::QueuedConnection);
        }).detach();
        QTimer::singleShot(20000, qApp, [w = std::weak_ptr<Spoken>(x)] { if (auto y = w.lock()) y->helper.kill(); }); // it does not answer
        return x;
    }
    void end() { stop = true, helper.kill(); }
};

// The button, the line and the time. It has the whole sound while it plays, and
// lets go of it a while after.
class SpokenView : public QWidget {
public:
    QString path;                       // empty until it is on this PC
    std::function<void()> ask;          // the person wants to hear it, and it is not here yet
    std::function<void()> bad;          // it cannot be opened
    Glyph *play_ = new Glyph(Glyph::Play, {});
    Track *line = new Track(T("Time", "Tempo"));
    QLabel *clock = label("", look::soft, .85);
    bool playing = false, wanted = false; // wanted: it plays as soon as it can
    std::vector<int16_t> pcm;
    size_t at = 0, from = 0, whole;      // samples: what the device has already, where it began, all of it
    static SpokenView *&current() { static SpokenView *v = nullptr; return v; }
    explicit SpokenView(int seconds) : whole(size_t(qMax(1, seconds)) * MEDIA_RATE)
    {
        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(0, 0, 0, 0), h->setSpacing(4), h->addWidget(play_), h->addWidget(line, 1), h->addWidget(clock);
        play_->setFixedSize(34, 34), clock->setWordWrap(false), line->setFocusPolicy(Qt::NoFocus);
        beat.setInterval(20), rest.setSingleShot(true), rest.setInterval(45000);
        connect(play_, &QAbstractButton::clicked, this, [this] { playing || wanted ? pause() : start(); });
        connect(&beat, &QTimer::timeout, this, &SpokenView::step);
        connect(&rest, &QTimer::timeout, this, [this] { pcm = {}; });
        line->moved = [this](double x, bool) { go(size_t(x * double(whole))); };
        tell();
    }
    ~SpokenView() override
    {
        if (current() == this) current() = nullptr;
        if (opening) opening->end();
    }
    void start()
    {
        if (MediaView::current()) MediaView::current()->pause();
        MediaView::hush() = [] { if (current()) current()->pause(); };
        if (current() && current() != this) current()->pause();
        current() = this, wanted = true, rest.stop(), tell();
        if (path.isEmpty()) { if (ask) ask(); return; }
        if (!pcm.empty()) return run();
        if (opening) return;
        opening = Spoken::open(path, [this](std::vector<int16_t> x) {
            opening.reset(), pcm = std::move(x);
            if (pcm.empty()) { wanted = false, tell(); if (bad) bad(); return; }
            from = size_t(double(from) * double(pcm.size()) / double(whole)), whole = pcm.size();
            wanted ? run() : rest.start(), tell();
        });
    }
    void pause()
    {
        if (playing) from = at = place();
        playing = wanted = false, sound.reset(), beat.stop(), rest.start(), tell();
    }
    size_t place() const // where the ears are
    {
        if (!playing) return from;
        return qMin(at, from + size_t(qMax<qint64>(0, sound ? sound->heard() : since.nsecsElapsed() / 1000) * (MEDIA_RATE / 1000) / 1000));
    }
private:
    std::shared_ptr<Spoken> opening;
    std::unique_ptr<MediaSound> sound;  // none: without a sound card the time still goes on
    QElapsedTimer since, dry;
    QTimer beat, rest;
    void run()
    {
        if (from + MEDIA_RATE / 50 >= pcm.size()) from = 0;
        sound = std::make_unique<MediaSound>(), at = from, playing = true, wanted = false, dry.invalidate();
        sound->volume = qBound(0, MediaView::file().value("media/volume", 100).toInt(), 100);
        if (!sound->play(MediaView::file().value("voice/output").toByteArray().toStdString())) sound.reset();
        since.start(), feed(), beat.start();
        if (sound) sound->on(true);
        tell();
    }
    void go(size_t to)
    {
        from = qMin(to, whole);
        if (playing) {
            at = from, since.restart(), dry.invalidate();
            if (sound) sound->empty(), feed();
        }
        tell();
    }
    void feed()
    {
        int16_t b[960 * 2];
        if (!sound) at = pcm.size();
        while (at < pcm.size() && sound->room() >= 960) {
            const size_t n = qMin<size_t>(960, pcm.size() - at);
            for (size_t i = 0; i < n; i++) b[i * 2] = b[i * 2 + 1] = pcm[at + i];
            sound->put(b, unsigned(n)), at += n;
        }
    }
    void step()
    {
        feed();
        if (at >= pcm.size() && (sound ? !sound->held() : place() >= at)) {
            if (!dry.isValid()) dry.start();
            if (dry.elapsed() >= (sound ? 250 : 0)) return pause(), from = at = 0, tell(); // the last of it is still on its way to the ears
        }
        tell();
    }
    void tell()
    {
        const size_t p = place();
        QString all = MediaView::time_of(qint64(whole) * 1000 / (MEDIA_RATE / 1000)), t = p || playing ? MediaView::time_of(qint64(p) * 1000 / (MEDIA_RATE / 1000)) + " / " + all : all;
        const Glyph::What w = playing || wanted ? Glyph::Pause : Glyph::Play;
        if (clock->text() != t) clock->setText(t);
        if (play_->what != w || play_->toolTip().isEmpty()) play_->what = w, play_->setToolTip(w == Glyph::Pause ? T("Pause", "Pausar") : T("Play", "Tocar")), play_->setAccessibleName(play_->toolTip()), play_->update();
        line->set(double(p) / double(whole)), line->setEnabled(!path.isEmpty());
    }
};

class SpokenBubble : public Bubble {
public:
    std::function<void(bool)> press;    // yes: bring it here; no: take it back
    std::function<bool()> there;        // in a group: who offers it is online
    SpokenView *view;
    QLabel *sub = label("", look::faint, .78), *head = nullptr;
    Glyph *undo = new Glyph(Glyph::Close, T("Take it back", "Desfazer o envio"));
    bool broken = false;
    SpokenBubble(ItemP x, std::function<void(bool)> f, std::function<bool()> up = {}) : Bubble(std::move(x)), press(std::move(f)), there(std::move(up)), view(new SpokenView(Spoken::seconds(i->file, i->size)))
    {
        auto *v = new QVBoxLayout(this);
        auto *h = new QHBoxLayout;
        v->setContentsMargins(8, 6, 12, 7), v->setSpacing(0), h->setContentsMargins(4, 0, 0, 0), h->setSpacing(4);
        if (!i->who.isEmpty()) head = label("", look::soft, .85, true), head->setWordWrap(false), head->setTextFormat(Qt::PlainText), head->setContentsMargins(4, 1, 0, 0), v->addWidget(head);
        sub->setWordWrap(false), undo->setFixedSize(20, 20), h->addWidget(sub, 1), h->addWidget(undo), v->addWidget(view), v->addLayout(h);
        view->ask = [this] { if (can()) press(true); else view->pause(); };
        view->bad = [this] { broken = true, fill(); };
        connect(undo, &QAbstractButton::clicked, this, [this] { press(false); });
        fill();
    }
    // it can still come: it waits, or in a group did not arrive the first time
    bool can() const { return !i->mine && !i->job && (i->state == "wait" || (!i->net.isEmpty() && (i->state == "cancelled" || i->state == "failed"))) && (!there || there()); }
    void fill() override
    {
        const QString &st = i->state;
        QString t, here = i->mine || st == "done" ? i->place() : QString();
        bool trouble = broken || st == "failed" || st == "lost";
        if (!here.isEmpty() && view->path != here) {
            view->path = here;
            if (view->wanted) view->start(); // the person pressed play, and here it is
        } else if (st == "failed" && view->wanted) view->pause();
        if (broken) t = T("It cannot be played", "Não deu para tocar");
        else if (i->mine && !i->net.isEmpty()) t = st == "gone" ? T("taken back", "desfeito") : st == "lost" ? T("nobody got it", "ninguém recebeu") : i->got ? T("heard by %1 of %2", "ouvido por %1 de %2").arg(i->got).arg(qMax(i->got, i->reach)) : st == "sending" ? QString() : T("not heard yet", "ainda não ouvido");
        else if (i->mine) t = st == "done" ? T("heard", "ouvido") : st == "cancelled" ? T("taken back", "desfeito") : st == "refused" ? T("refused", "recusado") : st == "wait" || st == "going" ? T("not heard yet", "ainda não ouvido") : T("not delivered", "não entregue");
        else if (st == "cancelled" || st == "gone") t = T("taken back", "desfeito");
        else if (st == "failed") t = T("did not arrive", "não chegou");
        else if (st == "wait" && there && !there()) t = T("Offline now", "Offline agora");
        sub->setText(t.isEmpty() ? when() : when() + "  ·  " + t), tint(sub, trouble ? look::trouble : look::faint);
        view->play_->setEnabled(!broken && (!view->path.isEmpty() || can() || st == "going"));
        undo->setVisible(i->mine && (st == "wait" || (i->offered() && i->got < qMax(1, i->reach))));
        if (parentWidget()) fit(most_);
    }
    void fit(int most) override
    {
        most_ = most;
        const int w = qMin(most, 280);
        if (head) head->setText(head->fontMetrics().elidedText(i->who, Qt::ElideRight, w - 26));
        layout()->invalidate(), layout()->activate(), setFixedSize(w, layout()->sizeHint().height());
    }
private:
    int most_ = 300;
};

// In the place of the text while the person speaks. Enter sends it, Esc does not.
class Recorder : public QWidget {
public:
    std::function<void(QByteArray, int)> done; // the file and its seconds; nothing when it was thrown away
    std::unique_ptr<VoiceAudio> audio;
    std::shared_ptr<VoiceNote> note;
    Glyph *bin = new Glyph(Glyph::Bin, T("Throw away", "Descartar")), *go = new Glyph(Glyph::Send, T("Send", "Enviar"));
    explicit Recorder(VoiceCall *v) : voice(v)
    {
        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(0, 0, 0, 0), h->setSpacing(4), h->addWidget(bin), h->addStretch(), h->addWidget(go);
        for (Glyph *g : {bin, go}) g->setFixedSize(34, 38);
        setFocusPolicy(Qt::StrongFocus), setFixedHeight(38), setAccessibleName(T("Recording a voice message", "Gravando uma mensagem de voz")), hide();
        beat.setInterval(60);
        connect(&beat, &QTimer::timeout, this, [this] { if (note->seconds() >= VoiceNote::Longest) halt(); update(); });
        connect(bin, &QAbstractButton::clicked, this, [this] { end(false); });
        connect(go, &QAbstractButton::clicked, this, [this] { end(true); });
        connect(voice, &VoiceCall::changed, this, [this] { if (voice->live()) halt(); }); // the call has the microphone now
    }
    bool active() const { return !!note; }
    bool begin()
    {
        note = std::make_shared<VoiceNote>(), audio = std::make_unique<VoiceAudio>();
        audio->through([n = note](int16_t *pcm) { n->add(pcm); }), audio->quiet(VoiceCall::reduces()), audio->microphone(true);
#ifndef ELO_TEST
        if (!audio->start(true, voice->device(true).toStdString())) return audio.reset(), note.reset(), false;
#endif
        return beat.start(), show(), setFocus(), true;
    }
    void halt() { audio.reset(), beat.stop(), update(); }
    void end(bool send)
    {
        if (!note) return;
        halt();
        const double s = note->seconds();
        const std::string f = send && s >= .3 ? note->file() : std::string();
        note.reset(), hide(), done(QByteArray(f.data(), qsizetype(f.size())), int(s + .5));
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Escape) end(false);
        else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { if (go->isEnabled()) end(true); }
        else QWidget::keyPressEvent(e);
    }
    void paintEvent(QPaintEvent *) override
    {
        if (!note) return;
        QPainter g(this);
        const QRectF r(bin->geometry().right() + 5.5, .5, go->x() - bin->geometry().right() - 11, height() - 1);
        const double s = note->seconds(), y = height() / 2.;
        const QString t = MediaView::time_of(qint64(s * 1e6));
        const int w = fontMetrics().horizontalAdvance("0:00");
        g.setRenderHint(QPainter::Antialiasing), g.setPen(QColor(0x2f, 0x32, 0x38)), g.setBrush(QColor(0x13, 0x14, 0x16)), g.drawRoundedRect(r, 9, 9);
        g.setPen(Qt::NoPen), g.setBrush(audio ? look::trouble : look::faint), g.drawEllipse(QPointF(r.x() + 14, y), 4, 4);
        g.setPen(look::text), g.drawText(QRectF(r.x() + 26, 0, w + 4, height()), Qt::AlignVCenter | Qt::AlignLeft, t);
        const QRectF line(r.x() + w + 40, y - 2, r.width() - w - 54, 4);
        g.setPen(Qt::NoPen), g.setBrush(look::raised), g.drawRoundedRect(line, 2, 2);
        if (audio) g.setBrush(look::soft), g.drawRoundedRect(QRectF(line.x(), line.y(), line.width() * note->level() / 100, 4), 2, 2);
    }
private:
    VoiceCall *voice;
    QTimer beat;
};
