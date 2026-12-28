/*
 * Renderer-Kern auf OpenGL 3.3 core (Schritt 3 Grafik, NOTES "Schritt 3").
 *
 * Das Spiel zeichnet nur vorab transformierte Eckpunkte (XYZRHW, Bildpixel).
 * Der Vertex-Shader rechnet sie in Clip-Koordinaten zurueck: w = 1/rhw, damit
 * Texturen und Farben perspektivisch richtig interpoliert werden wie bei
 * Direct3D. Direct3D 7 legt Pixelmitten auf ganze Zahlen, OpenGL auf .5,
 * daher +0.5. Tiefe: z in [0,1] -> NDC 2z-1.
 * Bildzeile 0 (oben) liegt im Framebuffer-Objekt in GL-Zeile 0 (unten): So
 * zaehlen beide Systeme die Zeilen in dieselbe Richtung, und Pixel genau auf
 * waagrechten Kanten fallen wie bei Direct3D an dasselbe Dreieck (Vergleich
 * mit dgVoodoo: sonst eine Zeile Versatz an Kachelkanten). rgl_present dreht
 * das Bild bei der Ausgabe.
 * Gezeichnet wird in ein Framebuffer-Objekt in Spielaufloesung (Back Buffer);
 * rgl_present skaliert es seitenrichtig ins Fenster und wendet die
 * Gamma-Tabelle an. OpenGL-Typen und -Konstanten aus Khronos glcorearb.h.
 * Derselbe Kern laeuft auch auf OpenGL ES 3.0 (Android, Kleinrechner): g_es,
 * erkannt an GL_VERSION. Unterschiede: Kopf der Shader, glClearDepthf statt
 * glClearDepth, kein GL_BGRA (die Bytes gehen als RGBA hinein, die Textur
 * vertauscht beim Lesen), glReadPixels nur in RGBA, Punktgroesse im Shader.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <GL/glcorearb.h>
#include "rgl.h"

#define GLFUNCS(X) \
    X(PFNGLCLEARPROC, glClear) X(PFNGLCLEARCOLORPROC, glClearColor) \
    X(PFNGLVIEWPORTPROC, glViewport) X(PFNGLSCISSORPROC, glScissor) X(PFNGLENABLEPROC, glEnable) \
    X(PFNGLDISABLEPROC, glDisable) X(PFNGLBLENDFUNCPROC, glBlendFunc) X(PFNGLDEPTHFUNCPROC, glDepthFunc) \
    X(PFNGLDEPTHMASKPROC, glDepthMask) X(PFNGLDRAWARRAYSPROC, glDrawArrays) X(PFNGLTEXIMAGE2DPROC, glTexImage2D) \
    X(PFNGLTEXPARAMETERIPROC, glTexParameteri) X(PFNGLBINDTEXTUREPROC, glBindTexture) \
    X(PFNGLGENTEXTURESPROC, glGenTextures) X(PFNGLDELETETEXTURESPROC, glDeleteTextures) \
    X(PFNGLREADPIXELSPROC, glReadPixels) X(PFNGLPIXELSTOREIPROC, glPixelStorei) X(PFNGLGETERRORPROC, glGetError) \
    X(PFNGLGETSTRINGPROC, glGetString) X(PFNGLCOLORMASKPROC, glColorMask) \
    X(PFNGLCREATESHADERPROC, glCreateShader) X(PFNGLSHADERSOURCEPROC, glShaderSource) \
    X(PFNGLCOMPILESHADERPROC, glCompileShader) X(PFNGLGETSHADERIVPROC, glGetShaderiv) \
    X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) X(PFNGLCREATEPROGRAMPROC, glCreateProgram) \
    X(PFNGLATTACHSHADERPROC, glAttachShader) X(PFNGLLINKPROGRAMPROC, glLinkProgram) \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog) \
    X(PFNGLUSEPROGRAMPROC, glUseProgram) X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) \
    X(PFNGLUNIFORM1IPROC, glUniform1i) X(PFNGLUNIFORM1FPROC, glUniform1f) X(PFNGLUNIFORM2FPROC, glUniform2f) \
    X(PFNGLUNIFORM3FPROC, glUniform3f) X(PFNGLFINISHPROC, glFinish) \
    X(PFNGLUNIFORM3IPROC, glUniform3i) X(PFNGLUNIFORM4FPROC, glUniform4f) \
    X(PFNGLGENBUFFERSPROC, glGenBuffers) X(PFNGLBINDBUFFERPROC, glBindBuffer) X(PFNGLBUFFERDATAPROC, glBufferData) \
    X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays) X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
    X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, glDisableVertexAttribArray) X(PFNGLVERTEXATTRIB4FPROC, glVertexAttrib4f) \
    X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers) X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D) X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers) \
    X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer) X(PFNGLRENDERBUFFERSTORAGEPROC, glRenderbufferStorage) \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, glFramebufferRenderbuffer) \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus) X(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers) \
    X(PFNGLDELETERENDERBUFFERSPROC, glDeleteRenderbuffers) X(PFNGLACTIVETEXTUREPROC, glActiveTexture) \
    X(PFNGLDRAWELEMENTSPROC, glDrawElements) X(PFNGLUNIFORM4FVPROC, glUniform4fv) \
    X(PFNGLBLITFRAMEBUFFERPROC, glBlitFramebuffer) X(PFNGLGETINTEGERVPROC, glGetIntegerv) \
    X(PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC, glRenderbufferStorageMultisample) \
    X(PFNGLBLENDFUNCSEPARATEPROC, glBlendFuncSeparate)

#define DECL(t, n) static t p_##n;
GLFUNCS(DECL)
#undef DECL
/* Nur eine von beiden gibt es sicher: glClearDepth fehlt in OpenGL ES. */
static PFNGLCLEARDEPTHPROC p_glClearDepth;
static PFNGLCLEARDEPTHFPROC p_glClearDepthf;
static int g_es;                /* OpenGL ES 3 */
/* GL_EXT_multisampled_render_to_texture (registry.khronos.org), nur OpenGL ES: Die Abtastpunkte bleiben im
 * schnellen Speicher der Grafikkarte, in der Textur kommt gleich das gemittelte Bild an. */
typedef void (APIENTRYP texture_ms_t)(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level, GLsizei samples);
typedef void (APIENTRYP storage_ms_t)(GLenum target, GLsizei samples, GLenum format, GLsizei width, GLsizei height);
static texture_ms_t p_texture_ms;
static storage_ms_t p_storage_ms;
static PFNGLINVALIDATEFRAMEBUFFERPROC p_invalidate;

static int g_ready;
static GLuint g_prog[6], g_fprog, g_mvao[2], g_mvbo[2], g_mcbo, g_mibo, g_pprog, g_vao, g_pvao, g_vbo, g_cbo, g_fbo, g_color, g_depth, g_blit_tex, g_lut;
static GLuint g_ms_fbo, g_ms_color, g_ms_depth;     /* Zielbild mit mehreren Abtastpunkten (rgl_smooth) */
static int g_ms_now;                    /* bind_target: es wird gerade dorthin gezeichnet */
static int g_ms_tile;                   /* zeichnet mit WAY_TILE in g_color */
static int g_ms_dirty;                  /* neuer als g_color */
static int g_ms_bad;                    /* hat nicht geklappt, nicht weiter versuchen */
static int g_software;                  /* Mesa rechnet ohne Grafikkarte, siehe rgl_init */
int rgl_smooth, rgl_cover = 1, rgl_many, rgl_way;

/* Womit geglaettet wird. WAY_COPY: eigenes Zielbild, danach kopiert (PC). WAY_TILE: mit der Erweiterung in g_color
 * (OpenGL ES). WAY_FXAA: ohne sie, beim Ausgeben (rgl_present); dafuer steht im Alpha des Zielbilds, was Anzeige ist
 * und scharf bleiben soll (1) und was Welt (0). */
enum { WAY_NONE, WAY_COPY, WAY_TILE, WAY_FXAA };
static int way(void) {
    if (!g_es) return rgl_smooth && !g_ms_bad && !g_software ? WAY_COPY : WAY_NONE;
    if (rgl_smooth < 2) return WAY_NONE;
    if (rgl_way == 1) return g_ms_bad ? WAY_NONE : WAY_COPY;
    return p_texture_ms && !g_ms_bad && rgl_way != 2 ? WAY_TILE : WAY_FXAA;
}
static int g_fx;                        /* bind_target: WAY_FXAA */
static int g_edge;                      /* in diesem Bild sind erste Zeile und Spalte nur halb gedeckt, siehe u_edge */
int rgl_calm(void) { return g_es ? rgl_smooth > 1 : rgl_smooth || rgl_many; }
static int g_w, g_h;
static int g_win_w, g_win_h;             /* rgl_window */
static struct { GLint size, tex, hastex, c, a, tf, atest, aref, z, many, cover; } g_u[6];   /* [1] = rgl_depth an, [2] = Netz; ab 3 dasselbe fuer mehrere Abtastpunkte (OpenGL ES) */
static struct { GLint eye, m, depth, lens, clamp; } g_um[2];
static int g_dep;
static float g_per, g_near;
static struct { GLint src, lut, gamma, scale, edge; } g_up[2];    /* [1] = mit FXAA */

static const char* k_vs =
    "layout(location=0) in vec4 a_pos;\n"
    "layout(location=1) in vec4 a_col;\n"
    "layout(location=2) in vec2 a_uv;\n"
    "layout(location=3) in vec4 a_clamp;\n"   /* Texturbereich u0,v0,u1,v1 (rgl_draw_clamp) */
    "uniform vec2 u_size;\n"
    "RAND out vec4 v_col;\n"
    "RAND out vec2 v_uv;\n"
    "#ifdef VIELE\n"
    "out vec2 v_step;\n"
    "#endif\n"
    "flat out vec4 v_clamp;\n"
    "void main() {\n"
    "  float w = a_pos.w > 0.0 ? 1.0 / a_pos.w : 1.0;\n"
    "  vec2 n = vec2((a_pos.x + 0.5) * 2.0 / u_size.x - 1.0, (a_pos.y + 0.5) * 2.0 / u_size.y - 1.0);\n"
    "  gl_Position = vec4(n * w, (TIEFE * 2.0 - 1.0) * w, w);\n"
    "  PUNKT\n"
    "  v_col = a_col.bgra;\n"   /* D3DCOLOR 0xAARRGGBB liegt als B,G,R,A im Speicher */
    "  v_uv = a_uv;\n"
    "#ifdef VIELE\n"
    "  v_step = a_uv;\n"
    "#endif\n"
    "  v_clamp = a_clamp;\n"
    "}\n";

/* Eigenes Programm fuer rgl_depth; das andere bleibt, wie es war. u_z: per,
 * near, 1 = ganz hinten. Ab 256 Einheiten 1 - 240/Abstand, davor gerade. */
static const char* k_depth =
    "#define TIEFE tiefe(a_pos.z)\n"
    "uniform vec3 u_z;\n"
    "float tiefe(float z) {\n"
    "  if (u_z.z > 0.5) return 1.0;\n"
    "  float d = (z - u_z.y) * u_z.x, c = u_z.y * u_z.x;\n"
    "  return d >= 256.0 ? 1.0 - 240.0 / d : max(d + c, 0.0) * 0.0625 / (256.0 + c);\n"
    "}\n";
static const char* k_depth_old = "#define TIEFE a_pos.z\n";

/* Netz (rgl_mesh_draw): dieselbe Tiefe wie tiefe() ab 256 Einheiten. Davor
 * endet das Bild bei 240; so nah zeichnet boden.c nichts. */
static const char* k_mvs =
    "layout(location=0) in vec4 a_pos;\n"
    "layout(location=1) in vec4 a_col;\n"
    "layout(location=2) in vec2 a_uv;\n"
    "layout(location=3) in vec4 a_clamp;\n"
    "uniform vec2 u_size;\n"
    "uniform vec3 u_eye;\n"
    "uniform vec4 u_m[3];\n"
    "uniform vec4 u_depth;\n"
    "uniform vec3 u_lens;\n"
    "uniform int u_clamp;\n"
    "RAND out vec4 v_col;\n"
    "RAND out vec2 v_uv;\n"
    "#ifdef VIELE\n"
    "out vec2 v_step;\n"
    "#endif\n"
    "flat out vec4 v_clamp;\n"
    "void main() {\n"
    "  vec4 p = vec4(a_pos.xyz - u_eye, 1.0);\n"
    "  float w = dot(u_m[2], p), d = dot(u_depth, p) + a_pos.w;\n"
    "  vec2 q = vec2(dot(u_m[0], p), dot(u_m[1], p)) * u_lens.x + (u_lens.yz + 0.5) * w;\n"
    "  gl_Position = vec4(q * 2.0 / u_size - w, d >= 256.0 ? w - 480.0 * w / d : w - 480.0, w);\n"
    "  PUNKT\n"
    "  v_col = a_col.bgra;\n"
    "  v_uv = a_uv;\n"
    "#ifdef VIELE\n"
    "  v_step = a_uv;\n"
    "#endif\n"
    "  v_clamp = u_clamp != 0 ? a_clamp : vec4(-1e4, -1e4, 1e4, 1e4);\n"
    "}\n";

/* centroid: Am Rand eines Dreiecks liegt die Bildpunktmitte oft ausserhalb. Mit
 * mehreren Abtastpunkten wuerde dort ueber den Texturrand hinaus gelesen (helle
 * und dunkle Punkte an Flaechengrenzen). v_step ist dieselbe Stelle ohne das,
 * nur fuer die Schrittweite von Bildpunkt zu Bildpunkt.
 * u_many: Fallen mehrere Texel auf einen Bildpunkt, liest eine Probe nur einen
 * davon, und bei jeder Bewegung einen anderen (Flimmern). Das Mittel aus vier
 * Proben auf einem gedrehten Quadrat steht ruhiger; der Uebergang ab 1/2 Texel
 * ist weich. Keine Mipmaps: Die Bilder liegen dicht an dicht auf ungeraden
 * Stellen der Texturseiten, Stufen liefen ineinander (NOTES Phase 8).
 * u_cover: Alpha wird zum Anteil der Abtastpunkte, die zaehlen, auf einen
 * Bildpunkt Breite geschaerft; die Schwelle bleibt, wo der Alpha-Test sie hat.
 * OpenGL ES hat u_many (VIELE) nie und u_cover (DECKUNG) nur in den Programmen
 * fuer mehrere Abtastpunkte: Schon die abgeschalteten Zweige kosteten auf dem
 * Samsung A52s rund 10 % der Bilder (NOTES Phase 9). */
static const char* k_fs =
    "RAND in vec4 v_col;\n"
    "RAND in vec2 v_uv;\n"
    "#ifdef VIELE\n"
    "in vec2 v_step;\n"
    "#endif\n"
    "flat in vec4 v_clamp;\n"
    "out vec4 o;\n"
    "uniform sampler2D u_tex;\n"
    "uniform int u_hastex;\n"
    "uniform ivec3 u_c;\n"      /* Operation, Argument 1, Argument 2 (Codes aus rgl.h) */
    "uniform ivec3 u_a;\n"
    "uniform vec4 u_tf;\n"
    "uniform int u_atest;\n"
    "uniform float u_aref;\n"
    "uniform int u_many;\n"
    "uniform int u_cover;\n"
    "vec4 at(vec2 uv) { return textureLod(u_tex, clamp(uv, v_clamp.xy, v_clamp.zw), 0.0); }\n"
    "vec4 arg(int a, vec4 t) {\n"
    "  int s = a & 15;\n"
    "  vec4 r = s == 2 ? t : (s == 3 ? u_tf : v_col);\n"
    "  if ((a & 16) != 0) r = vec4(1.0) - r;\n"
    "  if ((a & 32) != 0) r = vec4(r.a);\n"
    "  return r;\n"
    "}\n"
    "vec4 op(int o, vec4 a1, vec4 a2) {\n"
    "  if (o == 1) return a1;\n"
    "  if (o == 2) return a2;\n"
    "  if (o == 3) return a1 * a2;\n"
    "  if (o == 4) return clamp(a1 * a2 * 2.0, 0.0, 1.0);\n"
    "  if (o == 5) return clamp(a1 * a2 * 4.0, 0.0, 1.0);\n"
    "  if (o == 6) return clamp(a1 + a2, 0.0, 1.0);\n"
    "  if (o == 7) return clamp(a1 + a2 - 0.5, 0.0, 1.0);\n"
    "  if (o == 8) return clamp(a1 - a2, 0.0, 1.0);\n"
    "  return v_col;\n"
    "}\n"
    "void main() {\n"
    "  vec4 t = u_hastex != 0 ? texture(u_tex, clamp(v_uv, v_clamp.xy, v_clamp.zw)) : vec4(1.0);\n"
    "#ifdef VIELE\n"
    "  if (u_many != 0) {\n"
    "    vec2 dx = dFdx(v_step), dy = dFdy(v_step);\n"
    "    vec2 size = vec2(textureSize(u_tex, 0));\n"
    "    float k = clamp(2.0 * max(length(dx * size), length(dy * size)) - 1.0, 0.0, 1.0);\n"
    "    dx *= k * 0.125;\n"
    "    dy *= k * 0.125;\n"
    "    if (k > 0.0) t = 0.25 * (at(v_uv - dx - 3.0 * dy) + at(v_uv + 3.0 * dx - dy) + at(v_uv + dx + 3.0 * dy) + at(v_uv - 3.0 * dx + dy));\n"
    "  }\n"
    "#endif\n"
    "  vec3 c = op(u_c.x, arg(u_c.y, t), arg(u_c.z, t)).rgb;\n"
    "  float a = op(u_a.x, arg(u_a.y, t), arg(u_a.z, t)).a;\n"
    "#ifdef DECKUNG\n"
    "  float wide = max(fwidth(a), 0.004);\n"
    "  if (u_cover != 0) {\n"
    "    a = clamp((a - u_aref / 255.0) / wide + 0.5, 0.0, 1.0);\n"
    "    if (a <= 0.0) discard;\n"
    "  } else\n"
    "#endif\n"
    "  if (u_atest != 0) {\n"
    "    float v = floor(a * 255.0 + 0.5);\n"
    "    bool p = u_atest == 1 ? false : u_atest == 2 ? v < u_aref : u_atest == 3 ? v == u_aref :\n"
    "             u_atest == 4 ? v <= u_aref : u_atest == 5 ? v > u_aref : u_atest == 6 ? v != u_aref : v >= u_aref;\n"
    "    if (!p) discard;\n"
    "  }\n"
    "  o = vec4(c, a);\n"
    "}\n";

/* Bildausgabe: Zielbild mit Gamma-Tabelle (256x1, je Kanal) */
static const char* k_pvs =
    "out vec2 v_uv;\n"
    "void main() {\n"
    "  vec2 p = vec2((gl_VertexID & 1) != 0 ? 1.0 : -1.0, (gl_VertexID & 2) != 0 ? 1.0 : -1.0);\n"
    "  v_uv = vec2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);\n"
    "  gl_Position = vec4(p, 0.0, 1.0);\n"
    "}\n";

static const char* k_pfs =
    "in vec2 v_uv;\n"
    "out vec4 o;\n"
    "uniform sampler2D u_src;\n"
    "uniform sampler2D u_lut;\n"
    "uniform int u_gamma;\n"
    "uniform float u_scale;\n"
    "uniform float u_edge;\n"
    /* FXAA nach Timothy Lottes, leichte Fassung: Helligkeit an den vier Ecken gibt
     * die Richtung der Kante, gemittelt wird hoechstens 2 Bildpunkte weit laengs. */
    "#ifdef WEICH\n"
    "vec3 get(vec2 uv) {\n"
    "  vec2 px = 1.0 / vec2(textureSize(u_src, 0));\n"
    "  vec4 m = texture(u_src, uv), a = texture(u_src, uv - px), b = texture(u_src, uv + vec2(px.x, -px.y));\n"
    "  vec4 c = texture(u_src, uv + vec2(-px.x, px.y)), d = texture(u_src, uv + px);\n"
    "  const vec3 g = vec3(0.299, 0.587, 0.114);\n"
    "  vec4 l = vec4(dot(a.rgb, g), dot(b.rgb, g), dot(c.rgb, g), dot(d.rgb, g));\n"
    "  float lm = dot(m.rgb, g), lo = min(lm, min(min(l.x, l.y), min(l.z, l.w))), hi = max(lm, max(max(l.x, l.y), max(l.z, l.w)));\n"
    "  float sharp = max(m.a, max(max(a.a, b.a), max(c.a, d.a)));\n"
    "  if (hi - lo < max(0.05, hi * 0.125) || sharp >= 1.0) return m.rgb;\n"
    "  vec2 dir = vec2(l.z + l.w - l.x - l.y, l.x + l.z - l.y - l.w);\n"
    "  float r = max((l.x + l.y + l.z + l.w) * 0.03125, 0.0078125);\n"
    "  dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + r), -4.0, 4.0) * px;\n"
    "  vec3 n = 0.5 * (texture(u_src, uv - dir / 6.0).rgb + texture(u_src, uv + dir / 6.0).rgb);\n"
    "  vec3 w = 0.5 * n + 0.25 * (texture(u_src, uv - dir * 0.5).rgb + texture(u_src, uv + dir * 0.5).rgb);\n"
    "  float lw = dot(w, g);\n"
    "  return mix(lw < lo || lw > hi ? n : w, m.rgb, sharp);\n"
    "}\n"
    "#else\n"
    "vec3 get(vec2 uv) { return texture(u_src, uv).rgb; }\n"
    "#endif\n"
    "void main() {\n"
    "  vec2 uv = v_uv;\n"
    /* Scharfe Bildpunkte: glatt nur auf der Breite eines Bildpunkts des Fensters
     * an ihren Kanten. So sind alle gleich gross, auch wenn die Vergroesserung
     * nicht aufgeht (480 -> 1080); geht sie auf, ist es genau "naechster Punkt". */
    "  if (u_scale > 0.0) {\n"
    "    vec2 size = vec2(textureSize(u_src, 0)), p = v_uv * size, f = fract(p) - 0.5;\n"
    "    float s = max(u_scale, 1.0), r = 0.5 - 0.5 / s;\n"
    "    uv = (floor(p) + 0.5 + (f - clamp(f, -r, r)) * s) / size;\n"
    "  }\n"
    /* Das Spiel schneidet alles bei 0 ab, der Mitte der ersten Spalte und Zeile. Mit mehreren
     * Abtastpunkten sind die nur halb gedeckt, zu sehen ist dort der Nachbar. */
    "  uv = max(uv, u_edge / vec2(textureSize(u_src, 0)));\n"
    "  vec3 c = get(uv);\n"
    "  if (u_gamma != 0) {\n"
    "    vec3 i = (floor(c * 255.0 + 0.5) + 0.5) / 256.0;\n"
    "    c = vec3(texture(u_lut, vec2(i.r, 0.5)).r, texture(u_lut, vec2(i.g, 0.5)).g, texture(u_lut, vec2(i.b, 0.5)).b);\n"
    "  }\n"
    "  o = vec4(c, 1.0);\n"
    "}\n";

/* In OpenGL ES ist die Punktgroesse ohne Zuweisung unbestimmt, im Kern-Profil
 * gilt glPointSize (1). */
static const char* k_head = "#version 330 core\n#define RAND centroid\n#define VIELE\n#define DECKUNG\n#define PUNKT\n";
#define HEAD_ES "#version 300 es\n#define PUNKT gl_PointSize = 1.0;\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n"
static const char* k_head_es = HEAD_ES "#define RAND\n";
static const char* k_head_ms = HEAD_ES "#define RAND centroid\n#define DECKUNG\n";
static const char* k_head_fx = HEAD_ES "#define WEICH\n";

static GLuint shader(GLenum type, const char* head, const char* more, const char* src) {
    GLuint s = p_glCreateShader(type);
    GLint ok = 0;
    const char* part[3] = { head, more, src };
    p_glShaderSource(s, 3, part, NULL);
    p_glCompileShader(s);
    p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        p_glGetShaderInfoLog(s, sizeof log, NULL, log);
        fprintf(stderr, "[gl] Shader-Fehler: %s\n", log);
    }
    return s;
}

static GLuint program(const char* head, const char* more, const char* vs, const char* fs) {
    GLuint p = p_glCreateProgram();
    GLint ok = 0;
    p_glAttachShader(p, shader(GL_VERTEX_SHADER, head, more, vs));
    p_glAttachShader(p, shader(GL_FRAGMENT_SHADER, head, "", fs));
    p_glLinkProgram(p);
    p_glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        p_glGetProgramInfoLog(p, sizeof log, NULL, log);
        fprintf(stderr, "[gl] Programm-Fehler: %s\n", log);
        return 0;
    }
    return p;
}

/* Die drei Programme zum Zeichnen ab k (0 oder 3) mit ihren Stellen */
static int draw_programs(int k, const char* head) {
    if (g_prog[k + 2]) return 1;
    g_prog[k] = program(head, k_depth_old, k_vs, k_fs);
    g_prog[k + 1] = program(head, k_depth, k_vs, k_fs);
    g_prog[k + 2] = program(head, "", k_mvs, k_fs);
    if (!g_prog[k] || !g_prog[k + 1] || !g_prog[k + 2]) return 0;
    for (int i = k; i < k + 3; i++) {
        g_u[i].size = p_glGetUniformLocation(g_prog[i], "u_size");
        g_u[i].tex = p_glGetUniformLocation(g_prog[i], "u_tex");
        g_u[i].hastex = p_glGetUniformLocation(g_prog[i], "u_hastex");
        g_u[i].c = p_glGetUniformLocation(g_prog[i], "u_c");
        g_u[i].a = p_glGetUniformLocation(g_prog[i], "u_a");
        g_u[i].tf = p_glGetUniformLocation(g_prog[i], "u_tf");
        g_u[i].atest = p_glGetUniformLocation(g_prog[i], "u_atest");
        g_u[i].aref = p_glGetUniformLocation(g_prog[i], "u_aref");
        g_u[i].z = p_glGetUniformLocation(g_prog[i], "u_z");
        g_u[i].many = p_glGetUniformLocation(g_prog[i], "u_many");
        g_u[i].cover = p_glGetUniformLocation(g_prog[i], "u_cover");
    }
    int j = k / 3;
    g_um[j].eye = p_glGetUniformLocation(g_prog[k + 2], "u_eye");
    g_um[j].m = p_glGetUniformLocation(g_prog[k + 2], "u_m");
    g_um[j].depth = p_glGetUniformLocation(g_prog[k + 2], "u_depth");
    g_um[j].lens = p_glGetUniformLocation(g_prog[k + 2], "u_lens");
    g_um[j].clamp = p_glGetUniformLocation(g_prog[k + 2], "u_clamp");
    return 1;
}

static GLuint show_program(int j, const char* head) {
    GLuint p = program(head, "", k_pvs, k_pfs);
    if (!p) return 0;
    g_up[j].src = p_glGetUniformLocation(p, "u_src");
    g_up[j].lut = p_glGetUniformLocation(p, "u_lut");
    g_up[j].gamma = p_glGetUniformLocation(p, "u_gamma");
    g_up[j].scale = p_glGetUniformLocation(p, "u_scale");
    g_up[j].edge = p_glGetUniformLocation(p, "u_edge");
    return p;
}

/* Name als ganzes Wort in der Liste des Treibers */
static int has_extension(const char* name) {
    const char* s = (const char*)p_glGetString(GL_EXTENSIONS);
    size_t n = strlen(name);
    for (; s && (s = strstr(s, name)); s += n)
        if (s[n] == ' ' || !s[n]) return 1;
    return 0;
}

int rgl_init(rgl_getproc_t gp) {
    int missing = 0;
#define LOAD(t, n) if (!(p_##n = (t)gp(#n))) { fprintf(stderr, "[gl] %s fehlt\n", #n); missing++; }
    GLFUNCS(LOAD)
#undef LOAD
    if (missing) return 0;
    const char* ver = (const char*)p_glGetString(GL_VERSION);
    g_es = ver && !strncmp(ver, "OpenGL ES", 9);
    if (g_es) p_glClearDepthf = (PFNGLCLEARDEPTHFPROC)gp("glClearDepthf");
    else p_glClearDepth = (PFNGLCLEARDEPTHPROC)gp("glClearDepth");
    if (!p_glClearDepth && !p_glClearDepthf) { fprintf(stderr, "[gl] glClearDepth fehlt\n"); return 0; }
    fprintf(stderr, "[gl] %s / %s / %s\n", (const char*)p_glGetString(GL_VENDOR), (const char*)p_glGetString(GL_RENDERER),
            (const char*)p_glGetString(GL_VERSION));
    /* Mesa ohne Grafikkarte: Nach glDisable(GL_MULTISAMPLE) stimmt dort die Tiefe nicht, in Figuren und
     * Gegenstaenden fehlen Teile (Mesa 25.0.7, x86_64 und ARM64). Ohne Glaettung ist es auch schneller. */
    if (!g_es && strstr((const char*)p_glGetString(GL_RENDERER), "llvmpipe")) g_software = 1;
    if (g_es) {
        p_invalidate = (PFNGLINVALIDATEFRAMEBUFFERPROC)gp("glInvalidateFramebuffer");
        if (has_extension("GL_EXT_multisampled_render_to_texture")) {
            p_storage_ms = (storage_ms_t)gp("glRenderbufferStorageMultisampleEXT");
            if (p_storage_ms) p_texture_ms = (texture_ms_t)gp("glFramebufferTexture2DMultisampleEXT");
        }
    }
    g_pprog = show_program(0, g_es ? k_head_es : k_head);
    if (!draw_programs(0, g_es ? k_head_es : k_head) || !g_pprog) return 0;
    p_glGenVertexArrays(1, &g_vao);
    p_glBindVertexArray(g_vao);
    p_glGenBuffers(1, &g_vbo);
    p_glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    p_glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(rgl_vertex), (void*)0);
    p_glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(rgl_vertex), (void*)16);
    p_glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(rgl_vertex), (void*)20);
    p_glEnableVertexAttribArray(0);
    p_glEnableVertexAttribArray(1);
    p_glEnableVertexAttribArray(2);
    /* Texturbereich je Eckpunkt (Kachelkanten, rgl_draw_clamp); ohne Feld
     * gilt der feste Wert: keine Begrenzung */
    p_glGenBuffers(1, &g_cbo);
    p_glBindBuffer(GL_ARRAY_BUFFER, g_cbo);
    p_glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    p_glVertexAttrib4f(3, -1e4f, -1e4f, 1e4f, 1e4f);
    p_glGenVertexArrays(2, g_mvao);
    p_glGenBuffers(2, g_mvbo);
    p_glGenBuffers(1, &g_mcbo);
    p_glGenBuffers(1, &g_mibo);
    for (int k = 0; k < 2; k++) {
        p_glBindVertexArray(g_mvao[k]);
        p_glBindBuffer(GL_ARRAY_BUFFER, g_mvbo[k]);
        p_glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(rgl_mesh_vertex), (void*)0);
        p_glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(rgl_mesh_vertex), (void*)16);
        p_glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(rgl_mesh_vertex), (void*)20);
        p_glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(rgl_mesh_vertex), (void*)28);
        for (GLuint i = 0; i < 4; i++) p_glEnableVertexAttribArray(i);
        if (!k) {                   /* Farben des festen Netzes: rgl_mesh_colors */
            p_glBindBuffer(GL_ARRAY_BUFFER, g_mcbo);
            p_glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, 4, (void*)0);
        }
        p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_mibo);   /* gehoert zum VAO */
    }
    p_glBindVertexArray(0);
    p_glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    p_glPixelStorei(GL_PACK_ALIGNMENT, 4);
    g_blit_tex = rgl_tex_new();
    p_glGenTextures(1, &g_lut);
    p_glGenVertexArrays(1, &g_pvao);   /* Bildausgabe: Eckpunkte aus gl_VertexID */
    g_ready = 1;
    return 1;
}

static void bind_target(void);
int rgl_ready(void) { return g_ready; }

/* ---- Kantenglaettung: ein zweites Zielbild mit 4 Abtastpunkten je Bildpunkt.
 * Ausgabe und Zuruecklesen nehmen g_color, resolve bringt es auf den Stand. */
static void ms_free(void) {
    if (!g_ms_fbo) return;
    p_glDeleteFramebuffers(1, &g_ms_fbo);
    if (g_ms_color) p_glDeleteRenderbuffers(1, &g_ms_color);
    p_glDeleteRenderbuffers(1, &g_ms_depth);
    g_ms_fbo = g_ms_color = 0;
    g_ms_dirty = 0;
}

static void copy_color(GLuint from, GLuint to) {
    p_glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
    p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, to);
    p_glBlitFramebuffer(0, 0, g_w, g_h, 0, 0, g_w, g_h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

static void resolve(void) {
    if (g_ms_fbo && g_ms_dirty && !g_ms_tile) copy_color(g_ms_fbo, g_fbo);
    g_ms_dirty = 0;
}

/* Zielbild mit Glaettung anlegen oder aufgeben; der Inhalt geht mit */
static int ms_ready(void) {
    int w = way(), tile = w == WAY_TILE;
    if (g_ms_fbo && (tile != g_ms_tile || (w != WAY_COPY && !tile))) {
        resolve();
        ms_free();
    }
    if (w != WAY_COPY && !tile) return 0;
    if (g_ms_fbo) return 1;
    GLint n = 0;
    p_glGetIntegerv(GL_MAX_SAMPLES, &n);    /* derselbe Wert wie MAX_SAMPLES_EXT */
    if (n > 4) n = 4;
    while (p_glGetError() != GL_NO_ERROR) {}
    int ok = n >= 2 && (!g_es || draw_programs(3, k_head_ms));
    g_ms_tile = tile;
    p_glGenFramebuffers(1, &g_ms_fbo);
    p_glGenRenderbuffers(1, &g_ms_depth);
    p_glBindRenderbuffer(GL_RENDERBUFFER, g_ms_depth);
    if (tile) {
        p_storage_ms(GL_RENDERBUFFER, n, GL_DEPTH_COMPONENT24, g_w, g_h);
        p_glBindFramebuffer(GL_FRAMEBUFFER, g_ms_fbo);
        p_texture_ms(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_color, 0, n);
    } else {
        p_glRenderbufferStorageMultisample(GL_RENDERBUFFER, n, GL_DEPTH_COMPONENT24, g_w, g_h);
        p_glGenRenderbuffers(1, &g_ms_color);
        p_glBindRenderbuffer(GL_RENDERBUFFER, g_ms_color);
        p_glRenderbufferStorageMultisample(GL_RENDERBUFFER, n, GL_RGBA8, g_w, g_h);
        p_glBindFramebuffer(GL_FRAMEBUFFER, g_ms_fbo);
        p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, g_ms_color);
    }
    p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g_ms_depth);
    if (!ok || p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE || p_glGetError() != GL_NO_ERROR) {
        fprintf(stderr, "[gl] keine Kantenglaettung (%d Abtastpunkte)\n", (int)n);
        ms_free();
        g_ms_bad = 1;
        return 0;
    }
    p_glDepthMask(GL_TRUE);
    if (g_es) p_glClearDepthf(1.0f);
    else p_glClearDepth(1.0);
    p_glClear(GL_DEPTH_BUFFER_BIT);
    if (!g_es) copy_color(g_fbo, g_ms_fbo);         /* in OpenGL ES nicht erlaubt, dort fehlt kurz der alte Inhalt */
    fprintf(stderr, "[gl] Kantenglaettung mit %d Abtastpunkten%s\n", (int)n, tile ? ", gleich in die Textur" : "");
    return 1;
}

/* ---- Bildanfang auf OpenGL ES mit Glaettung. Die Grafikkarte zeichnet kachelweise; was sie nicht ganz
 * loeschen darf, laedt sie vorher wieder, mit mehreren Abtastpunkten teuer (Samsung A52s, Canyon 88 statt 106
 * Bilder). Loeschbefehle vor dem ersten Zeichnen warten deshalb: Kommt die Welt, wird einmal alles geloescht.
 * Zu sehen ist das nicht: Sie beginnt mit dem Hintergrund, den das Spiel ueber das ganze Bild und ganz nach
 * hinten zeichnet (far_away; es loescht die Tiefe nicht selbst). Sonst (Menues, Videos, Ladebild) wird genau
 * das geloescht, was verlangt war. */
typedef struct { int x0, y0, x1, y1, color, depth; uint32_t argb; float z; } clear_t;
static clear_t g_wait[8];
static int g_nwait, g_fresh = 1;        /* 1 = seit der letzten Ausgabe nichts gezeichnet */
static int g_world_next;                /* gleich kommt der Hintergrund der Welt */
static void clear_now(const clear_t* c);

static void frame_start(void) {
    g_fresh = 0;
    p_glDisable(GL_SCISSOR_TEST);
    if (g_world_next && way() != WAY_NONE && g_es) {
        clear_t c = { 0, 0, g_w, g_h, 1, 1, 0, 1.0f };
        clear_now(&c);
    } else {
        if (g_fx) {                     /* alles auf Welt: Anzeige kommt mit den naechsten Befehlen dazu */
            p_glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
            p_glClearColor(0, 0, 0, 0);
            p_glClear(GL_COLOR_BUFFER_BIT);
            p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        }
        for (int i = 0; i < g_nwait; i++) clear_now(&g_wait[i]);
    }
    g_nwait = 0;
}

int rgl_target(int w, int h) {
    rgl_flush();
    if (!g_ready || w <= 0 || h <= 0) return 0;
    if (g_fbo && w == g_w && h == g_h) return 1;
    if (g_fbo) {
        ms_free();
        g_ms_bad = 0;
        p_glDeleteFramebuffers(1, &g_fbo);
        p_glDeleteTextures(1, &g_color);
        p_glDeleteRenderbuffers(1, &g_depth);
    }
    g_nwait = 0;
    g_w = w;
    g_h = h;
    p_glGenTextures(1, &g_color);
    p_glBindTexture(GL_TEXTURE_2D, g_color);
    p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, g_es ? GL_RGBA : GL_BGRA, GL_UNSIGNED_BYTE, NULL);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    p_glGenRenderbuffers(1, &g_depth);
    p_glBindRenderbuffer(GL_RENDERBUFFER, g_depth);
    p_glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    p_glGenFramebuffers(1, &g_fbo);
    p_glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_color, 0);
    p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g_depth);
    GLenum st = p_glCheckFramebufferStatus(GL_FRAMEBUFFER);
    fprintf(stderr, "[gl] Zielbild %dx%d %s\n", w, h, st == GL_FRAMEBUFFER_COMPLETE ? "ok" : "UNVOLLSTAENDIG");
    rgl_clear(0, 0, w, h, 1, 1, 0xFF000000u, 1.0f);
    return st == GL_FRAMEBUFFER_COMPLETE;
}

void rgl_target_size(int* w, int* h) {
    *w = g_win_w > 0 ? g_win_w : g_w;
    *h = g_win_w > 0 ? g_win_h : g_h;
}

unsigned rgl_tex_new(void) {
    rgl_flush();
    GLuint t = 0;
    if (!g_ready && !p_glGenTextures) return 0;
    p_glGenTextures(1, &t);
    p_glBindTexture(GL_TEXTURE_2D, t);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);   /* Direct3D: D3DTADDRESS_WRAP */
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    if (g_es) {                                     /* Daten sind BGRA, siehe rgl_tex_upload */
        p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_R, GL_BLUE);
        p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_B, GL_RED);
    }
    return t;
}

void rgl_tex_free(unsigned t) {
    rgl_flush();
    GLuint id = t;
    if (g_ready && t) p_glDeleteTextures(1, &id);
}

void rgl_tex_upload(unsigned t, int w, int h, const uint32_t* bgra) {
    rgl_flush();
    if (!g_ready || !t) return;
    p_glBindTexture(GL_TEXTURE_2D, t);
    p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, g_es ? GL_RGBA : GL_BGRA, GL_UNSIGNED_BYTE, bgra);
}

static const GLenum k_prim[] = { GL_POINTS, GL_LINES, GL_LINE_STRIP, GL_TRIANGLES, GL_TRIANGLE_STRIP, GL_TRIANGLE_FAN };
static const GLenum k_cmp[] = { GL_ALWAYS, GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL };
static const GLenum k_bf[] = { GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                               GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA_SATURATE };

void rgl_window(int w, int h) {
    rgl_flush();
    g_win_w = w;
    g_win_h = h;
    /* Alpha des Fensters bleibt 1, siehe rgl_present */
    p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, w > 0 ? GL_FALSE : GL_TRUE);
}

static void bind_target(void) {
    if (g_win_w > 0) {
        p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
        p_glViewport(0, 0, g_win_w, g_win_h);
        g_ms_now = g_fx = 0;
        return;
    }
    g_ms_now = g_ms_dirty = ms_ready();
    p_glBindFramebuffer(GL_FRAMEBUFFER, g_ms_now ? g_ms_fbo : g_fbo);
    p_glViewport(0, 0, g_w, g_h);
    g_fx = way() == WAY_FXAA;
    if (g_fresh) frame_start();
}

void rgl_draw(int prim, const rgl_vertex* v, int n, const rgl_state* s) {
    rgl_draw_clamp(prim, v, n, s, NULL);
}

/* Zeichenbefehle werden gesammelt und die Eckpunkte in einem Stueck hochgeladen
 * (rgl_flush): Ein eigener Puffer je Befehl kostete auf dem Samsung A52s rund
 * 30 us, ein grosser Puffer mit glMapBufferRange je Befehl sogar rund 1 ms. */
int rgl_queue = 1;

typedef struct {
    rgl_state s;
    int prim, first, n, clamp;
    int depth;                  /* rgl_depth, mit per und near_ */
    float per, near_;
} cmd_t;
static cmd_t* g_cmd;
static rgl_vertex* g_vert;
static float* g_vclamp;
static int g_ncmd, g_capcmd, g_nvert, g_capvert;

static void set_state(const cmd_t* c) {
    const rgl_state* s = &c->s;
    int m = c->depth + (g_es && g_ms_now ? 3 : 0);
    p_glUseProgram(g_prog[m]);
    if (c->depth) p_glUniform3f(g_u[m].z, c->per, c->near_, s->far_away ? 1.0f : 0.0f);
    p_glUniform2f(g_u[m].size, (float)(g_win_w > 0 ? g_win_w : g_w), (float)(g_win_w > 0 ? g_win_h : g_h));
    p_glActiveTexture(GL_TEXTURE0);
    p_glUniform1i(g_u[m].tex, 0);
    if (s->tex) {
        p_glBindTexture(GL_TEXTURE_2D, s->tex);
        p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, s->linear_mag ? GL_LINEAR : GL_NEAREST);
        p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, s->linear_min ? GL_LINEAR : GL_NEAREST);
    }
    p_glUniform1i(g_u[m].hastex, s->tex != 0);
    p_glUniform3i(g_u[m].c, s->cop, s->carg1, s->carg2);
    p_glUniform3i(g_u[m].a, s->aop, s->aarg1, s->aarg2);
    p_glUniform4f(g_u[m].tf, ((s->tfactor >> 16) & 255) / 255.0f, ((s->tfactor >> 8) & 255) / 255.0f,
                  (s->tfactor & 255) / 255.0f, (s->tfactor >> 24) / 255.0f);
    p_glUniform1i(g_u[m].atest, s->atest ? (s->afunc == RGL_CMP_ALWAYS ? 0 : s->afunc) : 0);
    p_glUniform1f(g_u[m].aref, (float)s->aref);
    p_glUniform1i(g_u[m].many, rgl_many && !g_es && s->world && s->tex && s->linear_min);
    /* Ohne world gilt die Bildpunktmitte fuer alle Abtastpunkte: Schrift und
     * Anzeige bleiben Punkt fuer Punkt gleich, und der Hintergrund deckt auch
     * die erste Zeile und Spalte ganz (seine Kanten gehen durch deren Mitte) */
    int cover = g_ms_now && rgl_cover && s->world && s->tex && !s->blend && s->atest && (s->afunc == RGL_CMP_GEQUAL || s->afunc == RGL_CMP_GREATER);
    p_glUniform1i(g_u[m].cover, cover);
    if (g_ms_now) {
        g_edge |= g_es || s->world;
        /* fehlt in OpenGL ES */
        if (s->world && !g_es) p_glEnable(GL_MULTISAMPLE);
        else if (!g_es) p_glDisable(GL_MULTISAMPLE);
        if (cover) p_glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
        else p_glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    }
    if (s->zenable) {
        p_glEnable(GL_DEPTH_TEST);
        p_glDepthFunc(k_cmp[s->zfunc & 7]);
    } else {
        p_glDisable(GL_DEPTH_TEST);
    }
    p_glDepthMask(s->zwrite ? GL_TRUE : GL_FALSE);
    if (s->blend) {
        p_glEnable(GL_BLEND);
        if (g_fx) p_glBlendFuncSeparate(k_bf[s->src % 11], k_bf[s->dst % 11], GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        else p_glBlendFunc(k_bf[s->src % 11], k_bf[s->dst % 11]);
    } else {
        p_glDisable(GL_BLEND);
    }
    if (g_fx) p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, s->world || s->far_away ? GL_FALSE : GL_TRUE);
}

void rgl_flush(void) {
    int clamp = -1, any = 0;
    if (!g_ncmd) return;
    for (int i = 0; i < g_ncmd && g_fresh && !g_world_next; i++) g_world_next = g_cmd[i].s.far_away && g_cmd[i].s.zwrite && !g_cmd[i].s.blend;
    bind_target();
    g_world_next = 0;
    p_glBindVertexArray(g_vao);
    for (int i = 0; i < g_ncmd; i++) any |= g_cmd[i].clamp;
    if (any) {
        p_glBindBuffer(GL_ARRAY_BUFFER, g_cbo);
        p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)g_nvert * 4 * sizeof(float), g_vclamp, GL_STREAM_DRAW);
    }
    p_glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)g_nvert * sizeof *g_vert, g_vert, GL_STREAM_DRAW);
    for (int i = 0; i < g_ncmd; i++) {
        const cmd_t* c = &g_cmd[i];
        if (c->clamp != clamp) {
            clamp = c->clamp;
            if (clamp) p_glEnableVertexAttribArray(3);
            else p_glDisableVertexAttribArray(3);
        }
        set_state(c);
        p_glDrawArrays(k_prim[c->prim], c->first, c->n);
    }
    if (g_fx) p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    g_ncmd = g_nvert = 0;
}

void rgl_draw_clamp(int prim, const rgl_vertex* v, int n, const rgl_state* s, const float* clamp) {
    if (!g_ready || !g_fbo || n <= 0 || prim < 0 || prim > RGL_TRIANGLE_FAN) return;
    if (g_ncmd == g_capcmd) {
        int cap = g_capcmd ? g_capcmd * 2 : 512;
        cmd_t* q = realloc(g_cmd, cap * sizeof *q);
        if (!q) return;
        g_cmd = q;
        g_capcmd = cap;
    }
    if (g_nvert + n > g_capvert) {
        int cap = (g_nvert + n) * 2;
        rgl_vertex* q = realloc(g_vert, cap * sizeof *q);
        if (q) g_vert = q;
        float* f = realloc(g_vclamp, cap * 4 * sizeof *f);
        if (f) g_vclamp = f;
        if (!q || !f) return;
        g_capvert = cap;
    }
    cmd_t* c = &g_cmd[g_ncmd++];
    c->s = *s;
    c->prim = prim;
    c->first = g_nvert;
    c->n = n;
    c->clamp = clamp != NULL;
    /* Zeichnen ohne Tiefe (Videos, Menues im Fenster) braucht nur ein z im Bild */
    c->depth = g_dep && s->zenable;
    c->per = g_per;
    c->near_ = g_near;
    memcpy(g_vert + g_nvert, v, n * sizeof *v);
    if (clamp) memcpy(g_vclamp + g_nvert * 4, clamp, n * 4 * sizeof *clamp);
    g_nvert += n;
    if (!rgl_queue) rgl_flush();
}

void rgl_mesh_upload(const rgl_mesh_vertex* v, int n) {
    rgl_flush();
    if (!g_ready) return;
    p_glBindBuffer(GL_ARRAY_BUFFER, g_mvbo[0]);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)n * sizeof *v, v, GL_STATIC_DRAW);
}

void rgl_mesh_colors(const uint32_t* c, int n) {
    rgl_flush();
    if (!g_ready) return;
    p_glBindBuffer(GL_ARRAY_BUFFER, g_mcbo);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)n * sizeof *c, c, GL_DYNAMIC_DRAW);
}

void rgl_mesh_frame(const uint32_t* index, int n, const rgl_mesh_vertex* moving, int m) {
    rgl_flush();
    if (!g_ready || n <= 0) return;
    p_glBindVertexArray(g_mvao[0]);
    p_glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)n * sizeof *index, index, GL_STREAM_DRAW);
    if (m <= 0) return;
    p_glBindBuffer(GL_ARRAY_BUFFER, g_mvbo[1]);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)m * sizeof *moving, moving, GL_STREAM_DRAW);
}

void rgl_mesh_draw(const rgl_mesh_view* v, const rgl_mesh_part* part, int parts) {
    rgl_flush();
    if (!g_ready || !g_fbo || parts <= 0) return;
    float m[12];
    for (int r = 0; r < 3; r++) {
        for (int k = 0; k < 3; k++) m[4 * r + k] = v->m[3 * r + k];
        m[4 * r + 3] = v->t[r];
    }
    bind_target();
    int j = g_es && g_ms_now;
    p_glUseProgram(g_prog[3 * j + 2]);
    p_glUniform3f(g_um[j].eye, v->eye[0], v->eye[1], v->eye[2]);
    p_glUniform4fv(g_um[j].m, 3, m);
    p_glUniform4fv(g_um[j].depth, 1, v->depth);
    p_glUniform3f(g_um[j].lens, v->scale, v->cx, v->cy);
    p_glUniform1i(g_um[j].clamp, v->clamp);
    for (int i = 0; i < parts; i++) {
        cmd_t c;
        memset(&c, 0, sizeof c);
        c.s = part[i].s;
        c.s.world = 1;
        c.depth = 2;
        set_state(&c);
        p_glBindVertexArray(g_mvao[part[i].moving != 0]);
        p_glDrawElements(GL_TRIANGLES, part[i].n, GL_UNSIGNED_INT, (void*)((size_t)part[i].first * sizeof(uint32_t)));
    }
    if (g_fx) p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

void rgl_depth(int on, float per, float near_) {
    g_dep = on;
    g_per = per;
    g_near = near_;
}

void rgl_finish(void) { rgl_flush(); if (g_ready) p_glFinish(); }

static void clear_now(const clear_t* c) {
    int part = c->x0 > 0 || c->y0 > 0 || c->x1 < g_w || c->y1 < g_h;
    GLbitfield m = 0;
    bind_target();
    if (part || !g_es) {
        p_glEnable(GL_SCISSOR_TEST);
        p_glScissor(c->x0, c->y0, c->x1 - c->x0, c->y1 - c->y0);
    }
    if (c->color) {
        p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        p_glClearColor(((c->argb >> 16) & 255) / 255.0f, ((c->argb >> 8) & 255) / 255.0f, (c->argb & 255) / 255.0f,
                       g_fx ? 0.0f : (c->argb >> 24) / 255.0f);
        m |= GL_COLOR_BUFFER_BIT;
    }
    if (c->depth) {
        p_glDepthMask(GL_TRUE);
        if (g_es) p_glClearDepthf(c->z);
        else p_glClearDepth(c->z);
        m |= GL_DEPTH_BUFFER_BIT;
    }
    p_glClear(m);
    p_glDisable(GL_SCISSOR_TEST);
}

void rgl_clear(int x0, int y0, int x1, int y1, int color, int depth, uint32_t argb, float z) {
    rgl_flush();
    if (!g_ready || !g_fbo) return;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > g_w) x1 = g_w;
    if (y1 > g_h) y1 = g_h;
    if (x1 <= x0 || y1 <= y0) return;
    clear_t c = { x0, y0, x1, y1, color, depth, argb, z };
    if (g_es && way() != WAY_NONE && g_fresh && g_win_w <= 0 && g_nwait < 8) g_wait[g_nwait++] = c;
    else clear_now(&c);
}

/* Bild aus dem Speicher ins Zielbild (DirectDraw-Blt aus einer Offscreen-
 * Surface, z. B. Videos): als Textur ueber ein Rechteck aus zwei Dreiecken. */
void rgl_blit(const uint32_t* bgra, int sw, int sh, const int src[4], const int dst[4], int linear) {
    rgl_flush();
    if (!g_ready || !g_fbo) return;
    rgl_tex_upload(g_blit_tex, sw, sh, bgra);
    float u0 = (float)src[0] / sw, v0 = (float)src[1] / sh, u1 = (float)src[2] / sw, v1 = (float)src[3] / sh;
    float x0 = dst[0] - 0.5f, y0 = dst[1] - 0.5f, x1 = dst[2] - 0.5f, y1 = dst[3] - 0.5f;
    rgl_vertex q[6] = {
        { x0, y0, 0, 1, 0xFFFFFFFFu, u0, v0 }, { x1, y0, 0, 1, 0xFFFFFFFFu, u1, v0 }, { x0, y1, 0, 1, 0xFFFFFFFFu, u0, v1 },
        { x1, y0, 0, 1, 0xFFFFFFFFu, u1, v0 }, { x1, y1, 0, 1, 0xFFFFFFFFu, u1, v1 }, { x0, y1, 0, 1, 0xFFFFFFFFu, u0, v1 },
    };
    rgl_state s;
    memset(&s, 0, sizeof s);
    s.tex = g_blit_tex;
    s.linear_mag = s.linear_min = linear;
    s.cop = s.aop = RGL_OP_ARG1;
    s.carg1 = s.aarg1 = RGL_ARG_TEXTURE;
    p_glBindTexture(GL_TEXTURE_2D, g_blit_tex);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    rgl_draw(RGL_TRIANGLES, q, 6, &s);
}

void rgl_read(uint32_t* out, int pitch_px) {
    rgl_flush();
    if (!g_ready || !g_fbo) return;
    uint32_t* tmp = malloc((size_t)g_w * g_h * 4);
    if (!tmp) return;
    if (g_nwait) bind_target();
    ms_ready();
    resolve();
    p_glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    p_glReadPixels(0, 0, g_w, g_h, g_es ? GL_RGBA : GL_BGRA, GL_UNSIGNED_BYTE, tmp);
    if (g_es)
        for (size_t i = 0, n = (size_t)g_w * g_h; i < n; i++)
            tmp[i] = (tmp[i] & 0xFF00FF00u) | (tmp[i] >> 16 & 0xFFu) | (tmp[i] & 0xFFu) << 16;
    for (int y = 0; y < g_h; y++)
        memcpy(out + (size_t)y * pitch_px, tmp + (size_t)y * g_w, (size_t)g_w * 4);
    free(tmp);
}

void rgl_read_window(unsigned char* rgb, int w, int h) {
    rgl_flush();
    if (!g_ready) return;
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (g_es) {
        unsigned char* q = malloc((size_t)w * h * 4);
        if (!q) return;
        p_glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, q);
        for (size_t i = 0, n = (size_t)w * h; i < n; i++) memcpy(rgb + i * 3, q + i * 4, 3);
        free(q);
        return;
    }
    p_glPixelStorei(GL_PACK_ALIGNMENT, 1);
    p_glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    p_glPixelStorei(GL_PACK_ALIGNMENT, 4);
}

void rgl_present(int win_w, int win_h, const uint8_t* gamma, int pixels, int vp[4]) {
    rgl_flush();
    if (!g_ready || !g_fbo || win_w <= 0 || win_h <= 0) return;
    if (g_nwait) bind_target();
    int many = ms_ready();
    if (g_es && way() != WAY_NONE && p_invalidate) {    /* die Tiefe braucht nach dem Bild niemand mehr */
        const GLenum d = GL_DEPTH_ATTACHMENT;
        p_glBindFramebuffer(GL_FRAMEBUFFER, g_ms_fbo ? g_ms_fbo : g_fbo);
        p_invalidate(GL_FRAMEBUFFER, 1, &d);
    }
    resolve();
    int fx = way() == WAY_FXAA && !pixels;
    if (fx && !g_fprog && !(g_fprog = show_program(1, k_head_fx))) fx = 0;
    /* seitenrichtig einpassen, mittig */
    int w = win_w, h = (int)((long long)win_w * g_h / g_w);
    if (h > win_h) { h = win_h; w = (int)((long long)win_h * g_w / g_h); }
    int x = (win_w - w) / 2, y = (win_h - h) / 2;
    vp[0] = x; vp[1] = y; vp[2] = w; vp[3] = h;
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    p_glViewport(0, 0, win_w, win_h);
    p_glDisable(GL_SCISSOR_TEST);
    p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    p_glClearColor(0, 0, 0, 1);
    p_glClear(GL_COLOR_BUFFER_BIT);
    p_glViewport(x, win_h - y - h, w, h);
    p_glDisable(GL_DEPTH_TEST);
    p_glDisable(GL_BLEND);
    p_glUseProgram(fx ? g_fprog : g_pprog);
    p_glActiveTexture(GL_TEXTURE1);
    p_glBindTexture(GL_TEXTURE_2D, g_lut);
    if (gamma) {
        uint8_t rgb[256 * 3];
        for (int i = 0; i < 256; i++) {
            rgb[i * 3] = gamma[i];
            rgb[i * 3 + 1] = gamma[256 + i];
            rgb[i * 3 + 2] = gamma[512 + i];
        }
        p_glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 256, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb);
        p_glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    p_glUniform1i(g_up[fx].lut, 1);
    p_glUniform1i(g_up[fx].gamma, gamma != NULL);
    p_glUniform1f(g_up[fx].scale, pixels ? (float)w / (float)g_w : 0.0f);
    p_glActiveTexture(GL_TEXTURE0);
    p_glBindTexture(GL_TEXTURE_2D, g_color);
    p_glUniform1i(g_up[fx].src, 0);
    p_glUniform1f(g_up[fx].edge, many && g_edge ? 1.5f : 0.0f);
    p_glBindVertexArray(g_pvao);
    /* Alpha des Fensters bleibt 1 (Clear oben): Unter Windows zaehlt es
     * nicht, ein Linux-Desktop (Wayland, WSLg) zeigt das Fenster sonst
     * durchsichtig. */
    p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    p_glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    g_fresh = 1;
    g_edge = 0;
    GLenum e = p_glGetError();
    static int errs;
    if (e != GL_NO_ERROR && errs++ < 10) fprintf(stderr, "[gl] Fehler 0x%04X\n", e);
}
