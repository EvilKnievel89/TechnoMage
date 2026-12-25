/* Texte in fuenf Sprachen: wie Windows, sonst Englisch (setup.cpp;
 * --sprache de|en|fr|it|es waehlt fest). Deutsch und Englisch stehen an Ort und
 * Stelle, die uebrigen in texte.h. */
#pragma once
enum Sprache { DE, EN, FR, IT, ES };
extern Sprache g_sprache;
extern const wchar_t* const g_kuerzel[5];       /* de, en, fr, it, es */
const wchar_t* T(const wchar_t* de, const wchar_t* en);
