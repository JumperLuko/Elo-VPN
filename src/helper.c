/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* helper.c: looks up the STUN servers and asks the router to open the port
 * (PCP, NAT-PMP, UPnP). It runs in a child process that ends after a few
 * seconds, so the memory of the resolver and any trouble reading what a
 * router answered never stay in the service. Results are lines on a pipe:
 *   stun IP PORT | tcpstun IP PORT | map METHOD IP PORT | pin METHOD ID |
 *   shut refused, or silent when no router answers to any of the three
 * What it has to do comes as text:
 *   open KEY                          the names, and the port
 *   names                             only the names: the person wants no port
 *   close KEY METHOD PORT METHOD ID   the port that was opened, "-" for none
 * KEY goes with a request of PCP: who does not have it cannot change the port. */
#include "os.h"
#include "elo.h"
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

static int out;
static uint16_t port;
static char lan[INET_ADDRSTRLEN], lan6[INET6_ADDRSTRLEN];
static struct in_addr lan_a, gw;
static struct sockaddr_in6 lan6_a, gw6;

static void say(const char *f, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *f, ...)
{
    char b[256];
    va_list v;
    __builtin_va_start(v, f);
    int n = vsnprintf(b, sizeof b, f, v);
    __builtin_va_end(v);
    if (n > 0 && n < (int)sizeof b && write(out, b, (size_t)n) < 0) _exit(1);
}
static int local_for(int fam, const char *dst, struct sockaddr_storage *ss)
{
    struct ep e;
    socklen_t n = sizeof *ss;
    ep_parse(&e, dst, 9);
    int s = socket(fam, SOCK_DGRAM | SOCK_CLOEXEC, 0), r = -1;
    struct sockaddr_storage d;
    socklen_t dn = ep_sa(&e, &d);
    if (s >= 0 && !connect(s, (void *)&d, dn) && !getsockname(s, (void *)ss, &n)) r = 0;
    if (s >= 0) close(s);
    return r;
}
#ifdef _WIN32
static void gateways(void)
{
    static const struct in6_addr none;
    uint32_t i;
    route_to(0, &gw, &i);
    if (!route_to(1, &gw6.sin6_addr, &i) && memcmp(&gw6.sin6_addr, &none, 16)) gw6.sin6_family = AF_INET6, gw6.sin6_scope_id = i;
}
#else
static void gateways(void)
{
    char l[256], dev[32];
    unsigned long d, g;
    FILE *f = fopen("/proc/net/route", "re");
    while (f && fgets(l, sizeof l, f))
        if (sscanf(l, "%31s %lx %lx", dev, &d, &g) == 3 && d == 0 && g && strncmp(dev, "elo", 3)) {
            gw.s_addr = (in_addr_t)g;
            break;
        }
    if (f) fclose(f);
    f = fopen("/proc/net/ipv6_route", "re");
    char dst[40], src[40], via[40];
    unsigned pl, sl, met, ref, use, fl;
    while (f && fgets(l, sizeof l, f))
        if (sscanf(l, "%39s %x %39s %x %39s %x %x %x %x %31s", dst, &pl, src, &sl, via, &met, &ref, &use, &fl, dev) == 10 &&
            pl == 0 && strspn(via, "0") != 32 && strncmp(dev, "elo", 3)) {
            gw6.sin6_family = AF_INET6;
            for (int i = 0; i < 16; i++) {
                unsigned v;
                sscanf(via + 2 * i, "%2x", &v);
                gw6.sin6_addr.s6_addr[i] = (uint8_t)v;
            }
            char p[64];
            snprintf(p, sizeof p, "/sys/class/net/%s/ifindex", dev);
            FILE *i = fopen(p, "re");
            if (i && fscanf(i, "%u", &gw6.sin6_scope_id) != 1) gw6.sin6_scope_id = 0;
            if (i) fclose(i);
            break;
        }
    if (f) fclose(f);
}
#endif
static int ask(int s, const void *q, size_t n, uint8_t *a, size_t cap)
{
    for (int t = 0, wait = 250; t < 3; t++, wait *= 2) {
        if (send(s, q, n, 0) < 0) return -1;
        struct pollfd p = {s, POLLIN, 0};
        if (poll(&p, 1, wait) > 0) {
            ssize_t r = recv(s, a, cap, 0);
            if (r > 0) return (int)r;
            if (r < 0) return -1;
        }
    }
    return -1;
}
static void put32(uint8_t *p, uint32_t v) { v = htonl(v), memcpy(p, &v, 4); }
static void put16(uint8_t *p, uint16_t v) { v = htons(v), memcpy(p, &v, 2); }

/* What the router said: OPENED, or why not. */
enum { OPENED, SILENT, REFUSED };
enum { LEASE = 3600 };
static uint8_t nonce[12];

/* life 0 closes it. want: the port outside, 0 when any will do. */
static int pcp(int v6, int proto, int want, uint32_t life, struct ep *e)
{
    uint8_t q[60] = {2, 1}, a[1100];
    int s = socket(v6 ? AF_INET6 : AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0), n = -1;
    if (s < 0) return SILENT;
    put32(q + 4, life);
    if (v6) memcpy(q + 8, &lan6_a.sin6_addr, 16);
    else q[18] = q[19] = 0xff, memcpy(q + 20, &lan_a, 4);
    memcpy(q + 24, nonce, 12);
    q[36] = (uint8_t)proto;
    put16(q + 40, port), put16(q + 42, (uint16_t)want);
    if (!v6) q[54] = q[55] = 0xff;
    if (v6) {
        struct sockaddr_in6 g = gw6, me = lan6_a;
        g.sin6_port = htons(5351), me.sin6_port = 0;
        if (!bind(s, (void *)&me, sizeof me) && !connect(s, (void *)&g, sizeof g)) n = ask(s, q, 60, a, sizeof a);
    } else {
        struct sockaddr_in g = {.sin_family = AF_INET, .sin_port = htons(5351), .sin_addr = gw};
        if (!connect(s, (void *)&g, sizeof g)) n = ask(s, q, 60, a, sizeof a);
    }
    close(s);
    if (n < 4 || a[0] != 2 || a[1] != 0x81 || a[3] == 1) return SILENT; /* 1: it speaks another version */
    if (a[3]) return REFUSED;
    if (n < 60 || memcmp(a + 24, nonce, 12)) return SILENT;
    *e = (struct ep){.port = (uint16_t)(a[42] << 8 | a[43])};
    memcpy(e->a, a + 56, 4);
    return OPENED;
}
/* which: 1 UDP, 2 TCP. life 0 closes it. */
static int natpmp(int which, int want, uint32_t life, struct ep *e)
{
    uint8_t q[12] = {0}, a[64];
    struct sockaddr_in g = {.sin_family = AF_INET, .sin_port = htons(5351), .sin_addr = gw};
    int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0), r = SILENT, n;
    if (s < 0) return SILENT;
    if (!connect(s, (void *)&g, sizeof g) && (n = ask(s, q, 2, a, sizeof a)) >= 4 && a[1] == 128) {
        r = REFUSED;
        if (n >= 12 && !a[2] && !a[3]) {
            *e = (struct ep){0};
            memcpy(e->a, a + 8, 4);
            q[1] = (uint8_t)which;
            put16(q + 4, port), put16(q + 6, (uint16_t)want), put32(q + 8, life);
            if (ask(s, q, 12, a, sizeof a) >= 16 && a[1] == 128 + which && !a[2] && !a[3]) e->port = (uint16_t)(a[10] << 8 | a[11]), r = OPENED;
        }
    }
    close(s);
    return r;
}

/* ---- UPnP: plain HTTP to the router, nothing else ---- */
static char page[65536];
static int http(const struct sockaddr_in *to, const char *req, size_t n)
{
    int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    size_t got = 0;
    time_t stop = time(0) + 5;
    page[0] = 0;
    if (s < 0) return -1;
    connect(s, (const void *)to, sizeof *to);
    struct pollfd p = {s, POLLOUT, 0};
    if (poll(&p, 1, 2500) <= 0 || send(s, req, n, MSG_NOSIGNAL) != (ssize_t)n) goto out;
    p.events = POLLIN;
    while (got < sizeof page - 1 && time(0) < stop && poll(&p, 1, 2500) > 0) {
        ssize_t r = recv(s, page + got, sizeof page - 1 - got, 0);
        if (r <= 0) break;
        got += (size_t)r;
    }
out:
    close(s);
    page[got] = 0;
    return strncmp(page, "HTTP/1.", 7) ? -1 : atoi(page + 9);
}
/* text between <tag> and </tag>, looked for from p on */
static int tag(const char *p, const char *name, char *o, size_t cap)
{
    char t[64];
    snprintf(t, sizeof t, "<%s>", name);
    const char *b = strstr(p, t);
    if (!b) return -1;
    b += strlen(t);
    size_t n = strcspn(b, "<\r\n");
    if (n >= cap) return -1;
    memcpy(o, b, n), o[n] = 0;
    return 0;
}
static struct sockaddr_in igd;
static char wan_url[256], wan_type[96], pin_url[256], pin_type[96];

static int soap(const char *url, const char *type, const char *action, const char *args)
{
    char body[1500], req[2300], host[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &igd.sin_addr, host, sizeof host);
    int n = snprintf(body, sizeof body,
        "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:%s xmlns:u=\"%s\">%s</u:%s>"
        "</s:Body></s:Envelope>\r\n", action, type, args, action);
    if (n < 0 || n >= (int)sizeof body) return -1;
    int r = snprintf(req, sizeof req,
        "POST %s HTTP/1.1\r\nHost: %s:%d\r\nContent-Type: text/xml; charset=\"utf-8\"\r\n"
        "SOAPAction: \"%s#%s\"\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s",
        url, host, ntohs(igd.sin_port), type, action, n, body);
    if (r < 0 || r >= (int)sizeof req) return -1;
    return http(&igd, req, (size_t)r);
}
/* "http://192.168.0.1:1900/x.xml": only the router that answered is accepted */
static const char *split_url(const char *u, struct sockaddr_in *a, struct in_addr must)
{
    char h[64];
    if (strncasecmp(u, "http://", 7)) return 0;
    u += 7;
    size_t n = strcspn(u, ":/");
    if (n >= sizeof h) return 0;
    memcpy(h, u, n), h[n] = 0, u += n;
    int p = 80;
    if (*u == ':') p = atoi(u + 1), u += strcspn(u, "/");
    memset(a, 0, sizeof *a);
    a->sin_family = AF_INET, a->sin_port = htons((uint16_t)p);
    if (inet_pton(AF_INET, h, &a->sin_addr) != 1 || a->sin_addr.s_addr != must.s_addr || p < 1 || p > 65535) return 0;
    return *u ? u : "/";
}
static void path_of(const char *u, char *o, size_t cap)
{
    if (!strncasecmp(u, "http://", 7)) u += 7, u += strcspn(u, "/");
    snprintf(o, cap, "%s%s", *u == '/' ? "" : "/", u);
}
static int upnp_find(void)
{
    static const char *const st[] = {"urn:schemas-upnp-org:device:InternetGatewayDevice:1",
                                     "urn:schemas-upnp-org:device:InternetGatewayDevice:2"};
    char q[300], a[1500];
    int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    struct sockaddr_in me = {.sin_family = AF_INET, .sin_addr = lan_a}, from;
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(1900)};
    inet_pton(AF_INET, "239.255.255.250", &to.sin_addr);
    if (s < 0) return -1;
    setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, &lan_a, sizeof lan_a);
    if (bind(s, (void *)&me, sizeof me) < 0) goto no;
    for (int t = 0; t < 2; t++) {
        for (int i = 0; i < 2; i++) {
            int n = snprintf(q, sizeof q, "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\n"
                             "MAN: \"ssdp:discover\"\r\nMX: 1\r\nST: %s\r\n\r\n", st[i]);
            sendto(s, q, (size_t)n, 0, (void *)&to, sizeof to);
            /* also straight to the router: a firewall on this PC lets that answer in */
            struct sockaddr_in g = {.sin_family = AF_INET, .sin_port = htons(1900), .sin_addr = gw};
            sendto(s, q, (size_t)n, 0, (void *)&g, sizeof g);
        }
        struct pollfd p = {s, POLLIN, 0};
        while (poll(&p, 1, 1500) > 0) {
            socklen_t fl = sizeof from;
            ssize_t n = recvfrom(s, a, sizeof a - 1, 0, (void *)&from, &fl);
            if (n <= 0) break;
            a[n] = 0;
            char *l = strcasestr(a, "\nlocation:");
            if (!l) continue;
            l += 10, l += strspn(l, " \t"), l[strcspn(l, "\r\n")] = 0;
            const char *path = split_url(l, &igd, from.sin_addr);
            if (!path || strlen(path) > 200) continue;
            char req[400], h[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &igd.sin_addr, h, sizeof h);
            int rn = snprintf(req, sizeof req, "GET %s HTTP/1.1\r\nHost: %s:%d\r\nConnection: close\r\n\r\n", path, h, ntohs(igd.sin_port));
            if (http(&igd, req, (size_t)rn) != 200) continue;
            for (const char *x = page; (x = strstr(x, "<service>")); x++) {
                char ty[96], cu[240];
                if (tag(x, "serviceType", ty, sizeof ty) || tag(x, "controlURL", cu, sizeof cu)) continue;
                if (strstr(ty, ":WANIPConnection:") || strstr(ty, ":WANPPPConnection:")) {
                    if (!*wan_url) path_of(cu, wan_url, sizeof wan_url), strcpy(wan_type, ty);
                } else if (strstr(ty, ":WANIPv6FirewallControl:")) {
                    path_of(cu, pin_url, sizeof pin_url), strcpy(pin_type, ty);
                }
            }
            if (*wan_url || *pin_url) {
                close(s);
                return 0;
            }
        }
    }
no:
    close(s);
    return -1;
}
static int upnp_add(const char *proto, int ext, int lease)
{
    char a[900];
    snprintf(a, sizeof a, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort>"
             "<NewProtocol>%s</NewProtocol><NewInternalPort>%d</NewInternalPort>"
             "<NewInternalClient>%s</NewInternalClient><NewEnabled>1</NewEnabled>"
             "<NewPortMappingDescription>Elo</NewPortMappingDescription>"
             "<NewLeaseDuration>%d</NewLeaseDuration>", ext, proto, port, lan, lease);
    return soap(wan_url, wan_type, "AddPortMapping", a);
}
static void upnp_del(const char *proto, int ext)
{
    char a[300], who[64];
    snprintf(a, sizeof a, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>%s</NewProtocol>", ext, proto);
    /* it may be of another PC by now */
    if (soap(wan_url, wan_type, "GetSpecificPortMappingEntry", a) == 200 && !tag(page, "NewInternalClient", who, sizeof who) && !strcmp(who, lan))
        soap(wan_url, wan_type, "DeletePortMapping", a);
}
static int upnp(int need4, int need6)
{
    char a[900], ip[64], id[16];
    int r = SILENT;
    if (upnp_find() < 0) return r;
    if (need4 && *wan_url) r = REFUSED;
    if (r == REFUSED && soap(wan_url, wan_type, "GetExternalIPAddress", "") == 200 &&
        !tag(page, "NewExternalIPAddress", ip, sizeof ip)) {
        struct ep e;
        int lease = LEASE;
        for (int t = 0, ext = port; t < 5 && !ep_parse(&e, ip, 1); t++) {
            char err[16] = "";
            if (upnp_add("UDP", ext, lease) == 200) {
                say("map UPnP %s %d\n", ip, ext), r = OPENED;
                upnp_add("TCP", ext, lease);
                break;
            }
            tag(page, "errorCode", err, sizeof err);
            if (!strcmp(err, "725")) lease = 0;          /* only permanent leases */
            else if (!strcmp(err, "718")) ext = ext < 65000 ? ext + 1 : 20000; /* port taken */
            else break;
        }
    }
    if (need6 && *pin_url) {
        snprintf(a, sizeof a, "<RemoteHost></RemoteHost><RemotePort>0</RemotePort><InternalClient>%s</InternalClient>"
                 "<InternalPort>%d</InternalPort><Protocol>17</Protocol><LeaseTime>%d</LeaseTime>", lan6, port, LEASE);
        if (soap(pin_url, pin_type, "AddPinhole", a) == 200) say("pin UPnP %d\n", tag(page, "UniqueID", id, sizeof id) ? 0 : atoi(id));
    }
    return r;
}
/* What was opened does not wait for the end of its lease, and some routers
 * only know leases without an end. */
static void shut(const char *how, int ext, const char *pin, int id, int ok4, int ok6)
{
    struct ep e;
    if (ok4 && !strcmp(how, "PCP")) pcp(0, IPPROTO_UDP, 0, 0, &e), pcp(0, IPPROTO_TCP, 0, 0, &e);
    if (ok4 && !strcmp(how, "NAT-PMP")) natpmp(1, 0, 0, &e), natpmp(2, 0, 0, &e);
    if (ok6 && !strcmp(pin, "PCP")) pcp(1, IPPROTO_UDP, 0, 0, &e);
    int u4 = ok4 && !strcmp(how, "UPnP"), u6 = ok6 && !strcmp(pin, "UPnP");
    if ((!u4 && !u6) || upnp_find() < 0) return;
    if (u4 && *wan_url) upnp_del("UDP", ext), upnp_del("TCP", ext);
    if (u6 && *pin_url) {
        char a[60];
        snprintf(a, sizeof a, "<UniqueID>%d</UniqueID>", id);
        soap(pin_url, pin_type, "DeletePinhole", a);
    }
}

static void resolve(const char *kind, const char *host, const char *serv, int type)
{
    struct addrinfo h = {.ai_socktype = type}, *r = 0;
    struct ep e;
    if (getaddrinfo(host, serv, &h, &r)) return;
    int seen4 = 0, seen6 = 0;
    for (struct addrinfo *p = r; p; p = p->ai_next) {
        int *seen = p->ai_family == AF_INET6 ? &seen6 : &seen4;
        if (ep_from_sa(&e, p->ai_addr) || (*seen)++) continue;
        say("%s %s %d\n", kind, ep_ip(&e), e.port);
    }
    freeaddrinfo(r);
}

static void names(const char *stun)
{
    if (*stun) { /* tests: "ip:port,ip:port" */
        char b[256];
        snprintf(b, sizeof b, "%s", stun);
        for (char *s = strtok(b, ","); s; s = strtok(0, ",")) {
            char *c = strrchr(s, '=');
            if (!c) continue;
            *c = 0;
            say("stun %s %s\n", s, c + 1);
            say("tcpstun %s %s\n", s, c + 1);
        }
    } else {
        resolve("stun", "stun.l.google.com", "19302", SOCK_DGRAM);
        resolve("stun", "stun.cloudflare.com", "3478", SOCK_DGRAM);
        resolve("tcpstun", "turn.cloudflare.com", "3478", SOCK_STREAM);
    }
    say("resolved\n");
}

void helper_run(int fd, uint16_t p, const char *stun, const char *job)
{
    struct sockaddr_storage ss;
    char what[8] = "", hexed[25] = "", how[16] = "-", pin[16] = "-";
    int ext = 0, id = 0;
    out = fd, port = p;
    alarm(25);
    sscanf(job, "%7s %24s %15s %d %15s %d", what, hexed, how, &ext, pin, &id);
    for (unsigned i = 0, v; i < 12 && sscanf(hexed + 2 * i, "%2x", &v) == 1; i++) nonce[i] = (uint8_t)v;
    int closing = !strcmp(what, "close");
    if (!closing) names(stun);
    if (!closing && strcmp(what, "open")) {
        say("done\n");
        return;
    }
    gateways();
    int ok6 = gw6.sin6_family && !local_for(AF_INET6, "2606:4700:4700::1111", &ss);
    if (ok6) {
        memcpy(&lan6_a, &ss, sizeof lan6_a);
        inet_ntop(AF_INET6, &lan6_a.sin6_addr, lan6, sizeof lan6);
        ok6 = (lan6_a.sin6_addr.s6_addr[0] & 0xe0) == 0x20;
    }
    int ok4 = gw.s_addr && !local_for(AF_INET, "1.1.1.1", &ss);
    struct ep e;
    if (ok4) {
        lan_a = ((struct sockaddr_in *)&ss)->sin_addr;
        inet_ntop(AF_INET, &lan_a, lan, sizeof lan);
        ep_from_sa(&e, &ss);
        if (ep_public(&e)) ok4 = 0; /* no router changes the port */
    }
    if (closing) {
        shut(how, ext, pin, id, ok4, ok6);
        return;
    }
    if (ok6 && pcp(1, IPPROTO_UDP, port, LEASE, &e) == OPENED) say("pin PCP 0\n"), ok6 = 0;
    if (ok4) {
        /* TCP too, at the same number: for a friend whose network blocks UDP */
        int r = pcp(0, IPPROTO_UDP, port, LEASE, &e), was = r;
        if (r == OPENED) {
            say("map PCP %s %d\n", ep_ip(&e), e.port);
            pcp(0, IPPROTO_TCP, e.port, LEASE, &e);
        } else if ((r = natpmp(1, port, LEASE, &e)) == OPENED) {
            say("map NAT-PMP %s %d\n", ep_ip(&e), e.port);
            natpmp(2, e.port, LEASE, &e);
        }
        if (r == REFUSED) was = r;
        if (r != OPENED) r = upnp(1, ok6), ok6 = 0;
        if (r == REFUSED) was = r;
        if (r != OPENED) say("shut %s\n", was == REFUSED ? "refused" : "silent");
    }
    if (ok6) upnp(0, 1);
    say("done\n");
}
