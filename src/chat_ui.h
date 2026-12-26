// The chat and the files, the part of the window. The service delivers the
// messages and says what happened (see chat.h). The content of a file goes
// straight from one window to the other over TCP, inside the tunnel, and only
// after the person on the other side accepted it.
#include <atomic>
#include <cmath>
#include <memory>
#include <thread>
#ifndef Q_OS_WIN
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#endif

// ---------------------------------------------------------------------- sockets
// give and take wait up to a second, and then say later(), so that whoever
// calls them can see if it should still go on.
#ifdef Q_OS_WIN
static void hang_up(int fd) { ::closesocket(SOCKET(fd)); }
static bool later() { int e = WSAGetLastError(); return e == WSAEWOULDBLOCK || e == WSAEINTR; }
static bool ready(int fd, bool out, int ms) // SO_RCVTIMEO can lose data there
{
    WSAPOLLFD p{SOCKET(fd), SHORT(out ? POLLOUT : POLLIN), 0};
    if (WSAPoll(&p, 1, ms) > 0) return true;
    return WSASetLastError(WSAEWOULDBLOCK), false;
}
static qint64 give(int fd, const char *b, qint64 n) { return ready(fd, true, 1000) ? ::send(SOCKET(fd), b, int(n), 0) : -1; }
static qint64 take(int fd, char *b, qint64 n) { return ready(fd, false, 1000) ? ::recv(SOCKET(fd), b, int(n), 0) : -1; }
static int new_socket(bool = false)
{
    SOCKET s = WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, nullptr, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
    u_long on = 1;
    if (s != INVALID_SOCKET) ::ioctlsocket(s, FIONBIO, &on);
    return int(s);
}
static bool call(int fd, const sockaddr_in &a)
{
    fd_set yes, no;
    timeval t{3, 0};
    if (!::connect(SOCKET(fd), reinterpret_cast<const sockaddr *>(&a), sizeof a)) return true;
    if (WSAGetLastError() != WSAEWOULDBLOCK) return false;
    yes.fd_count = no.fd_count = 1, yes.fd_array[0] = no.fd_array[0] = SOCKET(fd);
    return ::select(0, nullptr, &yes, &no, &t) > 0 && FD_ISSET(SOCKET(fd), &yes);
}
static int answer(int door, sockaddr_in *who)
{
    int n = sizeof *who, fd = ready(door, false, 200) ? int(::accept(SOCKET(door), reinterpret_cast<sockaddr *>(who), &n)) : -1;
    if (fd >= 0) SetHandleInformation(HANDLE(SOCKET(fd)), HANDLE_FLAG_INHERIT, 0);
    return fd;
}
using size_of_address = int;
#else
static void hang_up(int fd) { ::close(fd); }
static bool later() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
static void patient(int fd, int seconds)
{
    timeval t{seconds, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t), setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t);
}
static qint64 give(int fd, const char *b, qint64 n) { return ::send(fd, b, size_t(n), MSG_NOSIGNAL); }
static qint64 take(int fd, char *b, qint64 n) { return ::recv(fd, b, size_t(n), 0); }
static int new_socket(bool listens = false) { return ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | (listens ? SOCK_NONBLOCK : 0), 0); }
static bool call(int fd, const sockaddr_in &a)
{
    patient(fd, 3);
    bool ok = !::connect(fd, reinterpret_cast<const sockaddr *>(&a), sizeof a);
    return patient(fd, 1), ok;
}
static int answer(int door, sockaddr_in *who)
{
    pollfd p{door, POLLIN, 0};
    socklen_t n = sizeof *who;
    int fd = poll(&p, 1, 200) > 0 ? ::accept4(door, reinterpret_cast<sockaddr *>(who), &n, SOCK_CLOEXEC) : -1;
    if (fd >= 0) patient(fd, 1);
    return fd;
}
using size_of_address = socklen_t;
#endif

static QString bytes_of(double n) { return QLocale().formattedDataSize(qint64(n), 1, QLocale::DataSizeTraditionalFormat); }

// ------------------------------------------------------------ one file on its way
// It runs in a thread of its own; the window only looks at these numbers.
struct Job {
    enum End { Running, Fine, Broken, NoRoom, NoWrite, NoRead, Changed };
    std::atomic<qint64> done{0};
    std::atomic<int> end{Running};
    std::atomic<bool> stop{false};
    QString path;            // where it is, or where it goes; written before end
    bool replace = false;    // the person said yes to it
    qint64 size = 0;
    QByteArray token;
};
static constexpr int Piece = 1 << 20, Patience = 45000;

// All of it, or false: the other side is gone, silent for too long, or it was cancelled.
static bool move_all(int fd, char *b, qint64 n, bool out, const Job &j, int patience = Patience, Job::End *closed = nullptr)
{
    QElapsedTimer quiet;
    for (quiet.start(); n > 0;) {
        qint64 k = out ? give(fd, b, n) : take(fd, b, n);
        if (k < 0 && later() && !j.stop && quiet.elapsed() < patience) continue;
        if (!k && closed) *closed = Job::Fine; // the other side said goodbye
        if (j.stop || k <= 0) return false;
        b += k, n -= k, quiet.restart();
    }
    return true;
}
// "photo.png", "photo (2).png"…
static QString other_name(const QString &path, int n)
{
    QFileInfo f(path);
    QString s = f.fileName().endsWith(".tar." + f.suffix()) ? "tar." + f.suffix() : f.suffix(), b = f.fileName();
    if (!s.isEmpty()) b.chop(s.size() + 1), s.prepend('.');
    return f.path() + "/" + b + QString(" (%1)").arg(n) + s;
}
// What came from another PC says so, as after a download: Windows then checks
// a program before it runs for the first time.
static void from_outside(const QString &path)
{
#ifdef Q_OS_WIN
    static const char zone[] = "[ZoneTransfer]\r\nZoneId=3\r\n";
    QString s = QDir::toNativeSeparators(QDir::cleanPath(QFileInfo(path).absoluteFilePath())) + ":Zone.Identifier";
    if (s.startsWith("\\\\")) s = "\\\\?\\UNC" + s.mid(1); // else a long path is refused
    else s.prepend("\\\\?\\");
    DWORD n;
    HANDLE h = CreateFileW(reinterpret_cast<const wchar_t *>(s.utf16()), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) WriteFile(h, zone, sizeof zone - 1, &n, nullptr), CloseHandle(h);
#else
    Q_UNUSED(path);
#endif
}
// The window of the friend, and nobody else, comes in: it knows the password.
static int let_in(Job &j, int door, quint32 from)
{
    int fd = -1;
    QElapsedTimer t;
    for (t.start(); fd < 0 && !j.stop && t.elapsed() < 60000;) {
        sockaddr_in a{};
        if ((fd = answer(door, &a)) < 0) continue;
        char said[16];
        if (a.sin_addr.s_addr != from || !move_all(fd, said, sizeof said, false, j) || memcmp(said, j.token.constData(), sizeof said)) hang_up(fd), fd = -1;
    }
    hang_up(door);
    return fd;
}
static int reach(Job &j, quint32 to, quint16 port)
{
    sockaddr_in a{};
    a.sin_family = AF_INET, a.sin_addr.s_addr = to, a.sin_port = htons(port);
    int fd = -1;
    for (int n = 0; fd < 0 && n < 20 && !j.stop; n++) {
        fd = new_socket();
        if (call(fd, a)) break;
        hang_up(fd), fd = -1, QThread::msleep(300);
    }
    return fd;
}
static Job::End receive_file(Job &j, int door, quint32 from)
{
    int fd = let_in(j, door, from);
    if (fd < 0) return Job::Broken;
    QFile f(j.path + ".part");
    for (int n = 2; f.exists() && n < 1000; n++) f.setFileName(j.path + QString(".%1.part").arg(n));
    bool made = f.open(QIODevice::WriteOnly | QIODevice::NewOnly);
    Job::End r = made ? Job::Fine : Job::NoWrite;
    std::unique_ptr<char[]> b(new char[Piece]);
    while (r == Job::Fine && j.done < j.size) {
        qint64 n;
        QElapsedTimer quiet;
        for (quiet.start(); (n = take(fd, b.get(), qMin<qint64>(Piece, j.size - j.done))) < 0 && later() && !j.stop && quiet.elapsed() < Patience;) {}
        if (n <= 0 || j.stop) r = Job::Broken;
        else if (f.write(b.get(), n) != n) r = Job::NoRoom;
        else j.done += n;
    }
    if (r == Job::Fine && !f.flush()) r = Job::NoRoom;
    f.close();
    if (r == Job::Fine) from_outside(f.fileName());
    if (r == Job::Fine) {
        QString to = j.path;
        if (j.replace) QFile::remove(to);
        for (int n = 2; !QFile::rename(f.fileName(), to); n++) { // never over a file that is there
            if (n > 999 || !QFileInfo::exists(to)) { r = Job::NoWrite; break; }
            to = other_name(j.path, n);
        }
        if (r == Job::Fine) j.path = to;
    }
    if (r != Job::Fine && made) QFile::remove(f.fileName());
    if (r == Job::Fine) { char ok = 'K'; move_all(fd, &ok, 1, true, j); }
    hang_up(fd);
    return r;
}
static Job::End send_file(Job &j, quint32 to, quint16 port)
{
    QFile f(j.path);
    if (!f.open(QIODevice::ReadOnly)) return Job::NoRead;
    if (f.size() != j.size) return Job::Changed;
    int fd = reach(j, to, port);
    if (fd < 0) return Job::Broken;
    Job::End r = move_all(fd, j.token.data(), j.token.size(), true, j) ? Job::Fine : Job::Broken;
    std::unique_ptr<char[]> b(new char[Piece]);
    while (r == Job::Fine && j.done < j.size) {
        qint64 n = f.read(b.get(), qMin<qint64>(Piece, j.size - j.done));
        if (n <= 0) r = n < 0 ? Job::NoRead : Job::Changed;
        else for (qint64 at = 0, k; at < n; at += k, j.done += k) { // in steps, so that a slow line also shows progress
            k = qMin<qint64>(n - at, 65536);
            if (!move_all(fd, b.get() + at, k, true, j)) { r = Job::Broken; break; }
        }
    }
    char ok = 0; // the friend has it all, on the disk
    if (r == Job::Fine && (!move_all(fd, &ok, 1, false, j) || ok != 'K')) r = Job::Broken;
    hang_up(fd);
    return r;
}

#include "screen_ui.h"

struct Item {
    QString key, text, file, screen, state, why;
    QString who;             // in a group: who wrote it, when it was not me
    bool mine = false, note = false; // note: something that happened, not a message
    qint64 at = 0, size = 0;
    std::shared_ptr<Job> job;
    QElapsedTimer clock;
    qint64 last = 0;
    double speed = 0;
    QElapsedTimer began;     // the screen
    qint64 lasted = -1;      // seconds, once it ended
    bool said() const { return file.isEmpty() && screen.isEmpty(); } // a message
    bool open() const { return !said() && (state == "wait" || state == "going"); }
};
using ItemP = std::shared_ptr<Item>;

// ------------------------------------------------------------- what is on the screen
class Bubble : public QWidget {
public:
    ItemP i;
    explicit Bubble(ItemP x) : i(std::move(x)) { setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed); }
    virtual void fit(int most) = 0; // as wide as its text, up to this
    virtual void fill() = 0;
    void paintEvent(QPaintEvent *) override
    {
        QPainter g(this);
        g.setRenderHint(QPainter::Antialiasing), g.setPen(Qt::NoPen), g.setBrush(i->mine ? QColor(0x36, 0x39, 0x41) : look::card), g.drawRoundedRect(rect(), 12, 12);
    }
    QString when() const { return QLocale().toString(QDateTime::fromMSecsSinceEpoch(i->at).time(), QLocale::ShortFormat); }
};
class TextBubble : public Bubble {
public:
    class View : public QTextEdit { // can be selected, wraps long words, lets the wheel through
    public:
        void wheelEvent(QWheelEvent *e) override { e->ignore(); }
        void contextMenuEvent(QContextMenuEvent *e) override
        {
            QMenu m;
            m.setWindowFlag(Qt::FramelessWindowHint), m.setAttribute(Qt::WA_TranslucentBackground);
            connect(m.addAction(T("Copy", "Copiar")), &QAction::triggered, this, [this] { copy_text(textCursor().hasSelection() ? textCursor().selection().toPlainText() : toPlainText()); });
            m.exec(e->globalPos());
        }
        void focusOutEvent(QFocusEvent *e) override
        {
            QTextEdit::focusOutEvent(e);
            if (e->reason() == Qt::PopupFocusReason) return;
            QTextCursor c = textCursor();
            c.clearSelection(), setTextCursor(c);
        }
    } *v = new View;
    QLabel *foot = label("", look::faint, .78), *head = nullptr;
    explicit TextBubble(ItemP x) : Bubble(std::move(x))
    {
        if (!i->who.isEmpty()) head = label("", look::soft, .85, true), head->setParent(this), head->setWordWrap(false), head->setTextFormat(Qt::PlainText);
        v->setParent(this), foot->setParent(this), foot->setWordWrap(false);
        v->setReadOnly(true), v->setFrameShape(QFrame::NoFrame), v->setFocusPolicy(Qt::ClickFocus), v->setObjectName("said");
        v->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff), v->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        v->document()->setDocumentMargin(0), v->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        if (only_emoji(i->text)) v->setFont(sized(font(), 2.2));
        v->setPlainText(i->text), fill();
    }
    static bool only_emoji(const QString &t)
    {
        const QList<uint> u = t.toUcs4();
        if (u.isEmpty() || u.size() > 12) return false;
        for (uint c : u) if (!(c >= 0x1f000 || (c >= 0x2190 && c < 0x2c00) || c == 0x200d || c == 0xfe0f)) return false;
        return true;
    }
    void fill() override
    {
        bool lost = i->state == "lost";
        foot->setText(when() + (lost ? "  ·  " + T("not delivered", "não entregue") : i->state == "part" ? "  ·  " + T("did not reach everybody", "não chegou a todos") : QString())), tint(foot, lost ? look::trouble : look::faint), foot->adjustSize();
        if (width() < foot->width() + 24) resize(foot->width() + 24, height()), setFixedSize(size());
    }
    void fit(int most) override
    {
        QTextDocument *d = v->document();
        d->setTextWidth(most - 26);
        int w = qMin(most - 26, int(std::ceil(d->idealWidth())) + 1);
        d->setTextWidth(w);
        int h = int(std::ceil(d->size().height())), top = 8, all = qMax(w, foot->width()) + 24;
        if (head) {
            head->setText(head->fontMetrics().elidedText(i->who, Qt::ElideRight, most - 26)), head->adjustSize(), head->move(12, 7);
            all = qMax(all, head->width() + 24), top += head->height() + 1;
        }
        v->setGeometry(12, top, w + 2, h), foot->move(all - 12 - foot->width(), top + h + 1);
        setFixedSize(all, top + h + foot->height() + 7);
    }
};
// "Bob joined the call", in the middle and without a bubble.
class NoteBubble : public Bubble {
    QLabel *t = label("", look::faint, .85);
public:
    explicit NoteBubble(ItemP x) : Bubble(std::move(x)) { t->setParent(this), t->setTextFormat(Qt::PlainText), t->setWordWrap(false), fill(); }
    void paintEvent(QPaintEvent *) override {}
    void fill() override {}
    void fit(int most) override
    {
        QString end = "  ·  " + when();
        t->setText(t->fontMetrics().elidedText(i->text, Qt::ElideRight, most - t->fontMetrics().horizontalAdvance(end)) + end), t->adjustSize(), t->move(0, 4);
        setFixedSize(t->width(), t->height() + 8);
    }
};
class FileBubble : public Bubble {
public:
    QLabel *name = label("", look::text, 1, true), *sub = label("", look::soft, .9);
    QProgressBar *bar = new QProgressBar;
    QPushButton *yes = button("", true, true), *no = button("", false, true);
    std::function<void(bool)> press;
    FileBubble(ItemP x, std::function<void(bool)> f) : Bubble(std::move(x)), press(std::move(f))
    {
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(56, 10, 14, 10), v->setSpacing(3);
        name->setWordWrap(false), name->setToolTip(i->file), sub->setMinimumHeight(sub->fontMetrics().height());
        name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        bar->setRange(0, 1000), bar->setTextVisible(false), bar->setFixedHeight(6);
        auto *h = new QHBoxLayout;
        h->setContentsMargins(0, 4, 0, 0), h->setSpacing(6), h->addWidget(yes), h->addWidget(no), h->addStretch();
        v->addWidget(name), v->addWidget(sub), v->addWidget(bar), v->addLayout(h);
        connect(yes, &QPushButton::clicked, this, [this] { press(true); });
        connect(no, &QPushButton::clicked, this, [this] { press(false); });
        fill();
    }
    void paintEvent(QPaintEvent *e) override
    {
        Bubble::paintEvent(e);
        QPainter g(this);
        g.setRenderHint(QPainter::Antialiasing), g.translate(30, 30);
        g.setPen(Qt::NoPen), g.setBrush(i->mine ? QColor(0x4a, 0x4e, 0x58) : look::raised), g.drawEllipse(QPointF(0, 0), 17, 17);
        g.setBrush(Qt::NoBrush), g.setPen(QPen(look::text, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (!i->screen.isEmpty()) return Glyph::monitor(g);
        g.drawPolygon(QPolygonF{{-5.5, -7.5}, {1.5, -7.5}, {5.5, -3.5}, {5.5, 7.5}, {-5.5, 7.5}}), g.drawPolyline(QPolygonF{{1.5, -7.5}, {1.5, -3.5}, {5.5, -3.5}});
    }
    void fill() override
    {
        if (!i->screen.isEmpty()) return fill_screen();
        const QString &st = i->state;
        QString z = bytes_of(double(i->size)), t;
        bool going = st == "going", there = going && i->job;
        if (st == "wait") t = z + "  ·  " + (i->mine ? T("waiting for the yes", "esperando aceitar") : T("wants to send you", "quer mandar para você"));
        else if (going) {
            qint64 d = i->job ? i->job->done.load() : 0;
            t = T("%1 of %2", "%1 de %2").arg(bytes_of(double(d)), z);
            if (i->speed > 0) t += "  ·  " + bytes_of(i->speed) + "/s";
            if (i->speed > 0 && d < i->size) {
                qint64 left = qint64(double(i->size - d) / i->speed) + 1;
                t += "  ·  " + (left < 60 ? QString::number(left) + " s" : left < 3600 ? QString::number((left + 30) / 60) + " min" : QString("%1 h %2 min").arg(left / 3600).arg(left % 3600 / 60));
            }
            bar->setValue(i->size ? int(double(d) / double(i->size) * 1000) : 0);
        } else if (st == "done") t = z + "  ·  " + (i->mine ? T("sent", "enviado") : T("received", "recebido"));
        else t = z + "  ·  " + (st == "refused" ? (i->mine ? T("refused", "recusado") : T("you refused", "você recusou")) : st == "cancelled" ? T("cancelled", "cancelado") : T("did not finish", "não terminou"));
        if (!i->why.isEmpty()) t += "\n" + i->why;
        bool got = st == "done" && !i->mine && i->job;
        sub->setText(t), tint(sub, st == "failed" ? look::trouble : look::soft), bar->setVisible(there);
        yes->setText(got ? T("Open folder", "Abrir pasta") : T("Accept", "Aceitar")), yes->setVisible(got || (st == "wait" && !i->mine)), yes->setToolTip(got ? i->job->path : QString());
        no->setText(st == "wait" && !i->mine ? T("Refuse", "Recusar") : T("Cancel", "Cancelar")), no->setVisible(st == "wait" || going);
        if (parentWidget()) fit(most_);
    }
    void fill_screen()
    {
        const QString &st = i->state;
        bool wait = st == "wait", going = st == "going";
        QString t = wait ? (i->mine ? T("waiting for the yes", "esperando aceitar") : T("wants to show you", "quer mostrar para você")) + (i->screen.contains("sound") ? T(", with sound", ", com som") : QString())
                  : going ? (i->mine ? T("live", "ao vivo") : T("watching", "assistindo"))
                  : st == "refused" ? (i->mine ? T("refused", "recusado") : T("you refused", "você recusou"))
                  : st == "failed" ? T("the connection was lost", "a conexão caiu") : T("ended", "terminou");
        if (!wait && !going && i->lasted >= 0) t += "  ·  " + minutes(i->lasted);
        sub->setText(t), tint(sub, st == "failed" ? look::trouble : look::soft), bar->hide();
        yes->setText(T("Watch", "Assistir")), yes->setVisible(wait && !i->mine);
        no->setText(going ? T("Stop", "Parar") : i->mine ? T("Cancel", "Cancelar") : T("Refuse", "Recusar")), no->setVisible(wait || going);
        if (parentWidget()) fit(most_);
    }
    QString named() const { return i->screen.isEmpty() ? i->file : i->screen.startsWith("window") ? T("Window", "Janela") : T("Screen", "Tela"); }
    int most_ = 300;
    void fit(int most) override
    {
        most_ = most;
        int w = qMin(most, 310);
        name->setText(name->fontMetrics().elidedText(named(), Qt::ElideMiddle, w - 72));
        layout()->invalidate(), layout()->activate();
        setFixedSize(w, layout()->hasHeightForWidth() ? layout()->totalHeightForWidth(w) : layout()->sizeHint().height());
    }
};

// The usual ones, in the font of the system.
class Faces : public QFrame {
public:
    std::function<void(QString)> pick;
    explicit Faces(QWidget *p) : QFrame(p, Qt::Popup | Qt::FramelessWindowHint)
    {
        static const char *const all = "😀 😃 😄 😁 😆 😅 😂 🤣 😊 😇 🙂 🙃 😉 😍 🥰 😘 😋 😛 😜 🤪 🤨 🧐 🤓 😎 🥳 😏 😒 😔 😕 🙁 😣 😖 😫 😩 🥺 😢 😭 😤 😠 😡 🤬 🤯 😳 🥵 🥶 😱 😨 😰 "
            "🤗 🤔 🤭 🤫 😶 😐 😑 😬 🙄 😮 🥱 😴 🤤 😵 🤐 🤢 🤮 🤧 😷 🤒 🤠 😈 👿 🤡 👻 💀 👽 🤖 💩 😺 😹 😻 👍 👎 👌 ✌️ 🤞 🤟 🤘 👊 ✊ 👏 🙌 🙏 💪 👀 👋 🫡 "
            "❤️ 🧡 💛 💚 💙 💜 🖤 🤍 💔 💯 💥 💫 💤 🔥 ⭐ ✨ 🎉 🎊 🎁 🏆 🎮 🕹️ 🎲 🎯 🎵 🎧 📷 💻 📁 📎 🔒 🔑 ⚡ ☀️ 🌙 🌈 ☔ ❄️ 🐶 🐱 🐸 🐢 🐍 🦊 🐻 🐼 🍕 🍔 🍟 🌭 🍿 🍩 🍺 ☕ ✅ ❌ ❓ ❗ ⏰ 🚀";
        setObjectName("faces"), setAttribute(Qt::WA_TranslucentBackground);
        auto *v = new QVBoxLayout(this);
        auto *a = new QScrollArea;
        auto *w = new QWidget;
        auto *g = new QGridLayout(w);
        v->setContentsMargins(8, 8, 4, 8), v->addWidget(a), a->setWidget(w), a->setWidgetResizable(true), a->viewport()->setAutoFillBackground(false), w->setAutoFillBackground(false), a->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        g->setContentsMargins(0, 0, 4, 0), g->setSpacing(1);
        int n = 0;
        QFont f = sized(font(), 1.5);
        for (const QString &e : QString::fromUtf8(all).split(' ')) {
            auto *b = new QToolButton;
            b->setText(e), b->setFont(f), b->setFixedSize(36, 36), b->setAutoRaise(true), b->setFocusPolicy(Qt::NoFocus);
            g->addWidget(b, n / 8, n % 8), n++;
            connect(b, &QToolButton::clicked, this, [this, e] { pick(e); });
        }
        setFixedSize(8 * 37 + 28, 240);
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter g(this);
        g.setRenderHint(QPainter::Antialiasing), g.setPen(QColor(0x3a, 0x3d, 0x45)), g.setBrush(look::over), g.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 10, 10);
    }
};
// Where the person writes: grows up to six lines, Enter sends.
class Pen : public QPlainTextEdit {
public:
    std::function<void()> enter;
    std::function<void(QStringList)> files;
    Pen()
    {
        setObjectName("pen"), setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded), setAcceptDrops(false), setTabChangesFocus(true);
        connect(this, &QPlainTextEdit::textChanged, this, &Pen::grow);
        grow();
    }
    void grow()
    {
        int n = qBound(1, int(document()->documentLayout()->documentSize().height()), 6);
        setFixedHeight(n * fontMetrics().lineSpacing() + 24);
    }
    void resizeEvent(QResizeEvent *e) override { QPlainTextEdit::resizeEvent(e), grow(); }
    void keyPressEvent(QKeyEvent *e) override
    {
        if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && !(e->modifiers() & Qt::ShiftModifier)) return enter();
        QPlainTextEdit::keyPressEvent(e);
    }
    static QStringList local(const QMimeData *m)
    {
        QStringList l;
        for (const QUrl &u : m->urls()) if (u.isLocalFile()) l << u.toLocalFile();
        return l;
    }
    void insertFromMimeData(const QMimeData *m) override // files copied in the file manager
    {
        if (QStringList l = local(m); !l.isEmpty()) return files(l);
        QPlainTextEdit::insertFromMimeData(m);
    }
};

class ChatWindow;
// All the chats, and the files on their way: they go on when a window closes.
class Chats : public QObject {
public:
    Service *s;
    VoiceCall *voice;
    QHash<QString, QList<ItemP>> all;
    QHash<QString, ChatWindow *> windows;
    QHash<QString, QList<ItemP>> groups;   // the same, of whole networks: see group_ui.h
    QHash<QString, QWidget *> rooms;
    QHash<QString, QString> paths; // the files I offered
    QTimer beat;
    QString reading;
    bool closed = false;           // no window is left, only files on their way
    bool moving = false;           // a window goes away for a moment, to come back larger
    std::function<void()> bye = [] { QCoreApplication::quit(); };
    explicit Chats(Service *sv);
    ~Chats() override;
    static QSettings &file() { static QSettings f("elo", "elo"); return f; }
    static bool ask() { return file().value("files/ask", true).toBool(); }
    static QString folder()
    {
        QString d = file().value("files/folder").toString();
        if (d.isEmpty()) d = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        return d.isEmpty() ? QDir::homePath() : d;
    }
    void no_window() { closed = true, leave(); }
    bool busy() const
    {
        if (voice->busy() || mine) return true;
        for (const auto &l : all) for (const ItemP &i : l) if (i->open() && (i->mine || i->job)) return true;
        return false;
    }
    void said(const QJsonObject &o);
    void show(const QString &peer);
    void look_again(); // which chat is in front of the person
    void offer(const QString &peer, const QStringList &files, std::function<void(QString)> bad);
    void accept(const QString &peer, const ItemP &i, QWidget *over, std::function<void(QString)> bad);
    void start(const QString &peer, const ItemP &i, const QString &path, bool replace, std::function<void(QString)> bad);
    void drop(const QString &peer, const ItemP &i) { s->send("drop " + peer + " " + i->key); }
    // my screen, shown to one friend at a time
    struct Share {
        QString peer, key;
        bool window = false;
        int height = 1080, fps = 30;
        std::shared_ptr<Capture> from; // ends in the thread of the interface, whoever lets go of it last
        std::shared_ptr<ScreenJob> job = std::make_shared<ScreenJob>();
        std::shared_ptr<Crowd> crowd;  // a group: peer is the network, and these are who watches
        QElapsedTimer began;
        ~Share() { job->stop = true; }
    };
    std::unique_ptr<Share> mine;
    struct Watching { QString net, key; std::shared_ptr<ScreenJob> job; QPointer<QWidget> view; bool opened = false; };
    enum { ScreensMost = 8 };
    std::vector<std::shared_ptr<Watching>> seeing; // the screens that others show to a group, and I watch
    Watching *sees(const QString &key) const { for (const auto &w : seeing) if (w->key == key) return w.get(); return nullptr; }
    bool is_group(const QString &id) const { return rooms.contains(id) || !net_of(s, id).isEmpty(); }
    QString named(const QString &id) const { QJsonObject n = net_of(s, id); return n.isEmpty() ? called(friend_of(s, id)) : n["name"].toString(); }
    void group_said(const QJsonObject &o);
    void group_joined(const QString &net, const QString &peer);
    void show_group(const QString &net);
    void group_state();
    void group_complain(const QString &net, const QString &e);
    void group_watcher(const QString &peer, quint16 port, const QByteArray &token);
    void watch_group(const QString &net, const QString &peer, const QString &key, std::function<void(QString)> bad);
    void ask_share(const QString &peer, QWidget *over);
    void share(const QString &peer, const Capture::Want &w, int height);
    void unshare();
    void watch(const QString &peer, const ItemP &i, std::function<void(QString)> bad);
    qint64 sharing() const; // seconds that it is live; -1: nobody watches yet
private:
    void complain(const QString &peer, const QString &e);
    bool open_door(const QString &peer, const ItemP &i, std::shared_ptr<Job> job, std::function<Job::End(Job &, int door, quint32 from)> f, std::function<void(QString)> bad);
    void run(const QString &peer, const ItemP &i, std::function<Job::End(Job &)> f)
    {
        i->clock.start(), i->last = 0, i->speed = 0;
        std::thread([j = i->job, f] { j->end = f(*j); }).detach();
        beat.start(), changed(peer, i);
    }
    void changed(const QString &peer, const ItemP &i);
    void tick();
    void leave()
    {
        if (!closed || moving || busy()) return;
        for (QWidget *w : QApplication::topLevelWidgets()) if (w->isVisible()) return void(closed = false);
        bye();
    }
};

#include "room_ui.h"

class ChatWindow : public Room {
public:
    Avatar *avatar = new Avatar(36);
    Glyph *phone = new Glyph(Glyph::Phone, T("Voice call", "Chamada de voz")), *screen_ = new Glyph(Glyph::Screen, {});
    CallBar *bar;
    QFrame *live = new QFrame; // my screen, while it goes to this friend
    QLabel *live_text = label("", look::text, .96, true);
    QTimer live_clock;
    QLabel *title = label("", look::text, 1.12, true), *sub = label("", look::soft, .92), *none = label("", look::faint, .95);
    Glyph *face = new Glyph(Glyph::Face, "Emoji"), *clip = new Glyph(Glyph::Clip, T("Send a file", "Mandar um arquivo")), *go = new Glyph(Glyph::Send, T("Send", "Enviar"));
    Faces *faces = nullptr;
    ChatWindow(Service *sv, Chats *cs, const QString &who) : Room(sv, cs, who)
    {
        setAcceptDrops(true), setMinimumSize(300, 320), resize(400, fits(this, 540));
        auto *h = new QVBoxLayout;
        head->setContentsMargins(18, 0, 18, 0), head->setSpacing(6), head->addWidget(avatar), head->addSpacing(4), head->addLayout(h, 1);
        h->setSpacing(1), h->addWidget(title), h->addWidget(sub), head->addWidget(phone), head->addWidget(screen_), head->addWidget(words), head->addWidget(shut);
        phone->setFocusPolicy(Qt::TabFocus), screen_->setFocusPolicy(Qt::TabFocus);
        connect(screen_, &QAbstractButton::clicked, this, [this] { c->ask_share(id, this); });
        bar = new CallBar(c->voice, id);
        for (auto *b : bar->findChildren<QPushButton *>()) b->setFocusPolicy(Qt::TabFocus); // they go away: the cursor stays in the text
        under->addWidget(bar);
        auto *lr = new QHBoxLayout, *lh = new QHBoxLayout(live);
        auto *halt = button(T("Stop", "Parar"), false, true);
        live->setObjectName("call"), live->setStyleSheet("QFrame#call { background: #212327; border-radius: 10px; }"), live->hide();
        halt->setStyleSheet("QPushButton { color: #ffb7b8; background: #4e2c32; padding: 5px 9px; } QPushButton:hover { background: #67343c; }"), halt->setObjectName("halt");
        lh->setContentsMargins(9, 6, 9, 6), lh->addWidget(live_text, 1), lh->addWidget(halt);
        lr->setContentsMargins(12, 0, 12, 0), lr->addWidget(live), column->addLayout(lr);
        connect(halt, &QPushButton::clicked, this, [this] { c->unshare(), pen->setFocus(); }), halt->setFocusPolicy(Qt::TabFocus);
        connect(&live_clock, &QTimer::timeout, this, &ChatWindow::fill_live), live_clock.setInterval(1000);
        connect(phone, &QAbstractButton::clicked, this, [this] { c->voice->dial(id); });
        connect(c->voice, &VoiceCall::changed, this, &ChatWindow::fill);
        connect(c->voice, &VoiceCall::notice, this, [this](const QString &p, const QString &text) {
            if (id == p) toast->say(text);
        });
        connect(s, &Service::photoReady, avatar, [this] { avatar->showPeer(s, friend_of(s, id)); });
        title->setWordWrap(false), sub->setWordWrap(false);
        for (QLabel *l : {title, sub}) l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        none->setAlignment(Qt::AlignCenter), lines->addWidget(none), lines->addStretch(), column->addWidget(area, 1);
        auto *b = new QHBoxLayout;
        b->setContentsMargins(10, 0, 10, 0), b->setSpacing(4);
        b->addWidget(face, 0, Qt::AlignBottom), b->addWidget(clip, 0, Qt::AlignBottom), b->addWidget(pen, 1), b->addWidget(go, 0, Qt::AlignBottom), column->addLayout(b);
        for (Glyph *g : {face, clip, go}) g->setFixedSize(34, 38), g->setFocusPolicy(Qt::TabFocus); // a click leaves the cursor in the text
        toast = new Toast(this);
        pen->enter = [this] { send(); };
        pen->files = [this](const QStringList &l) { offer(l); };
        connect(go, &QAbstractButton::clicked, this, [this] { send(); });
        connect(pen, &QPlainTextEdit::textChanged, this, [this] { go->setEnabled(pen->isEnabled() && !pen->toPlainText().trimmed().isEmpty()); });
        connect(face, &QAbstractButton::clicked, this, [this] {
            if (!faces) faces = new Faces(this), faces->pick = [this](const QString &e) { pen->insertPlainText(e); };
            faces->move(side->mapToGlobal(QPoint(10, pen->y() - faces->height() - 6))), faces->show();
        });
        connect(clip, &QAbstractButton::clicked, this, &ChatWindow::browse);
        connect(s, &Service::changed, this, &ChatWindow::fill);
        for (const ItemP &i : c->all.value(id)) put(i);
        fill(), pen->setFocus();
    }
    ~ChatWindow() override { c->windows.remove(id), QTimer::singleShot(0, c, [k = c] { k->look_again(); }); }
    // the screen of the friend; beside it mine, or the place for it
    void sync() override
    {
        bool on = stage->first<ScreenView>(), here = c->mine && c->mine->peer == id && !c->mine->key.isEmpty();
        auto *m = stage->first<MyScreen>();
        auto *i = stage->first<Invited>();
        if (m && (!on || !here || m->j != c->mine->job)) stage->drop(m), m = nullptr;
        if (i && (!on || c->mine || !screen_->isEnabled())) stage->drop(i), i = nullptr;
        if (on && here && !m) {
            m = new MyScreen(s, c->mine->job, [this] { c->unshare(), pen->setFocus(); });
            m->how = [this] { return c->sharing() < 0 ? T("waiting", "esperando") : T("%1 watches", "%1 assistindo").arg(called(friend_of(s, id))); };
            stage->put(m);
        }
        if (on && !c->mine && !i && screen_->isEnabled()) i = new Invited(s), i->pressed = [this] { c->ask_share(id, this); }, stage->put(i);
        open(on), live->setVisible(c->mine && c->mine->peer == id && !on);
    }
    void close_screens() override { while (auto *v = stage->first<ScreenView>()) stage->tiles.removeAll(v), v->hide(), v->close(); sync(); }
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
        down = true, c->offer(id, l, [w = QPointer<ChatWindow>(this)](const QString &e) { if (w) w->toast->say(e, true); });
    }
    void put(const ItemP &i)
    {
        if (Bubble *b = shown.value(i->key)) return b->fill();
        if (!i->mine) said();
        Bubble *b;
        if (i->said()) b = new TextBubble(i);
        else b = new FileBubble(i, [this, i](bool yes) {
            pen->setFocus(); // the button that was pressed goes away
            if (!yes) return c->drop(id, i);
            if (!i->screen.isEmpty()) return c->watch(id, i, [w = QPointer<ChatWindow>(this)](const QString &e) { if (w) w->toast->say(e, true); });
            if (i->state == "done") return void(QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(i->job->path).path()))); // never the file itself
            c->accept(id, i, this, [w = QPointer<ChatWindow>(this)](const QString &e) { if (w) w->toast->say(e, true); });
        });
        if (i->mine) down = true;
        shown[i->key] = b, none->hide();
        lines->addWidget(b, 0, i->mine ? Qt::AlignRight : Qt::AlignLeft), b->fit(most());
        while (shown.size() > 500) { // the oldest ones leave the screen, as they left the memory of the service
            auto *o = dynamic_cast<Bubble *>(lines->itemAt(3)->widget());
            if (!o || o->i->open()) break;
            shown.remove(o->i->key), lines->removeWidget(o), o->deleteLater();
        }
    }
    void send()
    {
        QString t = pen->toPlainText().replace('\t', "    ").remove('\r').trimmed();
        if (t.isEmpty() || !pen->isEnabled()) return;
        down = true, pen->clear();
        const QStringList parts = pieces(t);
        for (const QString &p : parts) s->send("say " + id + " " + QString(p).replace('\\', "\\\\").replace('\n', "\\n"), [w = QPointer<ChatWindow>(this), p](const QString &e) {
            if (!w || e.isEmpty()) return;
            w->toast->say(problem(e), true);
            if (w->pen->toPlainText().isEmpty()) w->pen->setPlainText(p);
        });
    }
    // One message has up to 1000 bytes: a longer text goes as several, cut where it hurts least.
    static QStringList pieces(QString t)
    {
        QStringList l;
        while (!t.isEmpty() && l.size() < 40) {
            qsizetype n = t.size();
            if (t.toUtf8().size() > 1000) {
                qsizetype low = 0;
                QTextBoundaryFinder f(QTextBoundaryFinder::Grapheme, t);
                for (qsizetype k = 0, size = 0; (k = f.toNextBoundary()) >= 0; low = k) if ((size += QStringView(t).mid(low, k - low).toUtf8().size()) > 1000) break;
                n = low > 0 ? low : 200;
                qsizetype at = t.lastIndexOf('\n', n - 1);
                if (at < n / 2) at = t.lastIndexOf(' ', n - 1);
                if (at >= n / 2) n = at + 1;
            }
            if (QString p = t.left(n).trimmed(); !p.isEmpty()) l << p;
            t.remove(0, n);
        }
        return l;
    }
    void fill() override
    {
        QJsonObject p = friend_of(s, id);
        avatar->showPeer(s, p);
        bool up = p["up"].toBool(), can = up && p["chat"].toBool();
        phone->setVisible(!c->voice->busy());
        phone->setEnabled(up && p["voice"].toBool());
        bool screens = p["screen"].toBool(), here = c->mine && c->mine->peer == id;
        screen_->setEnabled(up && screens && !c->mine), screen_->setAccessibleName(T("Share screen", "Compartilhar tela"));
        screen_->setToolTip(up && !screens ? problem("no_screen") : c->mine ? T("Already sharing the screen", "A tela já está sendo compartilhada") : screen_->accessibleName());
        fill_live();
        if (here != live_clock.isActive()) here ? live_clock.start() : live_clock.stop();
        phone->setToolTip(up && !p["voice"].toBool() ? problem("no_voice") : T("Voice call", "Chamada de voz"));
        QString nm = p.isEmpty() ? title->property("full").toString() : called(p);
        int ms = p["ms"].toInt(-1);
        title->setProperty("full", nm), title->setText(title->fontMetrics().elidedText(nm, Qt::ElideRight, qMax(80, width() - 158 - (stage->isHidden() ? 0 : 72)))), setWindowTitle(nm);
        sub->setText(!up ? why(s->now["on"].toBool() ? p["hint"].toString() : "off") : T("Online", "Online") + "  ·  " + way(p) + (ms < 0 ? QString() : "  ·  " + (ms ? QString::number(ms) + " ms" : QString("< 1 ms"))));
        none->setText(T("Only the two of you can read this.\nIt is gone when Elo closes.", "Só vocês dois leem isto.\nSome quando o Elo fecha."));
        pen->setPlaceholderText(can ? T("Message", "Mensagem") : up ? T("Your friend needs Elo 0.6.0", "Seu amigo precisa do Elo 0.6.0") : T("Your friend is offline", "Seu amigo está offline"));
        if (pen->isEnabled() != can) {
            pen->setEnabled(can);
            if (can && isActiveWindow()) pen->setFocus();
        }
        face->setEnabled(can), clip->setEnabled(can), go->setEnabled(can && !pen->toPlainText().trimmed().isEmpty());
        sync();
    }
    void fill_live()
    {
        if (!c->mine || c->mine->peer != id) return;
        qint64 t = c->sharing();
        const auto &j = *c->mine->job;
        QString what = c->mine->window ? T("Your window", "Sua janela") : T("Your screen", "Sua tela");
        live_text->setText(t < 0 ? what + "  ·  " + T("waiting", "esperando") : what + "  ·  " + minutes(t));
        live->setToolTip(t < 0 || !j.w ? QString() : QString("%1 × %2  ·  %3 fps  ·  %4 Mbit/s").arg(j.w.load()).arg(j.h.load()).arg(j.rate.load()).arg(j.kbit / 1000., 0, 'f', 1));
    }
    void dragEnterEvent(QDragEnterEvent *e) override { if (pen->isEnabled() && !Pen::local(e->mimeData()).isEmpty()) e->acceptProposedAction(); }
    void dropEvent(QDropEvent *e) override { e->acceptProposedAction(), offer(Pen::local(e->mimeData())); }
};

inline Chats::Chats(Service *sv) : QObject(sv), s(sv), voice(new VoiceCall(sv))
{
    connect(voice, &VoiceCall::changed, this, [this] { if (!voice->busy()) QTimer::singleShot(0, this, &Chats::leave); });
    connect(voice, &VoiceCall::ring, this, [this](const QString &id) {
        if (QApplication::activeWindow()) show(id);
    });
    beat.setInterval(200);
    connect(&beat, &QTimer::timeout, this, &Chats::tick);
    connect(s, &Service::chat, this, &Chats::said);
    connect(s, &Service::wanted, this, &Chats::show);
    connect(s, &Service::group, this, &Chats::group_said);
    connect(s, &Service::group_joined, this, &Chats::group_joined);
    connect(s, &Service::group_watch, this, &Chats::group_watcher);
    connect(s, &Service::group_end, this, [this](const QString &what, const QString &why) { if (mine && mine->crowd && (what == "share" || why == "lost")) unshare(); });
    connect(s, &Service::changed, this, &Chats::group_state);
    connect(qApp, &QGuiApplication::lastWindowClosed, this, &Chats::no_window);
    connect(s, &Service::changed, this, [this] {
        if (s->alive) return;
        for (auto &l : all) for (const ItemP &i : l) if (i->job) i->job->stop = true;
        for (auto &l : all) for (const ItemP &i : l) if (i->open()) i->state = "failed";
        for (auto *w : windows) for (Bubble *b : w->shown) b->fill();
        mine.reset(), all.clear(), groups.clear(), reading.clear(); // a service that starts again remembers nothing
    });
}
inline Chats::~Chats()
{
    QElapsedTimer t; // a file that did not finish does not stay half written
    for (auto &l : all) for (const ItemP &i : l) if (i->job) i->job->stop = true;
    for (t.start(); t.elapsed() < 2500; QThread::msleep(20)) {
        bool left = false;
        for (auto &l : all) for (const ItemP &i : l) if (i->job && i->job->end == Job::Running) left = true;
        if (!left) return;
    }
}
inline void Chats::changed(const QString &peer, const ItemP &i)
{
    if (!i->screen.isEmpty()) {
        if (i->state == "going" && !i->began.isValid()) i->began.start();
        if (!i->open() && i->began.isValid() && i->lasted < 0) i->lasted = i->began.elapsed() / 1000;
        if (!i->open() && mine && mine->key == i->key) mine->job->stop = true, mine.reset();
        if (!i->open() && i->job) if (auto *v = dynamic_cast<ScreenView *>(std::static_pointer_cast<ScreenJob>(i->job)->view.data())) v->over(); // not the tile of my own
        emit s->changed(); // the buttons of every window
    }
    if (ChatWindow *w = windows.value(peer)) w->put(i);
}
inline void Chats::said(const QJsonObject &o)
{
    QString peer = o["peer"].toString(), key = o["key"].toString(), was;
    QList<ItemP> &l = all[peer];
    ItemP i;
    for (const ItemP &x : l) if (x->key == key) i = x;
    if (!i) {
        l << (i = std::make_shared<Item>());
        i->key = key, i->mine = o["mine"].toBool(), i->text = o["text"].toString(), i->file = o["file"].toString(), i->screen = o["screen"].toString(), i->at = qint64(o["at"].toDouble()), i->size = qint64(qBound(0., o["size"].toDouble(), 9e15));
        if (l.size() > 500 && !l[0]->open()) l.removeFirst();
    }
    was = i->state, i->state = o["state"].toString();
    if (i->mine && i->state == "going" && was != "going" && o.contains("token")) { // accepted: call the window of the friend
        quint32 to = inet_addr(friend_of(s, peer)["ip"].toString().toLatin1().constData());
        quint16 port = quint16(o["port"].toInt());
        QByteArray token = QByteArray::fromHex(o["token"].toString().toLatin1());
        if (mine && mine->key == key) {
            i->job = mine->job, i->job->token = token;
            run(peer, i, [to, port, j = mine->job, from = mine->from](Job &) { return send_screen(j, *from, to, port); });
            return leave();
        }
        i->job = std::make_shared<Job>();
        i->job->path = paths.value(key), i->job->size = i->size, i->job->token = token;
        if (paths.contains(key)) run(peer, i, [to, port](Job &j) { return send_file(j, to, port); });
    }
    if (i->job && !i->open() && i->state != "done") i->job->stop = true;
    changed(peer, i), leave();
}
inline void Chats::tick()
{
    bool left = false;
    for (auto it = all.begin(); it != all.end(); ++it) for (const ItemP &i : it.value()) {
        if (!i->job || i->state != "going") continue;
        int end = i->job->end;
        if (!end) {
            left = true;
            if (qint64 t = i->clock.elapsed(); t >= 900) {
                double now = double(i->job->done - i->last) * 1000 / double(t);
                i->speed = i->speed > 0 ? i->speed * .6 + now * .4 : now, i->last = i->job->done, i->clock.restart();
            }
        } else {
            i->why = end == Job::NoRoom ? T("The disk is full", "O disco encheu") : end == Job::NoWrite ? T("Could not write in that folder", "Não deu para gravar nessa pasta")
                   : end == Job::NoRead ? T("The file could not be read", "Não deu para ler o arquivo") : end == Job::Changed ? T("The file changed after you offered it", "O arquivo mudou depois de oferecido") : QString();
            i->state = end == Job::Fine ? "done" : "failed"; // the service says it to the others
            s->send("filed " + it.key() + " " + i->key + (end == Job::Fine ? " 1" : " 0"));
        }
        changed(it.key(), i);
    }
    if (!left) beat.stop();
    leave();
}
inline void Chats::show(const QString &peer)
{
    if (is_group(peer)) return show_group(peer);
    ChatWindow *&w = windows[peer];
    if (!w) w = new ChatWindow(s, this, peer), w->show();
    else if (!w->isActiveWindow()) w->hide(), w->show(); // a new surface comes to the front
    w->raise(), w->activateWindow();
}
inline void Chats::look_again()
{
    QString now;
    for (auto i = windows.begin(); i != windows.end(); ++i) if (i.value()->isActiveWindow()) now = i.key();
    for (auto i = rooms.begin(); i != rooms.end(); ++i) if (i.value()->isActiveWindow()) now = i.key();
    if (now != reading && s->alive) reading = now, s->send("reading " + now);
}
inline void Chats::offer(const QString &peer, const QStringList &files, std::function<void(QString)> bad)
{
    for (const QString &p : files) {
        QFileInfo f(p);
        if (f.isDir()) {
            bad(T("A folder does not go as it is. Compress it first.", "Pasta não vai direto. Compacte ela antes."));
            continue;
        }
        if (!f.isFile() || !f.isReadable()) {
            bad(T("Could not read ", "Não deu para ler ") + f.fileName());
            continue;
        }
        QByteArray k(8, 0);
        QRandomGenerator::system()->generate(reinterpret_cast<quint32 *>(k.data()), reinterpret_cast<quint32 *>(k.data() + 8));
        QString key = QString::fromLatin1(k.toHex()), name = f.fileName();
        while (name.toUtf8().size() > 190) { // the end says what kind of file it is
            QString end = f.suffix().size() < 12 && !f.suffix().isEmpty() ? "." + f.suffix() : QString();
            name = name.left(name.size() - end.size() - 1) + end;
        }
        paths[key] = f.absoluteFilePath();
        s->send(QString("offer %1 %2 %3 ").arg(peer, key).arg(f.size()) + name, [bad](const QString &e) { if (!e.isEmpty()) bad(problem(e)); });
    }
}
inline void Chats::accept(const QString &peer, const ItemP &i, QWidget *over, std::function<void(QString)> bad)
{
    QString name = QFileInfo(i->file).fileName(), dir = ask() ? file().value("files/last", folder()).toString() : folder();
    if (!QDir(dir).exists() && (dir != folder() || !QDir().mkpath(dir))) dir = folder(), QDir().mkpath(dir);
    if (!ask()) return start(peer, i, dir + "/" + name, false, bad);
    auto *d = new QFileDialog(over, T("Save the file", "Salvar o arquivo"), dir);
    d->setAttribute(Qt::WA_DeleteOnClose), d->setAcceptMode(QFileDialog::AcceptSave), d->setFileMode(QFileDialog::AnyFile), d->selectFile(name);
    connect(d, &QFileDialog::fileSelected, this, [this, peer, i, bad](const QString &p) {
        file().setValue("files/last", QFileInfo(p).path());
        start(peer, i, p, QFileInfo::exists(p), bad); // else another one with this name may come in before it
    });
    d->open();
}
inline void Chats::start(const QString &peer, const ItemP &i, const QString &path, bool replace, std::function<void(QString)> bad)
{
    if (i->state != "wait" || i->job) return;
    QStorageInfo disk(QFileInfo(path).path());
    if (disk.isValid() && disk.bytesAvailable() < i->size) return bad(T("It does not fit there. Missing ", "Não cabe aí. Faltam ") + bytes_of(double(i->size - disk.bytesAvailable())));
    auto job = std::make_shared<Job>();
    job->path = path, job->replace = replace, job->size = i->size;
    open_door(peer, i, job, [](Job &j, int door, quint32 from) { return receive_file(j, door, from); }, bad);
}
// The friend gets a port and a password, and its window calls this one.
inline bool Chats::open_door(const QString &peer, const ItemP &i, std::shared_ptr<Job> job, std::function<Job::End(Job &, int, quint32)> f, std::function<void(QString)> bad)
{
    sockaddr_in a{};
    size_of_address n = sizeof a;
    a.sin_family = AF_INET, a.sin_addr.s_addr = inet_addr(s->now["ip"].toString().toLatin1().constData());
    int door = new_socket(true);
    if (::bind(door, reinterpret_cast<sockaddr *>(&a), sizeof a) || ::listen(door, 4) || ::getsockname(door, reinterpret_cast<sockaddr *>(&a), &n)) return hang_up(door), bad(T("Could not open a port for your friend", "Não deu para abrir uma porta para o seu amigo")), false;
    QByteArray t(16, 0);
    QRandomGenerator::system()->generate(reinterpret_cast<quint32 *>(t.data()), reinterpret_cast<quint32 *>(t.data() + 16));
    i->job = job, job->token = t;
    quint32 from = inet_addr(friend_of(s, peer)["ip"].toString().toLatin1().constData());
    s->send(QString("take %1 %2 %3 ").arg(peer, i->key).arg(ntohs(a.sin_port)) + t.toHex(), [this, peer, i, door, from, f, bad](const QString &e) {
        if (!e.isEmpty()) return hang_up(door), i->job->stop = true, i->job.reset(), bad(problem(e));
        run(peer, i, [door, from, f](Job &j) { return f(j, door, from); });
    });
    return true;
}

// ----------------------------------------------------------------- the screen
inline void Chats::complain(const QString &peer, const QString &e)
{
    if (rooms.contains(peer)) return group_complain(peer, e);
    if (ChatWindow *w = windows.value(peer)) w->toast->say(e, true);
}
inline void Chats::ask_share(const QString &peer, QWidget *over)
{
    QString why;
    if (mine) return;
    if (!Capture::possible(&why)) return complain(peer, why);
    auto *d = new ShareDialog(over, is_group(peer) ? QString() : called(friend_of(s, peer)));
    d->setAttribute(Qt::WA_DeleteOnClose), d->setModal(true);
    d->go = [this, peer](const Capture::Want &w, int height) { share(peer, w, height); };
    d->open();
}
inline void Chats::share(const QString &peer, const Capture::Want &w, int height)
{
    if (mine) return;
    mine = std::make_unique<Share>();
    mine->peer = peer, mine->height = mine->job->height = height, mine->fps = mine->job->fps = w.fps;
    mine->from = std::shared_ptr<Capture>(Capture::make(), [](Capture *c) { QMetaObject::invokeMethod(qApp, [c] { delete c; }, Qt::QueuedConnection); });
    Capture *c = mine->from.get();
    c->sound = [j = mine->job](const int16_t *pcm, unsigned n) { j->sound.feed(pcm, n); };
    c->failed = [this, c, peer](const QString &e) {
        if (!mine || mine->from.get() != c) return;
        mine.reset(), emit s->changed();
        if (!e.isEmpty()) complain(peer, e);
        leave();
    };
    c->over = [this, c] { if (mine && mine->from.get() == c) unshare(); };
    c->ready = [this, c, peer, sound = !w.sound.isEmpty()](bool window) { // the person chose: now the friend hears of it
        if (!mine || mine->from.get() != c || !mine->key.isEmpty()) return;
        QByteArray k(8, 0);
        QRandomGenerator::system()->generate(reinterpret_cast<quint32 *>(k.data()), reinterpret_cast<quint32 *>(k.data() + 8));
        mine->key = QString::fromLatin1(k.toHex()), mine->window = window;
        if (is_group(peer)) {
            mine->crowd = std::make_shared<Crowd>(), mine->began.start();
            std::thread([j = mine->job, crowd = mine->crowd, from = mine->from] { j->end = send_crowd(j, *from, *crowd); }).detach();
        }
        s->send(QString(mine->crowd ? "gshare %1 %2 %3" : "share %1 %2 %3").arg(peer, mine->key).arg((window ? 1 : 0) | (sound ? 2 : 0)), [this, c, peer](const QString &e) {
            if (e.isEmpty() || !mine || mine->from.get() != c) return;
            mine.reset(), emit s->changed(), complain(peer, problem(e));
        });
        emit s->changed();
    };
    emit s->changed();
    c->start(w);
}
inline void Chats::unshare()
{
    if (!mine) return;
    QString peer = mine->peer, key = mine->key;
    bool group = !!mine->crowd;
    mine->job->stop = true, mine.reset(); // the picture stops here and now, whatever the service answers
    if (!key.isEmpty()) s->send(group ? QString("gunshare") : "drop " + peer + " " + key);
    emit s->changed();
    leave();
}
inline qint64 Chats::sharing() const
{
    if (mine && mine->crowd) return mine->began.elapsed() / 1000;
    if (mine) for (const ItemP &i : all.value(mine->peer)) if (i->key == mine->key && i->began.isValid()) return i->began.elapsed() / 1000;
    return -1;
}
inline void Chats::watch(const QString &peer, const ItemP &i, std::function<void(QString)> bad)
{
    if (i->state != "wait" || i->job) return;
    auto job = std::make_shared<ScreenJob>();
    if (!open_door(peer, i, job, [w = std::weak_ptr<ScreenJob>(job)](Job &, int door, quint32 from) {
        auto k = w.lock();
        return k ? watch_screen(k, door, from) : (hang_up(door), Job::Broken);
    }, bad)) return;
    bool sound = i->screen.contains("sound");
    if (sound) job->sound.play(file().value("voice/output").toByteArray().toStdString());
    ChatWindow *&w = windows[peer];
    if (!w) w = new ChatWindow(s, this, peer), w->show();
    auto *v = new ScreenView(s, i->key, peer, job, sound);
    v->bye = [this, peer, i] { if (i->open()) drop(peer, i); QTimer::singleShot(0, this, &Chats::leave); };
    w->seat(v);
}

#include "group_ui.h"
