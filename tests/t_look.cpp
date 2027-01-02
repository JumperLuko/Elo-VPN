// SPDX-License-Identifier: GPL-3.0-or-later
// Light or dark and the accent colour as the desktop says, at the start and with the windows open; what the person
// chose in Settings; and the manner of Plasma. It has a bus of its own, and a portal that is not one.
#define ELO_TEST
#include "../src/window.cpp"
#include <QtTest>
#include <cstdio>
#include <unistd.h>
static int bad;
static void ok(const char *n, bool v) { bad += !v; printf("%s look: %s\n", v ? "PASS" : "FAIL", n), fflush(stdout); }
static bool until(std::function<bool()> f, int ms = 8000) { return QTest::qWaitFor(f, ms); }

struct Three { double r = 0, g = 0, b = 0; };
Q_DECLARE_METATYPE(Three)
QDBusArgument &operator<<(QDBusArgument &a, const Three &t) { return a.beginStructure(), a << t.r << t.g << t.b, a.endStructure(), a; }
const QDBusArgument &operator>>(const QDBusArgument &a, Three &t) { return a.beginStructure(), a >> t.r >> t.g >> t.b, a.endStructure(), a; }
struct Portal : QDBusVirtualObject {
    uint scheme = 0;
    Three colour;
    QString introspect(const QString &) const override { return {}; }
    bool handleMessage(const QDBusMessage &m, const QDBusConnection &c) override
    {
        if (m.member() != "ReadAll") return false;
        const QMap<QString, QVariantMap> all{{"org.freedesktop.appearance", {{"color-scheme", scheme}, {"accent-color", QVariant::fromValue(colour)}}}};
        return c.send(m.createReply(QVariant::fromValue(all)));
    }
};
// each line of the input is what it says from then on: the scheme and the three parts of the colour
static int portal(int argc, char **argv)
{
    QCoreApplication a(argc, argv);
    qDBusRegisterMetaType<QMap<QString, QVariantMap>>(), qDBusRegisterMetaType<Three>();
    Portal p;
    auto bus = QDBusConnection::sessionBus();
    bool up = false;
    QSocketNotifier n(0, QSocketNotifier::Read);
    QObject::connect(&n, &QSocketNotifier::activated, &a, [&] {
        char b[200];
        const ssize_t k = read(0, b, sizeof b - 1);
        if (k <= 0) return a.quit();
        b[k] = 0;
        if (sscanf(b, "%u %lf %lf %lf", &p.scheme, &p.colour.r, &p.colour.g, &p.colour.b) != 4) return;
        if (!up) up = bus.registerVirtualObject("/org/freedesktop/portal/desktop", &p) && bus.registerService("org.freedesktop.portal.Desktop");
        bus.send(QDBusMessage::createSignal("/org/freedesktop/portal/desktop", "org.freedesktop.portal.Settings", "SettingChanged") << QString("org.freedesktop.appearance") << QString("color-scheme") << QVariant::fromValue(QDBusVariant(p.scheme)));
        puts(up ? "up" : "no"), fflush(stdout);
    });
    return a.exec();
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "portal")) return portal(argc, argv);
    if (argc < 2) {
        QTemporaryFile f; // a bus that starts no service, so that the real portal stays out
        f.setAutoRemove(false);
        if (f.open()) f.write("<busconfig><type>session</type><listen>unix:tmpdir=/tmp</listen><policy context=\"default\"><allow send_destination=\"*\" eavesdrop=\"true\"/><allow eavesdrop=\"true\"/><allow own=\"*\"/></policy></busconfig>"), f.close();
        const QByteArray conf = f.fileName().toUtf8();
        execlp("dbus-run-session", "dbus-run-session", "--config-file", conf.constData(), "--", argv[0], conf.constData(), nullptr);
        f.remove();
        return puts("PASS look: left out, there is no dbus-run-session here"), 0;
    }
    QFile::remove(argv[1]);
    qunsetenv("ENLACE_LOOK"), qputenv("XDG_CURRENT_DESKTOP", "GNOME"), qputenv("QT_QPA_PLATFORM", "offscreen");
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, home.path());
    QApplication app(argc, argv);
    look::dress(app);
    {
        SystemLook none(&app);
        QTest::qWait(200), ok("no portal: dark, and the button as it always was", !look::light && look::strong == look::of(look::R_strong, true) && look::strong.lightness() > 200);
    }
    QProcess p;
    auto say = [&](const char *t) { p.write(t), p.write("\n"); return p.waitForReadyRead(5000) && p.readAll().startsWith("up"); };
    p.start(argv[0], {"portal"}), p.waitForStarted();
    ok("a portal", say("1 0.2 0.52 0.89"));
    auto *sys = new SystemLook(&app);
    ok("the first time it is waited for: dark, in the colour of the desktop", !look::light && look::strong == QColor(51, 133, 227) && look::on_strong == QColor(Qt::white));
    Service s(nullptr);
    QDialog d;
    auto *v = new QVBoxLayout(&d);
    auto *l = label("a", look::text);
    auto *row = new QHBoxLayout;
    auto *no = button("no"), *yes = button("yes", true);
    row->addWidget(no, 1), row->addWidget(yes, 1), v->addWidget(l), v->addWidget(new LookRow), v->addLayout(row), d.show();
    auto *theme = d.findChildren<QComboBox *>()[0], *manner = d.findChildren<QComboBox *>()[1];
    auto paper = [&] { return d.grab().toImage().pixelColor(2, 2); };
    ok("dark on the screen", paper().lightness() < 60 && l->palette().color(QPalette::WindowText).lightness() > 200);
    say("0 0.78 0.53 0"), ok("the desktop turns light with the window open, and so does it", until([&] { return look::light; }) && look::strong == QColor(199, 135, 0) && paper().lightness() > 220);
    QTest::qWait(50), ok("the letters too", l->palette().color(QPalette::WindowText).lightness() < 80);
    say("2 1 1 0.8"), ok("on a very light accent the letters are dark", until([&] { return look::strong == QColor(255, 255, 204); }) && look::on_strong.lightness() < 60);
    say("2 -1 -1 -1"), ok("no accent: the one of Enlace", until([&] { return look::strong == look::of(look::R_strong, false) && look::strong == QColor::fromRgb(0x2a6fd0); }));
    auto choose = [](QComboBox *c, const char *k) { c->setCurrentIndex(c->findData(k)), emit c->activated(c->currentIndex()); };
    choose(theme, "dark"), ok("chosen dark in Settings, whatever the desktop says", !look::light && paper().lightness() < 60);
    say("2 0.2 0.52 0.89"), ok("but the colour is still the one of the desktop", until([&] { return look::strong == QColor(51, 133, 227); }) && !look::light);
    QFile k(home.path() + "/kdeglobals");
    if (k.open(QFile::WriteOnly)) k.write("[Colors:Window]\nBackgroundNormal=10,40,10\nForegroundNormal=240,250,240\n[Colors:View]\nBackgroundNormal=5,20,5\n"), k.close();
    choose(manner, "plasma"), ok("the manner of Plasma has the colours of its theme", look::back == QColor(10, 40, 10) && look::field == QColor(5, 20, 5) && paper() == QColor(10, 40, 10));
    d.hide(), d.show(), ok("and the button that does it comes first", row->itemAt(0)->widget() == yes && row->itemAt(1)->widget() == no);
    choose(theme, "light"), ok("a dark theme does not go into a light window", look::light && look::back == QColor(0xef, 0xf0, 0xf1) && paper().lightness() > 220);
    choose(theme, ""), choose(manner, ""), ok("back to as the desktop", look::light && !look::plasma);
    delete sys, look::light = false, look::desktop = {}, look::dress(app);
    ok("the next time it opens as it was, before the portal answers", look::light && look::strong == QColor(51, 133, 227));
    p.closeWriteChannel(), p.waitForFinished(2000);
    return bad != 0;
}
