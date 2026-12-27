// Included by window.cpp: who wants to get into my networks, all in one
// place, and what was decided before.
class BoxDialog : public QDialog {
public:
    Service *s;
    Pick *pick = new Pick({T("Waiting", "Esperando"), T("Before", "Histórico")});
    QScrollArea *roll = new QScrollArea;
    QVBoxLayout *rows = nullptr;
    QLabel *none = label("", look::soft), *msg = label("", look::trouble);
    Card *options = new Card;
    Switch *tells = new Switch;
    QComboBox *days = new QComboBox;
    QPushButton *forget = button(T("Clear history", "Limpar histórico"));
    QJsonArray past;
    int seen = -1;
    QString shape;
    BoxDialog(Service *sv, QWidget *p) : QDialog(p), s(sv)
    {
        setWindowTitle(T("Requests to join", "Pedidos para entrar"));
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(18, 16, 18, 18), v->setSpacing(12);
        v->addWidget(pick), v->addWidget(none), v->addWidget(roll), v->addWidget(msg), v->addWidget(options), v->addWidget(forget);
        msg->hide(), none->setAlignment(Qt::AlignCenter), none->setContentsMargins(20, 26, 20, 26);
        roll->setWidgetResizable(true), roll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff), roll->setFocusPolicy(Qt::NoFocus);
        roll->viewport()->setAutoFillBackground(false);
        options->in->addLayout(option(T("Tell me when somebody asks", "Avisar quando alguém pedir"), T("Off, only the number in the window says it.", "Desligado, só o número na janela mostra."), tells));
        tells->setAccessibleName(T("Tell me when somebody asks", "Avisar quando alguém pedir")), days->setAccessibleName(T("Keep who stops asking", "Guardar quem para de pedir"));
        for (int n : {1, 7, 30, 0}) days->addItem(n == 1 ? T("1 day", "1 dia") : n ? QString::number(n) + T(" days", " dias") : T("For ever", "Sempre"), n);
        options->in->addSpacing(4), options->in->addLayout(option(T("Keep who stops asking", "Guardar quem para de pedir"), T("Then the request goes to the history.", "Depois o pedido vai para o histórico."), days));
        connect(pick->g, &QButtonGroup::idClicked, this, [this] { shape.clear(), fill(); });
        connect(tells, &QAbstractButton::clicked, this, [this] { go(tells->isChecked() ? "tell asks 0" : "tell asks 1"); });
        connect(days, &QComboBox::activated, this, [this] { go("ask_days " + days->currentData().toString()); });
        connect(forget, &QPushButton::clicked, this, [this] { go("past clear"); });
        connect(s, &Service::changed, this, &BoxDialog::fill);
        connect(s, &Service::photoReady, this, [this] { shape.clear(), fill(); });
        resize(400, 10), fill();
    }
    static QHBoxLayout *option(const QString &t, const QString &sub, QWidget *w)
    {
        auto *h = new QHBoxLayout;
        auto *l = new QVBoxLayout;
        l->setSpacing(2), l->addWidget(label(t, look::text, 1, true)), l->addWidget(label(sub, look::soft, .93));
        h->setSpacing(14), h->addLayout(l, 1), h->addWidget(w, 0, Qt::AlignVCenter);
        return h;
    }
    static QString ago(qint64 at)
    {
        qint64 m = qMax<qint64>(0, QDateTime::currentMSecsSinceEpoch() - at) / 60000;
        return m < 1 ? T("now", "agora") : m < 60 ? T("%1 min ago", "há %1 min").arg(m) : m < 48 * 60 ? T("%1 h ago", "há %1 h").arg(m / 60) : T("%1 days ago", "há %1 dias").arg(m / 1440);
    }
    static QString when(qint64 at) { return QLocale().toString(QDateTime::fromMSecsSinceEpoch(at), QLocale::ShortFormat); }
    void go(const QString &c)
    {
        s->send(c, [w = QPointer<BoxDialog>(this)](const QString &e) {
            if (w) w->msg->setText(e.isEmpty() ? QString() : problem(e)), w->msg->setVisible(!e.isEmpty()), w->fit();
        });
    }
    void line(const QJsonObject &who, const QString &sub, const QList<QWidget *> &does)
    {
        auto *c = new Card;
        auto *h = new QHBoxLayout;
        auto *t = new QVBoxLayout;
        auto *face = new Avatar(36);
        auto *name = label(who["name"].toString(), look::text, 1, true), *more = label(sub, look::soft, .93);
        QJsonObject o = who;
        o["up"] = true, face->showPeer(s, o);
        t->setSpacing(2), t->addStretch(), t->addWidget(name), t->addWidget(more), t->addStretch();
        h->setSpacing(12), h->addWidget(face), h->addLayout(t, 1);
        for (QWidget *w : does) h->addWidget(w, 0, Qt::AlignVCenter);
        c->in->setContentsMargins(14, 10, 12, 10), c->in->addLayout(h), rows->addWidget(c);
    }
    void fit()
    {
        if (!rows) return;
        QWidget *w = roll->widget();
        rows->invalidate(), rows->activate();
        int width = this->width() - 36, h = rows->hasHeightForWidth() ? rows->totalHeightForWidth(width) : rows->totalSizeHint().height();
        w->setMinimumWidth(0), roll->setFixedHeight(qMin(h, 330)), roll->setVisible(rows->count() > 0), none->setVisible(!rows->count());
        fit_to(this);
    }
    void fill()
    {
        const QJsonObject &o = s->now;
        bool old = pick->g->checkedId() == 1;
        if (int v = o["past"].toInt(); s->alive && v != seen) { // it changes little: asked for, and not in the state
            seen = v;
            s->send("past", [w = QPointer<BoxDialog>(this)](const QString &l) { if (w) w->past = QJsonDocument::fromJson(l.toUtf8()).array(), w->fill(); });
        }
        tells->set(o["tell"].toObject()["asks"].toBool());
        if (!days->view()->isVisible()) {
            int n = o["ask_days"].toInt(), at = days->findData(n);
            if (at < 0) days->addItem(QString::number(n) + T(" days", " dias"), n), at = days->count() - 1;
            days->setCurrentIndex(at);
        }
        options->setVisible(!old), forget->setVisible(old && !past.isEmpty());
        QStringList sh{old ? "old" : "now"};
        QList<QPair<QJsonObject, QJsonObject>> asks;
        for (const auto &x : o["nets"].toArray()) for (const auto &a : x.toObject()["asks"].toArray()) asks << qMakePair(x.toObject(), a.toObject());
        std::stable_sort(asks.begin(), asks.end(), [](const auto &a, const auto &b) { return a.second["at"].toDouble() > b.second["at"].toDouble(); });
        pick->g->button(0)->setText(T("Waiting", "Esperando") + (asks.isEmpty() ? QString() : QString("  %1").arg(asks.size())));
        if (old) for (const auto &x : past) sh << QString::number(x.toObject()["at"].toDouble(), 'f', 0) + x.toObject()["again"].toVariant().toString();
        else for (const auto &a : asks) sh << a.second["id"].toString() + a.second["name"].toString() + a.second["photo"].toString() + a.first["name"].toString() + ago(qint64(a.second["at"].toDouble()));
        if (sh.join(' ') == shape) return;
        shape = sh.join(' ');
        auto *w = new QWidget;
        w->setAutoFillBackground(false), rows = new QVBoxLayout(w), rows->setContentsMargins(0, 0, 0, 0), rows->setSpacing(8);
        if (old) for (const auto &x : past) {
            QJsonObject a = x.toObject();
            QString what = a["what"].toString(), in = a["in"].toString(), at = "\n" + when(qint64(a["at"].toDouble()));
            QList<QWidget *> does;
            if (a["again"].toBool()) {
                auto *b = button(T("Let ask again", "Deixar pedir de novo"), false, true);
                connect(b, &QPushButton::clicked, this, [this, a] { go("again " + a["net"].toString() + " " + a["id"].toString()); }), does << b;
            }
            line(a, (what == "in" ? T("Got into ", "Entrou em ") : what == "no" ? T("Refused in ", "Recusado em ") : T("Stopped asking for ", "Parou de pedir para ")) + in + at, does);
        } else for (const auto &x : asks) {
            QString cmd = x.first["id"].toString() + " " + x.second["id"].toString();
            auto *yes = button(T("Accept", "Aceitar"), true, true);
            auto *no = new Glyph(Glyph::Close, T("Refuse", "Recusar"));
            connect(yes, &QPushButton::clicked, this, [this, cmd] { go("admit " + cmd); }), connect(no, &QAbstractButton::clicked, this, [this, cmd] { go("refuse " + cmd); });
            line(x.second, x.first["name"].toString() + "  ·  " + ago(qint64(x.second["at"].toDouble())), {yes, no});
        }
        none->setText(old ? T("Nothing was decided yet.", "Nada foi decidido ainda.") : T("Nobody is asking to join your networks.", "Ninguém está pedindo para entrar nas suas redes."));
        roll->setWidget(w), w->show(), fit();
    }
};
