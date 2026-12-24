#ifndef TM_GDX_H
#define TM_GDX_H
/*
 * DirectDraw-Strukturen mit Zeigern im 32-Bit-Layout des Spiels (Linux-Port
 * 64 Bit, NOTES "Schritt 2"). Ein 64-Bit-Host darf hier nicht die
 * SDK-Typen nehmen, weil deren Zeiger 8 Byte breit waeren. Feldfolge aus
 * ddraw.h (SDK 10.0.26100.0); unter Windows (32 Bit) wird jede Lage gegen
 * das SDK geprueft. Strukturen ohne Zeiger (DDPIXELFORMAT, DDSCAPS2,
 * DDCOLORKEY) haben in beiden Faellen dieselbe Lage.
 */
#include <stdint.h>
#include <stddef.h>
#include <ddraw.h>

typedef struct {
    DWORD dwSize;
    DWORD dwFlags;
    DWORD dwHeight;
    DWORD dwWidth;
    union { LONG lPitch; DWORD dwLinearSize; };
    union { DWORD dwBackBufferCount; DWORD dwDepth; };
    union { DWORD dwMipMapCount; DWORD dwRefreshRate; DWORD dwSrcVBHandle; };
    DWORD dwAlphaBitDepth;
    DWORD dwReserved;
    uint32_t lpSurface;                         /* Gastadresse */
    union { DDCOLORKEY ddckCKDestOverlay; DWORD dwEmptyFaceColor; };
    DDCOLORKEY ddckCKDestBlt;
    DDCOLORKEY ddckCKSrcOverlay;
    DDCOLORKEY ddckCKSrcBlt;
    union { DDPIXELFORMAT ddpfPixelFormat; DWORD dwFVF; };
    DDSCAPS2 ddsCaps;
    DWORD dwTextureStage;
} GDDSURFACEDESC2;

/* Die Zeiger-Felder (Z-/Alpha-Surfaces, Muster) stehen in Unions mit DWORDs;
 * im Spiel-Layout ist jedes Feld 4 Byte breit. */
typedef struct {
    DWORD dwSize, dwDDFX, dwROP, dwDDROP, dwRotationAngle, dwZBufferOpCode, dwZBufferLow, dwZBufferHigh,
          dwZBufferBaseDest, dwZDestConstBitDepth, dwZDestConst, dwZSrcConstBitDepth, dwZSrcConst,
          dwAlphaEdgeBlendBitDepth, dwAlphaEdgeBlend, dwReserved, dwAlphaDestConstBitDepth, dwAlphaDestConst,
          dwAlphaSrcConstBitDepth, dwAlphaSrcConst;
    union { DWORD dwFillColor; DWORD dwFillDepth; DWORD dwFillPixel; };
    DDCOLORKEY ddckDestColorkey;
    DDCOLORKEY ddckSrcColorkey;
} GDDBLTFX;

#if defined(_WIN32) && !defined(_WIN64)
#define GDX_SAME(T, G, f) typedef char gdx_chk_##G##_##f[offsetof(T, f) == offsetof(G, f) ? 1 : -1];
typedef char gdx_chk_size_sd[sizeof(GDDSURFACEDESC2) == sizeof(DDSURFACEDESC2) ? 1 : -1];
typedef char gdx_chk_size_fx[sizeof(GDDBLTFX) == sizeof(DDBLTFX) ? 1 : -1];
GDX_SAME(DDSURFACEDESC2, GDDSURFACEDESC2, lPitch) GDX_SAME(DDSURFACEDESC2, GDDSURFACEDESC2, dwBackBufferCount)
GDX_SAME(DDSURFACEDESC2, GDDSURFACEDESC2, dwRefreshRate) GDX_SAME(DDSURFACEDESC2, GDDSURFACEDESC2, lpSurface)
GDX_SAME(DDSURFACEDESC2, GDDSURFACEDESC2, ddckCKSrcBlt) GDX_SAME(DDSURFACEDESC2, GDDSURFACEDESC2, ddpfPixelFormat)
GDX_SAME(DDSURFACEDESC2, GDDSURFACEDESC2, ddsCaps) GDX_SAME(DDSURFACEDESC2, GDDSURFACEDESC2, dwTextureStage)
GDX_SAME(DDBLTFX, GDDBLTFX, dwZDestConst) GDX_SAME(DDBLTFX, GDDBLTFX, dwAlphaSrcConst)
GDX_SAME(DDBLTFX, GDDBLTFX, dwFillColor) GDX_SAME(DDBLTFX, GDDBLTFX, ddckSrcColorkey)
#undef GDX_SAME
#endif

#endif
