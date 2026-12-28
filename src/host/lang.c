/*
 * Sprache von Texten und Sprachausgabe (lang.h, NOTES "Sprache umstellen?").
 *
 * Belegt (Analyse 04.11.2026): FUN_0040f4a0 liest LANGUAGE aus TECHMAGE.CFG nach
 * 0x59DE18; die Tabelle 0x56217C (GER, ENG, FRA, ITA, SPA, NL) liefert den
 * Ordner fuer TXT\%s\GLOBALS.DLG (0x44C6C0) und TXT\%s\%s.DLG (0x44C9AE). Die
 * Sprachausgabe oeffnet FUN_0051b970 als SPC\%s.PCK (0x58055C) ohne Sprache.
 *
 * Belegt (25.12.2026): Der Dialog-, Questlog- und Startmenueschrift in den TPL
 * der SCREENFUN-CD fehlen alle Buchstaben mit Akzent; die TPL der
 * internationalen CDs haben sie. Fuer Franzoesisch, Italienisch und Spanisch
 * liegen diese gemeinsam in Gfx\Hi\Int, LSM.TPL in Gfx\Hi\<Sprache>. Die Bilder
 * darin sind dieselben, nur anders angeordnet. Sind sie da, nimmt sie deshalb
 * jede Sprache: So laesst sich im laufenden Spiel umschalten (tm_lang_switch),
 * ohne das Level neu zu laden.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lang.h"
#include "guest.h"
#include "port.h"
#include "hcom.h"
#include "plat.h"
#include "settings.h"
#include "menu.h"
#include "tasten.h"

#define LANG_VAR    0x0059DE18u   /* Sprache des Spiels (Index) */
#define LANG_DIRS   0x0056217Cu   /* char*[6]: GER, ENG, FRA, ITA, SPA, NL */

static char g_game[1024];
static int g_setting;               /* aus der TechnoMage.ini, geprueft */

/* Auswahl im Menue. Eine weitere Sprache braucht hier eine Zeile, eigene
 * Menuetexte (sonst englisch) und ihre Dateien (konverter/katalog/sprachen.json). */
static const struct {
    int id;                         /* Index in LANG_DIRS */
    const char* iso;                /* Kuerzel der Systemsprache */
    const char* ini;                /* Wert in der TechnoMage.ini */
    const char* name;               /* in der eigenen Sprache */
    const char* need[2];            /* ohne diese Dateien nicht waehlbar */
} k_lang[] = {
    { TM_LANG_GER, "de", "Deutsch", "Deutsch", { NULL, NULL } },
    { TM_LANG_ENG, "en", "Englisch", "English", { "Txt\\Eng\\globals.dlg", NULL } },
    { TM_LANG_FRA, "fr", "Franzoesisch", "Fran\xE7" "ais", { "Txt\\Fra\\globals.dlg", "Gfx\\Hi\\Int\\TM_SM.TPL" } },
    { TM_LANG_ITA, "it", "Italienisch", "Italiano", { "Txt\\Ita\\globals.dlg", "Gfx\\Hi\\Int\\TM_SM.TPL" } },
    { TM_LANG_SPA, "es", "Spanisch", "Espa\xF1ol", { "Txt\\Spa\\globals.dlg", "Gfx\\Hi\\Int\\TM_SM.TPL" } },
};
#define N_LANG ((int)(sizeof k_lang / sizeof k_lang[0]))
static int g_list[N_LANG], g_list_n;    /* vorhandene Sprachen, Index in k_lang */
static char* g_buf;                 /* 512 Byte im Gastspeicher */

static int game_file_exists(const char* rel) {
    char p[1100];
    snprintf(p, sizeof p, "%s\\%s", g_game, rel);
    FILE* f = tm_plat_fopen(p, "rb");
    if (f) fclose(f);
    return f != NULL;
}

/* Solange in der INI keine Sprache steht: die des Systems, sonst Englisch,
 * sonst Deutsch (Wunsch des Nutzers, 25.12.2026). Testhilfe TM_UI_SPRACHE=fr. */
static int system_lang(void) {
    const char* v = getenv("TM_UI_SPRACHE");
    if (!v) v = tm_plat_language();
    if (!*v) return TM_LANG_GER;
    for (int i = 0; i < g_list_n; i++)
        if (!strcmp(k_lang[g_list[i]].iso, v)) return k_lang[g_list[i]].id;
    return tm_lang_available(TM_LANG_ENG) ? TM_LANG_ENG : TM_LANG_GER;
}

void tm_lang_init(const char* game_dir) {
    snprintf(g_game, sizeof g_game, "%s", game_dir);
    g_list_n = 0;
    for (int i = 0; i < N_LANG; i++) {
        int ok = 1;
        for (int k = 0; k < 2; k++)
            if (k_lang[i].need[k] && !game_file_exists(k_lang[i].need[k])) ok = 0;
        if (ok) g_list[g_list_n++] = i;
    }
    char v[32];
    GetPrivateProfileStringA("Spiel", "Sprache", "", v, sizeof v, tm_settings_path());
    int want = tm_lang_parse(v);
    g_setting = !v[0] ? system_lang() : tm_lang_available(want) ? want : TM_LANG_GER;
    if (want > 0 && want != g_setting)
        fprintf(stderr, "[sprache] %s eingestellt, aber die Dateien dazu fehlen: Deutsch\n", v);
    fprintf(stderr, "[sprache] %s%s, vorhanden:", tm_lang_ini(g_setting), v[0] ? "" : " (nach der Systemsprache)");
    for (int i = 0; i < g_list_n; i++) fprintf(stderr, " %s", k_lang[g_list[i]].ini);
    fprintf(stderr, "\n");
    g_buf = hc_alloc(512);
}

void tm_lang_apply(void) { G32(LANG_VAR) = (uint32_t)g_setting; }

int tm_lang_current(void) { return (int)G32(LANG_VAR); }
int tm_lang_setting(void) { return g_setting; }

int tm_lang_available(int lang) {
    for (int i = 0; i < g_list_n; i++)
        if (k_lang[g_list[i]].id == lang) return 1;
    return 0;
}

int tm_lang_count(void) { return g_list_n; }
int tm_lang_at(int pos) { return pos >= 0 && pos < g_list_n ? k_lang[g_list[pos]].id : TM_LANG_GER; }

int tm_lang_pos(int lang) {
    for (int i = 0; i < g_list_n; i++)
        if (k_lang[g_list[i]].id == lang) return i;
    return 0;
}

static int find_lang(int lang) {
    for (int i = 0; i < N_LANG; i++)
        if (k_lang[i].id == lang) return i;
    return 0;
}

const char* tm_lang_ini(int lang) { return k_lang[find_lang(lang)].ini; }
const char* tm_lang_name(int lang) { return k_lang[find_lang(lang)].name; }

int tm_lang_parse(const char* v) {
    for (int i = 0; i < N_LANG; i++)
        if (!_stricmp(v, k_lang[i].ini) || !_stricmp(v, k_lang[i].name)) return k_lang[i].id;
    static const struct { const char* v; int id; } k[] = {
        { "Eng", TM_LANG_ENG }, { "Fra", TM_LANG_FRA }, { "Franz\xF6sisch", TM_LANG_FRA }, { "French", TM_LANG_FRA },
        { "Ita", TM_LANG_ITA }, { "Italian", TM_LANG_ITA }, { "Spa", TM_LANG_SPA }, { "Spanish", TM_LANG_SPA },
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++)
        if (!_stricmp(v, k[i].v)) return k[i].id;
    return -1;
}

/* Eigene Texte auf Franzoesisch, Italienisch und Spanisch, gesucht ueber den
 * deutschen Text (Windows-1252). Italienische Begriffe wie im Spiel
 * (Txt\Ita\globals.dlg, KFG_*, OPT_*). Was hier fehlt, erscheint englisch. */
static const struct { const char* de; const char* t[3]; } k_text[] = {
    { "Einstellungen",
      { "Param\xE8tres", "Impostazioni", "Ajustes" } },
    { "Anzeige",
      { "Affichage", "Schermo", "Pantalla" } },
    { "Ton",
      { "Son", "Audio", "Sonido" } },
    { "Steuerung",
      { "Commandes", "Comandi", "Controles" } },
    { "Spiel",
      { "Jeu", "Gioco", "Juego" } },
    { "Modus",
      { "Mode", "Modalit\xE0", "Modo" } },
    { "Aufl\xF6sung",
      { "R\xE9solution", "Risoluzione", "Resoluci\xF3n" } },
    { "Renderaufl\xF6sung",
      { "R\xE9solution de rendu", "Risoluzione di resa", "Resoluci\xF3n de render" } },
    { "Kantengl\xE4ttung",
      { "Anticr\xE9nelage", "Antialiasing", "Suavizado de bordes" } },
    { "FPS-Anzeige",
      { "Afficher les FPS", "Mostra FPS", "Mostrar FPS" } },
    { "Men\xFChintergrund",
      { "Arri\xE8re-plan du menu", "Sfondo del menu", "Fondo del men\xFA" } },
    { "Bild",
      { "Image", "Immagine", "Imagen" } },
    { "Akku-Anzeige",
      { "Afficher la batterie", "Mostra batteria", "Mostrar bater\xED" "a" } },
    { "Im Pausemen\xFC",
      { "En pause", "In pausa", "En pausa" } },
    { "Immer",
      { "Toujours", "Sempre", "Siempre" } },
    { "Akku",
      { "Batterie", "Batteria", "Bater\xED" "a" } },
    { "%d %%, l\xE4" "dt",
      { "%d %%, en charge", "%d %%, in carica", "%d %%, cargando" } },
    { "Vollbildfenster",
      { "Fen\xEAtre plein \xE9" "cran", "Finestra a tutto schermo", "Ventana completa" } },
    { "Fenster",
      { "Fen\xEAtre", "Finestra", "Ventana" } },
    { "Grafik",
      { "Graphismes", "Grafica", "Gr\xE1" "ficos" } },
    { "Retro",
      { "R\xE9tro", "Retro", "Retro" } },
    { "Modern",
      { "Moderne", "Moderna", "Moderno" } },
    { "Unbegrenzt",
      { "Illimit\xE9", "Illimitati", "Sin l\xEDmite" } },
    { "Helligkeit",
      { "Luminosit\xE9", "Luminosit\xE0", "Brillo" } },
    { "Ausgabe",
      { "Sortie", "Uscita", "Salida" } },
    { "Kopfh\xF6rer",
      { "Casque", "Cuffie", "Auriculares" } },
    { "Lautsprecher",
      { "Haut-parleurs", "Altoparlanti", "Altavoces" } },
    { "Ger\xE4usche",
      { "Effets", "Effetti", "Efectos" } },
    { "Musik",
      { "Musique", "Musica", "M\xFAsica" } },
    { "Sprachausgabe",
      { "Voix", "Parlato", "Voces" } },
    { "Sprache",
      { "Langue", "Lingua", "Idioma" } },
    { "Kamera per Mausrad",
      { "Cam\xE9ra \xE0 la molette", "Rotella: ruota visuale", "C\xE1mara con la rueda" } },
    { "Vibration",
      { "Vibration", "Vibrazione", "Vibraci\xF3n" } },
    { "Bluteffekte",
      { "Effets de sang", "Effetti di sangue", "Efectos de sangre" } },
    { "Keine",
      { "Aucun", "Nessuno", "Ninguno" } },
    { "Original",
      { "Original", "Originale", "Original" } },
    { "Mehr",
      { "Plus", "Di pi\xF9", "M\xE1s" } },
    { "Startvideos",
      { "Vid\xE9os de d\xE9marrage", "Video iniziali", "V\xED" "deos de inicio" } },
    { "Gilt ab dem n\xE4" "chsten Start",
      { "Au prochain d\xE9marrage", "Dal prossimo avvio", "Desde el pr\xF3ximo inicio" } },
    { "Aus",
      { "Non", "No", "No" } },
    { "An",
      { "Oui", "S\xEC", "S\xED" } },
    { "Zu sehen im Hauptmen\xFC",
      { "Visible dans le menu principal", "Visibile nel menu principale", "Visible en el men\xFA principal" } },
    { "Wirkt sofort",
      { "Effet imm\xE9" "diat", "Effetto immediato", "Efecto inmediato" } },
    { "Retro: 640 x 480 in 4:3, ohne Verbesserungen",
      { "R\xE9tro : 640 x 480 en 4:3, sans am\xE9liorations", "Retro: 640 x 480 in 4:3, senza miglioramenti", "Retro: 640 x 480 en 4:3, sin mejoras" } },
    { "Modern: Breitbild und alle Verbesserungen",
      { "Moderne : \xE9" "cran large et toutes les am\xE9liorations", "Moderna: schermo largo e tutti i miglioramenti", "Moderno: panor\xE1mico y con todas las mejoras" } },
    { "Speichern",
      { "Enregistrer", "Salva", "Guardar" } },
    { "Noch nicht gespeichert",
      { "Pas encore enregistr\xE9", "Non ancora salvato", "A\xFAn sin guardar" } },
    { "Gespeichert",
      { "Enregistr\xE9", "Salvato", "Guardado" } },
    { "Zur\xFC" "ck",
      { "Retour", "Indietro", "Volver" } },
    { "Aktion",
      { "Action", "Azione", "Acci\xF3n" } },
    { "Springen",
      { "Sauter", "Salta", "Saltar" } },
    { "Zauberspruch",
      { "Sort", "Formula magica", "Hechizo" } },
    { "Werkzeug",
      { "Outil", "Strumento", "Herramienta" } },
    { "Kamera links",
      { "Cam\xE9ra \xE0 gauche", "Visuale a sinistra", "C\xE1mara izquierda" } },
    { "Kamera rechts",
      { "Cam\xE9ra \xE0 droite", "Visuale a destra", "C\xE1mara derecha" } },
    { "Rucksack",
      { "Sac \xE0 dos", "Zaino", "Mochila" } },
    { "Karte",
      { "Carte", "Mappa", "Mapa" } },
    { "Questlog",
      { "Journal de qu\xEAtes", "Elenco incarichi", "Misiones" } },
    { "Laufen mit Maus",
      { "Marcher \xE0 la souris", "Correre col mouse", "Andar con rat\xF3n" } },
    { "Men\xFC",
      { "Menu", "Menu", "Men\xFA" } },
    { "Vorgaben wiederherstellen",
      { "R\xE9tablir les r\xE9glages par d\xE9" "faut", "Ripristina predefiniti", "Restablecer valores" } },
    { "Controller: Vorgaben wiederherstellen",
      { "Manette : r\xE9glages par d\xE9" "faut", "Controller: ripristina predefiniti", "Mando: restablecer valores" } },
    { "Neue Taste dr\xFC" "cken, Esc bricht ab",
      { "Appuyez sur la nouvelle touche, \xC9" "chap annule", "Premi il nuovo tasto, Esc annulla", "Pulsa la nueva tecla, Esc cancela" } },
    { "Eingabe dr\xFC" "cken, dann die neue Taste",
      { "Appuyez sur Entr\xE9" "e, puis sur la nouvelle touche", "Premi Invio, poi il nuovo tasto", "Pulsa Intro y luego la nueva tecla" } },
    { "Neuen Knopf dr\xFC" "cken, Steuerkreuz bricht ab",
      { "Appuyez sur le nouveau bouton, la croix annule", "Premi il nuovo pulsante, la croce direzionale annulla", "Pulsa el nuevo bot\xF3n, la cruceta cancela" } },
    { "Platz ausw\xE4hlen, dann den neuen Knopf dr\xFC" "cken",
      { "Choisissez une case, puis appuyez sur le nouveau bouton", "Scegli una casella, poi premi il nuovo pulsante", "Elige una casilla y pulsa el nuevo bot\xF3n" } },
    { "Diesen Knopf brauchen die Men\xFCs",
      { "Les menus ont besoin de ce bouton", "Questo pulsante serve per i menu", "Los men\xFAs necesitan este bot\xF3n" } },
    { "Knopf %d",
      { "Bouton %d", "Pulsante %d", "Bot\xF3n %d" } },
    { "Knopf ...",
      { "Bouton ...", "Pulsante ...", "Bot\xF3n ..." } },
    { "Taste ...",
      { "Touche ...", "Tasto ...", "Tecla ..." } },
    { "Maus links",
      { "Souris gauche", "Mouse sinistro", "Rat\xF3n izquierdo" } },
    { "Maus rechts",
      { "Souris droite", "Mouse destro", "Rat\xF3n derecho" } },
    { "Maus Mitte",
      { "Souris milieu", "Mouse centrale", "Rat\xF3n central" } },
    { "Strg links",
      { "Ctrl gauche", "Ctrl sinistro", "Ctrl izquierdo" } },
    { "Strg rechts",
      { "Ctrl droite", "Ctrl destro", "Ctrl derecho" } },
    { "Umschalt links",
      { "Maj gauche", "Maiusc sinistro", "May\xFAs izquierda" } },
    { "Umschalt rechts",
      { "Maj droite", "Maiusc destro", "May\xFAs derecha" } },
    { "Alt links",
      { "Alt gauche", "Alt sinistro", "Alt izquierdo" } },
    { "Alt Gr",
      { "Alt Gr", "Alt Gr", "Alt Gr" } },
    { "Leertaste",
      { "Espace", "Spazio", "Espacio" } },
    { "R\xFC" "cktaste",
      { "Retour arri\xE8re", "Backspace", "Retroceso" } },
    { "Feststelltaste",
      { "Verr. Maj", "Bloc Maiusc", "Bloq May\xFAs" } },
    { "Einfg",
      { "Inser", "Ins", "Insert" } },
    { "Entf",
      { "Suppr", "Canc", "Supr" } },
    { "Pos 1",
      { "D\xE9" "but", "Home", "Inicio" } },
    { "Ende",
      { "Fin", "Fine", "Fin" } },
    { "Bild auf",
      { "Page haut", "Pag su", "Re P\xE1g" } },
    { "Bild ab",
      { "Page bas", "Pag gi\xF9", "Av P\xE1g" } },
    { "Pfeil links",
      { "Fl\xE8" "che gauche", "Freccia sinistra", "Flecha izquierda" } },
    { "Pfeil rechts",
      { "Fl\xE8" "che droite", "Freccia destra", "Flecha derecha" } },
    { "Pfeil auf",
      { "Fl\xE8" "che haut", "Freccia su", "Flecha arriba" } },
    { "Pfeil ab",
      { "Fl\xE8" "che bas", "Freccia gi\xF9", "Flecha abajo" } },
    { "Num Eingabe",
      { "Entr\xE9" "e num.", "Num Invio", "Intro num." } },
    { "Num",
      { "Verr. num.", "Bloc Num", "Bloq Num" } },
    { "Pause",
      { "Pause", "Pausa", "Pausa" } },
    { "Rollen",
      { "Arr\xEAt d\xE9" "fil.", "Bloc Scorr", "Bloq Despl" } },
    { "Weiterspielen",
      { "Continuer", "Continua", "Continuar" } },
    { "Speichern und Laden",
      { "Sauvegarder et charger", "Salva e carica", "Guardar y cargar" } },
    { "Zum Hauptmen\xFC",
      { "Menu principal", "Menu principale", "Men\xFA principal" } },
    { "Neues Spiel",
      { "Nouvelle partie", "Nuova partita", "Nueva partida" } },
    { "Spiel laden",
      { "Charger une partie", "Carica partita", "Cargar partida" } },
    { "Spiel beenden",
      { "Quitter le jeu", "Esci dal gioco", "Salir del juego" } },
    { "Schnellspeichern",
      { "Sauvegarde rapide", "Salvataggio rapido", "Guardado r\xE1pido" } },
    { "Frei",
      { "Vide", "Vuoto", "Vac\xEDo" } },
    { "Zeit",
      { "Temps", "Tempo", "Tiempo" } },
    { "Leben",
      { "Sant\xE9", "Salute", "Salud" } },
    { "Mana",
      { "Mana", "Mana", "Man\xE1" } },
    { "Kein Spielstand",
      { "Aucune sauvegarde", "Nessun salvataggio", "Sin partida guardada" } },
    { "Laden? Ungespeichertes geht verloren.",
      { "Charger ? La progression non sauvegard\xE9" "e sera perdue.", "Caricare? I progressi non salvati andranno persi.", "\xBF" "Cargar? Se perder\xE1 el progreso no guardado." } },
    { "Spielstand \xFC" "berschreiben?",
      { "Remplacer la sauvegarde ?", "Sovrascrivere il salvataggio?", "\xBFSobrescribir la partida?" } },
    { "Spielstand l\xF6schen?",
      { "Supprimer la sauvegarde ?", "Eliminare il salvataggio?", "\xBF" "Eliminar la partida?" } },
    { "Laden fehlgeschlagen",
      { "\xC9" "chec du chargement", "Caricamento non riuscito", "Error al cargar" } },
    { "Speichern fehlgeschlagen",
      { "\xC9" "chec de la sauvegarde", "Salvataggio non riuscito", "Error al guardar" } },
    { "L\xF6schen fehlgeschlagen",
      { "\xC9" "chec de la suppression", "Eliminazione non riuscita", "Error al eliminar" } },
    { "Ja",
      { "Oui", "S\xEC", "S\xED" } },
    { "Nein",
      { "Non", "No", "No" } },
    { "Laden",
      { "Charger", "Carica", "Cargar" } },
    { "L\xF6schen",
      { "Supprimer", "Elimina", "Eliminar" } },
    { "Eingabe",
      { "Entr\xE9" "e", "Invio", "Intro" } },
    { "Ausw\xE4hlen",
      { "Choisir", "Seleziona", "Elegir" } },
    { "Tab",
      { "Tab", "Tab", "Tab" } },
    { "N\xE4" "chste Seite",
      { "Page suivante", "Pagina successiva", "P\xE1gina siguiente" } },
};

const char* tm_lang_text(const char* de, const char* en) {
    int lang = tm_lang_current();
    if (lang == TM_LANG_GER) return de;
    if (lang >= TM_LANG_FRA && lang <= TM_LANG_SPA)
        for (size_t i = 0; i < sizeof k_text / sizeof k_text[0]; i++)
            if (!strcmp(k_text[i].de, de)) return k_text[i].t[lang - TM_LANG_FRA];
    return en;
}

/* "SPC\<Datei>" (ohne weiteren Unterordner) -> "SPC\<Sprache>\<Datei>", wenn
 * die Datei dort liegt; Deutsch (0) bleibt. "GFX\HI\<Datei>" -> "GFX\HI\INT\"
 * in jeder Sprache, wenn es die Datei gibt (Schriften mit Akzenten), ausser
 * Deutsch und Englisch vorher "GFX\HI\<Sprache>\". */
void tm_lang_arg0(void) {
    uint32_t lang = G32(LANG_VAR);
    const char* p = GP(const char*, G32(g_esp + 4));
    if (getenv("TM_LANG_LOG")) fprintf(stderr, "[sprache] CreateFileA %s (Sprache %u)\n", p ? p : "-", lang);
    if (lang > 5 || !g_buf || !p) return;
    int gfx = !_strnicmp(p, "GFX", 3) && (p[3] == '\\' || p[3] == '/') &&
              !_strnicmp(p + 4, "HI", 2) && (p[6] == '\\' || p[6] == '/');
    if (!gfx && (!lang || _strnicmp(p, "SPC", 3) || (p[3] != '\\' && p[3] != '/'))) return;
    const char* name = p + (gfx ? 7 : 4);
    if (strchr(name, '\\') || strchr(name, '/')) return;
    const char* dir = GP(const char*, G32(LANG_DIRS + 4 * lang));
    if (!dir) return;
    char rel[512];
    snprintf(rel, sizeof rel, "%s\\%s\\%s", gfx ? "GFX\\HI" : "SPC", dir, name);
    if ((gfx && lang <= TM_LANG_ENG) || !game_file_exists(rel)) {
        if (!gfx) return;
        snprintf(rel, sizeof rel, "GFX\\HI\\INT\\%s", name);
        if (!game_file_exists(rel)) return;
    }
    snprintf(g_buf, 512, "%s", rel);
    G32(g_esp + 4) = GVA(g_buf);
    static int logged;
    if (logged++ < 8) fprintf(stderr, "[sprache] %s -> %s\n", p, g_buf);
}

/* ------------------------------------------------------------ Umschalten im laufenden Spiel */

/*
 * Texte (FUN_00417ad0 GLOBALS.DLG, FUN_00417bc0 <Level>.DLG): Datei = Laenge,
 * Anzahl, dann je Text Schluessel, 0, Text, 0. Im Speicher dazu eine Tabelle
 * mit einem Zeiger je Schluessel; FUN_00418210 sucht erst im Level, dann global.
 *
 * Hier zeigen Tabelle und Anzahl danach auf einen eigenen Speicher je Sprache.
 * Den Speicher des Spiels (0x59C620, 0x59C62C) laesst das stehen: Das Spiel gibt
 * ihn beim Levelwechsel selbst frei (FUN_00417740), und wer noch einen Zeiger
 * mitten in einen alten Text hat (laufender Dialog), liest weiter Gueltiges.
 * Texte, die das Spiel sich als Zeiger gemerkt hat (Questlog, Werte im
 * Inventar, ...), werden in seinen Daten gesucht und umgestellt. Ausgenommen
 * sind offene Dialogfenster: Sie merken sich auch, wie weit der Text schon
 * steht, und laufen deshalb in der alten Sprache zu Ende.
 */
#define LVL_TABLE   0x0059C61Cu     /* Zeiger auf die Tabelle; +8 (0x59C624) Anzahl */
#define GLOB_TABLE  0x0059C628u     /* ebenso, 0x59C630 */
#define LEVEL_NAME  0x00562158u     /* char*: Name des Levels in TXT\, SPC\ */
#define SPC_LOADED  0x007957F0u     /* Name der eingelesenen SPC-Tabelle (FUN_0051b970) */
#define KEY_NAMES   0x005621B4u     /* char*[6]: GERMAN, ENGLISH, ... */
#define DATA_START  0x00558000u     /* .data des Spiels */
#define DATA_END    0x014FDF88u
#define PICS_START  0x00B68740u     /* darin nur Texturseiten und Paletten (FUN_00429040) */
#define PICS_END    0x00F5B280u
#define DLG_START   0x0059C380u     /* offene Dialogfenster, 4 zu 0x48 Byte (FUN_00417ed0) */
#define DLG_END     0x0059C4A0u
#define MAX_TEXTS   4096

typedef struct { uint8_t* mem; uint32_t cap; } buf_t;
static buf_t g_txt[2][6];           /* 0 global, 1 Level; je Sprache */

typedef struct { uint32_t text, to; } move_t;
static move_t g_move[2 * MAX_TEXTS];

/* Datei lesen und Tabelle bauen: Adresse der Tabelle, *count Texte; 0 = Fehler. */
static uint32_t read_texts(int level, int lang, uint32_t* count) {
    char p[1300];
    const char* dir = GP(const char*, G32(LANG_DIRS + 4u * (uint32_t)lang));
    const char* name = level ? GP(const char*, G32(LEVEL_NAME)) : "GLOBALS";
    if (!dir || !name) return 0;
    snprintf(p, sizeof p, "%s\\TXT\\%s\\%s.DLG", g_game, dir, name);
    FILE* f = tm_plat_fopen(p, "rb");
    if (!f) return 0;
    uint32_t h[2], tab = 0;
    if (fread(h, 4, 2, f) != 2 || !h[0] || h[0] > 0x100000u || !h[1] || h[1] > MAX_TEXTS) goto out;
    buf_t* b = &g_txt[level][lang];
    uint32_t at = (h[0] + 1 + 3) & ~3u, need = at + 4 * h[1];
    if (b->cap < need) {            /* selten: der alte Speicher bleibt stehen, evtl. zeigt noch etwas darauf */
        uint8_t* m = hc_alloc(need + 0x8000);
        if (!m) goto out;
        b->mem = m;
        b->cap = need + 0x8000;
    }
    if (fread(b->mem, 1, h[0], f) != h[0]) goto out;
    b->mem[h[0]] = 0;
    uint32_t o = 0, base = GVA(b->mem);
    for (uint32_t i = 0; i < h[1]; i++) {
        if (o >= h[0]) goto out;
        G32(base + at + 4 * i) = base + o;
        for (int k = 0; k < 2; k++) o += (uint32_t)strlen((const char*)b->mem + o) + 1;
    }
    tab = base + at;
    *count = h[1];
out:
    fclose(f);
    return tab;
}

static uint32_t text_of(uint32_t key) { return key + (uint32_t)strlen(GP(const char*, key)) + 1; }

static uint32_t find_text(uint32_t tab, uint32_t n, const char* key) {
    for (uint32_t i = 0; i < n; i++)
        if (!strcmp(GP(const char*, G32(tab + 4 * i)), key)) return text_of(G32(tab + 4 * i));
    return 0;
}

static int by_text(const void* a, const void* b) {
    uint32_t x = ((const move_t*)a)->text, y = ((const move_t*)b)->text;
    return x < y ? -1 : x > y;
}

/* Tabelle austauschen; alter Text -> neuer Text nach g_move. */
static int swap_table(uint32_t var, uint32_t tab, uint32_t n, int moves) {
    uint32_t old = G32(var), cnt = G32(var + 8);
    for (uint32_t i = 0; old && i < cnt && moves < 2 * MAX_TEXTS; i++) {
        uint32_t key = G32(old + 4 * i), to = find_text(tab, n, GP(const char*, key));
        if (to) g_move[moves++] = (move_t){ text_of(key), to };
    }
    G32(var) = tab;
    G32(var + 8) = n;
    return moves;
}

static void move_pointers(int n) {
    int hits = 0, log = getenv("TM_LANG_LOG") != NULL;
    if (!n) return;
    qsort(g_move, (size_t)n, sizeof *g_move, by_text);
    uint32_t lo = g_move[0].text, hi = g_move[n - 1].text;
    for (uint32_t a = DATA_START; a < DATA_END; a += 4) {
        if (a == PICS_START) a = PICS_END;
        if (a == DLG_START) a = DLG_END;
        uint32_t v = G32(a);
        if (v < lo || v > hi) continue;
        move_t k = { v, 0 };
        const move_t* m = bsearch(&k, g_move, (size_t)n, sizeof *g_move, by_text);
        if (!m) continue;
        if (log) fprintf(stderr, "[sprache] 0x%06X: %.40s -> %.40s\n", a, GP(const char*, v), GP(const char*, m->to));
        G32(a) = m->to;
        hits++;
    }
    fprintf(stderr, "[sprache] %d Texte, %d gemerkte Zeiger umgestellt\n", n, hits);
}

int tm_lang_switch(int lang) {
    int from = tm_lang_current();
    if (lang == from) return 1;
    if (!tm_lang_available(lang) || from < 0 || from > 5) return 0;
    uint32_t gn = 0, ln = 0, lt = 0, gt = read_texts(0, lang, &gn);
    if (gt && G32(LVL_TABLE) && G32(LVL_TABLE + 8)) {
        lt = read_texts(1, lang, &ln);
        if (!lt) gt = 0;
    }
    if (!gt) {
        fprintf(stderr, "[sprache] %s: Texte nicht lesbar, bleibt bei %s\n", tm_lang_ini(lang), tm_lang_ini(from));
        return 0;
    }
    int n = swap_table(GLOB_TABLE, gt, gn, 0);
    if (lt) n = swap_table(LVL_TABLE, lt, ln, n);
    move_pointers(n);
    G32(LANG_VAR) = (uint32_t)lang;
    G8(SPC_LOADED) = 0;             /* Sprachausgabe: beim naechsten Satz neu oeffnen */
    uint32_t a = G32(KEY_NAMES + 4u * (uint32_t)from), b = G32(KEY_NAMES + 4u * (uint32_t)lang);
    if (a && b && strcmp(GP(const char*, a), GP(const char*, b))) tm_keys_reload(GP(const char*, b));
    fprintf(stderr, "[sprache] umgeschaltet: %s\n", tm_lang_ini(lang));
    return 1;
}
