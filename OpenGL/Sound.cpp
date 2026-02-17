#include "Sound.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#include <atomic>
#include <iostream>
#include <string>
#include <algorithm>

static std::atomic<bool> g_playing(false);
static std::string g_alias = "bgmusic";

static bool ends_with_ci(const std::string& s, const char* pat)
{
    size_t n = strlen(pat);
    if (s.size() < n) return false;
    auto it = s.end() - n;
    for (size_t i = 0; i < n; ++i)
    {
        char a = *(it + i);
        char b = pat[i];
        if (tolower(a) != tolower(b)) return false;
    }
    return true;
}

void Sound::PlayBackground(const std::string& filePath)
{
    if (filePath.empty()) return;

    // If WAV -> use simple PlaySound API (keeps previous behavior)
    if (ends_with_ci(filePath, ".wav"))
    {
        BOOL ok = PlaySoundA(filePath.c_str(), NULL, SND_FILENAME | SND_ASYNC | SND_LOOP);
        if (!ok)
            std::cerr << "Sound: PlaySound failed for: " << filePath << std::endl;
        g_playing.store(ok != 0);
        return;
    }

    // For MP3 (and other common formats supported by MCI) attempt to use WinMM MCI interface
    // This allows playing .mp3 without additional libraries on Windows.
    // Note: mciSendString is best-effort; if system has no codec it will fail.
    char cmd[1024];
    // Close previous if any
    mciSendStringA(("stop " + g_alias).c_str(), NULL, 0, NULL);
    mciSendStringA(("close " + g_alias).c_str(), NULL, 0, NULL);

    // Open new device
    snprintf(cmd, sizeof(cmd), "open \"%s\" type mpegvideo alias %s", filePath.c_str(), g_alias.c_str());
    MCIERROR err = mciSendStringA(cmd, NULL, 0, NULL);
    if (err != 0)
    {
        std::cerr << "Sound: mciSendString open failed for: " << filePath << " (error " << err << ")\n";
        g_playing.store(false);
        return;
    }

    // Play with repeat
    snprintf(cmd, sizeof(cmd), "play %s repeat", g_alias.c_str());
    err = mciSendStringA(cmd, NULL, 0, NULL);
    if (err != 0)
    {
        std::cerr << "Sound: mciSendString play failed for: " << filePath << " (error " << err << ")\n";
        // close device if play failed
        mciSendStringA(("close " + g_alias).c_str(), NULL, 0, NULL);
        g_playing.store(false);
        return;
    }

    g_playing.store(true);
}

void Sound::StopBackground()
{
    // Stop and close any opened alias
    mciSendStringA(("stop " + g_alias).c_str(), NULL, 0, NULL);
    mciSendStringA(("close " + g_alias).c_str(), NULL, 0, NULL);
    // Also stop PlaySound fallback
    PlaySoundA(NULL, 0, 0);
    g_playing.store(false);
}

bool Sound::IsPlaying()
{
    return g_playing.load();
}

#else

// Fallback pro ne-Windows: no-op (nepøehraje zvuk)
#include <iostream>

void Sound::PlayBackground(const std::string& filePath)
{
    (void)filePath;
    std::cerr << "Sound::PlayBackground: not implemented on this platform.\n";
}

void Sound::StopBackground()
{
}

bool Sound::IsPlaying()
{
    return false;
}

#endif