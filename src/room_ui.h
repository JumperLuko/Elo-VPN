/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */

// The window of a chat, of one friend or of a whole network, with the screens
// inside it: beside the chat where there is room, else above it. Each screen is
// a tile; a click makes one large and the others wait below it. The arrow at the
// edge puts the chat and the others out of sight, for one screen alone. Included
// by chat_ui.h.

// One screen, or the place for one: a rounded rectangle.
class Tile : public QWidget {
public:
    Service *s;
    QString key, peer;       // peer: whose it is, "me" for mine
    std::function<void()> pressed;
    bool loud = false;       // who shows it speaks
    bool alone = false;      // the only thing in the window: full screen
    Tile(Service *sv, const QString &k, const QString &who) : s(sv), key(k), peer(who) { setCursor(Qt::PointingHandCursor); }
    bool small() const { return height() < 130; }
    virtual QSize shape() const { return {16, 9}; }
    virtual void look() {}   // once a second, and when something changed
    virtual bool types() const { return false; } // the keyboard belongs to it, not to the text
    QJsonObject person() const { return peer == "me" ? s->now : friend_of(s, peer); }
    void speaks(bool on) { if (on != loud) loud = on, update(); }
protected:
    bool twice = false;      // the second click of two undoes the first
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton || std::exchange(twice, false)) return;
        if (!alone && rect().contains(e->position().toPoint()) && pressed) pressed();
    }
    // the corners are painted over the picture: cheaper than to cut every one
    void corners(QPainter &g) const
    {
        if (alone) return;
        QPainterPath one(QPointF(0, 0));
        one.lineTo(10, 0), one.arcTo(QRectF(0, 0, 20, 20), 90, 90), one.closeSubpath();
        g.save(), g.setRenderHint(QPainter::Antialiasing), g.setPen(Qt::NoPen), g.setBrush(look::day(look::R_back));
        for (int i = 0; i < 4; i++) {
            g.save(), g.translate(i == 1 || i == 2 ? width() : 0, i > 1 ? height() : 0), g.rotate(90 * i), g.drawPath(one), g.restore();
        }
        if (loud) g.setBrush(Qt::NoBrush), g.setPen(QPen(look::online, 2.2)), g.drawRoundedRect(QRectF(rect()).adjusted(1.1, 1.1, -1.1, -1.1), 9, 9);
        g.restore();
    }
    void plate(QPainter &g, const QString &text, int room) const // whose it is, at the bottom
    {
        QFont f = sized(font(), small() ? .85 : .95, true);
        QFontMetrics m(f);
        int h = small() ? 22 : 28, d = h - 8, gap = small() ? 6 : 10;
        if (room < d + 40) return;
        QString t = m.elidedText(text, Qt::ElideRight, room - d - 20);
        QRectF r(gap, height() - h - gap, m.horizontalAdvance(t) + d + 20, h);
        QJsonObject p = person();
        g.save(), g.setRenderHint(QPainter::Antialiasing), g.setPen(Qt::NoPen), g.setBrush(QColor(24, 25, 28, 225)), g.drawRoundedRect(r, h / 2., h / 2.);
        draw_photo(g, QRectF(r.x() + 4, r.y() + 4, d, d), s->photo(p), called(p), sized(font(), .7, true));
        g.setPen(look::text), g.setFont(f), g.drawText(r.adjusted(d + 10, 0, 0, 0), Qt::AlignVCenter | Qt::TextSingleLine, t), g.restore();
    }
    // where a picture of this size goes, with the whole of it in sight
    QRectF place_of(QSize i) const
    {
        qreal k = devicePixelRatioF();
        int w, h, vw = int(std::lround(width() * k)), vh = int(std::lround(height() * k));
        fit_picture(i.width(), i.height(), vw, vh, w, h);
        if (std::abs(w - i.width()) < 4) w = i.width(), h = i.height(); // point by point
        return QRectF(std::floor((vw - w) / 2.) / k, std::floor((vh - h) / 2.) / k, w / k, h / k);
    }
    // the newest picture of a job
    bool picture(QPainter &g, ScreenJob &j) const
    {
        std::lock_guard<std::mutex> l(j.lock);
        if (j.image.isNull()) return false;
        const QRectF r = place_of(j.image.size());
        if (std::abs(r.width() * devicePixelRatioF() - j.image.width()) > .5) g.setRenderHint(QPainter::SmoothPixmapTransform); // until the next one comes in the new size
        g.drawImage(r, j.image);
        return true;
    }
    void room_for(ScreenJob &j) const
    {
        qreal k = devicePixelRatioF();
        j.view_w = qMax(2, int(std::lround(width() * k))), j.view_h = qMax(2, int(std::lround(height() * k)));
    }
};

// The screen of a friend.
class ScreenView : public Tile {
public:
    std::shared_ptr<ScreenJob> j;
    std::function<void()> bye;            // it is gone, whoever ended it
    std::function<void(bool)> fills;      // the whole screen, or back
    std::function<void()> all;            // back to all of them side by side
    std::function<void(bool)> alone_;     // the others out of sight, or back
    QString who, note;
    QWidget *bar = new QWidget(this);
    Glyph *speaker = new Glyph(Glyph::Speaker, {}), *one = new Glyph(Glyph::One, {}), *grid = new Glyph(Glyph::Grid, T("Show all side by side", "Mostrar todas lado a lado")), *full = new Glyph(Glyph::Full, {}), *leave = new Glyph(Glyph::Close, T("Stop watching", "Parar de assistir"));
    QSlider *level = new QSlider(Qt::Horizontal);
    QLabel *info = label("", look::soft, .9);
    QTimer hide_bar, clock;
    Awake awake;
    bool muted = false, ended = false, sound;
    static QSettings &file() { static QSettings f("enlace", "enlace"); return f; }
    ScreenView(Service *sv, const QString &k, const QString &from, std::shared_ptr<ScreenJob> job, bool with_sound) : Tile(sv, k, from), j(std::move(job)), who(called(person())), note(T("Connecting…", "Conectando…")), sound(with_sound)
    {
        setAttribute(Qt::WA_DeleteOnClose), setAttribute(Qt::WA_OpaquePaintEvent), setMouseTracking(true), setAccessibleName(T("Screen of ", "Tela de ") + who);
        auto *h = new QHBoxLayout(bar);
        bar->setObjectName("over"), bar->setAttribute(Qt::WA_StyledBackground), bar->setStyleSheet("QWidget#over { background: rgba(24,25,28,225); border-radius: 12px; }"), bar->setCursor(Qt::ArrowCursor);
        h->setContentsMargins(10, 4, 6, 4), h->setSpacing(5);
        info->setWordWrap(false), h->addWidget(info), h->addWidget(speaker), h->addWidget(level), h->addWidget(one), h->addWidget(grid), h->addWidget(full), h->addWidget(leave);
        level->setFixedWidth(100), level->setRange(0, 100), level->setValue(qBound(0, file().value("screen/volume", 100).toInt(), 100)), level->setAccessibleName("Volume");
        speaker->setCheckable(true), one->setCheckable(true), one->hide(), grid->hide();
        for (QWidget *w : std::initializer_list<QWidget *>{speaker, level, one, grid, full, leave}) w->setFocusPolicy(Qt::NoFocus);
        connect(level, &QSlider::valueChanged, this, [this](int n) { file().setValue("screen/volume", n), muted = false, sounds(); });
        connect(speaker, &QAbstractButton::clicked, this, [this](bool on) { muted = on, sounds(); });
        connect(one, &QAbstractButton::clicked, this, [this](bool on) { if (alone_) alone_(on); });
        connect(grid, &QAbstractButton::clicked, this, [this] { if (all) all(); });
        connect(full, &QAbstractButton::clicked, this, &ScreenView::flip);
        connect(leave, &QAbstractButton::clicked, this, [this] { if (alone) flip(); close(); });
        look::night(this), hide_bar.setSingleShot(true), hide_bar.setInterval(2600);
        connect(&hide_bar, &QTimer::timeout, this, [this] { if (bar->underMouse() && isActiveWindow()) return hide_bar.start(); bar->hide(), update(), rest(); });
        connect(&clock, &QTimer::timeout, this, &ScreenView::look);
        clock.start(1000), j->view = this, sounds(), names(), bar->hide(), look();
        j->first_sound = [this] { // it began without one, and now there is
            if (sound) return;
            sound = true, j->sound.play(file().value("voice/output").toByteArray().toStdString()), place();
        };
    }
    ~ScreenView() override { j->stop = true; if (bye) bye(); }
    QSize shape() const override { return j->w > 0 && j->h > 0 ? QSize(j->w, j->h) : QSize(16, 9); }
    void sounds()
    {
        j->sound.volume = muted || j->away ? 0 : level->value();
        speaker->setChecked(muted || !level->value()), speaker->setToolTip(speaker->isChecked() ? T("Turn the sound on", "Ligar o som") : T("Mute", "Silenciar")), speaker->setAccessibleName(speaker->toolTip());
    }
    // out of sight and silent, and its owner does not send it meanwhile
    void away(bool on) { if (on != j->away) j->away = on, sounds(); }
    void names()
    {
        full->setToolTip(alone ? T("Leave full screen", "Sair da tela cheia") : T("Full screen", "Tela cheia")), full->setAccessibleName(full->toolTip());
        one->setToolTip(one->isChecked() ? T("Show the other screens", "Mostrar as outras telas") : T("Only this screen", "Só esta tela")), one->setAccessibleName(one->toolTip());
    }
    void look() override
    {
        QString t;
        if (j->w) t = QString("%1 × %2").arg(j->w.load()).arg(j->h.load()) + (j->rate ? QString("  ·  %1 fps").arg(j->rate.load()) : QString()) + (j->kbit >= 100 ? QString("  ·  %1 Mbit/s").arg(j->kbit / 1000., 0, 'f', 1) : QString()) + card_note(*j);
        info->setText(t), place();
    }
    void over() // it ended on the other side
    {
        if (ended) return;
        ended = true, note = farewell(), clock.stop(), bar->hide(), loud = false;
        { std::lock_guard<std::mutex> g(j->lock); j->image = QImage(); }
        rest(), update(), QTimer::singleShot(1500, this, [this] { if (alone) flip(); close(); });
    }
    void flip() { if (fills) fills(!alone); }
    virtual QString farewell() const { return T("The sharing ended", "O compartilhamento terminou"); }
    virtual void rest() { if (alone) setCursor(ended ? Qt::ArrowCursor : Qt::BlankCursor); } // the bar went away
    virtual void wake() { if (!ended) setCursor(alone ? Qt::ArrowCursor : Qt::PointingHandCursor), bar->show(), place(), hide_bar.start(), update(); }
    virtual void place() // what does not fit goes, the least useful first
    {
        info->setVisible(!info->text().isEmpty() && width() >= (sound ? 550 : 410)), speaker->setVisible(sound), level->setVisible(sound && width() >= 360);
        bar->layout()->invalidate();
        QSize n = bar->sizeHint();
        int gap = small() ? 6 : 10;
        bar->setGeometry(alone ? (width() - n.width()) / 2 : qMax(0, width() - n.width() - gap), height() - n.height() - (alone ? 14 : gap), n.width(), n.height());
    }
    void resizeEvent(QResizeEvent *) override { room_for(*j), place(); }
    void mouseMoveEvent(QMouseEvent *) override { wake(); }
    void leaveEvent(QEvent *) override { if (!alone && !bar->isHidden()) bar->hide(), hide_bar.stop(), update(); }
    void mouseDoubleClickEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) return;
        if (!alone && pressed) pressed();
        twice = true, flip();
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_F) flip();
        else if (e->key() == Qt::Key_M && sound) speaker->click(), wake();
        else QWidget::keyPressEvent(e);
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter g(this);
        g.fillRect(rect(), alone ? QColor(Qt::black) : QColor(0x0d, 0x0e, 0x10));
        if (!picture(g, *j)) g.setPen(look::soft), g.setFont(sized(font(), small() ? .85 : 1.05)), g.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap, note);
        corners(g);
        if (!alone) plate(g, who, bar->isHidden() ? width() - 20 : bar->x() - 16);
    }
};

// My own screen, as the others see it.
class MyScreen : public Tile {
public:
    std::shared_ptr<ScreenJob> j;
    std::function<QString()> how; // who watches
    QPushButton *tune = tune_button(), *halt = halt_button();
    QTimer clock;
    // for the tile and for the line above the chat
    static QPushButton *tune_button()
    {
        auto *b = button(T("Change", "Trocar"), false, true);
        b->setObjectName("tune"), b->setToolTip(T("Quality, sound, or another screen, without stopping", "Qualidade, som ou outra tela, sem parar"));
        b->setStyleSheet("QPushButton { padding: 5px 9px; }");
        return b;
    }
    static QPushButton *halt_button()
    {
        auto *b = button(T("Stop", "Parar"), false, true);
        b->setObjectName("halt"), look::style(b, "QPushButton { color: @on_end; background: @end; padding: 5px 9px; } QPushButton:hover { background: @end_hot; }");
        return b;
    }
    MyScreen(Service *sv, std::shared_ptr<ScreenJob> job, std::function<void()> other, std::function<void()> stop) : Tile(sv, "mine", "me"), j(std::move(job))
    {
        setAttribute(Qt::WA_OpaquePaintEvent), setAccessibleName(T("Your screen", "Sua tela"));
        for (auto *b : {tune, halt}) b->setParent(this), b->setFocusPolicy(Qt::NoFocus), b->setCursor(Qt::ArrowCursor);
        look::night(this);
        connect(tune, &QPushButton::clicked, this, [other] { other(); });
        connect(halt, &QPushButton::clicked, this, [stop] { stop(); }, Qt::QueuedConnection); // it takes this tile away
        connect(&clock, &QTimer::timeout, this, [this] { look(); });
        clock.start(1000), j->view = this, j->shown = true;
    }
    ~MyScreen() override { j->shown = false; }
    void look() override { place(), update(); }
    void place()
    {
        QSize n = halt->sizeHint(), m = tune->sizeHint();
        int gap = small() ? 6 : 10, x = width() - n.width() - gap, y = height() - n.height() - gap;
        bool over = width() < n.width() + m.width() + gap * 3; // one above the other
        for (auto *b : {tune, halt}) b->setVisible(!small() || underMouse());
        halt->setGeometry(x, y, n.width(), n.height()), tune->setGeometry(over ? width() - m.width() - gap : x - m.width() - 6, over ? y - m.height() - 6 : y, m.width(), m.height());
    }
    void resizeEvent(QResizeEvent *) override { room_for(*j), place(); }
    void enterEvent(QEnterEvent *) override { look(); }
    void leaveEvent(QEvent *) override { look(); }
    void paintEvent(QPaintEvent *) override
    {
        QPainter g(this);
        g.fillRect(rect(), QColor(0x0d, 0x0e, 0x10));
        picture(g, *j), corners(g);
        QString t = T("Your screen", "Sua tela"), x = how ? how() : QString();
        plate(g, small() || x.isEmpty() ? t : t + "  ·  " + x, halt->isHidden() ? width() - 20 : qMin(halt->x(), tune->x()) - 16);
    }
};

// A screen that nobody watches here yet: it uses the Internet of who shows it.
class Offered : public Tile {
public:
    QPushButton *yes = button(T("Watch", "Assistir"), true, true);
    Offered(Service *sv, const QString &k, const QString &from, std::function<void()> take) : Tile(sv, k, from)
    {
        yes->setParent(this), yes->setFocusPolicy(Qt::TabFocus), setCursor(Qt::ArrowCursor);
        connect(yes, &QPushButton::clicked, this, [this, take] { waiting(true), take(); });
    }
    void waiting(bool on) { yes->setEnabled(!on), yes->setText(on ? T("Connecting…", "Conectando…") : T("Watch", "Assistir")), place(); }
    void place() { QSize n = yes->sizeHint(); yes->setGeometry((width() - n.width()) / 2, height() / 2 + (small() ? 10 : 34), n.width(), n.height()); }
    void resizeEvent(QResizeEvent *) override { place(); }
    void paintEvent(QPaintEvent *) override
    {
        QPainter g(this);
        QJsonObject p = person();
        int d = small() ? 26 : 52;
        double c = height() / 2.;
        g.setRenderHint(QPainter::Antialiasing), g.setPen(loud ? QPen(look::online, 2.2) : QPen(Qt::NoPen)), g.setBrush(look::card), g.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 10, 10);
        draw_photo(g, QRectF((width() - d) / 2., c - (small() ? 40 : 62), d, d), s->photo(p), called(p), sized(font(), small() ? .85 : 1.3, true));
        QFont f = sized(font(), small() ? .85 : 1, true);
        g.setFont(f), g.setPen(look::text), g.drawText(QRectF(8, c - (small() ? 13 : 5), width() - 16, small() ? 20 : 26), Qt::AlignCenter, QFontMetrics(f).elidedText(T("%1 shows the screen", "%1 mostra a tela").arg(called(p)), Qt::ElideMiddle, width() - 16));
    }
};

// The place for my screen beside the one of a friend.
class Invited : public Tile {
public:
    explicit Invited(Service *sv) : Tile(sv, "invite", "me") { setAttribute(Qt::WA_Hover), setAccessibleName(T("Show yours too", "Mostrar a sua também")); }
    void paintEvent(QPaintEvent *) override
    {
        QPainter g(this);
        QPen p(underMouse() ? look::faint : look::dash, 1.5);
        QColor ink = underMouse() ? look::text : look::soft;
        double c = height() / 2., k = small() ? 1.2 : 1.8;
        p.setDashPattern({4, 4});
        g.setRenderHint(QPainter::Antialiasing), g.setPen(p), g.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 10, 10);
        g.save(), g.translate(width() / 2., c - 12), g.scale(k, k), g.setPen(QPen(ink, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)), Glyph::monitor(g), g.restore();
        g.setPen(ink), g.setFont(sized(font(), small() ? .85 : 1, true)), g.drawText(QRectF(4, c + (small() ? 5 : 16), width() - 8, 24), Qt::AlignCenter, accessibleName());
    }
};

// All the screens of a chat.
class Stage : public QWidget {
public:
    static constexpr int Gap = 8;
    QList<Tile *> tiles;
    QString chosen;          // the one that the person made large; "-" for none
    Tile *alone = nullptr;   // fills the window
    bool slim = false;       // above the chat, not beside it
    bool only = false;       // the large one has the place of all, and the others are out of sight
    std::function<void()> news, moved; // moved: another one is large, or they are back
    QPushButton *more = new QPushButton(this); // brings them back
    Stage()
    {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding), hide();
        more->setFocusPolicy(Qt::NoFocus), more->setCursor(Qt::PointingHandCursor), more->hide();
        look::style(more, "QPushButton { background: transparent; color: @soft; border: 0; border-radius: 7px; padding: 2px 12px; font-weight: 600; } QPushButton:hover { background: @raised; color: @text; }");
        connect(more, &QPushButton::clicked, this, [this] { only = false, moved ? moved() : place(); });
    }
    ~Stage() override { auto l = std::exchange(tiles, {}); for (Tile *t : l) t->disconnect(this), delete t; }
    template <class C> C *first() const { for (Tile *t : tiles) if (auto *v = dynamic_cast<C *>(t)) return v; return nullptr; }
    template <class C> int count() const { int n = 0; for (Tile *t : tiles) n += !!dynamic_cast<C *>(t); return n; }
    Tile *tile(const QString &key) const { for (Tile *t : tiles) if (t->key == key) return t; return nullptr; }
    Tile *large() const
    {
        if (tiles.size() < 2 || chosen == "-") return nullptr;
        if (Tile *t = tile(chosen)) return t;
        return slim || first<Invited>() ? static_cast<Tile *>(first<ScreenView>()) : nullptr;
    }
    // in the place of the one with the same key, else where it belongs
    void put(Tile *t, int at = -1)
    {
        for (int i = 0; i < tiles.size(); i++) if (tiles[i]->key == t->key) { Tile *old = tiles[i]; at = i, tiles.removeAt(i), old->hide(), old->disconnect(this), old->deleteLater(); break; }
        tiles.insert(at < 0 || at > tiles.size() ? tiles.size() : at, t);
        t->setParent(this);
        connect(t, &QObject::destroyed, this, [this, t] { tiles.removeAll(t); if (alone == t) alone = nullptr; place(); if (news) news(); });
        if (!t->pressed) t->pressed = [this, t] { if (!only) choose(large() == t ? QString("-") : t->key); };
        t->show(), place();
    }
    void drop(Tile *t) { tiles.removeAll(t), t->hide(), t->disconnect(this), t->deleteLater(), place(); }
    void choose(const QString &k) { if (tiles.size() > 1) chosen = k, moved ? moved() : place(); }
    int strip(int h) const { return slim ? 74 : qBound(72, h * 22 / 100, 118); }
    int hidden() const { int k = 0; for (Tile *t : tiles) k += t != large() && !dynamic_cast<Invited *>(t); return only ? k : 0; }
    int tall(int w) const { return w * 9 / 16 + (only ? (hidden() ? Row : 0) : large() ? Gap + 74 : 0); } // above the chat
    static constexpr int Row = 28;
    static QRect inside(const QRect &r, QSize s)
    {
        s.scale(r.size(), Qt::KeepAspectRatio);
        return QRect(r.x() + (r.width() - s.width()) / 2, r.y() + (r.height() - s.height()) / 2, s.width(), s.height());
    }
    void place()
    {
        int n = int(tiles.size()), W = width(), H = height();
        if (!n || W < 20 || H < 20) return;
        Tile *big = large();
        if (!big) only = false; // the one that had the place of all is gone
        for (Tile *t : tiles) {
            t->alone = t == alone, t->setVisible(alone ? t == alone : !only || t == big);
            if (auto *m = dynamic_cast<MyScreen *>(t)) m->j->shown = !only || t == big;
            if (auto *v = dynamic_cast<ScreenView *>(t)) v->away(only && t != big && t != alone), v->one->setVisible(n > 1 && !alone), v->one->setChecked(only), v->grid->setVisible(big == t && !only && !alone), v->names();
        }
        int out = hidden();
        more->setVisible(out && !alone);
        if (alone) return alone->setGeometry(rect()), alone->look(), alone->update();
        if (only) {
            more->setText(QString("⌃  ") + (out == 1 ? T("1 more screen", "Mais 1 tela") : T("%1 more screens", "Mais %1 telas").arg(out)));
            more->setGeometry((W - more->sizeHint().width()) / 2, H - Row + 4, more->sizeHint().width(), Row - 4);
            return big->setGeometry(inside(QRect(0, 0, W, H - (out ? Row : 0)), big->shape())), big->look(), big->update();
        }
        if (big) {
            int h = qMin(strip(H), H / 3), k = n - 1, w = qMin(h * 16 / 9, (W - Gap * (k - 1)) / k);
            h = w * 9 / 16;
            QRect r = inside(QRect(0, 0, W, H - h - Gap), big->shape());
            r.moveTop(qMax(0, (H - r.height() - Gap - h) / 2)), big->setGeometry(r);
            int x = (W - k * w - Gap * (k - 1)) / 2;
            for (Tile *t : tiles) if (t != big) t->setGeometry(x, r.bottom() + 1 + Gap, w, h), x += w + Gap;
        } else {
            int best = 1;
            double wide = 0;
            for (int c = 1; c <= n; c++) {
                int rows = (n + c - 1) / c;
                double w = qMin(double(W - Gap * (c - 1)) / c, double(H - Gap * (rows - 1)) / rows * 16 / 9);
                if (w > wide + .5) wide = w, best = c;
            }
            double tall_ = wide * 9 / 16;
            int rows = (n + best - 1) / best;
            double y = (H - rows * tall_ - Gap * (rows - 1)) / 2;
            for (int i = 0; i < n; i++) {
                int row = i / best, here = qMin(best, n - row * best);
                double x = (W - here * wide - Gap * (here - 1)) / 2;
                QRect r(int(x + (i % best) * (wide + Gap)), int(y + row * (tall_ + Gap)), int(wide), int(tall_));
                tiles[i]->setGeometry(n == 1 ? inside(rect(), tiles[i]->shape()) : r);
            }
        }
        for (Tile *t : tiles) t->look(), t->update();
    }
    void resizeEvent(QResizeEvent *) override { place(); }
};

// The arrow between the screens and the chat: puts away all but the large one,
// and brings it back.
class Edge : public QAbstractButton {
public:
    bool out = false, lying = false; // out: the chat is out of sight. lying: the chat is below, not beside
    int news = 0;
    enum { Thick = 14, Long = 46 };
    explicit Edge(QWidget *p) : QAbstractButton(p) { setCursor(Qt::PointingHandCursor), setFocusPolicy(Qt::NoFocus), hide(); }
    void paintEvent(QPaintEvent *) override
    {
        QPainter g(this);
        g.setRenderHint(QPainter::Antialiasing), g.setPen(Qt::NoPen), g.setBrush(underMouse() ? look::raised : look::over), g.drawRoundedRect(rect(), 5, 5);
        g.translate(width() / 2., height() / 2.);
        if (lying) g.rotate(90);
        if (out) g.rotate(180);
        g.setBrush(Qt::NoBrush), g.setPen(QPen(underMouse() ? look::text : look::soft, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        for (double x : {-3.6, .6}) g.drawPolyline(QPolygonF{{x, -3.8}, {x + 3.2, 0}, {x, 3.8}});
        if (out && news) g.setPen(Qt::NoPen), g.setBrush(look::strong), g.drawEllipse(QPointF(0, 14), 2.6, 2.6);
    }
};

class Room : public QWidget {
public:
    enum { Beside = 820, Column = 322 }; // from this width on the chat goes beside the screens
    Service *s;
    Chats *c;
    QString id;
    QWidget *top = new QWidget, *calls = new QWidget, *left = new QWidget, *side = new QWidget;
    QFrame *rule = new QFrame;
    QBoxLayout *body = new QBoxLayout(QBoxLayout::TopToBottom);
    QHBoxLayout *head = new QHBoxLayout(top);
    QVBoxLayout *all, *under = new QVBoxLayout(calls), *lefts = new QVBoxLayout(left), *column = new QVBoxLayout(side);
    Stage *stage = new Stage;
    Glyph *words = new Glyph(Glyph::Chat, {}), *shut = new Glyph(Glyph::Close, T("Close the screens", "Fechar as telas"));
    QScrollArea *area = new QScrollArea;
    QWidget *page = new QWidget;
    QVBoxLayout *lines = new QVBoxLayout(page);
    QHash<QString, Bubble *> shown;
    Pen *pen = new Pen;
    Basket *basket = new Basket;
    QWidget *waits = new QWidget; // around it
    Glyph *face = new Glyph(Glyph::Face, "Emoji"), *clip = new Glyph(Glyph::Clip, T("Send a file", "Mandar um arquivo")), *go = new Glyph(Glyph::Send, T("Send", "Enviar"));
    Glyph *mic = new Glyph(Glyph::Mic, {}); // in the place of Send while there is nothing to send
    SpokenRecorder *rec;
    Toast *toast = nullptr;
    Edge *edge = new Edge(this);
    QTimer beat;             // who speaks, and whether a picture changed its shape
    bool down = true;        // the end is in sight: stay there when something comes
    bool talk = true;        // the chat is in sight, beside the screens
    bool maxed = false;
    QSize before;            // how large the window was without the screens
    Room(Service *sv, Chats *cs, const QString &who) : s(sv), c(cs), id(who), rec(new SpokenRecorder(cs->voice))
    {
        setAttribute(Qt::WA_DeleteOnClose), setAcceptDrops(true);
#ifndef Q_OS_WIN
        setWindowIcon(QIcon::fromTheme("enlace-vpn"));
#endif
        all = new QVBoxLayout(this);
        all->setContentsMargins(0, 14, 0, 12), all->setSpacing(10), all->addWidget(top), all->addLayout(body, 1);
        body->setSpacing(10), body->addWidget(left), body->addWidget(rule), body->addWidget(side, 1);
        rule->setFixedWidth(1), look::style(rule, "background: @line;"), rule->hide(), left->hide();
        lefts->setContentsMargins(12, 0, 12, 0), lefts->setSpacing(10), lefts->addWidget(stage, 1), lefts->addWidget(calls, 0, Qt::AlignHCenter);
        under->setContentsMargins(0, 0, 0, 0), under->setSpacing(10), column->setContentsMargins(0, 0, 0, 0), column->setSpacing(10);
        for (Glyph *g : {words, shut}) g->setFocusPolicy(Qt::TabFocus), g->hide();
        words->setCheckable(true), words->setChecked(true);
        connect(words, &QAbstractButton::clicked, this, [this](bool on) { chat(on); });
        connect(edge, &QAbstractButton::clicked, this, [this] { focus(talk); });
        connect(shut, &QAbstractButton::clicked, this, [this] { pen->setFocus(), close_screens(); });
        auto *w = new QVBoxLayout(waits);
        w->setContentsMargins(14, 0, 14, 0), w->addWidget(basket), waits->hide();
        pen->things = [this](const QMimeData *m) { take_in(m); };
        pen->undo = [this] { if (!basket->all.empty()) basket->remove(basket->all.size() - 1); };
        stage->news = [this] { QTimer::singleShot(0, this, [this] { sync(); }); };
        stage->moved = [this] { arrange(); };
        beat.setInterval(120);
        connect(&beat, &QTimer::timeout, this, &Room::watch_tiles);
        lines->setContentsMargins(14, 4, 8, 4), lines->setSpacing(5), lines->addStretch();
        area->setWidget(page), area->setWidgetResizable(true), area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff), area->setFocusPolicy(Qt::NoFocus);
        area->viewport()->setAutoFillBackground(false), page->setAutoFillBackground(false), area->viewport()->installEventFilter(this);
        connect(area->verticalScrollBar(), &QScrollBar::rangeChanged, this, [this](int, int most_) { if (down) area->verticalScrollBar()->setValue(most_); });
        connect(area->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int n) { down = n >= area->verticalScrollBar()->maximum() - 30; });
    }
    void browse()
    {
        auto *d = new QFileDialog(this, T("Send a file", "Mandar um arquivo"), Chats::file().value("files/from", QDir::homePath()).toString());
        d->setAttribute(Qt::WA_DeleteOnClose), d->setFileMode(QFileDialog::ExistingFiles);
        connect(d, &QFileDialog::filesSelected, this, [this](const QStringList &l) {
            if (!l.isEmpty()) Chats::file().setValue("files/from", QFileInfo(l[0]).path());
            offer(l);
        });
        d->open();
    }
    void offer(const QStringList &l)
    {
        if (!pen->isEnabled()) return;
        down = true, c->offer(id, l, [w = QPointer<Room>(this)](const QString &e) { if (w) w->toast->say(e, true); });
    }
    // the microphone, beside the text or in its place
    void speaks(QHBoxLayout *b)
    {
        b->addWidget(mic, 0, Qt::AlignBottom), b->addWidget(rec, 1), mic->setFixedSize(34, 38), mic->setFocusPolicy(Qt::TabFocus);
        connect(mic, &QAbstractButton::clicked, this, [this] {
            if (!rec->begin()) toast->say(T("Microphone unavailable. Check audio settings.", "Microfone indisponível. Confira o áudio."), true);
            tools();
        });
        rec->keep = [this](const QByteArray &file) {
            QFile f(Chats::own_folder() + QString("/draft-%1.opus").arg(quintptr(this)));
            return f.open(QIODevice::WriteOnly) && f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) && f.write(file) == file.size() ? f.fileName() : QString();
        };
        rec->done = [this](const QByteArray &file, int seconds) {
            tools(), pen->setFocus();
            if (file.isEmpty()) return;
            Basket::Thing t;
            t.bytes = file, t.name = Spoken::name(seconds), down = true;
            c->send_pasted(id, std::move(t), [w = QPointer<Room>(this)](const QString &e) { if (w) w->toast->say(e, true); });
        };
    }
    void tools() // which of them are there now
    {
        const bool on = rec->active(), empty = basket->all.empty() && pen->toPlainText().trimmed().isEmpty(), call = c->voice->busy();
        for (QWidget *w : {static_cast<QWidget *>(face), static_cast<QWidget *>(clip), static_cast<QWidget *>(pen)}) w->setVisible(!on);
        mic->setVisible(!on && empty), go->setVisible(!on && !empty), go->setEnabled(ready()), rec->go->setEnabled(pen->isEnabled());
        mic->setEnabled(pen->isEnabled() && !call), mic->setToolTip(call ? T("Not during a call", "Não durante uma chamada") : T("Voice message", "Mensagem de voz")), mic->setAccessibleName(mic->toolTip());
    }
    // something to send: text, or what was pasted
    bool ready() const { return pen->isEnabled() && (!basket->all.empty() || !pen->toPlainText().trimmed().isEmpty()); }
    // files or a picture from the clipboard: they wait for Enter, since to send the wrong one cannot be undone
    void take_in(const QMimeData *m)
    {
        if (!pen->isEnabled()) return;
        bool room = true;
        if (const QStringList l = Pen::local(m); !l.isEmpty()) for (const QString &p : l) {
            QFileInfo f(p);
            if (f.isDir()) { toast->say(T("A folder does not go as it is. Compress it first.", "Pasta não vai direto. Compacte ela antes."), true); continue; }
            Basket::Thing t;
            t.path = p, t.name = f.fileName(), t.tip = t.name + "  ·  " + bytes_of(double(f.size()));
            if (media_kind(p) == PictureFile && f.size() < 30 << 20) { // small, and without waiting long: only for the eye
                QImageReader r(p);
                r.setAutoTransform(true);
                if (QSize z = r.size(); z.isValid()) r.setScaledSize(z.scaled(400, 400, Qt::KeepAspectRatioByExpanding)), t.face = r.read();
            }
            room = basket->add(std::move(t));
        } else {
            Basket::Thing t;
            QString kind = "png";
            for (const char *k : {"png", "gif", "jpeg", "webp"}) if (QByteArray b = m->data(QString("image/") + k); !b.isEmpty() && t.face.loadFromData(b)) { t.bytes = b, kind = k == QByteArray("jpeg") ? "jpg" : k; break; }
            if (t.bytes.isEmpty()) {
                t.image = qvariant_cast<QImage>(m->imageData());
                if (t.image.isNull()) return toast->say(T("This picture could not be read", "Não deu para ler esta imagem"), true);
                if (t.image.hasAlphaChannel() && clear(t.image)) t.image = t.image.convertToFormat(QImage::Format_RGB32); // some programs of Windows leave that part empty
                t.face = t.image;
            }
            QSize z = t.face.size();
            t.name = T("Picture", "Imagem") + QDateTime::currentDateTime().toString(" yyyy-MM-dd HH.mm.ss.") + kind;
            t.tip = t.name + QString("  ·  %1 × %2").arg(z.width()).arg(z.height()), room = basket->add(std::move(t));
        }
        if (!room) toast->say(T("Up to 20 at a time", "Até 20 por vez"), true);
        pen->setFocus();
    }
    static bool clear(const QImage &i) // nothing of it would be seen
    {
        QImage a = i.scaled(64, 64).convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) if (qAlpha(a.pixel(x, y))) return false;
        return true;
    }
    void post()
    {
        for (auto &t : basket->give()) c->send_pasted(id, std::move(t), [w = QPointer<Room>(this)](const QString &e) { if (w) w->toast->say(e, true); });
    }
    void dragEnterEvent(QDragEnterEvent *e) override { if (pen->isEnabled() && Pen::holds(e->mimeData())) e->acceptProposedAction(); }
    void dropEvent(QDropEvent *e) override
    {
        e->acceptProposedAction();
        if (QStringList l = Pen::local(e->mimeData()); !l.isEmpty()) offer(l);
        else take_in(e->mimeData());
    }
    Bubble *file_bubble(const ItemP &i)
    {
        std::function<bool()> up;
        if (!i->net.isEmpty() && !i->mine) up = [this, i] { return friend_of(s, i->from())["up"].toBool(); };
        if (Spoken::seconds(i->file, i->size) >= 0) {
            auto *b = new SpokenBubble(i, [this, i](bool yes) {
                if (!yes) return c->drop(id, i);
                c->hear(id, i, [w = QPointer<Room>(this)](const QString &e) { if (w) w->toast->say(e, true); });
            }, up);
            return b->view->over = [this, i] { if (!i->mine) follow(i); }, b;
        }
        return new FileBubble(i, [this, i](bool yes) {
            auto bad = [w = QPointer<Room>(this)](const QString &e) { if (w) w->toast->say(e, true); };
            pen->setFocus(); // the button that was pressed goes away
            if (!yes) return c->drop(id, i);
            if (!i->remote.isEmpty()) return c->ask_serve(id, i, this);
            if (!i->screen.isEmpty()) return c->watch(id, i, bad);
            if (i->state == "done") return void(QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(i->place()).path()))); // never the file itself
            c->accept(id, i, this, bad);
        }, up);
    }
    // after a voice message, the next one, when it comes right after and was not heard
    void follow(const ItemP &i)
    {
        bool after = false;
        for (int k = 0; k < lines->count(); k++) {
            auto *b = dynamic_cast<Bubble *>(lines->itemAt(k)->widget());
            if (!b || b->i->note) continue;
            if (b->i == i) { after = true; continue; }
            if (!after) continue;
            auto *v = dynamic_cast<SpokenBubble *>(b);
            if (v && !i->mine && !v->i->mine && !v->i->heard && v->view->play_->isEnabled()) v->view->start();
            return;
        }
    }
    virtual void sync() = 0;          // the tiles that belong there now, then arrange()
    virtual void close_screens() = 0; // the person had enough
    virtual void fill() = 0;
    bool wide() const { return !stage->isHidden() && width() >= Beside; }
    int most() const { return qMax(200, (area->viewport()->width() - 22) * 4 / 5); }
    void fit() { for (Bubble *b : shown) b->fit(most()); }
    void chat(bool on)
    {
        talk = on, words->setChecked(on), words->news = edge->news = 0, arrange();
        if (on) pen->setFocus();
        else if (Tile *t = stage->large() ? stage->large() : stage->first<ScreenView>()) t->setFocus();
    }
    virtual void bare(bool) {} // or not: only the screen that was chosen, without who is in the call
    // the large screen alone: the chat and the others out of sight. Or all of it back
    void focus(bool on) { stage->only = on && stage->large(), chat(!on); }
    // the screens come into the window, or leave it
    void open(bool on)
    {
        if (on == !stage->isHidden()) return arrange();
        stage->setVisible(on), words->setVisible(on), shut->setVisible(on);
        if (on) talk = true, stage->only = false, words->setChecked(true), words->news = edge->news = 0, beat.start();
        else {
            beat.stop(), stage->chosen.clear();
            if (stage->alone) fills(nullptr);
        }
        arrange();
        if (isVisible() && !isMaximized() && !isFullScreen()) on ? grow() : shrink();
    }
    void grow()
    {
        QRect room = screen()->availableGeometry();
        QSize want = Chats::file().value("screen/room", QSize(1200, 720)).toSize().expandedTo({900, 520}).boundedTo(room.size() - QSize(40, 60)).expandedTo(size());
        before = size();
        if (want == size()) return;
        if (QGuiApplication::platformName().startsWith("wayland")) { // only the desktop places a window there, and it does so with a new one
            c->moving = true, hide(), resize(want), show(), raise(), activateWindow(), c->moving = c->closed = false;
            return;
        }
        resize(want);
        QRect f = frameGeometry();
        f.moveRight(qMin(f.right(), room.right())), f.moveBottom(qMin(f.bottom(), room.bottom()));
        f.moveLeft(qMax(f.left(), room.left())), f.moveTop(qMax(f.top(), room.top())), move(f.topLeft());
    }
    void shrink()
    {
        if (!before.isValid()) return;
        if (width() >= Beside) Chats::file().setValue("screen/room", size());
        resize(before), before = QSize();
    }
    void arrange()
    {
        bool on = !stage->isHidden(), alone = !!stage->alone, w = wide(), chat = !alone && (talk || !on);
        bool called_ = false;
        bare(on && !talk && stage->only);
        for (int i = 0; i < under->count(); i++) if (QWidget *x = under->itemAt(i)->widget()) called_ |= !x->isHidden();
        body->setDirection(w ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom), body->setSpacing(w ? 0 : 10);
        body->setStretch(0, w || !chat ? 1 : 0), body->setStretch(2, w ? 0 : 1);
        top->setVisible(!alone), calls->setVisible(!alone && called_), left->setVisible(on || (called_ && !alone)), rule->setVisible(w && chat), side->setVisible(chat);
        side->setMinimumWidth(w ? Column : 0), side->setMaximumWidth(w ? Column : QWIDGETSIZE_MAX);
        int m = alone ? 0 : w ? 14 : 12;
        lefts->setContentsMargins(m, 0, m, 0), all->setContentsMargins(0, alone ? 0 : 14, 0, alone ? 0 : 12), all->setSpacing(alone ? 0 : 10);
        calls->setFixedWidth(w ? qMin(400, width() - Column - 40) : qMax(100, width() - 24));
        stage->slim = !w;
        if (on && !w && chat) stage->setFixedHeight(qMin(stage->tall(width() - 24), height() * 11 / 20));
        else stage->setMinimumHeight(0), stage->setMaximumHeight(QWIDGETSIZE_MAX);
        words->setToolTip(talk ? T("Hide the chat", "Esconder a conversa") : T("Show the chat", "Mostrar a conversa")), words->setAccessibleName(words->toolTip()), words->update();
        if (on) stage->place();
        edge->setVisible(on && !alone), edge->out = !chat, edge->lying = !w;
        bool more = stage->large() && !stage->only && stage->tiles.size() > 1 + stage->count<Invited>();
        edge->setToolTip(!chat ? T("Bring back the chat and the other screens", "Trazer de volta a conversa e as outras telas") : more ? T("Only this screen: hide the chat and the others", "Só esta tela: esconder a conversa e as outras") : words->toolTip()), edge->setAccessibleName(edge->toolTip());
        if (on && !alone) hang();
    }
    // the arrow stays in the middle of the edge
    void hang()
    {
        all->activate();
        QRect r = body->geometry();
        int b = Edge::Thick, l = Edge::Long;
        if (wide()) edge->setGeometry(edge->out ? width() - b : side->x() - b / 2 - 1, r.y() + (r.height() - l) / 2, b, l);
        else edge->setGeometry((width() - l) / 2, edge->out ? height() - b : side->y() - b / 2 - 5, l, b);
        edge->raise(), edge->update();
    }
    // one of them on the whole screen, or back
    void fills(ScreenView *v)
    {
        Tile *was = stage->alone;
        if (v == was) return;
        if (!was) maxed = isMaximized();
        stage->alone = v, arrange();
        if (v && !was) showFullScreen(), v->setFocus();
        else if (!v) maxed ? showMaximized() : showNormal(), was->types() ? was->setFocus() : pen->setFocus();
        stage->place();
        if (v) v->wake();
    }
    void seat(ScreenView *v)
    {
        v->fills = [this, v](bool on) { fills(on ? v : nullptr); };
        v->all = [this] { stage->choose("-"); };
        v->alone_ = [this, v](bool on) { if (on) stage->choose(v->key); stage->only = on && stage->large() == v, arrange(); };
        stage->put(v);
        open(true), sync();
    }
    void watch_tiles()
    {
        for (Tile *t : stage->tiles) t->speaks(c->voice->peer == id && c->voice->group && (t->peer == "me" ? c->voice->speaking() : c->voice->speaking(t->peer)));
        Tile *t = stage->large() ? stage->large() : stage->tiles.size() == 1 ? stage->tiles[0] : nullptr;
        if (!t || stage->alone) return;
        QSize a = t->shape(), b = t->size();
        if (b.height() > 40 && std::abs(double(a.width()) / a.height() - double(b.width()) / b.height()) > .03 && t->property("shape").toSize() != a) t->setProperty("shape", a), stage->place();
    }
    void said() { if (stage->isHidden() || talk) return; words->news = edge->news = 1, words->update(), edge->update(); }
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o == area->viewport() && e->type() == QEvent::Resize) fit();
        return QWidget::eventFilter(o, e);
    }
    void changeEvent(QEvent *e) override
    {
        if (e->type() == QEvent::ActivationChange) QTimer::singleShot(0, c, [k = c] { k->look_again(); });
        if (e->type() == QEvent::WindowStateChange && stage->alone && !isFullScreen() && !isMinimized()) QTimer::singleShot(0, this, [this] { if (stage->alone && !isFullScreen()) stage->alone = nullptr, arrange(); }); // the desktop did it
        QWidget::changeEvent(e);
    }
    void showEvent(QShowEvent *) override { fit(); }
    void resizeEvent(QResizeEvent *) override { arrange(), fit(), fill(); }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->matches(QKeySequence::Paste) && !stage->alone && pen->isEnabled()) { // wherever the last click was
            if (!talk && !stage->isHidden()) chat(true);
            pen->setFocus(), pen->paste();
        } else if (e->key() == Qt::Key_Escape) { if (stage->alone) fills(nullptr); else if (!basket->all.empty()) basket->give(); else if (stage->isHidden()) close(); else if (!talk || stage->only) focus(false); }
        else if (e->key() == Qt::Key_F11 && !stage->isHidden()) {
            auto *v = dynamic_cast<ScreenView *>(stage->large());
            stage->alone ? fills(nullptr) : v || (v = stage->first<ScreenView>()) ? fills(v) : void();
        } else QWidget::keyPressEvent(e);
    }
};
