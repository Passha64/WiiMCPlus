/****************************************************************************
 * WiiMC+ simulator (tools/sim/README.md)
 *
 * gx_soft.cpp: the graphics chip of the Wii (GX), the part WiiMC's menu
 * uses, done in software into a 640x480 picture. WiiMC's drawing code
 * (libwiigui, look, FreeTypeGX, menu_drawimg.cpp) is compiled unchanged on
 * the PC and calls these functions as it calls libogc on the Wii.
 *
 * What it does like the chip: quads / triangle strips and fans, a position
 * matrix (2D), a colour per vertex, one texture (RGBA8 / I8 / IA8 / RGB565 /
 * RGB5A3 in the chip's 4x4 tiles), bilinear filtering with clamp, the TEV
 * modes MODULATE / REPLACE / PASSCLR, alpha blending over the picture.
 ***************************************************************************/

#include <gccore.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include <png.h>
#include "sim.h"

static float fb[SIM_H][SIM_W][3];          // the picture, 0..1
extern int screenwidth;
static inline int SimW() { return screenwidth < SIM_W ? screenwidth : SIM_W; } // the picture's width
static Mtx posMtx;                          // GX_LoadPosMtxImm
static int tevMode = GX_PASSCLR;
static bool texOn = false;                  // GX_SetVtxDesc(GX_VA_TEX0, ...)

struct Tex { const u8 *data; int w, h, fmt; };
static Tex tex;

struct Vtx { float x, y, s, t, r, g, b, a; };
static Vtx verts[4096];
static int vcount = 0, prim = GX_QUADS;
static Vtx cur;
static bool havePos = false;

// ---------------------------------------------------------------------------
// textures: one texel as r, g, b, a (0..1)
// ---------------------------------------------------------------------------
static void Texel(int x, int y, float *c)
{
	if(x < 0) x = 0; if(y < 0) y = 0;
	if(x >= tex.w) x = tex.w - 1; if(y >= tex.h) y = tex.h - 1;
	const u8 *d = tex.data;
	switch(tex.fmt)
	{
		case GX_TF_RGBA8:
		{
			// 4x4 tiles of 64 bytes: 16 AR pairs, then 16 GB pairs
			int tile = ((y >> 2) * (tex.w >> 2) + (x >> 2)) * 64;
			int i = ((y & 3) << 2) + (x & 3);
			c[3] = d[tile + i * 2] / 255.0f;
			c[0] = d[tile + i * 2 + 1] / 255.0f;
			c[1] = d[tile + 32 + i * 2] / 255.0f;
			c[2] = d[tile + 32 + i * 2 + 1] / 255.0f;
			break;
		}
		case GX_TF_I8:
		{
			// 8x4 tiles
			int tile = ((y >> 2) * (tex.w >> 3) + (x >> 3)) * 32;
			float v = d[tile + ((y & 3) << 3) + (x & 7)] / 255.0f;
			c[0] = c[1] = c[2] = c[3] = v;
			break;
		}
		case GX_TF_IA8:
		{
			int tile = ((y >> 2) * (tex.w >> 2) + (x >> 2)) * 32;
			int i = (((y & 3) << 2) + (x & 3)) * 2;
			c[3] = d[tile + i] / 255.0f;
			c[0] = c[1] = c[2] = d[tile + i + 1] / 255.0f;
			break;
		}
		case GX_TF_RGB565:
		case GX_TF_RGB5A3:
		{
			int tile = ((y >> 2) * (tex.w >> 2) + (x >> 2)) * 32;
			int i = (((y & 3) << 2) + (x & 3)) * 2;
			u16 p = (d[tile + i] << 8) | d[tile + i + 1];
			if(tex.fmt == GX_TF_RGB565)
			{
				c[0] = ((p >> 11) & 31) / 31.0f; c[1] = ((p >> 5) & 63) / 63.0f; c[2] = (p & 31) / 31.0f; c[3] = 1;
			}
			else if(p & 0x8000)
			{
				c[0] = ((p >> 10) & 31) / 31.0f; c[1] = ((p >> 5) & 31) / 31.0f; c[2] = (p & 31) / 31.0f; c[3] = 1;
			}
			else
			{
				c[3] = ((p >> 12) & 7) / 7.0f; c[0] = ((p >> 8) & 15) / 15.0f; c[1] = ((p >> 4) & 15) / 15.0f; c[2] = (p & 15) / 15.0f;
			}
			break;
		}
		default:
			c[0] = c[1] = c[2] = c[3] = 1;
	}
}

// bilinear, as the chip's GX_LINEAR (the default of GX_InitTexObj)
static void Sample(float s, float t, float *c)
{
	float x = s * tex.w - 0.5f, y = t * tex.h - 0.5f;
	int x0 = (int)floorf(x), y0 = (int)floorf(y);
	float fx = x - x0, fy = y - y0;
	float a[4], b[4], e[4], f[4];
	Texel(x0, y0, a); Texel(x0 + 1, y0, b); Texel(x0, y0 + 1, e); Texel(x0 + 1, y0 + 1, f);
	for(int i = 0; i < 4; i++)
		c[i] = (a[i] * (1 - fx) + b[i] * fx) * (1 - fy) + (e[i] * (1 - fx) + f[i] * fx) * fy;
}

// ---------------------------------------------------------------------------
// one triangle: every pixel whose centre is inside
// ---------------------------------------------------------------------------
static void Triangle(const Vtx &p0, const Vtx &p1, const Vtx &p2)
{
	float area = (p1.x - p0.x) * (p2.y - p0.y) - (p2.x - p0.x) * (p1.y - p0.y);
	if(fabsf(area) < 1e-6f)
		return;
	int minX = (int)floorf(fminf(p0.x, fminf(p1.x, p2.x))), maxX = (int)ceilf(fmaxf(p0.x, fmaxf(p1.x, p2.x)));
	int minY = (int)floorf(fminf(p0.y, fminf(p1.y, p2.y))), maxY = (int)ceilf(fmaxf(p0.y, fmaxf(p1.y, p2.y)));
	if(minX < 0) minX = 0; if(minY < 0) minY = 0;
	if(maxX > SimW()) maxX = SimW(); if(maxY > SIM_H) maxY = SIM_H;
	for(int y = minY; y < maxY; y++)
		for(int x = minX; x < maxX; x++)
		{
			float px = x + 0.5f, py = y + 0.5f;
			float w0 = ((p1.x - px) * (p2.y - py) - (p2.x - px) * (p1.y - py)) / area;
			float w1 = ((p2.x - px) * (p0.y - py) - (p0.x - px) * (p2.y - py)) / area;
			float w2 = 1 - w0 - w1;
			const float eps = -1e-5f;
			if(w0 < eps || w1 < eps || w2 < eps)
				continue;
			float col[4] = {
				(w0 * p0.r + w1 * p1.r + w2 * p2.r) / 255.0f, (w0 * p0.g + w1 * p1.g + w2 * p2.g) / 255.0f,
				(w0 * p0.b + w1 * p1.b + w2 * p2.b) / 255.0f, (w0 * p0.a + w1 * p1.a + w2 * p2.a) / 255.0f };
			float out[4];
			if(texOn && tex.data && tevMode != GX_PASSCLR)
			{
				float tc[4];
				Sample(w0 * p0.s + w1 * p1.s + w2 * p2.s, w0 * p0.t + w1 * p1.t + w2 * p2.t, tc);
				if(tevMode == GX_REPLACE)
					memcpy(out, tc, sizeof(out));
				else // GX_MODULATE (and the others, close enough for the menu)
					for(int i = 0; i < 4; i++) out[i] = tc[i] * col[i];
			}
			else
				memcpy(out, col, sizeof(out));
			float a = out[3];
			for(int i = 0; i < 3; i++)
				fb[y][x][i] = fb[y][x][i] * (1 - a) + out[i] * a;
		}
}

// ---------------------------------------------------------------------------
// GX
// ---------------------------------------------------------------------------
extern "C" {

void GX_Begin(u8 p, u8 vtxfmt, u16 n) { (void)vtxfmt; (void)n; prim = p; vcount = 0; havePos = false; }

static void Emit()
{
	if(havePos && vcount < 4096)
		verts[vcount++] = cur;
	havePos = false;
}

void GX_End(void)
{
	Emit();
	switch(prim)
	{
		case GX_QUADS:
			for(int i = 0; i + 3 < vcount; i += 4)
			{
				Triangle(verts[i], verts[i + 1], verts[i + 2]);
				Triangle(verts[i], verts[i + 2], verts[i + 3]);
			}
			break;
		case GX_TRIANGLES:
			for(int i = 0; i + 2 < vcount; i += 3) Triangle(verts[i], verts[i + 1], verts[i + 2]);
			break;
		case GX_TRIANGLESTRIP:
			for(int i = 0; i + 2 < vcount; i++) Triangle(verts[i], verts[i + 1], verts[i + 2]);
			break;
		case GX_TRIANGLEFAN:
			for(int i = 1; i + 1 < vcount; i++) Triangle(verts[0], verts[i], verts[i + 1]);
			break;
		default: break; // lines and points: not used by the menu's look
	}
	vcount = 0;
}

static void Position(f32 x, f32 y, f32 z)
{
	Emit(); // a new position begins a new vertex
	cur.x = posMtx[0][0] * x + posMtx[0][1] * y + posMtx[0][2] * z + posMtx[0][3];
	cur.y = posMtx[1][0] * x + posMtx[1][1] * y + posMtx[1][2] * z + posMtx[1][3];
	cur.r = cur.g = cur.b = cur.a = 255;
	cur.s = cur.t = 0;
	havePos = true;
}
void GX_Position3f32(f32 x, f32 y, f32 z) { Position(x, y, z); }
void GX_Position2f32(f32 x, f32 y) { Position(x, y, 0); }
void GX_Position2s16(s16 x, s16 y) { Position(x, y, 0); }
void GX_Position3s16(s16 x, s16 y, s16 z) { Position(x, y, z); }
void GX_Color4u8(u8 r, u8 g, u8 b, u8 a) { cur.r = r; cur.g = g; cur.b = b; cur.a = a; }
void GX_Color1u32(u32 c) { GX_Color4u8(c >> 24, c >> 16, c >> 8, c); }
void GX_TexCoord2f32(f32 s, f32 t) { cur.s = s; cur.t = t; }

void GX_InitTexObj(GXTexObj *o, void *img, u16 wd, u16 ht, u8 fmt, u8, u8, u8)
{
	o->val[0] = (u32)(uintptr_t)img; // the pointer, in two halves (64-bit PC)
	o->val[1] = (u32)((uintptr_t)img >> 32);
	o->val[2] = wd; o->val[3] = ht; o->val[4] = fmt;
}
void GX_InitTexObjFilterMode(GXTexObj *, u8, u8) {}
void GX_LoadTexObj(GXTexObj *o, u8)
{
	tex.data = (const u8 *)(uintptr_t)(((u64)o->val[1] << 32) | o->val[0]);
	tex.w = o->val[2]; tex.h = o->val[3]; tex.fmt = o->val[4];
}
void GX_InvalidateTexAll(void) {}
void GX_SetTevOp(u8, u8 mode) { tevMode = mode; }
void GX_SetVtxDesc(u8 attr, u8 type) { if(attr == GX_VA_TEX0) texOn = (type != GX_NONE); }
void GX_ClearVtxDesc(void) { texOn = false; }
void GX_SetVtxAttrFmt(u8, u32, u32, u32, u32) {}
void GX_LoadPosMtxImm(Mtx mt, u32) { memcpy(posMtx, mt, sizeof(Mtx)); }
void GX_LoadProjectionMtx(Mtx44, u8) {}
void GX_SetBlendMode(u8, u8, u8, u8) {}
void GX_SetAlphaUpdate(u8) {}
void GX_SetNumChans(u8) {}
void GX_SetNumTexGens(u32) {}
void GX_SetNumTevStages(u8) {}
void GX_SetTevOrder(u8, u8, u32, u8) {}
void GX_SetTexCoordGen(u16, u32, u32, u32) {}
void GX_SetScissor(u32, u32, u32, u32) {}
void GX_SetScissorBoxOffset(s32, s32) {}
void GX_SetViewport(f32, f32, f32, f32, f32, f32) {}
void GX_Flush(void) {}
void GX_DrawDone(void) {}
void DCFlushRange(void *, u32) {}
void DCInvalidateRange(void *, u32) {}

// gu: 3x4 matrices as libogc
void guMtxIdentity(Mtx m) { memset(m, 0, sizeof(Mtx)); m[0][0] = m[1][1] = m[2][2] = 1; }
void guMtxCopy(Mtx s, Mtx d) { memcpy(d, s, sizeof(Mtx)); }
void guMtxConcat(Mtx a, Mtx b, Mtx ab)
{
	Mtx t;
	for(int i = 0; i < 3; i++)
		for(int j = 0; j < 4; j++)
			t[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + (j == 3 ? a[i][3] : 0);
	memcpy(ab, t, sizeof(Mtx));
}
void guMtxScaleApply(Mtx s, Mtx d, f32 x, f32 y, f32 z)
{
	for(int j = 0; j < 4; j++) { d[0][j] = s[0][j] * x; d[1][j] = s[1][j] * y; d[2][j] = s[2][j] * z; }
}
void guMtxTransApply(Mtx s, Mtx d, f32 x, f32 y, f32 z)
{
	if(s != d) memcpy(d, s, sizeof(Mtx));
	d[0][3] += x; d[1][3] += y; d[2][3] += z;
}
void guMtxRotAxisDeg(Mtx m, guVector *axis, f32 deg)
{
	// only the z axis is used by the menu
	(void)axis;
	float r = deg * (float)M_PI / 180.0f, c = cosf(r), s = sinf(r);
	guMtxIdentity(m);
	m[0][0] = c; m[0][1] = -s; m[1][0] = s; m[1][1] = c;
}
void guOrtho(Mtx44 mt, f32, f32, f32, f32, f32, f32) { memset(mt, 0, sizeof(Mtx44)); }

// time: microseconds of the PC
u64 gettime(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (u64)ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000;
}
u32 diff_usec(u64 a, u64 b) { return (u32)(b - a); }
u32 diff_msec(u64 a, u64 b) { return (u32)((b - a) / 1000); }
u32 diff_sec(u64 a, u64 b) { return (u32)((b - a) / 1000000); }

} // extern "C"

// ---------------------------------------------------------------------------
// the picture
// ---------------------------------------------------------------------------
void SimClear(GXColor c)
{
	for(int y = 0; y < SIM_H; y++)
		for(int x = 0; x < SimW(); x++)
		{
			fb[y][x][0] = c.r / 255.0f; fb[y][x][1] = c.g / 255.0f; fb[y][x][2] = c.b / 255.0f;
		}
	guMtxIdentity(posMtx);
}

void SimResetMatrix() { guMtxIdentity(posMtx); }

bool SimSavePng(const char *path)
{
	FILE *f = fopen(path, "wb");
	if(!f) return false;
	png_structp p = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
	png_infop info = png_create_info_struct(p);
	png_init_io(p, f);
	png_set_IHDR(p, info, SimW(), SIM_H, 8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE,
		PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
	png_write_info(p, info);
	static u8 row[SIM_W * 3];
	for(int y = 0; y < SIM_H; y++)
	{
		for(int x = 0; x < SimW(); x++)
			for(int i = 0; i < 3; i++)
			{
				float v = fb[y][x][i];
				row[x * 3 + i] = (u8)(v < 0 ? 0 : v > 1 ? 255 : v * 255.0f + 0.5f);
			}
		png_write_row(p, row);
	}
	png_write_end(p, info);
	png_destroy_write_struct(&p, &info);
	fclose(f);
	return true;
}
