/* Erzeugt von scripts/gen_vt.py aus C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um (nicht von Hand aendern).
 * Je Schnittstelle: Methodennamen und Argumentzahl ohne this, in vtable-Reihenfolge. */
#ifndef TM_DX7_VT_H
#define TM_DX7_VT_H

#define VT_N_IDirectDraw7 30
static const char* const k_names_IDirectDraw7[] = {
    "QueryInterface", "AddRef", "Release", "Compact", "CreateClipper", "CreatePalette", "CreateSurface", "DuplicateSurface", "EnumDisplayModes", "EnumSurfaces", "FlipToGDISurface", "GetCaps", "GetDisplayMode", "GetFourCCCodes", "GetGDISurface", "GetMonitorFrequency", "GetScanLine", "GetVerticalBlankStatus", "Initialize", "RestoreDisplayMode", "SetCooperativeLevel", "SetDisplayMode", "WaitForVerticalBlank", "GetAvailableVidMem", "GetSurfaceFromDC", "RestoreAllSurfaces", "TestCooperativeLevel", "GetDeviceIdentifier", "StartModeTest", "EvaluateMode" };
static const unsigned char k_argc_IDirectDraw7[] = {
    2, 0, 0, 0, 3, 4, 3, 2, 4, 4, 0, 2, 1, 2, 1, 1, 1, 1, 1, 0, 2, 5, 2, 3, 2, 0, 0, 2, 3, 2 };
enum {
    VT_IDirectDraw7_QueryInterface, VT_IDirectDraw7_AddRef, VT_IDirectDraw7_Release, VT_IDirectDraw7_Compact, VT_IDirectDraw7_CreateClipper, VT_IDirectDraw7_CreatePalette, VT_IDirectDraw7_CreateSurface, VT_IDirectDraw7_DuplicateSurface, VT_IDirectDraw7_EnumDisplayModes, VT_IDirectDraw7_EnumSurfaces, VT_IDirectDraw7_FlipToGDISurface, VT_IDirectDraw7_GetCaps, VT_IDirectDraw7_GetDisplayMode, VT_IDirectDraw7_GetFourCCCodes, VT_IDirectDraw7_GetGDISurface, VT_IDirectDraw7_GetMonitorFrequency, VT_IDirectDraw7_GetScanLine, VT_IDirectDraw7_GetVerticalBlankStatus, VT_IDirectDraw7_Initialize, VT_IDirectDraw7_RestoreDisplayMode, VT_IDirectDraw7_SetCooperativeLevel, VT_IDirectDraw7_SetDisplayMode, VT_IDirectDraw7_WaitForVerticalBlank, VT_IDirectDraw7_GetAvailableVidMem, VT_IDirectDraw7_GetSurfaceFromDC, VT_IDirectDraw7_RestoreAllSurfaces, VT_IDirectDraw7_TestCooperativeLevel, VT_IDirectDraw7_GetDeviceIdentifier, VT_IDirectDraw7_StartModeTest, VT_IDirectDraw7_EvaluateMode };

#define VT_N_IDirectDrawSurface7 49
static const char* const k_names_IDirectDrawSurface7[] = {
    "QueryInterface", "AddRef", "Release", "AddAttachedSurface", "AddOverlayDirtyRect", "Blt", "BltBatch", "BltFast", "DeleteAttachedSurface", "EnumAttachedSurfaces", "EnumOverlayZOrders", "Flip", "GetAttachedSurface", "GetBltStatus", "GetCaps", "GetClipper", "GetColorKey", "GetDC", "GetFlipStatus", "GetOverlayPosition", "GetPalette", "GetPixelFormat", "GetSurfaceDesc", "Initialize", "IsLost", "Lock", "ReleaseDC", "Restore", "SetClipper", "SetColorKey", "SetOverlayPosition", "SetPalette", "Unlock", "UpdateOverlay", "UpdateOverlayDisplay", "UpdateOverlayZOrder", "GetDDInterface", "PageLock", "PageUnlock", "SetSurfaceDesc", "SetPrivateData", "GetPrivateData", "FreePrivateData", "GetUniquenessValue", "ChangeUniquenessValue", "SetPriority", "GetPriority", "SetLOD", "GetLOD" };
static const unsigned char k_argc_IDirectDrawSurface7[] = {
    2, 0, 0, 1, 1, 5, 3, 5, 2, 2, 3, 2, 2, 1, 1, 1, 2, 1, 1, 2, 1, 1, 1, 2, 0, 4, 1, 0, 1, 2, 2, 1, 1, 5, 1, 2, 1, 1, 1, 2, 4, 3, 1, 1, 0, 1, 1, 1, 1 };
enum {
    VT_IDirectDrawSurface7_QueryInterface, VT_IDirectDrawSurface7_AddRef, VT_IDirectDrawSurface7_Release, VT_IDirectDrawSurface7_AddAttachedSurface, VT_IDirectDrawSurface7_AddOverlayDirtyRect, VT_IDirectDrawSurface7_Blt, VT_IDirectDrawSurface7_BltBatch, VT_IDirectDrawSurface7_BltFast, VT_IDirectDrawSurface7_DeleteAttachedSurface, VT_IDirectDrawSurface7_EnumAttachedSurfaces, VT_IDirectDrawSurface7_EnumOverlayZOrders, VT_IDirectDrawSurface7_Flip, VT_IDirectDrawSurface7_GetAttachedSurface, VT_IDirectDrawSurface7_GetBltStatus, VT_IDirectDrawSurface7_GetCaps, VT_IDirectDrawSurface7_GetClipper, VT_IDirectDrawSurface7_GetColorKey, VT_IDirectDrawSurface7_GetDC, VT_IDirectDrawSurface7_GetFlipStatus, VT_IDirectDrawSurface7_GetOverlayPosition, VT_IDirectDrawSurface7_GetPalette, VT_IDirectDrawSurface7_GetPixelFormat, VT_IDirectDrawSurface7_GetSurfaceDesc, VT_IDirectDrawSurface7_Initialize, VT_IDirectDrawSurface7_IsLost, VT_IDirectDrawSurface7_Lock, VT_IDirectDrawSurface7_ReleaseDC, VT_IDirectDrawSurface7_Restore, VT_IDirectDrawSurface7_SetClipper, VT_IDirectDrawSurface7_SetColorKey, VT_IDirectDrawSurface7_SetOverlayPosition, VT_IDirectDrawSurface7_SetPalette, VT_IDirectDrawSurface7_Unlock, VT_IDirectDrawSurface7_UpdateOverlay, VT_IDirectDrawSurface7_UpdateOverlayDisplay, VT_IDirectDrawSurface7_UpdateOverlayZOrder, VT_IDirectDrawSurface7_GetDDInterface, VT_IDirectDrawSurface7_PageLock, VT_IDirectDrawSurface7_PageUnlock, VT_IDirectDrawSurface7_SetSurfaceDesc, VT_IDirectDrawSurface7_SetPrivateData, VT_IDirectDrawSurface7_GetPrivateData, VT_IDirectDrawSurface7_FreePrivateData, VT_IDirectDrawSurface7_GetUniquenessValue, VT_IDirectDrawSurface7_ChangeUniquenessValue, VT_IDirectDrawSurface7_SetPriority, VT_IDirectDrawSurface7_GetPriority, VT_IDirectDrawSurface7_SetLOD, VT_IDirectDrawSurface7_GetLOD };

#define VT_N_IDirectDrawPalette 7
static const char* const k_names_IDirectDrawPalette[] = {
    "QueryInterface", "AddRef", "Release", "GetCaps", "GetEntries", "Initialize", "SetEntries" };
static const unsigned char k_argc_IDirectDrawPalette[] = {
    2, 0, 0, 1, 4, 3, 4 };
enum {
    VT_IDirectDrawPalette_QueryInterface, VT_IDirectDrawPalette_AddRef, VT_IDirectDrawPalette_Release, VT_IDirectDrawPalette_GetCaps, VT_IDirectDrawPalette_GetEntries, VT_IDirectDrawPalette_Initialize, VT_IDirectDrawPalette_SetEntries };

#define VT_N_IDirectDrawClipper 9
static const char* const k_names_IDirectDrawClipper[] = {
    "QueryInterface", "AddRef", "Release", "GetClipList", "GetHWnd", "Initialize", "IsClipListChanged", "SetClipList", "SetHWnd" };
static const unsigned char k_argc_IDirectDrawClipper[] = {
    2, 0, 0, 3, 1, 2, 1, 2, 2 };
enum {
    VT_IDirectDrawClipper_QueryInterface, VT_IDirectDrawClipper_AddRef, VT_IDirectDrawClipper_Release, VT_IDirectDrawClipper_GetClipList, VT_IDirectDrawClipper_GetHWnd, VT_IDirectDrawClipper_Initialize, VT_IDirectDrawClipper_IsClipListChanged, VT_IDirectDrawClipper_SetClipList, VT_IDirectDrawClipper_SetHWnd };

#define VT_N_IDirectDrawGammaControl 5
static const char* const k_names_IDirectDrawGammaControl[] = {
    "QueryInterface", "AddRef", "Release", "GetGammaRamp", "SetGammaRamp" };
static const unsigned char k_argc_IDirectDrawGammaControl[] = {
    2, 0, 0, 2, 2 };
enum {
    VT_IDirectDrawGammaControl_QueryInterface, VT_IDirectDrawGammaControl_AddRef, VT_IDirectDrawGammaControl_Release, VT_IDirectDrawGammaControl_GetGammaRamp, VT_IDirectDrawGammaControl_SetGammaRamp };

#define VT_N_IDirect3D7 8
static const char* const k_names_IDirect3D7[] = {
    "QueryInterface", "AddRef", "Release", "EnumDevices", "CreateDevice", "CreateVertexBuffer", "EnumZBufferFormats", "EvictManagedTextures" };
static const unsigned char k_argc_IDirect3D7[] = {
    2, 0, 0, 2, 3, 3, 3, 0 };
enum {
    VT_IDirect3D7_QueryInterface, VT_IDirect3D7_AddRef, VT_IDirect3D7_Release, VT_IDirect3D7_EnumDevices, VT_IDirect3D7_CreateDevice, VT_IDirect3D7_CreateVertexBuffer, VT_IDirect3D7_EnumZBufferFormats, VT_IDirect3D7_EvictManagedTextures };

#define VT_N_IDirect3DDevice7 49
static const char* const k_names_IDirect3DDevice7[] = {
    "QueryInterface", "AddRef", "Release", "GetCaps", "EnumTextureFormats", "BeginScene", "EndScene", "GetDirect3D", "SetRenderTarget", "GetRenderTarget", "Clear", "SetTransform", "GetTransform", "SetViewport", "MultiplyTransform", "GetViewport", "SetMaterial", "GetMaterial", "SetLight", "GetLight", "SetRenderState", "GetRenderState", "BeginStateBlock", "EndStateBlock", "PreLoad", "DrawPrimitive", "DrawIndexedPrimitive", "SetClipStatus", "GetClipStatus", "DrawPrimitiveStrided", "DrawIndexedPrimitiveStrided", "DrawPrimitiveVB", "DrawIndexedPrimitiveVB", "ComputeSphereVisibility", "GetTexture", "SetTexture", "GetTextureStageState", "SetTextureStageState", "ValidateDevice", "ApplyStateBlock", "CaptureStateBlock", "DeleteStateBlock", "CreateStateBlock", "Load", "LightEnable", "GetLightEnable", "SetClipPlane", "GetClipPlane", "GetInfo" };
static const unsigned char k_argc_IDirect3DDevice7[] = {
    2, 0, 0, 1, 2, 0, 0, 1, 2, 1, 6, 2, 2, 1, 2, 1, 1, 1, 2, 2, 2, 2, 0, 1, 1, 5, 7, 1, 1, 5, 7, 5, 7, 5, 2, 2, 3, 3, 1, 1, 1, 1, 2, 5, 2, 2, 2, 2, 3 };
enum {
    VT_IDirect3DDevice7_QueryInterface, VT_IDirect3DDevice7_AddRef, VT_IDirect3DDevice7_Release, VT_IDirect3DDevice7_GetCaps, VT_IDirect3DDevice7_EnumTextureFormats, VT_IDirect3DDevice7_BeginScene, VT_IDirect3DDevice7_EndScene, VT_IDirect3DDevice7_GetDirect3D, VT_IDirect3DDevice7_SetRenderTarget, VT_IDirect3DDevice7_GetRenderTarget, VT_IDirect3DDevice7_Clear, VT_IDirect3DDevice7_SetTransform, VT_IDirect3DDevice7_GetTransform, VT_IDirect3DDevice7_SetViewport, VT_IDirect3DDevice7_MultiplyTransform, VT_IDirect3DDevice7_GetViewport, VT_IDirect3DDevice7_SetMaterial, VT_IDirect3DDevice7_GetMaterial, VT_IDirect3DDevice7_SetLight, VT_IDirect3DDevice7_GetLight, VT_IDirect3DDevice7_SetRenderState, VT_IDirect3DDevice7_GetRenderState, VT_IDirect3DDevice7_BeginStateBlock, VT_IDirect3DDevice7_EndStateBlock, VT_IDirect3DDevice7_PreLoad, VT_IDirect3DDevice7_DrawPrimitive, VT_IDirect3DDevice7_DrawIndexedPrimitive, VT_IDirect3DDevice7_SetClipStatus, VT_IDirect3DDevice7_GetClipStatus, VT_IDirect3DDevice7_DrawPrimitiveStrided, VT_IDirect3DDevice7_DrawIndexedPrimitiveStrided, VT_IDirect3DDevice7_DrawPrimitiveVB, VT_IDirect3DDevice7_DrawIndexedPrimitiveVB, VT_IDirect3DDevice7_ComputeSphereVisibility, VT_IDirect3DDevice7_GetTexture, VT_IDirect3DDevice7_SetTexture, VT_IDirect3DDevice7_GetTextureStageState, VT_IDirect3DDevice7_SetTextureStageState, VT_IDirect3DDevice7_ValidateDevice, VT_IDirect3DDevice7_ApplyStateBlock, VT_IDirect3DDevice7_CaptureStateBlock, VT_IDirect3DDevice7_DeleteStateBlock, VT_IDirect3DDevice7_CreateStateBlock, VT_IDirect3DDevice7_Load, VT_IDirect3DDevice7_LightEnable, VT_IDirect3DDevice7_GetLightEnable, VT_IDirect3DDevice7_SetClipPlane, VT_IDirect3DDevice7_GetClipPlane, VT_IDirect3DDevice7_GetInfo };

#endif
