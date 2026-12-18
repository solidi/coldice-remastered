#include "hud.h"
#include "cl_util.h"

// Triangle rendering apis are in gEngfuncs.pTriAPI

#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "triangleapi.h"
#include "Exports.h"

#include "com_model.h"

#include <math.h>
typedef struct
{
	short type;
	short texFormat;
	int width;
	int height;
} msprite_t;

model_s* TRI_pModel = NULL;

extern cvar_t *cl_hudscale;
extern cvar_t *cl_hudbend;

void TriHud_Init()
{
}

void TriHUD_VidInit()
{
	TRI_pModel = NULL;
}

void TRI_GetSpriteParms(model_t* pSprite, int* frameWidth, int* frameHeight)
{
	if (!pSprite || pSprite->type != mod_sprite)
		return;

	msprite_t* pSpr = (msprite_t*)pSprite->cache.data;

	*frameWidth = pSpr->width;
	*frameHeight = pSpr->height;
}

#define HUDSCALE_MIN 0.25f
#define HUDSCALE_MAX 4.0f

static int g_iHudAnchorX = HUD_ANCHOR_AUTO;
static int g_iHudAnchorY = HUD_ANCHOR_AUTO;

bool TRI_HudScaleEnabled(void)
{
	return cl_hudscale && cl_hudscale->value > 0;
}

// cl_hudscale is a plain multiplier of the stock HUD size: 1 draws everything exactly where
// and as big as cl_hudscale 0 does, 2 doubles it. HUD_ANCHOR_NONE scopes draw unscaled.
float TRI_HudScale(void)
{
	if (!TRI_HudScaleEnabled())
		return 1.0f;

	if (g_iHudAnchorX == HUD_ANCHOR_NONE || g_iHudAnchorY == HUD_ANCHOR_NONE)
		return 1.0f;

	return fmin(fmax(cl_hudscale->value, HUDSCALE_MIN), HUDSCALE_MAX);
}

void TRI_GetHudAnchor(int* x, int* y)
{
	*x = g_iHudAnchorX;
	*y = g_iHudAnchorY;
}

void TRI_SetHudAnchor(int x, int y)
{
	g_iHudAnchorX = x;
	g_iHudAnchorY = y;
}

// AUTO picks the anchor from the thirds of the screen the element's centre falls in.
static int TRI_ResolveAnchor(int anchor, float start, float size, float screen)
{
	if (anchor != HUD_ANCHOR_AUTO)
		return anchor;

	float mid = start + size * 0.5f;
	if (mid < screen / 3.0f)
		return HUD_ANCHOR_START;
	if (mid > screen * 2.0f / 3.0f)
		return HUD_ANCHOR_END;
	return HUD_ANCHOR_CENTER;
}

static float TRI_MapCoord(float v, float screen, int anchor, float scale)
{
	switch (anchor)
	{
	case HUD_ANCHOR_END:
		return screen - (screen - v) * scale;
	case HUD_ANCHOR_CENTER:
		return screen * 0.5f + (v - screen * 0.5f) * scale;
	default:
		return v * scale;
	}
}

// Both edges are mapped and rounded, so adjacent pieces of one widget (digits, triangle rows,
// crosshair bars) stay seamless instead of accumulating per-piece rounding gaps.
static void TRI_MapSpan(int* pos, int* size, float screen, int anchor, float scale)
{
	if (!pos)
	{
		if (size)
			*size = (int)floor(*size * scale + 0.5f);
		return;
	}

	float start = (float)*pos;
	float length = size ? (float)*size : 0.0f;
	anchor = TRI_ResolveAnchor(anchor, start, length, screen);

	int a = (int)floor(TRI_MapCoord(start, screen, anchor, scale) + 0.5f);
	*pos = a;

	if (size)
	{
		int b = (int)floor(TRI_MapCoord(start + length, screen, anchor, scale) + 0.5f);
		int scaled = b - a;
		if (length > 0 && scaled < 1)
			scaled = 1;
		*size = scaled;
	}
}

void TRI_HudMapRect(int* x, int* y, int* w, int* h, bool swap)
{
	float scale = TRI_HudScale();
	if (scale == 1.0f)
		return;

	int anchorY = g_iHudAnchorY;
	if (!swap && anchorY == HUD_ANCHOR_AUTO)
		anchorY = HUD_ANCHOR_START;

	TRI_MapSpan(x, w, (float)ScreenWidth, g_iHudAnchorX, scale);
	TRI_MapSpan(y, h, (float)ScreenHeight, anchorY, scale);
}

void TRI_SprDrawStretchPic(model_t* pModel, int frame, float x, float y, float w, float h, float s1, float t1, float s2, float t2)
{
	if (!pModel) // missing sprites
		return;

	gEngfuncs.pTriAPI->SpriteTexture(pModel, frame);

	float drift = (((w + h)/ 2) * cl_hudbend->value);
	if (x > (ScreenWidth / 2))
		drift *= -1;

	// bend down on top sprites
	if (y < (ScreenHeight * .75))
		drift *= -1;

/*
	float multipler = 1;
	if (x < (ScreenWidth/2))
		multipler = ((ScreenWidth/2) - x) * 0.05;
	else
		multipler = (x - (ScreenWidth/2)) * 0.05;
	multipler = min(max(multipler, 1), 4);
	drift *= multipler;*/
	//h *= (multipler / 2);
	//w *= (multipler / 2);

	gEngfuncs.pTriAPI->Begin(TRI_QUADS);

	gEngfuncs.pTriAPI->TexCoord2f(s1, t1);
	gEngfuncs.pTriAPI->Vertex3f(x, y + drift, 0);

	gEngfuncs.pTriAPI->TexCoord2f(s2, t1);
	gEngfuncs.pTriAPI->Vertex3f(x + w, y, 0);

	gEngfuncs.pTriAPI->TexCoord2f(s2, t2);
	gEngfuncs.pTriAPI->Vertex3f(x + w, y + h, 0);

	gEngfuncs.pTriAPI->TexCoord2f(s1, t2);
	gEngfuncs.pTriAPI->Vertex3f(x, y + h + drift, 0);

	gEngfuncs.pTriAPI->End();
}

void TRI_SprDrawGeneric(int frame, int x, int y, const wrect_t* prc, bool changepos, bool swap)
{
	if (!TRI_HudScaleEnabled())
	{
		gEngfuncs.pfnSPR_Draw(frame, x, y, prc);
		return;
	}

	float s1, s2, t1, t2;
	int w, h;

	TRI_GetSpriteParms(TRI_pModel, &w, &h);

	if (w == 0 || h == 0) {
		return;
	}

	if (prc)
	{
		wrect_t rc = *prc;

		if (rc.left <= 0 || rc.left >= w)
			rc.left = 0;
		if (rc.top <= 0 || rc.top >= h)
			rc.top = 0;
		if (rc.right <= 0 || rc.right > w)
			rc.right = w;
		if (rc.bottom <= 0 || rc.bottom > h)
			rc.bottom = h;

		s1 = (float)rc.left / w;
		t1 = (float)rc.top / h;
		s2 = (float)rc.right / w;
		t2 = (float)rc.bottom / h;
		w = rc.right - rc.left;
		h = rc.bottom - rc.top;
	}
	else
	{
		s1 = t1 = 0.0f;
		s2 = t2 = 1.0f;
	}

	if (!changepos)
	{
		// Screen-centred sprite: only the size scales
		TRI_HudMapRect(NULL, NULL, &w, &h);
		x = (ScreenWidth - w) / 2;
		y = (ScreenHeight - h) / 2;
	}
	else
		TRI_HudMapRect(&x, &y, &w, &h, swap);

	TRI_SprDrawStretchPic(TRI_pModel, frame, x, y, w, h, s1, t1, s2, t2);
}

void TRI_SprDrawAdditive(int frame, int x, int y, const wrect_t* prc, bool changepos, bool swap)
{
	if (!TRI_HudScaleEnabled())
	{
		gEngfuncs.pfnSPR_DrawAdditive(frame, x, y, prc);
		return;
	}

	gEngfuncs.pTriAPI->RenderMode(kRenderTransAdd);

	TRI_SprDrawGeneric(frame, x, y, prc, changepos, swap);

	gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
}

void TRI_SprSet(HSPRITE spr, int r, int g, int b)
{
	if (!TRI_HudScaleEnabled())
	{
		gEngfuncs.pfnSPR_Set(spr, r, g, b);
		return;
	}

	TRI_pModel = (model_s*)gEngfuncs.GetSpritePointer(spr);
	gEngfuncs.pTriAPI->Color4ub(r, g, b, 255);
}

void TRI_FillRGBA(int x, int y, int width, int height, int r, int g, int b, int a, bool swap)
{
	TRI_HudMapRect(&x, &y, &width, &height, swap);

	gEngfuncs.pfnFillRGBA(x, y, width, height, r, g, b, a);
}

/*
void SetCrosshair(HSPRITE hspr, wrect_t rc, int r, int g, int b)
{
	gHUD.crossspr.spr = hspr;
	gHUD.crossspr.rc = rc;
	gHUD.crossspr.r = r;
	gHUD.crossspr.g = g;
	gHUD.crossspr.b = b;
}
*/
