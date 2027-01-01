/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#pragma once
#include <string>

// The programs people talk with. Who shares the sound of the PC can leave them
// out, so that nobody in a call there hears their own voice coming back.
// name: a program ("Discord.exe", "/opt/vesktop/vesktop"), what it calls itself
// ("WEBRTC VoiceEngine") or its id in Flatpak ("dev.vencord.Vesktop").
inline bool talk_app(std::string name)
{
    size_t cut = name.find_last_of("/\\");
    if (cut != std::string::npos) name.erase(0, cut + 1);
    for (char &c : name) if (c >= 'A' && c <= 'Z') c = char(c + 32);
    if (name.size() > 4 && !name.compare(name.size() - 4, 4, ".exe")) name.resize(name.size() - 4);
    if (name == "webrtc voiceengine" || name == "im.riot.riot" || name == "elo") return true;
    // an id: only its last part names the program
    size_t dots = 0;
    for (char c : name) dots += c == '.';
    if (dots >= 2 && name.find(' ') == std::string::npos) name.erase(0, name.rfind('.') + 1);
    // whatever follows is a flavour of the same one: discordcanary, ts3client_win64
    for (const char *k : {"discord", "vesktop", "vencord", "equibop", "legcord", "armcord", "webcord", "goofcord", "fluxer", "schildichat", "nheko", "neochat",
                          "fluffychat", "cinny", "teamspeak", "ts3client", "mumble", "telegram", "whatsapp", "ms-teams", "guilded"})
        if (!name.compare(0, std::string(k).size(), k)) return true;
    // words that other programs also start with
    for (const char *k : {"element", "fractal", "signal", "slack", "zoom", "teams", "skype", "jami"}) {
        size_t n = std::string(k).size();
        if (!name.compare(0, n, k) && (name.size() == n || name[n] == '-')) return true;
    }
    return false;
}
// Programs that play again what the others already play, over a virtual output:
// with them everything would come twice, and the voices of a call as well.
inline bool relay_app(std::string name)
{
    for (char &c : name) if (c >= 'A' && c <= 'Z') c = char(c + 32);
    for (const char *k : {"steelseriessonar", "voicemeeter", "fxsound", "nvidia broadcast", "wavelink", "audiorepeater"})
        if (!name.compare(0, std::string(k).size(), k)) return true;
    return false;
}
