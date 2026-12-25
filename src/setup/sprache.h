/* Texte in zwei Sprachen: Deutsch auf deutschem Windows, sonst Englisch
 * (setup.cpp, --sprache de|en waehlt fest). */
#pragma once
extern bool g_englisch;
inline const wchar_t* T(const wchar_t* de, const wchar_t* en) { return g_englisch ? en : de; }
