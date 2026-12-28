/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* net.c: the network card, the addresses and the firewall of Windows.
 *
 * The card is a Wintun adapter (https://www.wintun.net): packets of this PC
 * for friends come out of a piece of memory shared with the driver, packets
 * of friends go into another one. It is there only while Elo is on. */
#include "port.h"
#include "../elo.h"
#include "../thread.h"
#include "../tunnel.h"
#include <iphlpapi.h>
#include <mswsock.h>
#include <fwpmu.h>
#include <mstcpip.h>

static const GUID accept4_layer = {0xe1cd9fe7, 0xf4b5, 0x4273, {0x96, 0xc0, 0x59, 0x2e, 0x48, 0x7b, 0x86, 0x50}},  /* FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4 */
                  accept6_layer = {0xa3b42c97, 0x9f04, 0x4672, {0xb8, 0x7e, 0xce, 0xe9, 0xc4, 0x83, 0x25, 0x7f}},  /* ..._V6 */
                  by_card = {0x4cd62a49, 0x59c3, 0x4969, {0xb7, 0xf3, 0xbd, 0xa5, 0xd3, 0x28, 0x90, 0xa4}},        /* FWPM_CONDITION_IP_LOCAL_INTERFACE */
                  by_program = {0xd78e1e87, 0x8644, 0x4ea5, {0x94, 0x37, 0xd8, 0x09, 0xec, 0xef, 0xc9, 0x71}};     /* FWPM_CONDITION_ALE_APP_ID */

#ifndef FWPM_SESSION_FLAG_DYNAMIC
#define FWPM_SESSION_FLAG_DYNAMIC 1
#endif
#ifndef FWPM_FILTER_FLAG_CLEAR_ACTION_RIGHT
#define FWPM_FILTER_FLAG_CLEAR_ACTION_RIGHT 8
#endif

#define NAME L"Elo"
#define METRIC 5000     /* never the way to anywhere else */
#define RING 0x400000
#define MINECRAFT 4445  /* "Open to LAN" is announced on 224.0.2.60 */

/* ---------------------------------------------------------- wintun.dll */
typedef void *ADAPTER, *SESSION;
static ADAPTER (WINAPI *w_create)(const wchar_t *, const wchar_t *, const GUID *);
static void (WINAPI *w_close)(ADAPTER);
static void (WINAPI *w_luid)(ADAPTER, NET_LUID *);
static SESSION (WINAPI *w_start)(ADAPTER, DWORD);
static void (WINAPI *w_end)(SESSION);
static HANDLE (WINAPI *w_event)(SESSION);
static BYTE *(WINAPI *w_take)(SESSION, DWORD *);
static void (WINAPI *w_done)(SESSION, const BYTE *);
static BYTE *(WINAPI *w_room)(SESSION, DWORD);
static void (WINAPI *w_give)(SESSION, const BYTE *);
static void (WINAPI *w_logger)(void (CALLBACK *)(int, DWORD64, const wchar_t *));

static ADAPTER adapter;
static SESSION session;
static HANDLE packets, wake;
static NET_LUID luid;
static uint32_t my_ip;
static int gone, games_on, games_wanted;

static int bad(void)
{
    DWORD e = GetLastError();
    return -(int)(SYS_ERROR + (e ? e : ERROR_GEN_FAILURE));
}
static void CALLBACK wintun_says(int level, DWORD64 when, const wchar_t *text)
{
    (void)when;
    if (!level) return;
    char *s = utf8(text), b[400];
    int n = snprintf(b, sizeof b, "wintun: %s\n", s);
    free(s);
    if (n > 0) win_log(b, n < (int)sizeof b ? n : (int)sizeof b - 1);
}
static int get(HMODULE m, void *f, const char *name)
{
    FARPROC p = GetProcAddress(m, name);
    memcpy(f, &p, sizeof p);
    return !p;
}
static int load(void)
{
    static HMODULE m;
    if (m) return 0;
    if (!(m = LoadLibraryExW(L"wintun.dll", 0, LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32))) return bad();
    if (get(m, &w_create, "WintunCreateAdapter") || get(m, &w_close, "WintunCloseAdapter") || get(m, &w_luid, "WintunGetAdapterLUID") ||
        get(m, &w_start, "WintunStartSession") || get(m, &w_end, "WintunEndSession") || get(m, &w_event, "WintunGetReadWaitEvent") ||
        get(m, &w_take, "WintunReceivePacket") || get(m, &w_done, "WintunReleaseReceivePacket") || get(m, &w_room, "WintunAllocateSendPacket") ||
        get(m, &w_give, "WintunSendPacket") || get(m, &w_logger, "WintunSetLogger")) return FreeLibrary(m), m = 0, -(int)(SYS_ERROR + ERROR_PROC_NOT_FOUND);
    w_logger(wintun_says);
    return 0;
}

/* ------------------------------------------------------------ the card */
static void shield_up(void), shield_down(void);
int card_open(uint32_t ip, uint32_t mtu)
{
    /* always the same one, so that Windows sees the same network every time */
    static const GUID id = {0xe10a7c52, 0x3d1b, 0x4f86, {0x9b, 0x27, 0x5e, 0xc0, 0x41, 0xd8, 0x7f, 0x13}};
    int r = load();
    (void)mtu;
    if (r) return r;
    my_ip = ip, gone = 0;
    if (!wake && !(wake = CreateEventW(0, FALSE, FALSE, 0))) return bad();
    for (int i = 0; i < 3 && !adapter; i++) { /* the first time the driver is installed: Windows may be busy with another one */
        if (i) Sleep(1500);
        adapter = w_create(NAME, NAME, &id);
    }
    if (!adapter) return bad();
    w_luid(adapter, &luid);
    return 0;
}
static int address(uint32_t ip)
{
    MIB_UNICASTIPADDRESS_ROW a;
    InitializeUnicastIpAddressEntry(&a);
    a.InterfaceLuid = luid;
    a.Address.Ipv4.sin_family = AF_INET, a.Address.Ipv4.sin_addr.s_addr = htonl(ip);
    a.OnLinkPrefixLength = 16;
    a.DadState = IpDadStatePreferred; /* it comes from the key: nobody else has it */
    DWORD e = CreateUnicastIpAddressEntry(&a);
    return e && e != ERROR_OBJECT_ALREADY_EXISTS ? -(int)(SYS_ERROR + e) : 0;
}
int card_addr6(const uint8_t ip[16])
{
    MIB_UNICASTIPADDRESS_ROW a;
    InitializeUnicastIpAddressEntry(&a);
    a.InterfaceLuid = luid;
    a.Address.Ipv6.sin6_family = AF_INET6, memcpy(&a.Address.Ipv6.sin6_addr, ip, 16);
    a.OnLinkPrefixLength = 64;
    a.DadState = IpDadStatePreferred;
    DWORD e = CreateUnicastIpAddressEntry(&a);
    return e && e != ERROR_OBJECT_ALREADY_EXISTS ? -(int)(SYS_ERROR + e) : 0;
}
static void settings(ADDRESS_FAMILY family, uint32_t mtu)
{
    MIB_IPINTERFACE_ROW i;
    for (int t = 0; t < 30; t++) { /* it takes a moment to be there */
        InitializeIpInterfaceEntry(&i);
        i.InterfaceLuid = luid, i.Family = family;
        if (!GetIpInterfaceEntry(&i)) break;
        if (family == AF_INET6 || t == 29) return; /* IPv6 may be turned off */
        Sleep(100);
    }
    i.NlMtu = mtu, i.DadTransmits = 0, i.RouterDiscoveryBehavior = RouterDiscoveryDisabled;
    i.UseAutomaticMetric = FALSE, i.Metric = METRIC, i.SitePrefixLength = 0;
    i.WeakHostSend = i.WeakHostReceive = i.ForwardingEnabled = FALSE;
    SetIpInterfaceEntry(&i);
}
int card_up(uint32_t ip, uint32_t mtu)
{
    if (!(session = w_start(adapter, RING))) return bad();
    packets = w_event(session);
    settings(AF_INET, mtu), settings(AF_INET6, mtu);
    int r = address(ip);
    if (r) w_end(session), session = 0;
    else shield_up(), card_games(games_wanted);
    return r;
}
void card_close(void)
{
    int wanted = games_wanted;
    card_games(0), games_wanted = wanted, shield_down();
    if (session) w_end(session), session = 0;
    if (adapter) w_close(adapter), adapter = 0;
}
uint8_t *card_take(int *n)
{
    DWORD k = 0;
    uint8_t *b = w_take(session, &k);
    *n = (int)k;
    if (!b && !gone && GetLastError() == ERROR_HANDLE_EOF) gone = 1, post(T_NL, 1); /* somebody removed the card */
    return b;
}
void card_done(uint8_t *b) { w_done(session, b); }
void card_give(const uint8_t *b, int n)
{
    uint8_t *p = w_room(session, (DWORD)n);
    if (!p) return; /* full: this one is lost, as in any network */
    memcpy(p, b, (size_t)n);
    if (p[0] >> 4 == 4 && p[16] >> 4 == 14) {
        /* A program that waits for these joined the group on another card:
         * addressed to this PC the packet reaches it all the same. */
        uint32_t s = 0, to = htonl(my_ip);
        int h = (p[0] & 15) * 4;
        memcpy(p + 16, &to, 4), p[10] = p[11] = 0;
        for (int i = 0; i < h; i += 2) s += (uint32_t)p[i] << 8 | p[i + 1];
        s = (s & 0xffff) + (s >> 16), s += s >> 16, s = ~s;
        p[10] = (uint8_t)(s >> 8), p[11] = (uint8_t)s;
        if (p[9] == IPPROTO_UDP && !(p[6] & 0x1f) && !p[7] && n >= h + 8) p[h + 6] = p[h + 7] = 0; /* no checksum */
    }
    w_give(session, p);
}
void card_wait(int64_t ms)
{
    HANDLE h[2] = {wake, packets};
    WaitForMultipleObjects(gone ? 1 : 2, h, FALSE, ms < 0 ? 0 : ms > 3600000 ? 3600000 : (DWORD)ms + 1);
}
void card_wake(void) { SetEvent(wake); }

/* ------------------------------------------- games that look for each other */
/* A game that looks for others in the local network sends to 255.255.255.255,
 * and Windows puts that on one card only, the one with the Internet. A copy
 * goes through the loopback: a raw socket sees it there and it also goes to
 * friends. Minecraft announces itself to a multicast group instead. */
static thread games;
static int shut = -1, games_stop;

static void shout(const uint8_t *udp, int n, uint32_t to)
{
    uint8_t p[1500] = {0x45, [8] = 64, [9] = IPPROTO_UDP};
    uint32_t s = 0, me = htonl(my_ip), t = htonl(to);
    static uint16_t number;
    if (n < 8 || n > NET_MTU - 20) return;
    number++;
    p[2] = (uint8_t)((n + 20) >> 8), p[3] = (uint8_t)(n + 20), p[4] = (uint8_t)(number >> 8), p[5] = (uint8_t)number;
    memcpy(p + 12, &me, 4), memcpy(p + 16, &t, 4);
    for (int i = 0; i < 20; i += 2) s += (uint32_t)p[i] << 8 | p[i + 1];
    s = (s & 0xffff) + (s >> 16), s += s >> 16, s = ~s;
    p[10] = (uint8_t)(s >> 8), p[11] = (uint8_t)s;
    memcpy(p + 20, udp, (size_t)n), p[26] = p[27] = 0;
    tun_shout(p, n + 20);
}
static int ear(void)
{
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    int s = x_socket(AF_INET, SOCK_RAW | SOCK_NONBLOCK, IPPROTO_UDP);
    if (s >= 0 && x_bind(s, &a, sizeof a)) closesocket((SOCKET)s), s = -1;
    return s;
}
/* the group of Minecraft, on the card where Windows sends such things */
static int minecraft(uint32_t *local)
{
    SOCKADDR_INET d = {.Ipv4 = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(0xe000023c)}}, src;
    MIB_IPFORWARD_ROW2 row;
    if (GetBestRoute2(0, 0, 0, &d, 0, &row, &src) || row.InterfaceLuid.Value == luid.Value) return -1;
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(MINECRAFT), .sin_addr = src.Ipv4.sin_addr};
    struct ip_mreq m = {.imr_multiaddr.s_addr = htonl(0xe000023c), .imr_interface = src.Ipv4.sin_addr};
    int one = 1, s = x_socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
    if (s < 0) return -1;
    x_setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (x_bind(s, &a, sizeof a) || x_setsockopt(s, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m)) return closesocket((SOCKET)s), -1;
    *local = src.Ipv4.sin_addr.s_addr;
    return s;
}
THREAD(games_loop)
{
    static uint8_t b[65536];
    uint32_t local = 0;
    int raw = ear(), mc = minecraft(&local);
    int64_t again = mono() + 60000;
    (void)arg;
    while (!__atomic_load_n(&games_stop, __ATOMIC_ACQUIRE)) {
        struct pollfd f[3] = {{.fd = (SOCKET)shut, .events = POLLIN}};
        int n = 1, r;
        if (raw >= 0) f[n].fd = (SOCKET)raw, f[n++].events = POLLIN;
        if (mc >= 0) f[n].fd = (SOCKET)mc, f[n++].events = POLLIN;
        if (WSAPoll(f, (ULONG)n, 60000) < 0) Sleep(100);
        while (raw >= 0 && (r = (int)x_recv(raw, b, sizeof b, 0)) > 0) {
            int h = (b[0] & 15) * 4;
            if (r < 28 || h < 20 || r < h + 8 || b[9] != IPPROTO_UDP || memcmp(b + 16, "\xff\xff\xff\xff", 4)) continue;
            if ((b[12] == 10 && b[13] == 66) || (b[6] & 0x3f) || b[7]) continue; /* it already went to friends; or in pieces */
            shout(b + h, r - h, 0xffffffff);
        }
        while (mc >= 0) {
            struct sockaddr_in a;
            socklen_t al = sizeof a;
            if ((r = (int)x_recvfrom(mc, b + 8, 1400, 0, &a, &al)) < 0) break;
            if (a.sin_addr.s_addr != local) continue; /* the game of another PC at home */
            memcpy(b, &a.sin_port, 2), b[2] = MINECRAFT >> 8, b[3] = MINECRAFT & 255;
            b[4] = (uint8_t)((r + 8) >> 8), b[5] = (uint8_t)(r + 8);
            shout(b, r + 8, 0xe000023c);
        }
        if (mono() >= again) { /* the network may be another one by now */
            uint32_t was = local;
            int s = minecraft(&local);
            again = mono() + 60000;
            if (s >= 0 && was == local && mc >= 0) closesocket((SOCKET)s);
            else {
                if (mc >= 0) closesocket((SOCKET)mc);
                mc = s;
            }
        }
    }
    if (raw >= 0) closesocket((SOCKET)raw);
    if (mc >= 0) closesocket((SOCKET)mc);
    return 0;
}
void card_games(int on)
{
    games_wanted = on, on = on && session; /* the rules come before the card */
    if (on == games_on) return;
    if (on) {
        struct sockaddr_in a = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
        socklen_t n = sizeof a;
        shut = x_socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
        if (shut < 0 || x_bind(shut, &a, sizeof a) || x_getsockname(shut, &a, &n) || x_connect(shut, &a, n)) return;
        __atomic_store_n(&games_stop, 0, __ATOMIC_RELEASE);
        if (thread_start(&games, games_loop)) return;
    } else {
        __atomic_store_n(&games_stop, 1, __ATOMIC_RELEASE), x_send(shut, "", 1, 0);
        thread_join(games), closesocket((SOCKET)shut), shut = -1;
    }
    games_on = on;
}

/* ----------------------------------------------------- Windows Firewall */
/* To Windows the network of friends is an unknown one, where every program
 * is closed until its owner says otherwise in three windows. Elo has its own
 * protection (filter.c), which already decided about every packet that gets
 * to the card; so Windows is told to let those in, and also what comes for
 * Elo itself. These rules belong to this process: they end with it. */
static HANDLE wall_of;
static void shield_down(void) { if (wall_of) FwpmEngineClose0(wall_of), wall_of = 0; }
static void permit(const GUID *layer, FWPM_FILTER_CONDITION0 *c, UINT32 n, const GUID *sub, DWORD *e)
{
    static wchar_t name[] = L"Elo";
    FWPM_FILTER0 f = {.displayData = {name, name}, .flags = FWPM_FILTER_FLAG_CLEAR_ACTION_RIGHT, .layerKey = *layer, .subLayerKey = *sub,
                      .weight = {.type = FWP_UINT8, .uint8 = 15}, .numFilterConditions = n, .filterCondition = c, .action = {.type = FWP_ACTION_PERMIT}};
    DWORD r = FwpmFilterAdd0(wall_of, &f, 0, 0);
    if (r && !*e) *e = r;
}
static void shield_up(void)
{
    static wchar_t name[] = L"Elo";
    static const GUID sub = {0xe10a7c53, 0x3d1b, 0x4f86, {0x9b, 0x27, 0x5e, 0xc0, 0x41, 0xd8, 0x7f, 0x13}};
    FWPM_SESSION0 s = {.displayData = {name, name}, .flags = FWPM_SESSION_FLAG_DYNAMIC, .txnWaitTimeoutInMSec = 5000};
    FWPM_SUBLAYER0 l = {.subLayerKey = sub, .displayData = {name, name}, .weight = 0xffff};
    FWP_BYTE_BLOB *app = 0;
    wchar_t me[MAX_PATH * 2];
    UINT64 id = luid.Value;
    shield_down();
    DWORD e = FwpmEngineOpen0(0, RPC_C_AUTHN_WINNT, 0, &s, &wall_of);
    if (e) wall_of = 0;
    if (!e) e = FwpmSubLayerAdd0(wall_of, &l, 0);
    if (!e) {
        FWPM_FILTER_CONDITION0 card = {.fieldKey = by_card, .matchType = FWP_MATCH_EQUAL, .conditionValue = {.type = FWP_UINT64, .uint64 = &id}};
        permit(&accept4_layer, &card, 1, &sub, &e);
        permit(&accept6_layer, &card, 1, &sub, &e);
        GetModuleFileNameW(0, me, MAX_PATH * 2);
        DWORD r = FwpmGetAppIdFromFileName0(me, &app);
        if (!r) {
            FWPM_FILTER_CONDITION0 elo = {.fieldKey = by_program, .matchType = FWP_MATCH_EQUAL, .conditionValue = {.type = FWP_BYTE_BLOB_TYPE, .byteBlob = app}};
            permit(&accept4_layer, &elo, 1, &sub, &e);
            permit(&accept6_layer, &elo, 1, &sub, &e);
            FwpmFreeMemory0((void **)&app);
        } else if (!e) e = r;
    }
    if (e) {
        char b[100];
        win_log(b, snprintf(b, sizeof b, "Windows Firewall was not told about Elo (error %lu)\n", e));
    }
}

/* ------------------------------------------------- addresses of this PC */
static void CALLBACK address_news(void *c, MIB_UNICASTIPADDRESS_ROW *r, MIB_NOTIFICATION_TYPE t)
{
    (void)c, (void)t;
    if (!r || r->InterfaceLuid.Value != luid.Value) post(T_NL, 0);
}
static void CALLBACK route_news(void *c, MIB_IPFORWARD_ROW2 *r, MIB_NOTIFICATION_TYPE t)
{
    (void)c, (void)t;
    if (!r || r->InterfaceLuid.Value != luid.Value) post(T_NL, 0);
}
int watch_network(void)
{
    static HANDLE a, b;
    return NotifyUnicastIpAddressChange(AF_UNSPEC, address_news, 0, FALSE, &a) || NotifyRouteChange2(AF_UNSPEC, route_news, 0, FALSE, &b) ? -1 : 0;
}
int route_to(int v6, void *gateway, uint32_t *ifindex)
{
    SOCKADDR_INET d = {0}, src;
    MIB_IPFORWARD_ROW2 r;
    d.si_family = v6 ? AF_INET6 : AF_INET;
    inet_pton(d.si_family, v6 ? "2606:4700:4700::1111" : "1.1.1.1", v6 ? (void *)&d.Ipv6.sin6_addr : (void *)&d.Ipv4.sin_addr);
    if (GetBestRoute2(0, 0, 0, &d, 0, &r, &src)) return -1;
    if (v6) memcpy(gateway, &r.NextHop.Ipv6.sin6_addr, 16);
    else memcpy(gateway, &r.NextHop.Ipv4.sin_addr, 4);
    *ifindex = r.InterfaceIndex;
    return 0;
}

/* ------------------------------------------------- through the router */
/* Windows has no rules for the packets of one program: here it is a route for
 * that one address. So only when nobody answers there: then nothing on this PC
 * reaches it the straight way, and nothing is taken from another program. */
#define GATE_METRIC 4771 /* how the routes of Elo are told from others */
static MIB_IPFORWARD_ROW2 gates[64];
static int ngates;
int gate_find(const struct ep *local, struct gate *g)
{
    MIB_UNICASTIPADDRESS_ROW a;
    uint32_t ip = 0, by;
    memset(g, 0, sizeof *g);
    if (!local->v6) memcpy(&ip, local->a, 4);
    if (!ip || route_to(0, &by, &g->card) || !by) return -1;
    InitializeUnicastIpAddressEntry(&a);
    a.InterfaceIndex = g->card, a.Address.si_family = AF_INET, a.Address.Ipv4.sin_addr.s_addr = ip;
    if (GetUnicastIpAddressEntry(&a) || !a.OnLinkPrefixLength || a.OnLinkPrefixLength > 32) return memset(g, 0, sizeof *g), -1;
    g->gw = ntohl(by), g->local = ntohl(ip), g->mask = ~0u << (32 - a.OnLinkPrefixLength);
    return 0;
}
int gate_set(const struct gate *g, uint32_t ip, uint16_t port, int on)
{
    int at = 0;
    (void)port;
    while (at < ngates && gates[at].DestinationPrefix.Prefix.Ipv4.sin_addr.s_addr != htonl(ip)) at++;
    if (!on) {
        if (at < ngates) DeleteIpForwardEntry2(&gates[at]), gates[at] = gates[--ngates];
        return 0;
    }
    if (at < ngates) return 0;
    MIB_IPNET_ROW2 who = {.InterfaceIndex = g->card};
    who.Address.si_family = AF_INET, who.Address.Ipv4.sin_addr.s_addr = htonl(ip);
    if (at == 64 || (!GetIpNetEntry2(&who) && who.State != NlnsUnreachable && who.State != NlnsIncomplete)) return -1;
    MIB_IPFORWARD_ROW2 r;
    InitializeIpForwardEntry(&r);
    r.InterfaceIndex = g->card, r.Metric = GATE_METRIC, r.Protocol = MIB_IPPROTO_NETMGMT;
    r.DestinationPrefix.PrefixLength = 32, r.DestinationPrefix.Prefix.si_family = r.NextHop.si_family = AF_INET;
    r.DestinationPrefix.Prefix.Ipv4.sin_addr.s_addr = htonl(ip), r.NextHop.Ipv4.sin_addr.s_addr = htonl(g->gw);
    if (CreateIpForwardEntry2(&r)) return -1; /* also when the person has one there */
    gates[ngates++] = r;
    return 0;
}
void gate_clear(void)
{
    MIB_IPFORWARD_TABLE2 *t;
    ngates = 0;
    if (GetIpForwardTable2(AF_INET, &t)) return;
    for (ULONG i = 0; i < t->NumEntries; i++)
        if (t->Table[i].DestinationPrefix.PrefixLength == 32 && t->Table[i].Metric == GATE_METRIC && t->Table[i].Protocol == MIB_IPPROTO_NETMGMT) DeleteIpForwardEntry2(&t->Table[i]);
    FreeMibTable(t);
}
