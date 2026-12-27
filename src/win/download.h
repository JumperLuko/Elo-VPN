/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* download.h: how the window brings a new version, on Windows. In the program
 * itself and not with curl.exe: a program that starts another one, hidden, to
 * download an installer is what an antivirus looks for. It also takes the
 * proxy of Windows, and it knows when the antivirus stopped a file. */
#ifndef ELO_DOWNLOAD_H
#define ELO_DOWNLOAD_H
#include <windows.h>
#include <winhttp.h>

static bool elo_barred(DWORD e) { return e == ERROR_VIRUS_INFECTED || e == ERROR_VIRUS_DELETED; }
/* after a download that went well: can the file not be read any more, or is it gone? */
static bool elo_taken(const wchar_t *file)
{
    HANDLE f = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    DWORD e = f == INVALID_HANDLE_VALUE ? GetLastError() : 0;
    if (!e) CloseHandle(f);
    return elo_barred(e) || e == ERROR_FILE_NOT_FOUND;
}
/* Returns 0 or the error of Windows. Only https, also after a redirection
 * (WinHTTP refuses to leave it), unless plain, which is for the tests. */
static DWORD elo_download(const wchar_t *url, const wchar_t *file, bool plain, int seconds, ULONGLONG most)
{
    wchar_t host[256], where[2048];
    URL_COMPONENTS u{};
    u.dwStructSize = sizeof u, u.lpszHostName = host, u.dwHostNameLength = 256, u.lpszUrlPath = where, u.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url, 0, 0, &u)) return GetLastError();
    bool tls = u.nScheme == INTERNET_SCHEME_HTTPS;
    if (!tls && !plain) return ERROR_WINHTTP_UNRECOGNIZED_SCHEME;
    ULONGLONG end = GetTickCount64() + ULONGLONG(seconds) * 1000, got = 0;
    DWORD e = 0, code = 0, n = sizeof code;
    HANDLE f = INVALID_HANDLE_VALUE;
    HINTERNET s = WinHttpOpen(L"Elo", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (s) WinHttpSetTimeouts(s, 10000, 10000, 20000, 20000);
    HINTERNET c = s ? WinHttpConnect(s, host, u.nPort, 0) : nullptr;
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", where, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, tls ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    if (!r || !WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(r, nullptr) ||
        !WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &n, WINHTTP_NO_HEADER_INDEX)) e = GetLastError();
    else if (code != 200) e = ERROR_WINHTTP_INVALID_SERVER_RESPONSE;
    else if ((f = CreateFileW(file, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)) == INVALID_HANDLE_VALUE) e = GetLastError();
    else {
        static thread_local char b[65536];
        for (DWORD k = 0; !e; got += k) {
            if (!WinHttpReadData(r, b, sizeof b, &k)) e = GetLastError();
            else if (!k) break;
            else if (got + k > most) e = ERROR_FILE_TOO_LARGE;
            else if (GetTickCount64() > end) e = ERROR_WINHTTP_TIMEOUT;
            else if (!WriteFile(f, b, k, &n, nullptr)) e = GetLastError();
        }
        CloseHandle(f);
        if (e) DeleteFileW(file);
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return e;
}
#endif
