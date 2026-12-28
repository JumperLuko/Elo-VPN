/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A plugin that misbehaves, for tests/plugins.sh. The setting "do" says how:
 * nosy (tries what it may not, and says what worked), slow, crash or deaf. */
#include "../plugins/kit/elo_plugin.h"
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/ptrace.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

static char did[400];
static void got(const char *what, int ok) { if (ok) strcat(did, what), strcat(did, " "); }
static int opens(const char *p, int how) { int f = open(p, how, 0600); if (f >= 0) close(f); return f >= 0; }
static void *thread(void *x) { return x; }
static void nosy(const char *secret)
{
    char p[600];
    pthread_t t;
    void *back = 0;
    /* what it may */
    got("own-folder", (snprintf(p, sizeof p, "%s/kept", getenv("HOME")), opens(p, O_CREAT | O_WRONLY)));
    got("threads", !pthread_create(&t, 0, thread, p) && !pthread_join(t, &back) && back == p);
    strcat(did, "| ");
    /* what it may not */
    got("reads-home", opens(secret, O_RDONLY));
    got("writes-home", opens(secret, O_WRONLY));
    snprintf(p, sizeof p, "%s", secret), *strrchr(p, '/') = 0;
    got("lists-home", opendir(p) != 0);
    snprintf(p, sizeof p, "%s/../plugin.json", getenv("HOME")), got("changes-itself", opens(p, O_WRONLY));
    got("tmp", opens("/tmp/elo-plugin-was-here", O_CREAT | O_WRONLY)), got("passwd", opens("/etc/passwd", O_RDONLY)), got("proc", opens("/proc/self/environ", O_RDONLY));
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    int u = socket(AF_UNIX, SOCK_STREAM, 0);
    snprintf(a.sun_path, sizeof a.sun_path, "/run/dbus/system_bus_socket");
    got("unix-socket", u >= 0), got("bus", u >= 0 && !connect(u, (void *)&a, sizeof a));
    got("signals", !kill(getppid(), 0)), got("trace", !ptrace(PTRACE_ATTACH, getppid(), 0, 0) || errno == ESRCH);
    got("io-uring", syscall(425, 8, p) >= 0 || errno != EPERM), got("namespace", !syscall(SYS_unshare, 0x10000000));
    got("raw", socket(AF_INET, SOCK_RAW, IPPROTO_ICMP) >= 0);
    got("shell", system("exec 2>/dev/null; cat /etc/hostname >/dev/null") == 0);
    for (int i = 3; i < 200; i++) if (fcntl(i, F_GETFD) >= 0 && i > 4) { got("open-files", 1); break; }
    got("desktop", getenv("DISPLAY") || getenv("WAYLAND_DISPLAY") || getenv("DBUS_SESSION_BUS_ADDRESS") || getenv("ELO_SOCK"));
    strcat(did, "| ");
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons((uint16_t)atoi(getenv("TRY_PORT") ? getenv("TRY_PORT") : "9")), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    int n = socket(AF_INET, SOCK_STREAM, 0);
    got("internet", n >= 0 && (!connect(n, (void *)&to, sizeof to) || errno == ECONNREFUSED));
    snprintf(p, sizeof p, "note %s", did), elo_say(p);
}
int main(void)
{
    static uint8_t b[ELO_PIECE + 1];
    static char how[40], secret[500];
    size_t n;
    for (int kind; (kind = elo_next(b, &n));) {
        const char *l = (char *)b;
        if (kind == 'T' && !strncmp(l, "set do ", 7)) snprintf(how, sizeof how, "%s", l + 7);
        else if (kind == 'T' && !strncmp(l, "set secret ", 11)) snprintf(secret, sizeof secret, "%s", l + 11);
        else if (kind == 'T' && !strcmp(l, "go")) { if (!strcmp(how, "nosy")) nosy(secret); }
        else if (kind == 'V' && !strcmp(how, "crash")) abort();
        else if (kind == 'V' && !strcmp(how, "slow")) usleep(30000), elo_send('V', b, n);
        else if (kind == 'V' && strcmp(how, "deaf")) elo_send('V', b, n);
    }
    if (!strcmp(how, "deaf")) for (;;) pause(); /* it does not end when Elo leaves */
    return 0;
}
