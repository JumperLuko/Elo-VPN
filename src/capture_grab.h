// SPDX-License-Identifier: GPL-3.0-or-later
// The pictures of the desktop from the graphics card, as OBS takes them. In plain
// memory GNOME paints the whole screen a second time for who looks at it, and reads
// it back while everything else waits. That second time also comes out wrong for the
// windows that an extension bends: it forgets to clear the depth, in
// clutter_stage_paint_to_framebuffer(), and they have holes or are not there.
// enlace-grab reads them and the rest is as it was: what comes from it is plain
// memory. Only in GNOME, and whatever goes wrong goes on in memory, as before.
// Included by capture_linux.cpp.
#include "enlace.h"
#include "grab.h"
#include <poll.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>

class Grab {
    pid_t pid = 0;
    int fd = -1;
    grab_say first{};
    bool heard = false, good = false;
    qint64 began = 0;
    static qint64 ms() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000ll + t.tv_nsec / 1000000; }
    bool hear(grab_say &s, int wait) // false: not in time, or it is gone
    {
        const qint64 end = ms() + wait;
        for (;;) {
            pollfd p{fd, POLLIN, 0};
            int r = ::poll(&p, 1, int(std::max<qint64>(0, end - ms())));
            if (r < 0 && errno == EINTR) continue;
            return r > 0 && ::recv(fd, &s, sizeof s, MSG_DONTWAIT) == ssize_t(sizeof s);
        }
    }
    // A card that hangs can take the whole session with it. So it is written down
    // before the first picture, and crossed out when it went well for a while:
    // what is still there the next time is not tried again with this version.
    static QSettings file() { return QSettings("enlace", "enlace"); }
    static std::atomic<bool> &ours() { static std::atomic<bool> b{false}; return b; }
    static void mark(bool on) { QSettings f("enlace", "enlace"); on ? f.setValue("screen/grab", ENLACE_VERSION) : f.remove("screen/grab"); f.sync(); ours() = on; }
    static bool tell(const grab_say &s) { return fprintf(stderr, "enlace: the graphics card does not let its pictures be read (%u, 0x%x)\n", s.why, s.error), false; }
    enum { Long = 900, Trial = 8000 };
public:
    uint8_t *memory = nullptr;
    static bool wanted() { return ours() || QSettings("enlace", "enlace").value("screen/grab").toString() != ENLACE_VERSION; }
    ~Grab()
    {
        if (ours() && began && good) mark(false);
        if (fd >= 0) ::close(fd);
        if (pid > 0) { ::kill(pid, SIGKILL); while (::waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {} }
        if (memory) ::munmap(memory, GRAB_MEMORY);
    }
    bool open()
    {
        char me[4096];
        ssize_t n = ::readlink("/proc/self/exe", me, sizeof me);
        std::string exe(me, size_t(std::max<ssize_t>(0, n)));
        exe = exe.substr(0, exe.rfind('/') + 1) + "enlace-grab";
        if (const char *t = ::getenv("GRAB_PRETEND")) exe = t;
        if (::access(exe.c_str(), X_OK)) return false;
        int of = ::memfd_create("enlace-grab", MFD_CLOEXEC | MFD_ALLOW_SEALING), s[2]; // it costs only what is written in it
        if (of < 0) return false;
        void *p = ::ftruncate(of, GRAB_MEMORY) || ::fcntl(of, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL) ? MAP_FAILED : ::mmap(nullptr, GRAB_MEMORY, PROT_READ, MAP_SHARED, of, 0);
        if (p == MAP_FAILED || ::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, s)) { if (p != MAP_FAILED) ::munmap(p, GRAB_MEMORY); return ::close(of), false; }
        memory = static_cast<uint8_t *>(p), fd = s[0];
        int far = ::fcntl(of, F_DUPFD_CLOEXEC, 10), other = ::fcntl(s[1], F_DUPFD_CLOEXEC, 10); // far from 0 to 3, where they go in the other process
        ::close(of), ::close(s[1]);
        posix_spawn_file_actions_t f;
        posix_spawnattr_t a;
        sigset_t none, every;
        sigemptyset(&none), sigfillset(&every);
        posix_spawn_file_actions_init(&f), posix_spawnattr_init(&a);
        posix_spawn_file_actions_adddup2(&f, other, 0), posix_spawn_file_actions_addopen(&f, 1, "/dev/null", O_WRONLY, 0), posix_spawn_file_actions_addopen(&f, 2, "/dev/null", O_WRONLY, 0), posix_spawn_file_actions_adddup2(&f, far, 3);
        posix_spawnattr_setflags(&a, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF), posix_spawnattr_setsigmask(&a, &none), posix_spawnattr_setsigdefault(&a, &every);
        char name[] = "enlace-grab", *args[] = {name, nullptr};
        int e = ::posix_spawn(&pid, exe.c_str(), &f, &a, args, environ);
        posix_spawn_file_actions_destroy(&f), posix_spawnattr_destroy(&a);
        ::close(far), ::close(other);
        if (e) pid = 0;
        return !e;
    }
    // it began while the person chose what to show, so there is seldom something to wait for
    bool ready() { return heard ? good : (heard = true, good = hear(first, 1000) && (first.what == 'F' || tell(first)) && first.n > 0 && first.n <= GRAB_WAYS); }
    const grab_say &says() const { return first; }
    // the points are in the memory, in rows of w * 4 bytes
    bool take(int of, const grab_ask &q, bool *turned)
    {
        if (!good) return false;
        if (!began) mark(true), began = ms();
        iovec v{const_cast<grab_ask *>(&q), sizeof q};
        union { char b[CMSG_SPACE(sizeof(int))]; cmsghdr h; } c{};
        msghdr m{};
        m.msg_iov = &v, m.msg_iovlen = 1, m.msg_control = c.b, m.msg_controllen = sizeof c.b;
        cmsghdr *h = CMSG_FIRSTHDR(&m);
        h->cmsg_level = SOL_SOCKET, h->cmsg_type = SCM_RIGHTS, h->cmsg_len = CMSG_LEN(sizeof of), memcpy(CMSG_DATA(h), &of, sizeof of);
        grab_say s{};
        good = ::sendmsg(fd, &m, MSG_NOSIGNAL) == ssize_t(sizeof q) && hear(s, Long);
        if (!good) return ours() = false; // it crashed or hung: what was written down stays
        if (ours() && ms() - began > Trial) mark(false);
        return *turned = s.turned, s.what == 'D' || tell(s);
    }
};
