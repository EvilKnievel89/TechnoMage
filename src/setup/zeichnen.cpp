/* Zeichnen fuer das Installationsprogramm, siehe zeichnen.h. */
#include "zeichnen.h"
#include <cmath>
#include <map>
#include <memory>
#include <vector>
#include "ressourcen.h"

using namespace Gdiplus;

namespace {
ULONG_PTR g_token;
HINSTANCE g_inst;
std::unique_ptr<Bitmap> g_grund, g_rad, g_kern, g_logo;
DWORD g_logo_seit;
PrivateFontCollection* g_schriften;
FontFamily* g_fell;
FontFamily* g_lese;
int g_W, g_H;
float g_s = 1;
HDC g_dc;                               // Bild im Speicher
HBITMAP g_bild, g_alt;
HBITMAP g_hinten;                       // fertig vergroesserter Hintergrund
std::unique_ptr<Graphics> g_g;

struct Schein { std::unique_ptr<Bitmap> bild; float rand; };
std::map<std::wstring, Schein> g_scheine;

Color farbe(uint32_t c) { return Color(c); }

std::unique_ptr<Bitmap> ressource(int id) {
    HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!r) return nullptr;
    IStream* st = nullptr;
    HGLOBAL m = GlobalAlloc(GMEM_MOVEABLE, SizeofResource(g_inst, r));
    memcpy(GlobalLock(m), LockResource(LoadResource(g_inst, r)), SizeofResource(g_inst, r));
    GlobalUnlock(m);
    CreateStreamOnHGlobal(m, TRUE, &st);
    std::unique_ptr<Bitmap> roh(Bitmap::FromStream(st)), b;
    if (roh && roh->GetLastStatus() == Ok) {    // Kopie, die nicht mehr am Strom haengt
        b.reset(new Bitmap(roh->GetWidth(), roh->GetHeight(), PixelFormat32bppPARGB));
        Graphics(b.get()).DrawImage(roh.get(), Rect(0, 0, (INT)b->GetWidth(), (INT)b->GetHeight()), 0, 0,
                                    (INT)b->GetWidth(), (INT)b->GetHeight(), UnitPixel);
    }
    roh.reset();
    st->Release();
    return b;
}

void stil(Graphics& g) {
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetInterpolationMode(InterpolationModeHighQualityBilinear);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
}

/* Kanten auf ganze Pixel, mindestens 1 Pixel */
RectF raster(float x, float y, float w, float h) {
    float x0 = floorf(x * g_s + .5f), y0 = floorf(y * g_s + .5f), x1 = floorf((x + w) * g_s + .5f),
          y1 = floorf((y + h) * g_s + .5f);
    return RectF(x0, y0, max(1.0f, x1 - x0), max(1.0f, y1 - y0));
}

/* Schreibposition links, Grundlinie; Einheiten */
void lage(const std::wstring& s, float& x, float& y, float h, float em, int wo) {
    const float e = g_fell->GetEmHeight(FontStyleRegular);
    float hoch = em * (g_fell->GetCellAscent(FontStyleRegular) + g_fell->GetCellDescent(FontStyleRegular)) / e;
    if (wo != LINKS) x -= z_breite(s, em) * (wo == MITTE ? .5f : 1.0f);
    y += (h - hoch) * .5f;
}

void pfad(GraphicsPath& p, const std::wstring& s, float x, float y, float em) {
    p.AddString(s.c_str(), (INT)s.size(), g_fell, FontStyleRegular, em, PointF(x, y), StringFormat::GenericTypographic());
}
}

bool z_start(HINSTANCE inst) {
    g_inst = inst;
    GdiplusStartupInput ein;
    if (GdiplusStartup(&g_token, &ein, nullptr) != Ok) return false;
    g_grund = ressource(R_HINTERGRUND);
    g_rad = ressource(R_RAD);
    g_kern = ressource(R_KERN);
    HRSRC r = FindResourceW(inst, MAKEINTRESOURCEW(R_SCHRIFT), RT_RCDATA);
    g_schriften = new PrivateFontCollection;
    g_schriften->AddMemoryFont(LockResource(LoadResource(inst, r)), (INT)SizeofResource(inst, r));
    INT da = 0;
    g_fell = new FontFamily[1];
    g_schriften->GetFamilies(1, g_fell, &da);
    g_lese = new FontFamily(L"Georgia");
    if (!g_lese->IsAvailable()) { delete g_lese; g_lese = FontFamily::GenericSerif()->Clone(); }
    return g_grund && g_rad && g_kern && da == 1;
}

void z_ende() {
    g_g.reset();
    g_scheine.clear();
    g_grund.reset(), g_rad.reset(), g_kern.reset(), g_logo.reset();
    delete[] g_fell;
    delete g_lese;
    delete g_schriften;
    GdiplusShutdown(g_token);
}

float z_masstab() { return g_s; }

void z_groesse(int w, int h) {
    if (w == g_W && h == g_H) return;
    g_W = w, g_H = h, g_s = (float)h / 1080.0f;
    g_scheine.clear();
    g_g.reset();
    HDC schirm = GetDC(nullptr);
    if (!g_dc) g_dc = CreateCompatibleDC(schirm);
    if (g_bild) { SelectObject(g_dc, g_alt); DeleteObject(g_bild); DeleteObject(g_hinten); }
    BITMAPINFO bi = {};
    bi.bmiHeader = { sizeof bi.bmiHeader, w, -h, 1, 32, BI_RGB };
    void* px;
    g_hinten = CreateDIBSection(schirm, &bi, DIB_RGB_COLORS, &px, nullptr, 0);
    g_bild = CreateDIBSection(schirm, &bi, DIB_RGB_COLORS, &px, nullptr, 0);
    ReleaseDC(nullptr, schirm);
    g_alt = (HBITMAP)SelectObject(g_dc, g_hinten);
    {
        Graphics g(g_dc);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        ImageAttributes at;
        at.SetWrapMode(WrapModeTileFlipXY);
        g.DrawImage(g_grund.get(), Rect(0, 0, w, h), 0, 0, (INT)g_grund->GetWidth(), (INT)g_grund->GetHeight(), UnitPixel, &at);
    }
    SelectObject(g_dc, g_bild);
    g_g.reset(new Graphics(g_dc));
    stil(*g_g);
}

void z_beginn() {
    g_g->Flush(FlushIntentionSync);
    HDC h = CreateCompatibleDC(g_dc);
    HGDIOBJ alt = SelectObject(h, g_hinten);
    BitBlt(g_dc, 0, 0, g_W, g_H, h, 0, 0, SRCCOPY);
    SelectObject(h, alt);
    DeleteDC(h);
}

void z_zeigen(HDC dc) {
    g_g->Flush(FlushIntentionSync);
    BitBlt(dc, 0, 0, g_W, g_H, g_dc, 0, 0, SRCCOPY);
}

void z_rechteck(float x, float y, float w, float h, uint32_t c) {
    SolidBrush b(farbe(c));
    g_g->SetSmoothingMode(SmoothingModeNone);
    g_g->FillRectangle(&b, raster(x, y, w, h));
    g_g->SetSmoothingMode(SmoothingModeAntiAlias);
}

void z_verlauf(float x, float y, float w, float h, uint32_t links, uint32_t rechts) {
    RectF r = raster(x, y, w, h), v(r.X - 1, r.Y, r.Width + 2, r.Height);
    LinearGradientBrush b(v, farbe(links), farbe(rechts), LinearGradientModeHorizontal);
    g_g->SetSmoothingMode(SmoothingModeNone);
    g_g->FillRectangle(&b, r);
    g_g->SetSmoothingMode(SmoothingModeAntiAlias);
}

void z_rahmen(float x, float y, float w, float h, float t, uint32_t c) {
    z_rechteck(x, y, w, t, c);
    z_rechteck(x, y + h - t, w, t, c);
    z_rechteck(x, y + t, t, h - 2 * t, c);
    z_rechteck(x + w - t, y + t, t, h - 2 * t, c);
}

/* Weicher Rand um ein Rechteck: Stufen zu 1/16 */
void z_schatten(float x, float y, float w, float h, float rand, float a) {
    const int N = 16;
    for (int i = 0; i < N; i++) {
        float r = rand * (float)(N - i) / N;
        GraphicsPath p;
        float d = 2 * r * g_s;
        RectF q((x - r) * g_s, (y - r) * g_s, (w + 2 * r) * g_s, (h + 2 * r) * g_s);
        p.AddArc(q.X, q.Y, d, d, 180, 90);
        p.AddArc(q.GetRight() - d, q.Y, d, d, 270, 90);
        p.AddArc(q.GetRight() - d, q.GetBottom() - d, d, d, 0, 90);
        p.AddArc(q.X, q.GetBottom() - d, d, d, 90, 90);
        p.CloseFigure();
        SolidBrush b(farbe(ALPHA(0, a * 2.0f * (float)(i + 1) / (N * N))));
        g_g->FillPath(&b, &p);
    }
}

void z_linie(float x0, float y0, float x1, float y1, float dicke, uint32_t c) {
    Pen p(farbe(c), dicke * g_s);
    p.SetStartCap(LineCapRound);
    p.SetEndCap(LineCapRound);
    g_g->DrawLine(&p, x0 * g_s, y0 * g_s, x1 * g_s, y1 * g_s);
}

static void bild(Bitmap* b, const RectF& r, float a) {
    ColorMatrix m = { { { 1 }, { 0, 1 }, { 0, 0, 1 }, { 0, 0, 0, a }, { 0, 0, 0, 0, 1 } } };
    ImageAttributes at;
    at.SetColorMatrix(&m);
    g_g->DrawImage(b, r, 0, 0, (REAL)b->GetWidth(), (REAL)b->GetHeight(), UnitPixel, a < 1 ? &at : nullptr);
}

void z_zahnrad(float cx, float cy, float groesse, DWORD jetzt, float a) {
    float g = groesse * 1.04f * g_s, k = groesse * .37f * g_s;
    float puls = .775f + .225f * cosf((float)(jetzt % 2600u) / 2600.0f * 6.2831853f);
    GraphicsState s = g_g->Save();
    g_g->TranslateTransform(cx * g_s, cy * g_s);
    g_g->RotateTransform((float)(jetzt % 14000u) / 14000.0f * 360.0f);
    bild(g_rad.get(), RectF(-g / 2, -g / 2, g, g), a);
    g_g->Restore(s);
    bild(g_kern.get(), RectF(cx * g_s - k / 2, cy * g_s - k / 2, k, k), a * puls);
}

/* ------------------------------------------------------------ Schrift */

float z_breite(const std::wstring& s, float em) {
    static std::map<std::wstring, float> merk;  // je Einheit em; Leerzeichen am Ende zaehlen nicht
    auto f = merk.find(s);
    if (f != merk.end()) return f->second * em;
    static Bitmap* leer = new Bitmap(1, 1);     // bleibt: nach GdiplusShutdown darf nichts mehr frei werden
    Graphics g(leer);
    Font schrift(g_fell, 200, FontStyleRegular, UnitPixel);
    RectF r;
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    g.MeasureString(s.c_str(), (INT)s.size(), &schrift, PointF(0, 0), StringFormat::GenericTypographic(), &r);
    if (merk.size() > 2000) merk.clear();
    merk[s] = r.Width / 200;
    return r.Width / 200 * em;
}

float z_text(const std::wstring& s, float x, float y, float h, float em, uint32_t c, int wo) {
    lage(s, x, y, h, em, wo);
    GraphicsPath p;
    pfad(p, s, x * g_s, y * g_s, em * g_s);
    SolidBrush b(farbe(c));
    Pen st(farbe(c), em * g_s * .9f / 64 * 1.2f);   // etwas kraeftiger, wie die Menueschrift
    st.SetLineJoin(LineJoinRound);
    if ((c >> 24) == 255) g_g->DrawPath(&st, &p);
    g_g->FillPath(&b, &p);
    return z_breite(s, em);
}

/* Weichgezeichneter Text in einer Farbe, gemerkt je Text und Groesse. */
void z_schein(const std::wstring& s, float x, float y, float h, float em, uint32_t c, int wo) {
    wchar_t t[32];
    swprintf(t, 32, L"%.0f %08X ", em, c);
    lage(s, x, y, h, em, wo);
    Schein& e = g_scheine[t + s];
    float px = em * g_s, sigma = .13f * px;
    if (!e.bild) {
        int r = max(1, (int)(sigma * 1.1f + .5f)), rand = 3 * r + 2;
        int w = (int)(z_breite(s, em) * g_s) + 2 * rand + 2, hh = (int)(px * 1.4f) + 2 * rand;
        e.rand = (float)rand;
        e.bild.reset(new Bitmap(w, hh, PixelFormat32bppPARGB));
        {
            Graphics g(e.bild.get());
            stil(g);
            GraphicsPath p;
            pfad(p, s, (float)rand, (float)rand, px);
            SolidBrush weiss(Color(255, 255, 255, 255));
            g.FillPath(&weiss, &p);
        }
        BitmapData d;
        Rect ganz(0, 0, w, hh);
        e.bild->LockBits(&ganz, ImageLockModeRead | ImageLockModeWrite, PixelFormat32bppPARGB, &d);
        std::vector<int> a(w * hh), b(w * hh);
        for (int j = 0; j < hh; j++)
            for (int i = 0; i < w; i++) a[j * w + i] = ((uint32_t*)((BYTE*)d.Scan0 + j * d.Stride))[i] >> 24;
        auto kasten = [&](const std::vector<int>& q, std::vector<int>& z, int n, int m, int sn, int sm) {
            for (int j = 0; j < m; j++) {
                int sum = 0;
                for (int i = -r; i < n; i++) {
                    if (i + r < n) sum += q[j * sm + (i + r) * sn];
                    if (i - r - 1 >= 0) sum -= q[j * sm + (i - r - 1) * sn];
                    if (i >= 0) z[j * sm + i * sn] = sum / (2 * r + 1);
                }
            }
        };
        for (int k = 0; k < 3; k++) { kasten(a, b, w, hh, 1, w); kasten(b, a, hh, w, w, 1); }
        uint32_t ca = c >> 24;
        for (int j = 0; j < hh; j++)
            for (int i = 0; i < w; i++) {
                uint32_t v = (uint32_t)min(255, a[j * w + i] * 27 / 20) * ca / 255;
                ((uint32_t*)((BYTE*)d.Scan0 + j * d.Stride))[i] =
                    v << 24 | (c >> 16 & 255) * v / 255 << 16 | (c >> 8 & 255) * v / 255 << 8 | (c & 255) * v / 255;
            }
        e.bild->UnlockBits(&d);
    }
    g_g->DrawImage(e.bild.get(), RectF(floorf(x * g_s - e.rand + .5f), floorf(y * g_s - e.rand + .5f),
                                       (REAL)e.bild->GetWidth(), (REAL)e.bild->GetHeight()),
                   0, 0, (REAL)e.bild->GetWidth(), (REAL)e.bild->GetHeight(), UnitPixel);
}

float z_absatz(const std::wstring& s, float x, float y, float w, float h, float em, uint32_t c) {
    Font f(g_lese, em * g_s, FontStyleRegular, UnitPixel);
    StringFormat sf(StringFormat::GenericTypographic());
    sf.SetFormatFlags(sf.GetFormatFlags() & ~(StringFormatFlagsNoClip | StringFormatFlagsLineLimit));
    sf.SetTrimming(StringTrimmingEllipsisWord);
    RectF r(x * g_s, y * g_s, w * g_s, h * g_s), m;
    SolidBrush b(farbe(c));
    g_g->DrawString(s.c_str(), (INT)s.size(), &f, r, &sf, &b);
    g_g->MeasureString(s.c_str(), (INT)s.size(), &f, r, &sf, &m);
    return m.Height / g_s;
}

void z_pfad(const std::wstring& s, float x, float y, float w, float h, float em, uint32_t c) {
    Font f(g_lese, em * g_s, FontStyleRegular, UnitPixel);
    StringFormat sf(StringFormat::GenericTypographic());
    sf.SetFormatFlags(sf.GetFormatFlags() | StringFormatFlagsNoWrap);
    sf.SetTrimming(StringTrimmingEllipsisPath);
    sf.SetLineAlignment(StringAlignmentCenter);
    SolidBrush b(farbe(c));
    g_g->DrawString(s.c_str(), (INT)s.size(), &f, RectF(x * g_s, y * g_s, w * g_s, h * g_s), &sf, &b);
}

/* ------------------------------------------------------------ Schriftzug */

void z_logo_laden(const std::wstring& datei) {
    std::unique_ptr<Bitmap> roh(Bitmap::FromFile(datei.c_str()));
    if (!roh || roh->GetLastStatus() != Ok) return;
    int w = 1240, h = (int)(1240.0f * (float)roh->GetHeight() / (float)roh->GetWidth() + .5f);
    std::unique_ptr<Bitmap> b(new Bitmap(w, h, PixelFormat32bppPARGB));
    {
        Graphics g(b.get());
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.DrawImage(roh.get(), Rect(0, 0, w, h));
    }
    g_logo = std::move(b);
    g_logo_seit = GetTickCount();
}

void z_schriftzug(DWORD jetzt) {
    float a = g_logo ? min(1.0f, (float)(jetzt - g_logo_seit) / 900.0f) : 0;
    if (a < 1) {
        const std::wstring s = L"TechnoMage";
        const float em = 640.0f / z_breite(s, 1), x = 1848, y = 868, h = 150;
        z_schein(s, x, y + 4, h, em, 0xE6000000u, RECHTS);
        z_schein(s, x, y + 4, h, em, 0xE6000000u, RECHTS);
        float lx = x, ly = y;
        lage(s, lx, ly, h, em, RECHTS);
        GraphicsPath p;
        pfad(p, s, lx * g_s, ly * g_s, em * g_s);
        LinearGradientBrush b(PointF(0, (y + 28) * g_s), PointF(0, (y + h - 16) * g_s), Color(0), Color(0));
        BYTE d = (BYTE)(255 * (1 - a));
        Color c[] = { Color(d, 255, 240, 205), Color(d, 255, 217, 138), Color(d, 185, 138, 69), Color(d, 122, 84, 38) };
        REAL o[] = { 0, .4f, .72f, 1 };
        b.SetInterpolationColors(c, o, 4);
        Pen rand(Color(d, 42, 26, 10), 4 * g_s);
        rand.SetLineJoin(LineJoinRound);
        g_g->DrawPath(&rand, &p);
        g_g->FillPath(&b, &p);
    }
    if (g_logo) {
        float h = 620.0f * (float)g_logo->GetHeight() / (float)g_logo->GetWidth();
        bild(g_logo.get(), RectF(1228 * g_s, (1022 - h) * g_s, 620 * g_s, h * g_s), a);
    }
}
