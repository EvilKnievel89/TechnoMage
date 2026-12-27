#ifndef TM_FERN_H
#define TM_FERN_H

/* Figuren, Modelle und Lampensterne in der Ferne, nur gezeichnet (fern.c,
 * PLAN-Renderer.md Phase 7). TM_FERN=0 schaltet es ab, TM_FIGUREN=1 zaehlt.
 *
 * Lift-Patches: nach der Figurenschleife FUN_00457e10 (Thunk 0x401FF0) und
 * nach dem Zeichnen der Modelle FUN_00511d90 (Thunk 0x401721). */
void tm_fern_figures(void);
void tm_fern_models(void);

/* Was in diesem Bild gilt: 0 = nichts (Retro, Menueflug), 1 = alter Boden mit
 * groesserem Fenster: nur darin, mit dessen Ausblendung, 2 = neuer Boden: alles */
int tm_fern_mode(void);

#endif
