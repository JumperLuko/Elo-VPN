/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* wintool.exe: the small programs that winlab.py needs inside Windows.
 *   tcp PORT | udp PORT          servers that answer; udp says who asked ("ready" first)
 *   tcp6 PORT | try6 IP PORT     the same over IPv6
 *   seek IP PORT [FROM]          a game looking for others: prints who answers
 *   try tcp|udp IP PORT          open or shut
 *   minecraft say | hear         what "Open to LAN" sends, and who waits for it
 *   sink PORT | pour IP PORT S   speed: prints megabits per second */
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static struct sockaddr_in at(const char *ip, int port)
{
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((u_short)port)};
    a.sin_addr.s_addr = *ip ? inet_addr(ip) : 0;
    return a;
}
static void wait_ms(SOCKET s, DWORD ms) { setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char *)&ms, sizeof ms); }
int main(int n, char **v)
{
    static char b[1 << 20];
    WSADATA w;
    struct sockaddr_in a, f;
    int fl = sizeof f, r, one = 1;
    if (n < 3 || WSAStartup(0x202, &w)) return 2;
    setvbuf(stdout, 0, _IONBF, 0);
    SOCKET u = socket(AF_INET, SOCK_DGRAM, 0), t = socket(AF_INET, SOCK_STREAM, 0);
    if (!strcmp(v[1], "tcp") || !strcmp(v[1], "sink")) {
        a = at("", atoi(v[2]));
        if (bind(t, (void *)&a, sizeof a) || listen(t, 5)) return printf("bind %d\n", WSAGetLastError()), 1;
        puts("ready");
        for (;;) {
            SOCKET c = accept(t, 0, 0);
            if (*v[1] == 's') {
                unsigned long long all = 0, from = 0;
                while ((r = recv(c, b, sizeof b, 0)) > 0) { if (!from) from = GetTickCount64(); all += (unsigned)r; }
                printf("%llu\n", all * 8 / 1000 / (GetTickCount64() - from + 1));
                return 0;
            }
            send(c, "hi", 2, 0), closesocket(c);
        }
    }
    if (!strcmp(v[1], "tcp6") || !strcmp(v[1], "try6")) {
        struct sockaddr_in6 a6 = {.sin6_family = AF_INET6, .sin6_port = htons((u_short)atoi(v[n - 1]))};
        SOCKET s6 = socket(AF_INET6, SOCK_STREAM, 0);
        if (n > 3) {
            u_long nb = 1;
            fd_set ok, no;
            struct timeval tv = {1, 500000};
            inet_pton(AF_INET6, v[2], &a6.sin6_addr), ioctlsocket(s6, FIONBIO, &nb), connect(s6, (void *)&a6, sizeof a6);
            FD_ZERO(&ok);
            FD_SET(s6, &ok);
            no = ok;
            puts(select(0, 0, &ok, &no, &tv) > 0 && FD_ISSET(s6, &ok) ? "open" : "shut");
            return 0;
        }
        if (bind(s6, (void *)&a6, sizeof a6) || listen(s6, 5)) return printf("bind %d\n", WSAGetLastError()), 1;
        puts("ready");
        for (;;) closesocket(accept(s6, 0, 0));
    }
    if (!strcmp(v[1], "pour")) {
        a = at(v[2], atoi(v[3]));
        if (connect(t, (void *)&a, sizeof a)) return printf("connect %d\n", WSAGetLastError()), 1;
        unsigned long long end = GetTickCount64() + 1000ull * (unsigned)atoi(v[4]);
        while (GetTickCount64() < end && send(t, b, 262144, 0) > 0) {}
        shutdown(t, SD_SEND), recv(t, b, 1, 0);
        return 0;
    }
    if (!strcmp(v[1], "udp")) {
        a = at("", atoi(v[2])), setsockopt(u, SOL_SOCKET, SO_BROADCAST, (char *)&one, sizeof one);
        if (bind(u, (void *)&a, sizeof a)) return printf("bind %d\n", WSAGetLastError()), 1;
        puts("ready");
        for (;;) {
            if ((r = recvfrom(u, b, 1000, 0, (void *)&f, &fl)) < 0) continue;
            int k = sprintf(b, "match %s", inet_ntoa(f.sin_addr));
            printf("asked by %s\n", inet_ntoa(f.sin_addr)), sendto(u, b, k, 0, (void *)&f, fl);
        }
    }
    if (!strcmp(v[1], "seek")) {
        a = at(v[2], atoi(v[3])), setsockopt(u, SOL_SOCKET, SO_BROADCAST, (char *)&one, sizeof one), wait_ms(u, 1500);
        if (n > 4) f = at(v[4], 0), bind(u, (void *)&f, sizeof f);
        if (sendto(u, "?", 1, 0, (void *)&a, sizeof a) < 0) return printf("send %d\n", WSAGetLastError()), 1;
        int any = 0;
        while ((r = recvfrom(u, b, 1000, 0, (void *)&f, &fl)) > 0) b[r] = 0, printf("%s says %s\n", inet_ntoa(f.sin_addr), b), any = 1;
        if (!any) puts("none");
        return 0;
    }
    if (!strcmp(v[1], "try")) {
        a = at(v[3], atoi(v[4]));
        if (*v[2] == 't') {
            u_long nb = 1;
            fd_set s, e;
            struct timeval tv = {1, 500000};
            ioctlsocket(t, FIONBIO, &nb), connect(t, (void *)&a, sizeof a);
            FD_ZERO(&s);
            FD_SET(t, &s);
            FD_ZERO(&e);
            FD_SET(t, &e);
            puts(select(0, 0, &s, &e, &tv) > 0 && FD_ISSET(t, &s) ? "open" : "shut");
        } else wait_ms(u, 1000), sendto(u, "?", 1, 0, (void *)&a, sizeof a), puts(recvfrom(u, b, 1000, 0, 0, 0) > 0 ? "open" : "shut");
        return 0;
    }
    if (!strcmp(v[1], "raw")) { /* what a raw socket on this address sees */
        SOCKET r4 = socket(AF_INET, SOCK_RAW, IPPROTO_UDP);
        DWORD on = n > 4 ? (DWORD)atoi(v[4]) : 0, k;
        a = at(v[2], 0);
        printf("socket %d ", r4 == INVALID_SOCKET ? WSAGetLastError() : 0), printf("bind %d ", bind(r4, (void *)&a, sizeof a) ? WSAGetLastError() : 0);
        if (on) printf("rcvall %d ", WSAIoctl(r4, _WSAIOW(IOC_VENDOR, 1), &on, sizeof on, 0, 0, &k, 0, 0) ? WSAGetLastError() : 0);
        puts("ready"), wait_ms(r4, 1000);
        for (unsigned long long end = GetTickCount64() + 1000ull * (unsigned)atoi(v[3]); GetTickCount64() < end;)
            if ((r = recv(r4, b, 2000, 0)) > 20) {
                unsigned char *p = (unsigned char *)b, *q = p + (p[0] & 15) * 4;
                printf("%u.%u.%u.%u:%u > %u.%u.%u.%u:%u\n", p[12], p[13], p[14], p[15], q[0] << 8 | q[1], p[16], p[17], p[18], p[19], q[2] << 8 | q[3]);
            }
        return 0;
    }
    if (!strcmp(v[1], "minecraft")) {
        struct ip_mreq m = {.imr_multiaddr.s_addr = inet_addr("224.0.2.60")};
        if (*v[2] == 's') {
            const char *x = "[MOTD]A world[/MOTD][AD]54321[/AD]";
            a = at("224.0.2.60", 4445);
            for (int i = 0; i < 4; i++) sendto(u, x, (int)strlen(x), 0, (void *)&a, sizeof a), Sleep(500);
            return 0;
        }
        a = at("", 4445), setsockopt(u, SOL_SOCKET, SO_REUSEADDR, (char *)&one, sizeof one), wait_ms(u, 5000);
        if (bind(u, (void *)&a, sizeof a) || setsockopt(u, IPPROTO_IP, IP_ADD_MEMBERSHIP, (char *)&m, sizeof m)) return printf("join %d\n", WSAGetLastError()), 1;
        puts("ready");
        if ((r = recvfrom(u, b, 1000, 0, (void *)&f, &fl)) > 0) b[r] = 0, printf("%s says %s\n", inet_ntoa(f.sin_addr), b);
        else puts("none");
        return 0;
    }
    return 2;
}
