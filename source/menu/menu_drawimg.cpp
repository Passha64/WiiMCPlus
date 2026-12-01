/****************************************************************************
 * WiiMC+
 *
 * menu_drawimg.cpp
 * Drawing a picture or a rectangle of the menu with the graphics chip
 * (moved from video.cpp). Shared, unchanged, with the simulator on the PC
 * (tools/sim): there the GX calls draw into a picture.
 ***************************************************************************/

#include <gccore.h>
#include "video.h"      // GXmodelView2D
#include "menu_draw.h"  // DrawCheckThread

extern Mtx GXmodelView2D; // the 2D position of the menu (video.cpp; the simulator: identity)

/****************************************************************************
 * Menu_DrawImg
 *
 * Draws the specified image on screen using GX
 ***************************************************************************/
// a picture outside the Wii's memory would stop the graphics chip for
// good (black screen, GUI stuck in GX_DrawDone): not drawn (fix281).
// Pictures and text glyphs both come here.
bool DrawTexOk(const void *data, u16 width, u16 height)
{
#ifdef WIIMC_SIM
	// the PC: any address (the memory of the Wii does not exist there)
	return data && width && height && width <= 1024 && height <= 1024;
#else
	u32 a = (u32)data;
	bool inMem = (a >= 0x80000000 && a < 0x81800000) || (a >= 0x90000000 && a < 0x94000000);
	if(!inMem || width == 0 || height == 0 || width > 1024 || height > 1024)
		return false;
	return true;
#endif
}

void Menu_DrawImg(f32 xpos, f32 ypos, u16 width, u16 height, u8 data[],
	f32 degrees, f32 scaleX, f32 scaleY, u8 alpha, u8 format)
{
	Menu_DrawImgColor(xpos, ypos, width, height, data, degrees, scaleX, scaleY,
		(GXColor){0xff, 0xff, 0xff, alpha}, format);
}

// the same, the picture multiplied by a colour: a white icon takes the
// colour of the theme (look manager, docs/LOOK.md)
void Menu_DrawImgColor(f32 xpos, f32 ypos, u16 width, u16 height, u8 data[],
	f32 degrees, f32 scaleX, f32 scaleY, GXColor color, u8 format)
{
	if(data == NULL)
		return;
	DrawCheckThread("Menu_DrawImg");

	if(!DrawTexOk(data, width, height))
		return;

	// if width/height are not multiples of 4, assume that we correctly 
	// padded the texture and also pad the dimensions
	if(width%4) width += (4-width%4);
	if(height%4) height += (4-height%4);

	GXTexObj texObj;

	//u8 mipmap = GX_FALSE;
	//if(width == 600 && height == 600)
	//	mipmap = GX_TRUE;
	
	GX_InitTexObj(&texObj, data, width, height, format, GX_CLAMP, GX_CLAMP, GX_FALSE);
	//GX_InitTexObjFilterMode(&texObj, GX_NEAR, GX_NEAR);
	GX_LoadTexObj(&texObj, GX_TEXMAP0);
	GX_InvalidateTexAll();

	GX_SetTevOp (GX_TEVSTAGE0, GX_MODULATE);
	GX_SetVtxDesc (GX_VA_TEX0, GX_DIRECT);

	Mtx m,m1,m2, mv;
	width  >>= 1;
	height >>= 1;

	guMtxIdentity (m1);
	guMtxScaleApply(m1,m1,scaleX,scaleY,1.0);
	guVector axis = (guVector) {0 , 0, 1 };
	guMtxRotAxisDeg (m2, &axis, degrees);
	guMtxConcat(m2,m1,m);

	guMtxTransApply(m,m, xpos+width,ypos+height,0);
	guMtxConcat (GXmodelView2D, m, mv);
	GX_LoadPosMtxImm (mv, GX_PNMTX0);

	GX_Begin(GX_QUADS, GX_VTXFMT0,4);
	GX_Position3f32(-width, -height,  0);
	GX_Color4u8(color.r,color.g,color.b,color.a);
	GX_TexCoord2f32(0, 0);

	GX_Position3f32(width, -height,  0);
	GX_Color4u8(color.r,color.g,color.b,color.a);
	GX_TexCoord2f32(1, 0);

	GX_Position3f32(width, height,  0);
	GX_Color4u8(color.r,color.g,color.b,color.a);
	GX_TexCoord2f32(1, 1);

	GX_Position3f32(-width, height,  0);
	GX_Color4u8(color.r,color.g,color.b,color.a);
	GX_TexCoord2f32(0, 1);
	GX_End();
	
	GX_LoadPosMtxImm (GXmodelView2D, GX_PNMTX0);

	GX_SetTevOp (GX_TEVSTAGE0, GX_PASSCLR);
	GX_SetVtxDesc (GX_VA_TEX0, GX_NONE);
}

/****************************************************************************
 * Menu_DrawRectangle
 *
 * Draws a rectangle at the specified coordinates using GX
 ***************************************************************************/
void Menu_DrawRectangle(f32 x, f32 y, f32 width, f32 height, GXColor color, u8 filled)
{
	DrawCheckThread("Menu_DrawRectangle");
	long n = 4;
	f32 x2 = x+width;
	f32 y2 = y+height;
	guVector v[] = {{x,y,0.0f}, {x2,y,0.0f}, {x2,y2,0.0f}, {x,y2,0.0f}, {x,y,0.0f}};
	u8 fmt = GX_TRIANGLEFAN;

	if(!filled)
	{
		fmt = GX_LINESTRIP;
		n = 5;
	}

	GX_Begin(fmt, GX_VTXFMT0, n);
	for(long i=0; i<n; ++i)
	{
		GX_Position3f32(v[i].x, v[i].y,  v[i].z);
		GX_Color4u8(color.r, color.g, color.b, color.a);
	}
	GX_End();
}

