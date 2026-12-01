/* WiiMC+ simulator: the part of libogc's graphics (GX) and maths (gu) that
 * WiiMC's drawing code uses, done in software on the PC (gx_soft.cpp).
 * Same names and arguments as libogc: the drawing code is compiled as is. */
#ifndef SIM_GCCORE_H
#define SIM_GCCORE_H
#include "gctypes.h"
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { u8 r, g, b, a; } GXColor;
typedef struct { f32 x, y, z; } guVector;
typedef f32 Mtx[3][4];
typedef f32 Mtx44[4][4];
typedef f32 (*MtxP)[4];
typedef struct { u32 val[8]; } GXTexObj;
typedef struct { u16 fbWidth, efbHeight, xfbHeight, viTVMode, viXOrigin, viYOrigin, viWidth, viHeight; } GXRModeObj;
typedef void (*GXDrawDoneCallback)(void);
typedef struct { u16 x, y; } lwp_dummy;
typedef u32 lwp_t; typedef u32 mutex_t; typedef u32 lwpq_t;
#define LWP_THREAD_NULL 0xffffffff
/* threads and locks: the simulator draws from one thread (sim_stubs.cpp) */
s32 LWP_MutexInit(mutex_t *mutex, bool use_recursive);
s32 LWP_MutexLock(mutex_t mutex);
s32 LWP_MutexTryLock(mutex_t mutex);
s32 LWP_MutexUnlock(mutex_t mutex);
s32 LWP_MutexDestroy(mutex_t mutex);
s32 LWP_SuspendThread(lwp_t t);
s32 LWP_ResumeThread(lwp_t t);
int LWP_ThreadIsSuspended(lwp_t t);
u32 IRQ_Disable(void);
void IRQ_Restore(u32 level);
#define _CPU_ISR_Disable(l) ((l) = 0)
#define _CPU_ISR_Restore(l) ((void)(l))
#define LWP_MUTEX_NULL 0xffffffff

enum { GX_FALSE = 0, GX_TRUE = 1 };
/* the GameCube pad */
#define PAD_BUTTON_LEFT 0x0001
#define PAD_BUTTON_RIGHT 0x0002
#define PAD_BUTTON_DOWN 0x0004
#define PAD_BUTTON_UP 0x0008
#define PAD_TRIGGER_Z 0x0010
#define PAD_TRIGGER_R 0x0020
#define PAD_TRIGGER_L 0x0040
#define PAD_BUTTON_A 0x0100
#define PAD_BUTTON_B 0x0200
#define PAD_BUTTON_X 0x0400
#define PAD_BUTTON_Y 0x0800
#define PAD_BUTTON_MENU 0x1000
#define PAD_BUTTON_START 0x1000
u16 PAD_ButtonsDown(int pad); u16 PAD_ButtonsHeld(int pad); u16 PAD_ButtonsUp(int pad);
s8 PAD_StickX(int pad); s8 PAD_StickY(int pad); s8 PAD_SubStickX(int pad); s8 PAD_SubStickY(int pad);
u8 PAD_TriggerL(int pad); u8 PAD_TriggerR(int pad);
enum { GX_POINTS = 0xB8, GX_LINES = 0xA8, GX_LINESTRIP = 0xB0, GX_TRIANGLES = 0x90,
	GX_TRIANGLESTRIP = 0x98, GX_TRIANGLEFAN = 0xA0, GX_QUADS = 0x80 };
enum { GX_VTXFMT0 = 0, GX_VTXFMT1, GX_VTXFMT2, GX_VTXFMT3, GX_VTXFMT4, GX_VTXFMT5, GX_VTXFMT6, GX_VTXFMT7 };
#define GX_VTXFMT GX_VTXFMT0
enum { GX_VA_PTNMTXIDX = 0, GX_VA_POS = 9, GX_VA_NRM, GX_VA_CLR0, GX_VA_CLR1, GX_VA_TEX0 };
enum { GX_NONE = 0, GX_DIRECT, GX_INDEX8, GX_INDEX16 };
enum { GX_POS_XY = 0, GX_POS_XYZ, GX_CLR_RGB = 0, GX_CLR_RGBA, GX_TEX_S = 0, GX_TEX_ST };
enum { GX_U8 = 0, GX_S8, GX_U16, GX_S16, GX_F32, GX_RGB565 = 0, GX_RGB8, GX_RGBX8, GX_RGBA4, GX_RGBA6, GX_RGBA8 };
enum { GX_TEVSTAGE0 = 0 };
enum { GX_MODULATE = 0, GX_DECAL, GX_BLEND, GX_REPLACE, GX_PASSCLR };
enum { GX_TEXMAP0 = 0, GX_TEXMAP_NULL = 0xff, GX_TEXCOORD0 = 0, GX_TEXCOORDNULL = 0xff, GX_COLOR0A0 = 4, GX_COLORNULL = 0xff };
enum { GX_CLAMP = 0, GX_REPEAT, GX_MIRROR };
enum { GX_NEAR = 0, GX_LINEAR };
enum { GX_TF_I4 = 0, GX_TF_I8, GX_TF_IA4, GX_TF_IA8, GX_TF_RGB565, GX_TF_RGB5A3, GX_TF_RGBA8 };
enum { GX_PNMTX0 = 0, GX_ORTHOGRAPHIC = 1, GX_PERSPECTIVE = 0 };
enum { GX_BM_NONE = 0, GX_BM_BLEND, GX_BL_SRCALPHA = 4, GX_BL_INVSRCALPHA = 5, GX_LO_CLEAR = 0 };

void GX_Begin(u8 primitve, u8 vtxfmt, u16 vtxcnt);
void GX_End(void);
void GX_Position3f32(f32 x, f32 y, f32 z);
void GX_Position2f32(f32 x, f32 y);
void GX_Position2s16(s16 x, s16 y);
void GX_Position3s16(s16 x, s16 y, s16 z);
void GX_Color4u8(u8 r, u8 g, u8 b, u8 a);
void GX_Color1u32(u32 c);
void GX_TexCoord2f32(f32 s, f32 t);
void GX_InitTexObj(GXTexObj *obj, void *img, u16 wd, u16 ht, u8 fmt, u8 wrap_s, u8 wrap_t, u8 mipmap);
void GX_InitTexObjFilterMode(GXTexObj *obj, u8 minfilt, u8 magfilt);
void GX_LoadTexObj(GXTexObj *obj, u8 mapid);
void GX_InvalidateTexAll(void);
void GX_SetTevOp(u8 tevstage, u8 mode);
void GX_SetVtxDesc(u8 attr, u8 type);
void GX_ClearVtxDesc(void);
void GX_SetVtxAttrFmt(u8 vtxfmt, u32 vtxattr, u32 comptype, u32 compsize, u32 frac);
void GX_LoadPosMtxImm(Mtx mt, u32 pnidx);
void GX_LoadProjectionMtx(Mtx44 mt, u8 type);
void GX_SetBlendMode(u8 type, u8 src_fact, u8 dst_fact, u8 op);
void GX_SetAlphaUpdate(u8 enable);
void GX_SetNumChans(u8 num);
void GX_SetNumTexGens(u32 nr);
void GX_SetNumTevStages(u8 num);
void GX_SetTevOrder(u8 tevstage, u8 texcoord, u32 texmap, u8 color);
void GX_SetTexCoordGen(u16 texcoord, u32 tgen_typ, u32 tgen_src, u32 mtxsrc);
void GX_SetScissor(u32 xOrigin, u32 yOrigin, u32 wd, u32 ht);
void GX_SetScissorBoxOffset(s32 xoffset, s32 yoffset);
void GX_SetViewport(f32 xOrig, f32 yOrig, f32 wd, f32 ht, f32 nearZ, f32 farZ);
void GX_Flush(void);
void GX_DrawDone(void);
void DCFlushRange(void *startaddress, u32 len);
void DCInvalidateRange(void *startaddress, u32 len);

void guMtxIdentity(Mtx mt);
void guMtxCopy(Mtx src, Mtx dst);
void guMtxConcat(Mtx a, Mtx b, Mtx ab);
void guMtxScaleApply(Mtx src, Mtx dst, f32 xS, f32 yS, f32 zS);
void guMtxTransApply(Mtx src, Mtx dst, f32 xT, f32 yT, f32 zT);
void guMtxRotAxisDeg(Mtx mt, guVector *axis, f32 deg);
void guOrtho(Mtx44 mt, f32 t, f32 b, f32 l, f32 r, f32 n, f32 f);

u64 gettime(void);
u32 diff_sec(u64 start, u64 end);
u32 diff_msec(u64 start, u64 end);
u32 diff_usec(u64 start, u64 end);
#define ticks_to_millisecs(t) ((t) / 1000ULL)
#define ticks_to_microsecs(t) (t)
#define millisecs_to_ticks(t) ((u64)(t) * 1000ULL)
#define secs_to_ticks(t) ((u64)(t) * 1000000ULL)

#ifdef __cplusplus
}
#endif
#endif

// conf / video (Settings > Screen): the simulator's Wii is a 4:3 TV, 480i
#ifndef SIM_CONF
#define SIM_CONF
#define CONF_ASPECT_4_3  0
#define CONF_ASPECT_16_9 1
s32 CONF_GetAspectRatio(void);
static inline s32 IOS_GetVersion(void) { return 58; }
s32 CONF_GetProgressiveScan(void);
u32 VIDEO_HaveComponentCable(void);
#define CONF_VIDEO_NTSC 0
#define CONF_VIDEO_PAL  1
#define CONF_VIDEO_MPAL 2
#define CONF_SOUND_MONO     0
#define CONF_SOUND_STEREO   1
#define CONF_SOUND_SURROUND 2
s32 CONF_GetEuRGB60(void);
s32 CONF_GetVideo(void);
s32 CONF_GetSoundMode(void);
#endif
