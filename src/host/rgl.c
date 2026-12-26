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
    X(PFNGLDELETERENDERBUFFERSPROC, glDeleteRenderbuffers) X(PFNGLACTIVETEXTUREPROC, glActiveTexture)

#define DECL(t, n) static t p_##n;
GLFUNCS(DECL)
#undef DECL
/* Nur eine von beiden gibt es sicher: glClearDepth fehlt in OpenGL ES. */
static PFNGLCLEARDEPTHPROC p_glClearDepth;
static PFNGLCLEARDEPTHFPROC p_glClearDepthf;
static int g_es;                /* OpenGL ES 3 */

static int g_ready;
static GLuint g_prog, g_pprog, g_vao, g_pvao, g_vbo, g_cbo, g_fbo, g_color, g_depth, g_blit_tex, g_lut;
static int g_w, g_h;
static int g_win_w, g_win_h;             /* rgl_window */
static struct { GLint size, tex, hastex, c, a, tf, atest, aref; } u;
static struct { GLint src, lut, gamma, scale; } up;

static const char* k_vs =
    "layout(location=0) in vec4 a_pos;\n"
    "layout(location=1) in vec4 a_col;\n"
    "layout(location=2) in vec2 a_uv;\n"
    "layout(location=3) in vec4 a_clamp;\n"   /* Texturbereich u0,v0,u1,v1 (rgl_draw_clamp) */
    "uniform vec2 u_size;\n"
    "out vec4 v_col;\n"
    "out vec2 v_uv;\n"
    "flat out vec4 v_clamp;\n"
    "void main() {\n"
    "  float w = a_pos.w > 0.0 ? 1.0 / a_pos.w : 1.0;\n"
    "  vec2 n = vec2((a_pos.x + 0.5) * 2.0 / u_size.x - 1.0, (a_pos.y + 0.5) * 2.0 / u_size.y - 1.0);\n"
    "  gl_Position = vec4(n * w, (a_pos.z * 2.0 - 1.0) * w, w);\n"
    "  PUNKT\n"
    "  v_col = a_col.bgra;\n"   /* D3DCOLOR 0xAARRGGBB liegt als B,G,R,A im Speicher */
    "  v_uv = a_uv;\n"
    "  v_clamp = a_clamp;\n"
    "}\n";

static const char* k_fs =
    "in vec4 v_col;\n"
    "in vec2 v_uv;\n"
    "flat in vec4 v_clamp;\n"
    "out vec4 o;\n"
    "uniform sampler2D u_tex;\n"
    "uniform int u_hastex;\n"
    "uniform ivec3 u_c;\n"      /* Operation, Argument 1, Argument 2 (Codes aus rgl.h) */
    "uniform ivec3 u_a;\n"
    "uniform vec4 u_tf;\n"
    "uniform int u_atest;\n"
    "uniform float u_aref;\n"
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
    "  vec3 c = op(u_c.x, arg(u_c.y, t), arg(u_c.z, t)).rgb;\n"
    "  float a = op(u_a.x, arg(u_a.y, t), arg(u_a.z, t)).a;\n"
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
    "  vec3 c = texture(u_src, uv).rgb;\n"
    "  if (u_gamma != 0) {\n"
    "    vec3 i = (floor(c * 255.0 + 0.5) + 0.5) / 256.0;\n"
    "    c = vec3(texture(u_lut, vec2(i.r, 0.5)).r, texture(u_lut, vec2(i.g, 0.5)).g, texture(u_lut, vec2(i.b, 0.5)).b);\n"
    "  }\n"
    "  o = vec4(c, 1.0);\n"
    "}\n";

/* In OpenGL ES ist die Punktgroesse ohne Zuweisung unbestimmt, im Kern-Profil
 * gilt glPointSize (1). */
static const char* k_head = "#version 330 core\n#define PUNKT\n";
static const char* k_head_es = "#version 300 es\n#define PUNKT gl_PointSize = 1.0;\n"
                               "precision highp float;\nprecision highp int;\nprecision highp sampler2D;\n";

static GLuint shader(GLenum type, const char* src) {
    GLuint s = p_glCreateShader(type);
    GLint ok = 0;
    const char* part[2] = { g_es ? k_head_es : k_head, src };
    p_glShaderSource(s, 2, part, NULL);
    p_glCompileShader(s);
    p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        p_glGetShaderInfoLog(s, sizeof log, NULL, log);
        fprintf(stderr, "[gl] Shader-Fehler: %s\n", log);
    }
    return s;
}

static GLuint program(const char* vs, const char* fs) {
    GLuint p = p_glCreateProgram();
    GLint ok = 0;
    p_glAttachShader(p, shader(GL_VERTEX_SHADER, vs));
    p_glAttachShader(p, shader(GL_FRAGMENT_SHADER, fs));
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
    g_prog = program(k_vs, k_fs);
    g_pprog = program(k_pvs, k_pfs);
    if (!g_prog || !g_pprog) return 0;
    u.size = p_glGetUniformLocation(g_prog, "u_size");
    u.tex = p_glGetUniformLocation(g_prog, "u_tex");
    u.hastex = p_glGetUniformLocation(g_prog, "u_hastex");
    u.c = p_glGetUniformLocation(g_prog, "u_c");
    u.a = p_glGetUniformLocation(g_prog, "u_a");
    u.tf = p_glGetUniformLocation(g_prog, "u_tf");
    u.atest = p_glGetUniformLocation(g_prog, "u_atest");
    u.aref = p_glGetUniformLocation(g_prog, "u_aref");
    up.src = p_glGetUniformLocation(g_pprog, "u_src");
    up.lut = p_glGetUniformLocation(g_pprog, "u_lut");
    up.gamma = p_glGetUniformLocation(g_pprog, "u_gamma");
    up.scale = p_glGetUniformLocation(g_pprog, "u_scale");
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
    p_glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    p_glPixelStorei(GL_PACK_ALIGNMENT, 4);
    g_blit_tex = rgl_tex_new();
    p_glGenTextures(1, &g_lut);
    p_glGenVertexArrays(1, &g_pvao);   /* Bildausgabe: Eckpunkte aus gl_VertexID */
    g_ready = 1;
    return 1;
}

int rgl_ready(void) { return g_ready; }

int rgl_target(int w, int h) {
    if (!g_ready || w <= 0 || h <= 0) return 0;
    if (g_fbo && w == g_w && h == g_h) return 1;
    if (g_fbo) {
        p_glDeleteFramebuffers(1, &g_fbo);
        p_glDeleteTextures(1, &g_color);
        p_glDeleteRenderbuffers(1, &g_depth);
    }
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
    GLuint id = t;
    if (g_ready && t) p_glDeleteTextures(1, &id);
}

void rgl_tex_upload(unsigned t, int w, int h, const uint32_t* bgra) {
    if (!g_ready || !t) return;
    p_glBindTexture(GL_TEXTURE_2D, t);
    p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, g_es ? GL_RGBA : GL_BGRA, GL_UNSIGNED_BYTE, bgra);
}

static const GLenum k_prim[] = { GL_POINTS, GL_LINES, GL_LINE_STRIP, GL_TRIANGLES, GL_TRIANGLE_STRIP, GL_TRIANGLE_FAN };
static const GLenum k_cmp[] = { GL_ALWAYS, GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL };
static const GLenum k_bf[] = { GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                               GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA_SATURATE };

void rgl_window(int w, int h) {
    g_win_w = w;
    g_win_h = h;
    /* Alpha des Fensters bleibt 1, siehe rgl_present */
    p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, w > 0 ? GL_FALSE : GL_TRUE);
}

static void bind_target(void) {
    if (g_win_w > 0) {
        p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
        p_glViewport(0, 0, g_win_w, g_win_h);
        return;
    }
    p_glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    p_glViewport(0, 0, g_w, g_h);
}

void rgl_draw(int prim, const rgl_vertex* v, int n, const rgl_state* s) {
    rgl_draw_clamp(prim, v, n, s, NULL);
}

void rgl_draw_clamp(int prim, const rgl_vertex* v, int n, const rgl_state* s, const float* clamp) {
    if (!g_ready || !g_fbo || n <= 0 || prim < 0 || prim > RGL_TRIANGLE_FAN) return;
    bind_target();
    p_glUseProgram(g_prog);
    p_glUniform2f(u.size, (float)(g_win_w > 0 ? g_win_w : g_w), (float)(g_win_w > 0 ? g_win_h : g_h));
    p_glActiveTexture(GL_TEXTURE0);
    p_glUniform1i(u.tex, 0);
    if (s->tex) {
        p_glBindTexture(GL_TEXTURE_2D, s->tex);
        p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, s->linear_mag ? GL_LINEAR : GL_NEAREST);
        p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, s->linear_min ? GL_LINEAR : GL_NEAREST);
    }
    p_glUniform1i(u.hastex, s->tex != 0);
    p_glUniform3i(u.c, s->cop, s->carg1, s->carg2);
    p_glUniform3i(u.a, s->aop, s->aarg1, s->aarg2);
    p_glUniform4f(u.tf, ((s->tfactor >> 16) & 255) / 255.0f, ((s->tfactor >> 8) & 255) / 255.0f,
                  (s->tfactor & 255) / 255.0f, (s->tfactor >> 24) / 255.0f);
    p_glUniform1i(u.atest, s->atest ? (s->afunc == RGL_CMP_ALWAYS ? 0 : s->afunc) : 0);
    p_glUniform1f(u.aref, (float)s->aref);
    if (s->zenable) {
        p_glEnable(GL_DEPTH_TEST);
        p_glDepthFunc(k_cmp[s->zfunc & 7]);
    } else {
        p_glDisable(GL_DEPTH_TEST);
    }
    p_glDepthMask(s->zwrite ? GL_TRUE : GL_FALSE);
    if (s->blend) {
        p_glEnable(GL_BLEND);
        p_glBlendFunc(k_bf[s->src % 11], k_bf[s->dst % 11]);
    } else {
        p_glDisable(GL_BLEND);
    }
    p_glBindVertexArray(g_vao);
    if (clamp) {
        p_glBindBuffer(GL_ARRAY_BUFFER, g_cbo);
        p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)n * 4 * sizeof(float), clamp, GL_STREAM_DRAW);
        p_glEnableVertexAttribArray(3);
    } else {
        p_glDisableVertexAttribArray(3);
    }
    p_glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)n * sizeof *v, v, GL_STREAM_DRAW);
    p_glDrawArrays(k_prim[prim], 0, n);
}

void rgl_clear(int x0, int y0, int x1, int y1, int color, int depth, uint32_t argb, float z) {
    if (!g_ready || !g_fbo) return;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > g_w) x1 = g_w;
    if (y1 > g_h) y1 = g_h;
    if (x1 <= x0 || y1 <= y0) return;
    bind_target();
    p_glEnable(GL_SCISSOR_TEST);
    p_glScissor(x0, y0, x1 - x0, y1 - y0);
    GLbitfield m = 0;
    if (color) {
        p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        p_glClearColor(((argb >> 16) & 255) / 255.0f, ((argb >> 8) & 255) / 255.0f, (argb & 255) / 255.0f, (argb >> 24) / 255.0f);
        m |= GL_COLOR_BUFFER_BIT;
    }
    if (depth) {
        p_glDepthMask(GL_TRUE);
        if (g_es) p_glClearDepthf(z);
        else p_glClearDepth(z);
        m |= GL_DEPTH_BUFFER_BIT;
    }
    p_glClear(m);
    p_glDisable(GL_SCISSOR_TEST);
}

/* Bild aus dem Speicher ins Zielbild (DirectDraw-Blt aus einer Offscreen-
 * Surface, z. B. Videos): als Textur ueber ein Rechteck aus zwei Dreiecken. */
void rgl_blit(const uint32_t* bgra, int sw, int sh, const int src[4], const int dst[4], int linear) {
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
    if (!g_ready || !g_fbo) return;
    uint32_t* tmp = malloc((size_t)g_w * g_h * 4);
    if (!tmp) return;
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
    if (!g_ready || !g_fbo || win_w <= 0 || win_h <= 0) return;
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
    p_glUseProgram(g_pprog);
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
    p_glUniform1i(up.lut, 1);
    p_glUniform1i(up.gamma, gamma != NULL);
    p_glUniform1f(up.scale, pixels ? (float)w / (float)g_w : 0.0f);
    p_glActiveTexture(GL_TEXTURE0);
    p_glBindTexture(GL_TEXTURE_2D, g_color);
    p_glUniform1i(up.src, 0);
    p_glBindVertexArray(g_pvao);
    /* Alpha des Fensters bleibt 1 (Clear oben): Unter Windows zaehlt es
     * nicht, ein Linux-Desktop (Wayland, WSLg) zeigt das Fenster sonst
     * durchsichtig. */
    p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    p_glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    GLenum e = p_glGetError();
    static int errs;
    if (e != GL_NO_ERROR && errs++ < 10) fprintf(stderr, "[gl] Fehler 0x%04X\n", e);
}
