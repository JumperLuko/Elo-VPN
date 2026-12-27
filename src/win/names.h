/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* names.h: how the tray, the window and the installer of Windows find each
 * other. packaging/windows/setup.nsi has the class and the message too. */
#ifndef ELO_NAMES_H
#define ELO_NAMES_H
#define ELO_APP_ID L"Kxinha.Elo"
#define ELO_TRAY_CLASS L"EloTray"
#define ELO_MUTEX L"Local\\EloTray"
#define ELO_SHOW_EVENT L"Local\\EloShow"
#define ELO_QUIT_EVENT L"Local\\EloQuit"
#define ELO_BARRED 9 /* what "elod update" ends with when the antivirus stopped the new version */
#define WM_SHOW_ELO (WM_APP + 10)
#define WM_QUIT_ELO (WM_APP + 11)
#endif
