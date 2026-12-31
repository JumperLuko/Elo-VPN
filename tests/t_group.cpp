// Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The windows of three friends in one network: t_group SOCKET ROLE FOLDER.
// "ana" calls and shows a made up screen, "bob" joins at once, "cid" says no
// and comes in later, behind a poor connection. Then Ana and Bob both show one.
#define main t_screen_main
#include "t_screen.cpp"
#undef main
static double strength(const std::vector<int16_t> &p, double hz)
{
    double a = 0, b = 0;
    for (size_t k = 0; k < p.size(); k++) a += p[k] * std::cos(double(k) * hz * 2 * M_PI / 16000), b += p[k] * std::sin(double(k) * hz * 2 * M_PI / 16000);
    return p.empty() ? 0 : 2 * std::sqrt(a * a + b * b) / double(p.size());
}
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const QString me = argv[2];
    bool ana = me == "ana", bob = me == "bob";
    QStandardPaths::setTestModeEnabled(true), qputenv("ELO_SOCK", argv[1]);
    look::dress(app);
    Window w;
    w.show(), app.setQuitOnLastWindowClosed(false);
    Chats &c = *w.chats;
    VoiceCall &v = *c.voice;
    auto net = [&] { return w.s->now["nets"].toArray().at(0).toObject(); };
    auto group = [&] { return net()["group"].toObject(); };
    auto who = [&] { return int(group()["who"].toArray().size()); };
    if (!until([&] { return group()["can"].toInt() == 2; }, 20000)) return ok("all three can", false), 1;
    const QString id = net()["id"].toString();
    auto shot = [&](QWidget *x, const char *n) { if (qEnvironmentVariableIsSet("ELO_SCREEN_SHOT")) x->grab().save(qEnvironmentVariable("ELO_SCREEN_SHOT") + "/" + me + "-" + n + ".png"); };
    auto name = [&](const char *t) { return (me + ": " + t).toUtf8(); };
#define DO(n, x, ...) do { bool v_ = (x); ok(name(n).constData(), v_, ##__VA_ARGS__); } while (0)
    if (ana) { // the icons beside the name of the network
        auto *l = static_cast<Lines *>(w.tree->itemDelegate());
        QRect r = w.tree->visualItemRect(w.tree->topLevelItem(0));
        QTest::mouseClick(w.tree->viewport(), Qt::LeftButton, {}, QPoint(int(r.right() - Lines::Side - l->plus(net()) + 6 - Lines::Spot * 1.5), r.center().y()));
        DO("the balloon of the network opens the group", c.rooms.contains(id) && w.tree->topLevelItem(0)->isExpanded() && !v.busy());
    } else c.show(id);
    auto *k = static_cast<GroupWindow *>(c.rooms.value(id));
    if (!k) return 1;
    auto &msgs = c.groups[id];
    auto say = [&](const QString &t) { k->pen->setPlainText(t), QTest::keyClick(k->pen, Qt::Key_Return); };
    auto said = [&](const QString &from, const QString &t) { for (const ItemP &i : msgs) if (i->who == from && i->text == t) return true; return false; };
    auto both = [&](const QString &t) { for (const char *n : {"Ana", "Bob", "Cid"}) if (me != QString(n).toLower() && !said(n, t)) return false; return true; };
    // talk and listen without devices, with a note for each one
    double hz = ana ? 400 : bob ? 700 : 1100;
    std::vector<int16_t> heard;
    int64_t at = 0;
    QTimer audio;
    QElapsedTimer real;
    int64_t played = 0;
    audio.setTimerType(Qt::PreciseTimer);
    QObject::connect(&audio, &QTimer::timeout, [&] {
        if (!v.audio) return void(played = real.elapsed() / 20);
        for (; played < real.elapsed() / 20; played++) {
            int16_t in[320], out[320];
            for (int16_t &x : in) x = int16_t(5000 * std::sin(double(at++) * hz * 2 * M_PI / 16000));
            v.audio->capture(in, 320), v.audio->play(out, 320), heard.insert(heard.end(), out, out + 320);
        }
    });
    real.start(), audio.start(5);
    auto notes = [&] { heard.clear(), until([&] { return heard.size() >= 16000; }, 3000); return QList<int>{int(strength(heard, 400)), int(strength(heard, 700)), int(strength(heard, 1100))}; };
    auto text = [](const QList<int> &l) { return QString("Ana %1, Bob %2, Cid %3").arg(l[0]).arg(l[1]).arg(l[2]); };
    auto view = [&]() -> ScreenView * { for (Tile *x : k->stage->tiles) if (auto *q = dynamic_cast<ScreenView *>(x)) if (!q->ended) return q; return nullptr; };
    auto age = [&]() -> qint64 {
        auto *q = view();
        if (!q) return -1;
        std::lock_guard<std::mutex> g(q->j->lock);
        const QImage &i = q->j->image;
        if (i.isNull()) return -1;
        quint32 t = 0;
        for (int b = 0; b < 32; b++) if (qGray(i.pixel((2 * b + 1) * i.width() / 64, i.height() / 20)) > 128) t |= 1u << b;
        return qint64(qint32(quint32(ticks()) - t));
    };

    say("oi de " + me);
    DO("everybody reads everybody", until([&] { return msgs.size() >= 3; }) && std::all_of(msgs.begin(), msgs.end(), [](const ItemP &i) { return i->mine == i->who.isEmpty() && !i->note; }), QString::number(msgs.size()));
    if (ana) {
        until([&] { return both("ready"); }), QTest::qWait(3000); // who joins right after connecting was there before
        k->phone->click();
        DO("the call starts", until([&] { return v.live() && v.group; }) && !k->phone->isVisible() && k->bar->isVisible(), k->bar->state->text());
    } else {
        say("ready");
        DO("it rings, with yes and no", until([&] { return k->ring->isVisible() && k->yes->isVisible() && k->no->isVisible(); }, 15000), k->ring_text->text());
        shot(k, "ring"), (bob ? k->yes : k->no)->click();
    }
    if (me == "cid") {
        DO("no: it stops, and the call can still be joined", until([&] { return !k->no->isVisible() && who() == 2 && k->yes->isVisible(); }) && !v.busy(), k->ring_text->text());
        QTest::qWait(1500), k->phone->click();
    } else {
        DO("the other one is in", until([&] { return who() >= 1 && v.live(); }));
        auto n = notes();
        if (who() == 1) DO("only who is in the call is heard", n[ana ? 1 : 0] > 1500 && n[2] < 300, text(n));
    }
    DO("all three in the call", until([&] { return who() == 2 && v.live(); }) && k->there->who.size() == 3);
    auto notes_of = [&] { QStringList l; for (const ItemP &i : msgs) if (i->note) l << i->text; return l; };
    until([&] { return notes_of().size() >= (ana ? 2 : bob ? 1 : 0); }, 3000);
    DO("the chat says who joined after me", notes_of() == (ana ? QStringList{"Bob joined the call", "Cid joined the call"} : bob ? QStringList{"Cid joined the call"} : QStringList{}), notes_of().join(", "));
    QTest::qWait(500);
    auto n = notes();
    DO("two voices at once, not my own", (n[0] > 1200) == !ana && (n[1] > 1200) == !bob && (n[2] > 1200) == (ana || bob), text(n));
    DO("shows who speaks", k->there->loud.size() == 3, QString::number(k->there->loud.size()));
    shot(k, "call"), shot(&w, "main");
    say("talked"), until([&] { return both("talked"); });

    Capture::Want want;
    want.fps = 30, want.sound = "*";
    if (ana) {
        k->screen_->click();
        ShareDialog *d = nullptr;
        until([&] { for (auto *x : k->findChildren<QDialog *>()) if (auto *y = dynamic_cast<ShareDialog *>(x)) d = y; return !!d; }, 3000);
        DO("the button asks what to share, without the talk apps at first", d && d->isVisible() && d->sound->currentData() == Hearing::NoTalk && d->sound->currentText() == "This PC, without the talk apps", d ? d->sound->currentText() : QString("no dialog"));
        if (d) shot(d, "share"), d->yes->click();
        else c.share(id, want, 1080);
        DO("shows the screen, nobody watches yet", until([&] { return c.mine && c.mine->crowd && k->live->isVisible(); }) && !c.mine->crowd->watching && !c.mine->job->done, k->live_text->text());
        DO("both watch", until([&] { return c.mine && c.mine->crowd->watching == 2; }, 10000));
        QTest::qWait(1500), shot(k, "live");
        until([&] { return both("measured"); }, 40000);
        auto now = c.mine ? c.mine->want : want;
        now.sound = "", now.fps = 60, c.change(now, 720, false);
        DO("lighter and without sound, for all at once", c.mine && until([&] { return c.mine && c.mine->job->h == 720 && c.mine->job->kbit > 0; }) && until([&] { return said("Bob", "lighter") && said("Cid", "lighter"); }, 15000), c.mine ? QString("%1 x %2").arg(c.mine->job->w.load()).arg(c.mine->job->h.load()) : QString());
        now.sound = "*", now.fps = 30, c.change(now, 1080, false);
        printf("INFO group screen: %d kbit/s for each, %d fps\n", c.mine ? c.mine->job->kbit.load() : 0, c.mine ? c.mine->job->rate.load() : 0);
        frozen = true, QTest::qWait(1500), say("still");
        DO("one closes and comes back to a still screen", until([&] { return said("Bob", "back"); }, 15000));
        c.unshare();
        DO("stopped at once", !c.mine && until([&] { return !alive; }, 2500));
    } else {
        DO("the screen is announced", until([&] { return k->shown_->isVisible() && k->see->isVisible(); }), k->shown_text->text());
        shot(k, "offer"), k->see->click();
        DO("the picture arrives", until([&] { return age() >= 0 && age() < 4000; }, 15000), QString("%1 ms late").arg(age()));
        QList<qint64> l;
        until([] { return false; }, 5000);
        QElapsedTimer t;
        for (t.start(); t.elapsed() < 7000;) { QCoreApplication::processEvents(QEventLoop::AllEvents, 5), QThread::msleep(8); if (qint64 a = age(); a >= 0) l << a; }
        std::sort(l.begin(), l.end());
        int fps = view() ? view()->j->rate.load() : 0;
        QString how = l.isEmpty() ? QString("nothing") : QString("half under %1 ms, 9 of 10 under %2 ms, %3 fps").arg(l[l.size() / 2]).arg(l[l.size() * 9 / 10]).arg(fps);
        if (bob) DO("in time, whatever the other connection does", l.size() > 100 && l[l.size() / 2] < 150 && l[l.size() * 9 / 10] < 400 && fps >= 20, how);
        // AV1 may fit whole in it
        else DO("the poor connection gets a lighter one, in time", l.size() > 100 && l[l.size() / 2] < 700 && l[l.size() * 9 / 10] < 1500 && fps >= 8 && (view()->j->h <= 720 || view()->j->codec), how + QString(", %1 x %2").arg(view() ? view()->j->w.load() : 0).arg(view() ? view()->j->h.load() : 0));
        if (qEnvironmentVariableIsSet("CARD_PRETEND")) DO("the card of who shows made it for both", view() && (view()->j->codec & 7) == 1, QString::number(view() ? view()->j->codec.load() : -1));
        shot(view() ? static_cast<QWidget *>(view()) : k, "view");
        n = notes(); DO("and the voices go on", n[0] > 1200, text(n));
        auto *same = view();
        say("measured");
        DO("it changes while I watch, and the group knows", until([&] { return view() && view()->j->h == 720 && !(group()["screens"].toArray().at(0).toObject()["what"].toInt() & 2); }, 15000) && same == view());
        say("lighter"), until([&] { return said("Ana", "still"); }, 30000);
        if (bob) {
            view()->leave->click();
            DO("closed here, can be watched again", until([&] { return c.seeing.empty() && k->see->isVisible() && k->stage->isHidden(); }));
            k->see->click(); DO("a still screen comes whole", until([&] { return age() > 0; }, 10000));
            say("back");
        }
        DO("the screen ends for who watches", until([&] { return !view() && c.seeing.empty() && !k->shown_->isVisible() && k->stage->isHidden(); }, 20000));
    }
    // two at the same time, everything in one window
    say("next"), until([&] { return both("next"); }, 20000), frozen = false;
    auto views = [&] { QList<ScreenView *> l; for (Tile *t : k->stage->tiles) if (auto *q = dynamic_cast<ScreenView *>(t)) l << q; return l; };
    auto has = [](const std::shared_ptr<ScreenJob> &j) { std::lock_guard<std::mutex> g(j->lock); return !j->image.isNull(); };
    auto windows = [&] { int n_ = 0; for (QWidget *x : app.topLevelWidgets()) n_ += x->isVisible(); return n_; };
    int opened = windows();
    if (me != "cid") {
        if (bob) until([&] { return !group()["screens"].toArray().isEmpty(); }); // one after the other, so that the names have an order
        c.share(id, want, 720);
        DO("both show theirs", until([&] { return c.mine && c.mine->crowd && group()["screens"].toArray().size() == 1; }), c.mine ? QString() : QString("mine ended"));
        until([&] { return k->see->isVisible(); }), k->see->click();
        DO("the one of the other and mine in the window", until([&] { auto *m = k->stage->first<MyScreen>(); return views().size() == 1 && has(views()[0]->j) && m && has(m->j) && !k->live->isVisible(); }, 15000), QString::number(k->stage->tiles.size()));
        DO("two watch mine", until([&] { return c.mine && c.mine->crowd->watching == 2; }, 20000));
        QTest::qWait(600), shot(k, "two");
        say("saw");
        if (ana) { // Cid looks only at the one of Bob for a while
            until([&] { return said("Cid", "only Bob"); }, 40000);
            DO("who put mine out of sight gets nothing", until([&] { return c.mine && c.mine->crowd->watching == 1; }, 5000));
            say("one left");
            DO("and everything again when it comes back", until([&] { return c.mine && c.mine->crowd->watching == 2; }, 15000));
        }
        until([&] { return said("Cid", "enough"); }, 40000);
        if (bob) {
            k->stage->first<MyScreen>()->halt->click();
            DO("mine stops from its tile", until([&] { return !c.mine && !k->stage->first<MyScreen>() && views().size() == 1; }));
        } else {
            DO("the other one ends, mine goes on", until([&] { return views().isEmpty() && c.mine && k->stage->isHidden() && k->live->isVisible(); }, 15000));
            QTest::qWait(2500), c.unshare(); // long enough for Cid to see one alone
        }
    } else {
        DO("says that there are two", until([&] { return k->see->isVisible() && k->shown_text->text() == "2 screens live  ·  Ana, Bob"; }, 15000), k->shown_text->text());
        shot(k, "several"), k->see->click(), QCoreApplication::processEvents();
        DO("a tile for each, none starts by itself", k->stage->isVisible() && k->stage->count<Offered>() == 2 && views().isEmpty() && c.seeing.empty() && k->width() >= Room::Beside);
        shot(k, "offers");
        for (Tile *t : QList<Tile *>(k->stage->tiles)) if (auto *o = dynamic_cast<Offered *>(t)) o->yes->click();
        DO("both at once in this window, over a poor connection", until([&] { return views().size() == 2 && has(views()[0]->j) && has(views()[1]->j); }, 25000) && windows() == opened, QString("%1 windows, %2 screens").arg(windows()).arg(views().size()));
        QTest::qWait(1000), shot(k, "grid");
        if (views().size() == 2) {
            auto *a_ = views()[0], *b_ = views()[1];
            DO("side by side, the same size", a_->size() == b_->size() && !a_->geometry().intersects(b_->geometry()));
            QTest::mouseClick(b_, Qt::LeftButton);
            DO("a click makes one large", k->stage->large() == b_ && b_->width() > a_->width() * 2 && !a_->geometry().intersects(b_->geometry()));
            QTest::qWait(700), shot(k, "large");
            QTest::mouseClick(b_, Qt::LeftButton);
            DO("and another one brings them back", !k->stage->large() && a_->size() == b_->size());
            QTest::mouseClick(b_, Qt::LeftButton), QTest::mouseDClick(b_, Qt::LeftButton), QTest::qWait(100);
            DO("two clicks: the whole screen", k->isFullScreen() && b_->geometry() == k->rect() && !a_->isVisible());
            QTest::keyClick(k, Qt::Key_Escape), QTest::qWait(100);
            DO("and back", !k->isFullScreen() && a_->isVisible() && k->pen->isVisible());
            // one of them alone: the others out of sight, silent, and not sent
            b_->wake();
            DO("a button for one alone", !b_->one->isHidden() && b_->one->toolTip() == "Only this screen");
            b_->one->click(), QCoreApplication::processEvents();
            DO("only that one, with the chat", b_->isVisible() && !a_->isVisible() && k->pen->isVisible() && a_->j->away && !a_->j->sound.volume && b_->j->sound.volume == 100 && k->stage->more->isVisible(), k->stage->more->text());
            QTest::mouseClick(b_, Qt::LeftButton), QTest::qWait(400);
            DO("a click there changes nothing", k->stage->only && !a_->isVisible()); shot(k, "only");
            say("only Bob"), until([&] { return said("Ana", "one left"); }, 10000);
            for (qint64 was = -1, n = 0; was != a_->j->done && n < 10; n++) was = a_->j->done, QTest::qWait(300); // what was on its way still comes, over 4 Mbit/s
            qint64 had = a_->j->done;
            QTest::qWait(2000);
            DO("the hidden one uses no Internet", a_->j->done - had < 600, QString("%1 bytes in 2 s").arg(a_->j->done - had));
            QElapsedTimer back;
            back.start(), k->stage->more->click();
            DO("and comes back at once, live", a_->isVisible() && !a_->j->away && until([&] { return a_->j->done - had > 20000; }, 5000), QString("%1 ms").arg(back.elapsed()));
            // the arrow at the edge: the chat goes too
            DO("the arrow is at the edge of the chat", k->edge->isVisible() && std::abs(k->edge->geometry().center().x() - k->side->x()) < 6 && k->edge->toolTip().startsWith("Only this screen"), k->edge->toolTip());
            int before = b_->width();
            k->edge->click(), QTest::qWait(150);
            DO("one click: the screen alone", !k->pen->isVisible() && !a_->isVisible() && b_->width() > before && k->edge->isVisible() && k->edge->geometry().right() >= k->width() - 2, QString("%1 to %2 wide").arg(before).arg(b_->width()));
            shot(k, "focus"), k->edge->click(), QTest::qWait(150);
            DO("and another one brings all back", k->pen->isVisible() && a_->isVisible() && k->stage->large() == b_);
            k->edge->click(), QTest::keyClick(k, Qt::Key_Escape), QTest::qWait(100);
            DO("Esc too", k->pen->isVisible() && a_->isVisible() && k->isVisible());
            k->words->click(), QTest::keyClick(k, Qt::Key_Escape), QTest::qWait(100);
            a_->speaker->click();
            DO("each one has its own volume", !a_->j->sound.volume && b_->j->sound.volume == 100);
            say("typed while watching");
            DO("and the chat goes on", until([&] { return !msgs.isEmpty() && msgs.last()->state == "sent"; }));
        }
        until([&] { return said("Ana", "saw") && said("Bob", "saw"); }, 20000), say("enough");
        DO("when one ends the other stays", until([&] { return views().size() == 1 && views()[0]->peer == group()["screens"].toArray().at(0).toObject()["peer"].toString(); }, 15000));
        DO("and then the chat is alone again", until([&] { return k->stage->isHidden() && c.seeing.empty() && k->width() < Room::Beside; }, 20000), QString::number(k->width()));
    }
    say("over"), until([&] { return both("over"); }, 20000);
    if (ana) { k->bar->end->click(); DO("leaves", until([&] { return !v.busy() && !group()["in"].toBool() && k->phone->isVisible(); })); }
    else {
        DO("the call goes on for the other two", until([&] { return who() == 1 && v.live(); }));
        n = notes(); DO("and they still hear each other", n[bob ? 2 : 1] > 1200 && n[0] < 300, text(n));
    }
    say("bye"), until([&] { return both("bye"); });
    until([] { return false; }, 700);
    return bad;
}
