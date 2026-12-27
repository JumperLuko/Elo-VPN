// Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Which programs count as talk apps: t_talk
#include "../src/talk_apps.h"
#include <cstdio>
int main()
{
    int bad = 0;
    for (const char *n : {"Discord", "Discord.exe", "DiscordCanary.exe", "discord-ptb", "C:\\Users\\a\\AppData\\Local\\Discord\\app-1\\Discord.exe", "WEBRTC VoiceEngine", "vesktop", "vesktop.bin",
                          "dev.vencord.Vesktop", "com.discordapp.Discord", "Vencord", "Fluxer.exe", "fluxer", "Element", "Element.exe", "element-desktop", "im.riot.Riot", "org.gnome.Fractal", "nheko", "ts3client_win64.exe"})
        if (!talk_app(n)) bad++, printf("should be a talk app: %s\n", n);
    for (const char *n : {"", "Google Chrome", "chrome.exe", "Elemental.exe", "Element TD 2.exe", "Riot Client", "RiotClientServices.exe", "cs2", "spotify", "steam", "firefox", "Zoomed", "Signalis.exe", "electron", "wine64-preloader", "a.b"})
        if (talk_app(n)) bad++, printf("should not be a talk app: %s\n", n);
    for (const char *n : {"SteelSeriesSonar.exe", "voicemeeter8x64.exe", "Voicemeeter.exe", "FxSound.exe", "NVIDIA Broadcast.exe", "WaveLink.exe"})
        if (!relay_app(n)) bad++, printf("should be one that plays the others again: %s\n", n);
    for (const char *n : {"", "RobloxPlayerBeta.exe", "SteelSeriesGG.exe", "Spotify.exe", "wavosaur.exe", "nvidia share.exe"})
        if (relay_app(n)) bad++, printf("should not be one that plays the others again: %s\n", n);
    printf(bad ? "%d wrong\n" : "talk apps ok\n", bad);
    return !!bad;
}
