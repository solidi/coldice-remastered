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

// cl_hudbend: strength of the curved-visor bend. 0 = off, 1 = the intended bend, larger values
// bend harder, negative values bend the mirror way (-1 mirrors 1). Returns the signed value,
// clamped to +/-HUDBEND_MAX.
#define HUDBEND_MAX		10.0f
#define HUDBEND_UNIT	0.02f	// peak lift at cl_hudbend 1, as a fraction of the screen height

float TRI_HudBend(void)
{
	if (!cl_hudbend || !cl_hudbend->value)
		return 0.0f;

	return fmin(fmax(cl_hudbend->value, -HUDBEND_MAX), HUDBEND_MAX);
}

// CHudNoBend scopes (widgets with engine text that cannot follow the curve)
static int g_iHudNoBend = 0;

void TRI_PushHudNoBend(void)
{
	g_iHudNoBend++;
}

void TRI_PopHudNoBend(void)
{
	if (g_iHudNoBend > 0)
		g_iHudNoBend--;
}

// Sprites go through the triangle API (stretched, warped quads) when the HUD is scaled or bent;
// otherwise the engine's own sprite calls draw them.
bool TRI_HudTriEnabled(void)
{
	return TRI_HudScaleEnabled() || TRI_HudBend() != 0;
}

static float TRI_Clamp01(float v)
{
	return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

// The bend is one continuous displacement field over the screen, in screen pixels, so every piece
// of a widget (digits, bars, icons, text) lands on the same curve and adjacent pieces stay joined.
//
//  - Vertical weight: 0 in the middle band of the screen (crosshair height), rising smoothly to 1
//    in the top and bottom fifths where the HUD lives.
//  - Horizontal shape: 0 at the left / right screen edge, rising along a smoothstep (no kink at
//    either end) to 1 at the inner third and flat across the middle third, so a corner element
//    rises (bottom) or drops (top) the closer it gets to the centre, and the middle of the screen
//    moves as one piece with the inner ends. A negative cl_hudbend flips the vertical direction.
//  - The outer edges are also pulled in toward the centre, most at the very edge, for either sign
//    (pushing them outward would move corner elements off the screen).
//
// Peak lift is cl_hudbend x HUDBEND_UNIT x screen height (15 px at 1 on 768p). Widgets anchored to the
// horizontal centre move rigidly (no internal warp); HUD_ANCHOR_NONE and vertically centred widgets
// (crosshair ammo, spree circle) are not bent, so world markers and the crosshair stay put.
#define HUDBEND_BAND_START	0.2f	// |ny| where the vertical weight starts
#define HUDBEND_BAND_FULL	0.6f	// |ny| where it reaches 1
#define HUDBEND_INNER		(1.0f / 3.0f)	// |nx| where the horizontal shape reaches 1
#define HUDBEND_INWARD		0.4f	// horizontal pull at the edge, as a fraction of the peak lift

bool TRI_HudBendActive(void)
{
	if (TRI_HudBend() == 0 || g_iHudNoBend > 0)
		return false;

	if (g_iHudAnchorX == HUD_ANCHOR_NONE || g_iHudAnchorY == HUD_ANCHOR_NONE)
		return false;

	if (g_iHudAnchorY == HUD_ANCHOR_CENTER)
		return false;

	return true;
}

void TRI_HudBendOffset(float x, float y, float* dx, float* dy)
{
	*dx = *dy = 0.0f;

	if (!TRI_HudBendActive())
		return;

	const float halfW = ScreenWidth * 0.5f;
	const float halfH = ScreenHeight * 0.5f;
	if (halfW <= 0 || halfH <= 0)
		return;

	const float nx = (x - halfW) / halfW;
	const float ny = (y - halfH) / halfH;

	float u = TRI_Clamp01((fabs(ny) - HUDBEND_BAND_START) / (HUDBEND_BAND_FULL - HUDBEND_BAND_START));
	const float fy = u * u * (3.0f - 2.0f * u);
	if (fy <= 0)
		return;

	// t: 0 at the side edge, 1 at the inner third
	float t = 1.0f;
	if (g_iHudAnchorX != HUD_ANCHOR_CENTER)
		t = TRI_Clamp01((1.0f - fabs(nx)) / (1.0f - HUDBEND_INNER));
	const float fx = t * t * (3.0f - 2.0f * t);
	const float edge = (1.0f - t) * (1.0f - t);

	const float bend = TRI_HudBend();
	const float lift = bend * HUDBEND_UNIT * ScreenHeight;
	*dy = (ny > 0 ? -1.0f : 1.0f) * lift * fx * fy;
	*dx = (nx > 0 ? -1.0f : 1.0f) * fabs(lift) * HUDBEND_INWARD * edge * fy;
}

void TRI_HudBendPoint(int* x, int* y)
{
	float dx, dy;
	TRI_HudBendOffset((float)*x, (float)*y, &dx, &dy);
	*x += (int)floor(dx + 0.5f);
	*y += (int)floor(dy + 0.5f);
}

// Full-screen overlays drawn through the HUD wrappers are never bent
static bool TRI_HudBendRect(float w, float h)
{
	return TRI_HudBendActive() && !(w >= ScreenWidth * 0.5f && h >= ScreenHeight * 0.5f);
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

static void TRI_BendVertex(float x, float y, bool bend)
{
	if (bend)
	{
		float dx, dy;
		TRI_HudBendOffset(x, y, &dx, &dy);
		x += dx;
		y += dy;
	}
	gEngfuncs.pTriAPI->Vertex3f(x, y, 0);
}

// Draws the sprite as a textured quad. Under cl_hudbend the quad is split into a small grid and
// every grid vertex follows the bend field, so a wide sprite curves instead of just shearing.
void TRI_SprDrawStretchPic(model_t* pModel, int frame, float x, float y, float w, float h, float s1, float t1, float s2, float t2, bool bend)
{
	if (!pModel) // missing sprites
		return;

	gEngfuncs.pTriAPI->SpriteTexture(pModel, frame);

	int cols = 1, rows = 1;
	if (bend)
	{
		cols = (int)fmin(fmax(ceil(w / 16.0f), 1.0f), 12.0f);
		rows = (int)fmin(fmax(ceil(h / 32.0f), 1.0f), 4.0f);
	}

	gEngfuncs.pTriAPI->Begin(TRI_QUADS);

	for (int j = 0; j < rows; j++)
	{
		const float v0 = (float)j / rows, v1 = (float)(j + 1) / rows;
		const float ya = y + h * v0, yb = y + h * v1;
		const float ta = t1 + (t2 - t1) * v0, tb = t1 + (t2 - t1) * v1;

		for (int i = 0; i < cols; i++)
		{
			const float u0 = (float)i / cols, u1 = (float)(i + 1) / cols;
			const float xa = x + w * u0, xb = x + w * u1;
			const float sa = s1 + (s2 - s1) * u0, sb = s1 + (s2 - s1) * u1;

			gEngfuncs.pTriAPI->TexCoord2f(sa, ta);
			TRI_BendVertex(xa, ya, bend);

			gEngfuncs.pTriAPI->TexCoord2f(sb, ta);
			TRI_BendVertex(xb, ya, bend);

			gEngfuncs.pTriAPI->TexCoord2f(sb, tb);
			TRI_BendVertex(xb, yb, bend);

			gEngfuncs.pTriAPI->TexCoord2f(sa, tb);
			TRI_BendVertex(xa, yb, bend);
		}
	}

	gEngfuncs.pTriAPI->End();
}

void TRI_SprDrawGeneric(int frame, int x, int y, const wrect_t* prc, bool changepos, bool swap)
{
	if (!TRI_HudTriEnabled())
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

	// Screen-centred sprites (the engine crosshair copy) are never bent
	const bool bend = changepos && TRI_HudBendRect((float)w, (float)h);
	TRI_SprDrawStretchPic(TRI_pModel, frame, x, y, w, h, s1, t1, s2, t2, bend);
}

void TRI_SprDrawAdditive(int frame, int x, int y, const wrect_t* prc, bool changepos, bool swap)
{
	if (!TRI_HudTriEnabled())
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
	if (!TRI_HudTriEnabled())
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

	// Engine fills cannot warp, so under cl_hudbend a fill moves with the bend at its centre
	if (TRI_HudBendRect((float)width, (float)height))
	{
		float dx, dy;
		TRI_HudBendOffset(x + width * 0.5f, y + height * 0.5f, &dx, &dy);
		x += (int)floor(dx + 0.5f);
		y += (int)floor(dy + 0.5f);
	}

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
