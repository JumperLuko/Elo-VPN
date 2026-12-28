/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* port.c: sockets, epoll, clocks and files, under their Linux names. */
#define ELO_PORT_C
#include "port.h"
#include "../elo.h"
#include <bcrypt.h>
#include <io.h>
#undef socket
#undef bind
#undef connect
#undef listen
#undef getsockname
#undef getpeername
#undef setsockopt
#undef getsockopt
#undef send
#undef sendto
#undef recv
#undef recvfrom
#undef fopen
#undef rename
#undef gethostname
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif
#ifndef SIO_UDP_NETRESET
#define SIO_UDP_NETRESET _WSAIOW(IOC_VENDOR, 15)
#endif

/* ---------------------------------------------------------- clocks */
/* This counter goes on while the PC sleeps. */
int64_t micro(void)
{
    static int64_t f;
    LARGE_INTEGER c;
    if (!f) QueryPerformanceFrequency(&c), f = c.QuadPart;
    QueryPerformanceCounter(&c);
    return c.QuadPart / f * 1000000 + c.QuadPart % f * 1000000 / f;
}
int64_t mono(void) { return micro() / 1000; }
int64_t wall(void)
{
    FILETIME t;
    GetSystemTimePreciseAsFileTime(&t);
    return (int64_t)(((uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime) / 10000) - 11644473600000;
}
void rnd(void *p, size_t n)
{
    if (BCryptGenRandom(0, p, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) abort();
}

/* --------------------------------------------------------- sockets */
static int fail(void)
{
    static const struct { int w, e; } t[] = {
        {WSAEWOULDBLOCK, EAGAIN}, {WSAEINTR, EINTR}, {WSAEADDRINUSE, EADDRINUSE}, {WSAEACCES, EADDRINUSE}, /* a port that is somebody else's */
        {WSAECONNREFUSED, ECONNREFUSED}, {WSAECONNRESET, ECONNRESET}, {WSAETIMEDOUT, ETIMEDOUT}, {WSAENETUNREACH, ENETUNREACH},
        {WSAEHOSTUNREACH, EHOSTUNREACH}, {WSAEADDRNOTAVAIL, EADDRNOTAVAIL}, {WSAENOBUFS, ENOBUFS}, {WSAEAFNOSUPPORT, EAFNOSUPPORT}};
    int w = WSAGetLastError();
    errno = EIO;
    for (size_t i = 0; i < sizeof t / sizeof *t; i++) if (t[i].w == w) errno = t[i].e;
    return -1;
}
static int quiet(SOCKET s, int type)
{
    /* an ICMP error about one address must not look like an error of the socket */
    BOOL no = FALSE;
    DWORD n = 0;
    if ((type & 0xff) == SOCK_DGRAM) {
        WSAIoctl(s, SIO_UDP_CONNRESET, &no, sizeof no, 0, 0, &n, 0, 0);
        WSAIoctl(s, SIO_UDP_NETRESET, &no, sizeof no, 0, 0, &n, 0, 0);
    }
    u_long yes = 1;
    if (type & SOCK_NONBLOCK) ioctlsocket(s, (long)FIONBIO, &yes);
    return (int)s; /* the numbers of handles fit in 32 bits, also in a 64 bit Windows */
}
int x_socket(int family, int type, int proto)
{
    SOCKET s = WSASocketW(family, type & 0xff, proto, 0, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
    return s == INVALID_SOCKET ? fail() : quiet(s, type);
}
int x_bind(int s, const void *a, socklen_t n) { return bind((SOCKET)s, a, n) ? fail() : 0; }
int x_connect(int s, const void *a, socklen_t n)
{
    if (!connect((SOCKET)s, a, n)) return 0;
    fail();
    if (errno == EAGAIN) errno = EINPROGRESS;
    return -1;
}
int x_listen(int s, int n) { return listen((SOCKET)s, n) ? fail() : 0; }
int x_accept4(int s, void *a, socklen_t *n, int flags)
{
    SOCKET c = accept((SOCKET)s, a, n);
    if (c == INVALID_SOCKET) return fail();
    SetHandleInformation((HANDLE)c, HANDLE_FLAG_INHERIT, 0);
    return quiet(c, SOCK_STREAM | flags);
}
int x_getsockname(int s, void *a, socklen_t *n) { return getsockname((SOCKET)s, a, n) ? fail() : 0; }
int x_getpeername(int s, void *a, socklen_t *n) { return getpeername((SOCKET)s, a, n) ? fail() : 0; }
int x_setsockopt(int s, int l, int o, const void *v, socklen_t n) { return setsockopt((SOCKET)s, l, o, v, n) ? fail() : 0; }
int x_getsockopt(int s, int l, int o, void *v, socklen_t *n) { return getsockopt((SOCKET)s, l, o, v, n) ? fail() : 0; }
ssize_t x_send(int s, const void *b, size_t n, int flags)
{
    int r = send((SOCKET)s, b, (int)n, flags);
    return r == SOCKET_ERROR ? fail() : r;
}
ssize_t x_sendto(int s, const void *b, size_t n, int flags, const void *a, socklen_t an)
{
    int r = sendto((SOCKET)s, b, (int)n, flags, a, an);
    return r == SOCKET_ERROR ? fail() : r;
}
ssize_t x_recv(int s, void *b, size_t n, int flags)
{
    int r = recv((SOCKET)s, b, (int)n, flags);
    if (r != SOCKET_ERROR) return r;
    return WSAGetLastError() == WSAEMSGSIZE ? (ssize_t)n : fail(); /* longer than the room: as much as fits, as on Linux */
}
ssize_t x_recvfrom(int s, void *b, size_t n, int flags, void *a, socklen_t *an)
{
    int r = recvfrom((SOCKET)s, b, (int)n, flags, a, an);
    if (r != SOCKET_ERROR) return r;
    return WSAGetLastError() == WSAEMSGSIZE ? (ssize_t)n : fail();
}
int x_poll(struct pollfd *f, unsigned n, int ms)
{
    int r = WSAPoll(f, n, ms);
    return r == SOCKET_ERROR ? fail() : r;
}

/* ----------------------------------------------------------- epoll */
static WSAPOLLFD *fds;
static uint64_t *data;
static int nfds, room;
static SRWLOCK posts = SRWLOCK_INIT;
static uint32_t queue[64];
static int nqueue, bell = -1;

static int find(int s)
{
    for (int i = 1; i < nfds; i++) if (fds[i].fd == (SOCKET)s) return i;
    return 0;
}
static int grow(void)
{
    if (nfds < room) return 0;
    int n = room ? room * 2 : 64;
    void *a = realloc(fds, (size_t)n * sizeof *fds);
    if (a) fds = a;
    void *b = realloc(data, (size_t)n * sizeof *data);
    if (b) data = b;
    return a && b ? room = n, 0 : -1;
}
int port_start(void)
{
    WSADATA w;
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    socklen_t n = sizeof a;
    if (WSAStartup(MAKEWORD(2, 2), &w) || grow()) return -1;
    /* a socket that hears only itself wakes up epoll_wait() */
    bell = x_socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
    if (bell < 0 || x_bind(bell, &a, sizeof a) || x_getsockname(bell, &a, &n) || x_connect(bell, &a, n)) return -1;
    fds[0] = (WSAPOLLFD){.fd = (SOCKET)bell, .events = POLLIN}, nfds = 1;
    return 0;
}
void post(int type, unsigned a)
{
    uint32_t v = (uint32_t)type << 8 | (a & 255);
    AcquireSRWLockExclusive(&posts);
    int had = 0;
    for (int i = 0; i < nqueue; i++) had |= queue[i] == v;
    if (!had && nqueue < 64) queue[nqueue++] = v;
    ReleaseSRWLockExclusive(&posts);
    if (!had) x_send(bell, "", 1, 0);
}
int epoll_ctl(int ep, int op, int s, struct epoll_event *e)
{
    int i = find(s);
    (void)ep;
    if (op == EPOLL_CTL_DEL) {
        if (i) fds[i] = fds[--nfds], data[i] = data[nfds];
        return i ? 0 : -1;
    }
    if (!i) {
        if (op == EPOLL_CTL_MOD || grow()) return -1;
        i = nfds++;
    }
    fds[i] = (WSAPOLLFD){.fd = (SOCKET)s, .events = (SHORT)((e->events & EPOLLIN ? POLLIN : 0) | (e->events & EPOLLOUT ? POLLOUT : 0))};
    data[i] = e->data.u64;
    return 0;
}
int epoll_wait(int ep, struct epoll_event *e, int max, int ms)
{
    static int turn;
    int n = 0;
    (void)ep;
    if (WSAPoll(fds, (ULONG)nfds, ms) == SOCKET_ERROR) Sleep(20);
    if (fds[0].revents) {
        char c[16];
        while (recv((SOCKET)bell, c, sizeof c, 0) >= 0 || WSAGetLastError() == WSAEMSGSIZE) {}
    }
    AcquireSRWLockExclusive(&posts);
    while (nqueue && n < max) nqueue--, e[n].events = EPOLLIN, e[n++].data.u64 = (uint64_t)(queue[nqueue] >> 8) << 48 | (uint64_t)(queue[nqueue] & 255) << 24;
    ReleaseSRWLockExclusive(&posts);
    /* not always from the first one, so that all of them have their turn */
    for (int k = 0; k < nfds - 1 && n < max; k++) {
        int i = 1 + (turn + k) % (nfds - 1), r = fds[i].revents;
        if (!r) continue;
        e[n].events = (uint32_t)((r & POLLIN ? EPOLLIN : 0) | (r & POLLOUT ? EPOLLOUT : 0) | (r & (POLLERR | POLLNVAL) ? EPOLLERR : 0) | (r & POLLHUP ? EPOLLHUP : 0));
        e[n++].data.u64 = data[i];
        if (n == max) turn += k + 1;
    }
    return n;
}
int x_close(int s)
{
    epoll_ctl(0, EPOLL_CTL_DEL, s, 0);
    return closesocket((SOCKET)s) ? fail() : 0;
}

/* ----------------------------------------------------------- files */
wchar_t *wide(const char *s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, 0, 0);
    wchar_t *w = malloc((size_t)(n > 0 ? n : 1) * sizeof *w);
    if (!w) abort();
    *w = 0;
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}
char *utf8(const wchar_t *w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, 0, 0, 0, 0);
    char *s = malloc((size_t)(n > 0 ? n : 1));
    if (!s) abort();
    *s = 0;
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, 0, 0);
    return s;
}
FILE *x_fopen(const char *path, const char *mode)
{
    wchar_t *p = wide(path);
    int e = 0;
    FILE *f = _wfopen(p, *mode == 'w' ? L"wbN" : L"rbN"); /* N: not for child processes */
    if (!f) e = errno;
    free(p);
    errno = e;
    return f;
}
int x_rename(const char *from, const char *to)
{
    wchar_t *a = wide(from), *b = wide(to);
    int ok = 0;
    for (int i = 0; i < 20 && !ok; i++) { /* an antivirus may be looking at it */
        if (i) Sleep(50);
        ok = MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    }
    free(a), free(b);
    if (!ok) errno = EACCES;
    return ok ? 0 : -1;
}
int x_gethostname(char *b, size_t n)
{
    wchar_t w[256];
    DWORD k = 256;
    if (!GetComputerNameExW(ComputerNameDnsHostname, w, &k)) return -1;
    char *s = utf8(w);
    snprintf(b, n, "%s", s), free(s);
    return 0;
}
char *x_strcasestr(const char *s, const char *what)
{
    size_t n = strlen(what);
    for (; *s; s++) if (!_strnicmp(s, what, n)) return (char *)s;
    return 0;
}
ssize_t x_getline(char **l, size_t *cap, FILE *f)
{
    size_t n = 0;
    for (int c = 0; c != '\n' && (c = fgetc(f)) != EOF; (*l)[n++] = (char)c, (*l)[n] = 0) {
        if (*l && n + 2 <= *cap) continue;
        size_t want = *l ? *cap * 2 : 4096;
        char *more = realloc(*l, want);
        if (!more) return -1;
        *l = more, *cap = want;
    }
    return n ? (ssize_t)n : -1;
}
const char *sys_error(int r)
{
    static char b[300];
    wchar_t w[200] = L"";
    DWORD e = (DWORD)(-r - SYS_ERROR);
    if (-r < SYS_ERROR) return strerror(-r);
    if (!FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS | FORMAT_MESSAGE_MAX_WIDTH_MASK, 0, e, 0, w, 200, 0)) *w = 0;
    char *s = utf8(w);
    for (size_t n = strlen(s); n && (s[n - 1] == ' ' || s[n - 1] == '.'); ) s[--n] = 0;
    snprintf(b, sizeof b, "%s (%lu)", s, e), free(s);
    return b;
}
static DWORD WINAPI ring(void *s)
{
    Sleep((DWORD)(ULONG_PTR)s * 1000);
    TerminateProcess(GetCurrentProcess(), 1);
    return 0;
}
void alarm(unsigned s)
{
    HANDLE t = CreateThread(0, 0, ring, (void *)(ULONG_PTR)s, 0, 0);
    if (t) CloseHandle(t);
}
