#pragma once

#include <string>

class Sound
{
public:
    // Spustí pøehrávání pozadní smyèky (asynchronnì). Oèekává WAV soubor (cesta k souboru).
    static void PlayBackground(const std::string& filePath);

    // Zastaví pøehrávání pozadní smyèky.
    static void StopBackground();

    // Vrací informaci (best-effort) zda je nìco pøehráváno (implementováno na Windows).
    static bool IsPlaying();
};