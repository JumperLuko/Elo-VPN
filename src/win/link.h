/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* link.h: how the programs of the person reach the service, on Windows. It
 * starts when somebody asks for it, as systemd does on Linux. */
#ifndef ELO_LINK_H
#define ELO_LINK_H
#include <windows.h>
#include <aclapi.h>
#define ELO_PIPE L"\\\\.\\pipe\\elo"
#define ELO_SERVICE L"elo"

/* Returns the pipe, for overlapped use, or INVALID_HANDLE_VALUE with the
 * reason in GetLastError(). The service only learns who is calling: it
 * cannot act in the name of the person. While the service is not running any
 * program could wait there in its place, so the pipe has to belong to the
 * system or to the administrators. */
static HANDLE elo_link(const wchar_t *name)
{
    HANDLE h = CreateFileW(name, GENERIC_READ | FILE_WRITE_DATA | FILE_WRITE_ATTRIBUTES, 0, 0, OPEN_EXISTING,
                           FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, 0);
    PSID who = 0;
    PSECURITY_DESCRIPTOR d = 0;
    if (h == INVALID_HANDLE_VALUE) return h;
    int ok = !GetSecurityInfo(h, SE_KERNEL_OBJECT, OWNER_SECURITY_INFORMATION, &who, 0, 0, 0, &d) && who &&
             (IsWellKnownSid(who, WinLocalSystemSid) || IsWellKnownSid(who, WinBuiltinAdministratorsSid));
    if (d) LocalFree(d);
    if (ok) return h;
    CloseHandle(h), SetLastError(ERROR_ACCESS_DENIED);
    return INVALID_HANDLE_VALUE;
}
/* 0, or the error of Windows */
static DWORD elo_start(void)
{
    DWORD e = 0;
    SC_HANDLE m = OpenSCManagerW(0, 0, SC_MANAGER_CONNECT), s = m ? OpenServiceW(m, ELO_SERVICE, SERVICE_START) : 0;
    if (!s || !StartServiceW(s, 0, 0)) e = GetLastError();
    if (s) CloseServiceHandle(s);
    if (m) CloseServiceHandle(m);
    return e == ERROR_SERVICE_ALREADY_RUNNING ? 0 : e;
}
#endif
