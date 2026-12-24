#pragma once
/*
 * Nutzlast des Installationsprogramms: der Konverter (Python, Zig, Programm)
 * haengt gepackt hinten an der EXE, siehe paket.py, nutzlast().
 *
 *   [EXE][Block 0][Block 1]...[Verzeichnis][Fuss]
 *   Fuss (32 Byte):  "TMSETUP1", u64 Lage und u64 Laenge des Verzeichnisses,
 *                    u32 CRC-32 des Verzeichnisses (gepackt), u32 0
 *   Verzeichnis (gepackt): u32 Zahl der Dateien, je Datei u64 Laenge, u16 Laenge
 *                    des Namens, Name (UTF-8, mit /); u32 Zahl der Bloecke, je
 *                    Block u64 Lage, u32 gepackt, u32 entpackt, u32 CRC-32
 *                    (entpackt). Die Dateien liegen aneinandergereiht in den
 *                    Bloecken.
 * Gepackt wird mit LZMS (Windows Compression API, ab Windows 8).
 */
#include <windows.h>
#include <atomic>
#include <string>

struct Nutzlast {
    std::atomic<float> anteil{0};
    std::atomic<bool> halt{false};
    std::wstring fehler;            // leer: alles gut

    // true: die EXE enthaelt eine Nutzlast (oder ist beschaedigt)
    static bool vorhanden(const std::wstring& exe);
    bool entpacken(const std::wstring& exe, const std::wstring& ziel);
};
