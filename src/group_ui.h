// The window of a whole network: its chat, its call and the screen that
// somebody shows to it. The service knows who is there (see group.h).
// Included by chat_ui.h.

// Who is in the call, with a green ring around who speaks.
class Faces_ : public QWidget {
public:
    Service *s;
    VoiceCall *voice;
    QString net;
    QStringList who; // the first one is me, when I am in it
    QSet<QString> loud;
    QTimer look_;
    static constexpr int Side = 38, Step = 58;
    Faces_(Service *sv, VoiceCall *v, const QString &id) : s(sv), voice(v), net(id)
    {
        connect(&look_, &QTimer::timeout, this, [this] {
            QSet<QString> now;
            for (const QString &w : who) if (w == "me" ? voice->speaking() : voice->speaking(w)) now << w;
            if (now != loud) loud = now, update();
        });
        connect(s, &Service::photoReady, this, [this] { update(); });
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed), hide();
    }
    int across() const { return qMax(1, width() / Step); }
    int rows() const { return (int(who.size()) + across() - 1) / across(); }
    void fill()
    {
        QJsonObject g = net_of(s, net)["group"].toObject();
        QStringList now;
        if (g["in"].toBool()) now << "me";
        for (const auto &x : g["who"].toArray()) now << x.toString();
        QStringList names;
        for (const QString &w : now) names << called(w == "me" ? s->now : friend_of(s, w));
        who = now, setToolTip(names.join("\n")), setAccessibleName(T("In the call: ", "Na chamada: ") + names.join(", "));
        setVisible(!who.isEmpty()), setFixedHeight(qMax(1, rows()) * (Side + 26));
        bool mine = g["in"].toBool();
        if (mine != look_.isActive()) mine ? look_.start(120) : look_.stop();
        if (!mine) loud.clear();
        update();
    }
    void resizeEvent(QResizeEvent *) override { if (!who.isEmpty()) setFixedHeight(rows() * (Side + 26)); }
    void paintEvent(QPaintEvent *) override
    {
        QPainter g(this);
        g.setRenderHint(QPainter::Antialiasing);
        QFont small = sized(font(), .8), bold = sized(font(), 1, true);
        int n = int(who.size()), a = across();
        for (int i = 0; i < n; i++) {
            int row = i / a, here = qMin(a, n - row * a);
            double x = (width() - here * Step) / 2. + (i % a) * Step, y = row * (Side + 26) + 3;
            QJsonObject p = who[i] == "me" ? s->now : friend_of(s, who[i]);
            QRectF r(x + (Step - Side) / 2., y, Side, Side);
            draw_photo(g, r, s->photo(p), called(p), bold);
            if (loud.contains(who[i])) g.setBrush(Qt::NoBrush), g.setPen(QPen(look::online, 2.2)), g.drawEllipse(r.adjusted(-1.5, -1.5, 1.5, 1.5));
            g.setFont(small), g.setPen(look::soft);
            QString t = who[i] == "me" ? T("You", "Você") : called(p);
            g.drawText(QRectF(x + 2, y + Side + 3, Step - 4, 18), Qt::AlignHCenter | Qt::AlignTop | Qt::TextSingleLine, QFontMetrics(small).elidedText(t, Qt::ElideRight, Step - 4));
        }
    }
};

class GroupWindow : public QWidget {
public:
    Service *s;
    Chats *c;
    QString id;
    Glyph *phone = new Glyph(Glyph::Phone, {}), *screen_ = new Glyph(Glyph::Screen, {});
    QLabel *title = label("", look::text, 1.12, true), *sub = label("", look::soft, .92), *none = label("", look::faint, .95);
    Faces_ *there;
    CallBar *bar;
    QFrame *ring = new QFrame, *live = new QFrame, *shown_ = new QFrame;
    QLabel *ring_text = label("", look::text, .96, true), *live_text = label("", look::text, .96, true), *shown_text = label("", look::text, .96, true);
    QPushButton *yes = button(T("Join", "Entrar"), true, true), *no = button(T("Decline", "Recusar"), false, true), *halt = button(T("Stop", "Parar"), false, true), *see = button(T("Watch", "Assistir"), true, true);
    QTimer clock;
    QScrollArea *area = new QScrollArea;
    QWidget *page = new QWidget;
    QVBoxLayout *lines = new QVBoxLayout(page);
    QHash<QString, Bubble *> shown;
    Pen *pen = new Pen;
    Glyph *face = new Glyph(Glyph::Face, "Emoji"), *go = new Glyph(Glyph::Send, T("Send", "Enviar"));
    Faces *faces = nullptr;
    Toast *toast;
    bool down = true;
    GroupWindow(Service *sv, Chats *cs, const QString &net) : s(sv), c(cs), id(net), there(new Faces_(sv, cs->voice, net))
    {
        setAttribute(Qt::WA_DeleteOnClose);
#ifndef Q_OS_WIN
        setWindowIcon(QIcon::fromTheme("elo-vpn"));
#endif
        setMinimumSize(300, 360), resize(420, fits(this, 600));
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 14, 0, 12), v->setSpacing(10);
        auto *h = new QVBoxLayout;
        auto *head = new QHBoxLayout;
        head->setContentsMargins(20, 0, 18, 0), head->setSpacing(6), head->addLayout(h, 1), head->addWidget(phone), head->addWidget(screen_), v->addLayout(head);
        h->setSpacing(1), h->addWidget(title), h->addWidget(sub);
        for (QLabel *l : {title, sub}) l->setWordWrap(false), l->setTextFormat(Qt::PlainText), l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        phone->setFocusPolicy(Qt::TabFocus), screen_->setFocusPolicy(Qt::TabFocus);
        connect(phone, &QAbstractButton::clicked, this, [this] { c->voice->join(id); });
        connect(screen_, &QAbstractButton::clicked, this, [this] { c->ask_share(id, this); });
        auto padded = [&](QWidget *w) { auto *r = new QHBoxLayout; r->setContentsMargins(12, 0, 12, 0), r->addWidget(w), v->addLayout(r); };
        padded(there);
        bar = new CallBar(c->voice, id);
        for (auto *b : bar->findChildren<QPushButton *>()) b->setFocusPolicy(Qt::TabFocus);
        padded(bar);
        auto strip = [&](QFrame *f, QLabel *t, QList<QPushButton *> bs) {
            auto *r = new QHBoxLayout(f);
            f->setObjectName("call"), f->setStyleSheet("QFrame#call { background: #212327; border-radius: 10px; }"), f->hide();
            t->setWordWrap(false), t->setTextFormat(Qt::PlainText), t->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
            r->setContentsMargins(11, 6, 9, 6), r->addWidget(t, 1);
            for (auto *b : bs) r->addWidget(b), b->setFocusPolicy(Qt::TabFocus);
            padded(f);
        };
        strip(ring, ring_text, {yes, no}), strip(live, live_text, {halt}), strip(shown_, shown_text, {see});
        for (auto *b : {no, halt}) b->setStyleSheet("QPushButton { color: #ffb7b8; background: #4e2c32; padding: 5px 9px; } QPushButton:hover { background: #67343c; }");
        halt->setObjectName("halt");
        connect(yes, &QPushButton::clicked, this, [this] { pen->setFocus(), c->voice->join(id); });
        connect(no, &QPushButton::clicked, this, [this] { pen->setFocus(), s->send("gdecline " + id); });
        connect(halt, &QPushButton::clicked, this, [this] { pen->setFocus(), c->unshare(); });
        connect(see, &QPushButton::clicked, this, [this] { pen->setFocus(), c->watch_group(id, [w = QPointer<GroupWindow>(this)](const QString &e) { if (w) w->toast->say(e, true); }); });
        connect(&clock, &QTimer::timeout, this, &GroupWindow::fill_live), clock.setInterval(1000);
        connect(c->voice, &VoiceCall::changed, this, &GroupWindow::fill);
        connect(c->voice, &VoiceCall::notice, this, [this](const QString &p, const QString &text) { if (id == p) toast->say(text); });
        lines->setContentsMargins(14, 4, 8, 4), lines->setSpacing(5), lines->addStretch();
        none->setAlignment(Qt::AlignCenter), lines->addWidget(none), lines->addStretch();
        area->setWidget(page), area->setWidgetResizable(true), area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff), area->setFocusPolicy(Qt::NoFocus);
        area->viewport()->setAutoFillBackground(false), page->setAutoFillBackground(false), v->addWidget(area, 1);
        auto *b = new QHBoxLayout;
        b->setContentsMargins(10, 0, 10, 0), b->setSpacing(4);
        b->addWidget(face, 0, Qt::AlignBottom), b->addWidget(pen, 1), b->addWidget(go, 0, Qt::AlignBottom), v->addLayout(b);
        for (Glyph *g : {face, go}) g->setFixedSize(34, 38), g->setFocusPolicy(Qt::TabFocus);
        toast = new Toast(this);
        pen->enter = [this] { send(); };
        pen->files = [this](const QStringList &) { toast->say(T("Files go to one friend at a time, in the chat with that friend", "Arquivos vão para um amigo por vez, na conversa com ele"), true); };
        connect(go, &QAbstractButton::clicked, this, [this] { send(); });
        connect(pen, &QPlainTextEdit::textChanged, this, [this] { go->setEnabled(pen->isEnabled() && !pen->toPlainText().trimmed().isEmpty()); });
        connect(face, &QAbstractButton::clicked, this, [this] {
            if (!faces) faces = new Faces(this), faces->pick = [this](const QString &e) { pen->insertPlainText(e); };
            faces->move(mapToGlobal(QPoint(10, pen->y() - faces->height() - 6))), faces->show();
        });
        connect(area->verticalScrollBar(), &QScrollBar::rangeChanged, this, [this](int, int most) { if (down) area->verticalScrollBar()->setValue(most); });
        connect(area->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int n) { down = n >= area->verticalScrollBar()->maximum() - 30; });
        connect(s, &Service::changed, this, &GroupWindow::fill);
        for (const ItemP &i : c->groups.value(id)) put(i);
        fill(), pen->setFocus();
    }
    ~GroupWindow() override { c->rooms.remove(id), QTimer::singleShot(0, c, [k = c] { k->look_again(); }); }
    int most() const { return qMax(200, (area->viewport()->width() - 22) * 4 / 5); }
    void put(const ItemP &i)
    {
        if (Bubble *b = shown.value(i->key)) return b->fill(), b->fit(most());
        Bubble *b = new TextBubble(i);
        if (i->mine) down = true;
        shown[i->key] = b, none->hide();
        lines->addWidget(b, 0, i->mine ? Qt::AlignRight : Qt::AlignLeft), b->fit(most());
        while (shown.size() > 500) {
            auto *o = dynamic_cast<Bubble *>(lines->itemAt(3)->widget());
            if (!o) break;
            shown.remove(o->i->key), lines->removeWidget(o), o->deleteLater();
        }
    }
    void send()
    {
        QString t = pen->toPlainText().replace('\t', "    ").remove('\r').trimmed();
        if (t.isEmpty() || !pen->isEnabled()) return;
        down = true, pen->clear();
        for (const QString &p : ChatWindow::pieces(t)) s->send("gsay " + id + " " + QString(p).replace('\\', "\\\\").replace('\n', "\\n"), [w = QPointer<GroupWindow>(this), p](const QString &e) {
            if (!w || e.isEmpty()) return;
            w->toast->say(problem(e), true);
            if (w->pen->toPlainText().isEmpty()) w->pen->setPlainText(p);
        });
    }
    void fill()
    {
        QJsonObject n = net_of(s, id), g = n["group"].toObject();
        bool here = n["state"] == "member" && s->now["on"].toBool(), in = g["in"].toBool();
        int others = int(g["who"].toArray().size()), can = here ? g["can"].toInt() : 0;
        QString nm = n.isEmpty() ? title->property("full").toString() : n["name"].toString();
        title->setProperty("full", nm), title->setText(title->fontMetrics().elidedText(nm, Qt::ElideRight, qMax(80, width() - 120))), setWindowTitle(nm);
        QString t = !here ? T("You are disconnected", "Você está desconectado") : !can ? T("Nobody else is here now", "Ninguém mais está aqui agora") : can == 1 ? T("1 friend here", "1 amigo aqui") : T("%1 friends here", "%1 amigos aqui").arg(can);
        if (others + in) t += "  ·  " + T("%1 in the call", "%1 na chamada").arg(others + in);
        sub->setText(t);
        phone->setVisible(!in), phone->setEnabled(can && !c->voice->busy());
        phone->setToolTip(c->voice->busy() ? problem("busy") : others ? T("Join the call", "Entrar na chamada") : T("Call the group", "Ligar para o grupo")), phone->setAccessibleName(phone->toolTip());
        there->fill();
        bool rings = g["ring"].toBool() && !in;
        ring_text->setText(T("The group is calling", "O grupo está ligando")), ring->setVisible(rings || (others && !in));
        if (!rings) ring_text->setText(T("There is a call", "Tem uma chamada"));
        no->setVisible(rings), yes->setEnabled(!c->voice->busy());
        const QJsonObject o = g["screen"].toObject(); // const: else reading what is not there makes it
        bool mine = c->mine && c->mine->peer == id, seeing = c->seeing && c->seeing->net == id;
        shown_->setVisible(!o.isEmpty()), see->setVisible(!seeing);
        shown_text->setText(T("%1 shows the screen", "%1 mostra a tela").arg(called(friend_of(s, o["peer"].toString()))));
        screen_->setEnabled(can && !c->mine && o.isEmpty());
        screen_->setToolTip(c->mine ? T("Already sharing the screen", "A tela já está sendo compartilhada") : !o.isEmpty() ? problem("sharing") : T("Share screen", "Compartilhar tela")), screen_->setAccessibleName(screen_->toolTip());
        live->setVisible(mine), fill_live();
        if (mine != clock.isActive()) mine ? clock.start() : clock.stop();
        none->setText(T("Only who is in this network can read this.\nIt is gone when Elo closes.", "Só quem está nesta rede lê isto.\nSome quando o Elo fecha."));
        pen->setPlaceholderText(can ? T("Message to the group", "Mensagem para o grupo") : T("Nobody else is here now", "Ninguém mais está aqui agora"));
        if (pen->isEnabled() != !!can) {
            pen->setEnabled(can);
            if (can && isActiveWindow()) pen->setFocus();
        }
        face->setEnabled(can), go->setEnabled(can && !pen->toPlainText().trimmed().isEmpty());
    }
    void fill_live()
    {
        if (!c->mine || c->mine->peer != id) return;
        const auto &j = *c->mine->job;
        int n = c->mine->crowd ? c->mine->crowd->watching.load() : 0;
        QString what = c->mine->window ? T("Your window", "Sua janela") : T("Your screen", "Sua tela");
        live_text->setText(what + "  ·  " + (!n ? T("nobody watches yet", "ninguém assiste ainda") : n == 1 ? T("1 watching", "1 assistindo") : T("%1 watching", "%1 assistindo").arg(n)));
        live->setToolTip(!n || !j.w ? QString() : QString("%1 × %2  ·  %3 fps  ·  %4 Mbit/s").arg(j.w.load()).arg(j.h.load()).arg(j.rate.load()).arg(j.kbit * n / 1000., 0, 'f', 1));
    }
    void changeEvent(QEvent *e) override
    {
        if (e->type() == QEvent::ActivationChange) QTimer::singleShot(0, c, [k = c] { k->look_again(); });
        QWidget::changeEvent(e);
    }
    void showEvent(QShowEvent *) override { for (Bubble *b : shown) b->fit(most()); }
    void resizeEvent(QResizeEvent *) override
    {
        for (Bubble *b : shown) b->fit(most());
        fill();
    }
    void keyPressEvent(QKeyEvent *e) override { if (e->key() == Qt::Key_Escape) close(); }
};

inline void Chats::show_group(const QString &net)
{
    QWidget *&w = rooms[net];
    if (!w) w = new GroupWindow(s, this, net), w->show();
    else if (!w->isActiveWindow()) w->hide(), w->show(); // a new surface comes to the front
    w->raise(), w->activateWindow();
}
inline void Chats::group_said(const QJsonObject &o)
{
    QString net = o["net"].toString(), key = o["peer"].toString() + o["key"].toString();
    QList<ItemP> &l = groups[net];
    ItemP i;
    for (const ItemP &x : l) if (x->key == key) i = x;
    if (!i) {
        l << (i = std::make_shared<Item>());
        i->key = key, i->mine = o["mine"].toBool(), i->text = o["text"].toString(), i->at = qint64(o["at"].toDouble());
        if (!i->mine) i->who = o["name"].toString();
        if (l.size() > 500) l.removeFirst();
    }
    i->state = o["state"].toString();
    if (auto *w = static_cast<GroupWindow *>(rooms.value(net))) w->put(i);
}
inline void Chats::group_complain(const QString &net, const QString &e) { static_cast<GroupWindow *>(rooms.value(net))->toast->say(e, true); }
// the screen that I watch ends when it is not shown any more
inline void Chats::group_state()
{
    if (!seeing) return;
    bool on = net_of(s, seeing->net)["group"].toObject()["screen"].toObject()["key"] == seeing->key;
    if (on && !seeing->job->end && (seeing->view || !seeing->opened)) return;
    auto was = std::move(seeing);
    was->job->stop = true;
    if (was->view) static_cast<ScreenView *>(was->view.data())->over();
    for (QWidget *w : rooms) static_cast<GroupWindow *>(w)->fill();
}
inline void Chats::group_watcher(const QString &peer, quint16 port, const QByteArray &token)
{
    if (!mine || !mine->crowd || token.size() != 16) return;
    std::lock_guard<std::mutex> g(mine->crowd->lock);
    mine->crowd->asks.push_back({inet_addr(friend_of(s, peer)["ip"].toString().toLatin1().constData()), port, token});
}
inline void Chats::watch_group(const QString &net, std::function<void(QString)> bad)
{
    QJsonObject o = net_of(s, net)["group"].toObject()["screen"].toObject();
    QString peer = o["peer"].toString(), key = o["key"].toString();
    if (o.isEmpty()) return bad(problem("gone"));
    if (seeing) return bad(T("You are already watching a screen", "Você já está assistindo a uma tela"));
    sockaddr_in a{};
    size_of_address n = sizeof a;
    a.sin_family = AF_INET, a.sin_addr.s_addr = inet_addr(s->now["ip"].toString().toLatin1().constData());
    int door = new_socket(true);
    if (::bind(door, reinterpret_cast<sockaddr *>(&a), sizeof a) || ::listen(door, 4) || ::getsockname(door, reinterpret_cast<sockaddr *>(&a), &n)) return hang_up(door), bad(T("Could not open a port for your friend", "Não deu para abrir uma porta para o seu amigo"));
    QByteArray t(16, 0);
    QRandomGenerator::system()->generate(reinterpret_cast<quint32 *>(t.data()), reinterpret_cast<quint32 *>(t.data() + 16));
    auto job = std::make_shared<ScreenJob>();
    job->token = t;
    seeing = std::make_unique<Watching>(), seeing->net = net, seeing->key = key, seeing->job = job;
    quint32 from = inet_addr(friend_of(s, peer)["ip"].toString().toLatin1().constData());
    bool sound = o["what"].toInt() & 2;
    QString who = called(friend_of(s, peer));
    s->send(QString("gtake %1 %2 %3 %4 ").arg(net, peer, key).arg(ntohs(a.sin_port)) + t.toHex(), [this, job, door, from, sound, who, bad](const QString &e) {
        if (!e.isEmpty() || !seeing || seeing->job != job) {
            hang_up(door);
            if (seeing && seeing->job == job) seeing.reset();
            return bad(problem(e.isEmpty() ? QString("gone") : e));
        }
        std::thread([job, door, from] { job->end = watch_screen(job, door, from); }).detach();
        if (sound) job->sound.play(file().value("voice/output").toByteArray().toStdString());
        auto *v = new ScreenView(job, who, sound);
        seeing->view = v, seeing->opened = true;
        v->bye = [this] { QTimer::singleShot(0, this, [this] { group_state(), leave(); }); };
        auto *look = new QTimer(v); // it ended without the service knowing: the connection fell
        connect(look, &QTimer::timeout, this, &Chats::group_state), look->start(500);
        v->show();
        for (QWidget *w : rooms) static_cast<GroupWindow *>(w)->fill();
    });
}
