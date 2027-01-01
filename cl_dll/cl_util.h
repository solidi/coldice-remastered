/***
*
*	Copyright (c) 1999, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/
//
// cl_util.h
//

#ifndef _CLUTIL_H_
#define _CLUTIL_H_

#include "cvardef.h"

#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif

#include <stdio.h> // for safe_sprintf()
#include <stdarg.h>  // "
#include <string.h> // for strncpy()

void TRI_SprDrawGeneric(int frame, int x, int y, const wrect_t* prc, bool changepos = true, bool swap = true);
void TRI_SprDrawAdditive(int frame, int x, int y, const wrect_t* prc, bool changepos = true, bool swap = true);
void TRI_SprSet(HSPRITE spr, int r, int g, int b);
void TRI_FillRGBA(int x, int y, int width, int height, int r, int g, int b, int a, bool swap = true);

// cl_hudscale anchors. Coordinates passed to the HUD draw wrappers are scaled about the
// anchor: START = left/top edge, CENTER = screen centre, END = right/bottom edge.
// AUTO picks one per draw from the screen third the element's centre is in; widgets built
// from several draws should set an explicit anchor so all their pieces scale together.
// NONE draws in raw screen pixels (world-projected markers, full-screen overlays, text panels).
enum hud_anchor_e
{
	HUD_ANCHOR_AUTO = 0,
	HUD_ANCHOR_START,
	HUD_ANCHOR_CENTER,
	HUD_ANCHOR_END,
	HUD_ANCHOR_NONE,
};

bool TRI_HudScaleEnabled( void );
float TRI_HudScale( void );
void TRI_GetHudAnchor( int *x, int *y );
void TRI_SetHudAnchor( int x, int y );
// Maps a HUD rect (any pointer may be NULL) to screen pixels for the current scale and anchor
void TRI_HudMapRect( int *x, int *y, int *w, int *h, bool swap = true );

// cl_hudbend curved-visor bend (see triapihud.cpp). Offsets are in screen pixels and follow the
// current anchor: NONE and vertically centred scopes are never bent, horizontally centred ones
// move rigidly.
float TRI_HudBend( void );
bool TRI_HudTriEnabled( void );
bool TRI_HudBendActive( void );
void TRI_HudBendOffset( float x, float y, float *dx, float *dy );
// Moves a screen-pixel point (text drawn with the engine font) onto the bend
void TRI_HudBendPoint( int *x, int *y );
void TRI_PushHudNoBend( void );
void TRI_PopHudNoBend( void );

// Sets the cl_hudscale anchor for the rest of the enclosing scope
class CHudAnchor
{
public:
	CHudAnchor( int x, int y ) { TRI_GetHudAnchor( &m_iPrevX, &m_iPrevY ); TRI_SetHudAnchor( x, y ); }
	~CHudAnchor() { TRI_SetHudAnchor( m_iPrevX, m_iPrevY ); }
private:
	int m_iPrevX, m_iPrevY;
};

// Turns cl_hudbend off for the rest of the enclosing scope (cl_hudscale still applies). For widgets
// built around engine text, which cannot bend, so their sprites and boxes would skew off the text.
class CHudNoBend
{
public:
	CHudNoBend() { TRI_PushHudNoBend(); }
	~CHudNoBend() { TRI_PopHudNoBend(); }
};

// Macros to hook function calls into the HUD object
#define HOOK_MESSAGE(x) gEngfuncs.pfnHookUserMsg(#x, __MsgFunc_##x );

#define DECLARE_MESSAGE(y, x) int __MsgFunc_##x(const char *pszName, int iSize, void *pbuf) \
							{ \
							return gHUD.y.MsgFunc_##x(pszName, iSize, pbuf ); \
							}


#define HOOK_COMMAND(x, y) gEngfuncs.pfnAddCommand( x, __CmdFunc_##y );
#define DECLARE_COMMAND(y, x) void __CmdFunc_##x( void ) \
							{ \
								gHUD.y.UserCmd_##x( ); \
							}

inline float CVAR_GET_FLOAT( const char *x ) {	return gEngfuncs.pfnGetCvarFloat( (char*)x ); }
inline char* CVAR_GET_STRING( const char *x ) {	return gEngfuncs.pfnGetCvarString( (char*)x ); }
inline struct cvar_s *CVAR_CREATE( const char *cv, const char *val, const int flags ) {	return gEngfuncs.pfnRegisterVariable( (char*)cv, (char*)val, flags ); }

#define SPR_Load (*gEngfuncs.pfnSPR_Load)
#define SPR_Set_OLD (*gEngfuncs.pfnSPR_Set)
#define SPR_Frames (*gEngfuncs.pfnSPR_Frames)
#define SPR_GetList (*gEngfuncs.pfnSPR_GetList)

// SPR_Draw  draws a the current sprite as solid
#define SPR_Draw_OLD (*gEngfuncs.pfnSPR_Draw)
// SPR_DrawHoles  draws the current sprites,  with color index255 not drawn (transparent)
#define SPR_DrawHoles (*gEngfuncs.pfnSPR_DrawHoles)
// SPR_DrawAdditive  adds the sprites RGB values to the background  (additive transulency)
#define SPR_DrawAdditive_OLD (*gEngfuncs.pfnSPR_DrawAdditive)

// SPR_EnableScissor  sets a clipping rect for HUD sprites.  (0,0) is the top-left hand corner of the screen.
#define SPR_EnableScissor (*gEngfuncs.pfnSPR_EnableScissor)
// SPR_DisableScissor  disables the clipping rect
#define SPR_DisableScissor (*gEngfuncs.pfnSPR_DisableScissor)
//
#define FillRGBA_OLD (*gEngfuncs.pfnFillRGBA)

#define SPR_Draw (TRI_SprDrawGeneric)
#define SPR_Set (TRI_SprSet)
#define SPR_DrawAdditive (TRI_SprDrawAdditive)
#define FillRGBA (TRI_FillRGBA)

// ScreenHeight returns the height of the screen, in pixels
#define ScreenHeight (gHUD.m_scrinfo.iHeight)
// ScreenWidth returns the width of the screen, in pixels
#define ScreenWidth (gHUD.m_scrinfo.iWidth)

#define BASE_XRES 640.f

// use this to project world coordinates to screen coordinates
#define XPROJECT(x)	( (1.0f+(x))*ScreenWidth*0.5f )
#define YPROJECT(y) ( (1.0f-(y))*ScreenHeight*0.5f )

#define XRES(x)					(x  * ((float)ScreenWidth / 640))
#define YRES(y)					(y  * ((float)ScreenHeight / 480))

#define GetScreenInfo (*gEngfuncs.pfnGetScreenInfo)
#define ServerCmd (*gEngfuncs.pfnServerCmd)
#define EngineClientCmd (*gEngfuncs.pfnClientCmd)
//void SetCrosshair(HSPRITE hspr, wrect_t rc, int r, int g, int b);
#define SetCrosshair (*gEngfuncs.pfnSetCrosshair)
#define AngleVectors (*gEngfuncs.pfnAngleVectors)


// Gets the height & width of a sprite,  at the specified frame
inline int SPR_Height( HSPRITE x, int f )	{ return gEngfuncs.pfnSPR_Height(x, f); }
inline int SPR_Width( HSPRITE x, int f )	{ return gEngfuncs.pfnSPR_Width(x, f); }

inline 	client_textmessage_t	*TextMessageGet( const char *pName ) { return gEngfuncs.pfnTextMessageGet( pName ); }
inline 	int						TextMessageDrawChar( int x, int y, int number, int r, int g, int b ) 
{ 
	return gEngfuncs.pfnDrawCharacter( x, y, number, r, g, b ); 
}

// Engine text cannot be resized, so under cl_hudscale the console-string helpers work in HUD
// units: sizes are the pixel size divided by the scale, positions are mapped like sprites, and
// DrawConsoleString returns the HUD-unit end position, so measured layouts line up with sprites.
inline void GetConsoleStringSize( const char *string, int *width, int *height )
{
	gEngfuncs.pfnDrawConsoleStringLen( string, width, height );

	float scale = TRI_HudScale();
	if ( scale != 1.0f )
	{
		*width = (int)( *width / scale + 0.5f );
		*height = (int)( *height / scale + 0.5f );
	}
}

inline int DrawConsoleString( int x, int y, const char *string )
{
	float scale = TRI_HudScale();
	int sx = x, sy = y;
	if ( scale != 1.0f )
	{
		int w = 0, h = 0;
		GetConsoleStringSize( string, &w, &h );
		TRI_HudMapRect( &sx, &sy, &w, &h );
	}

	// cl_hudbend moves the string by the bend at its start; the returned end stays unbent
	int bx = sx, by = sy;
	TRI_HudBendPoint( &bx, &by );
	int end = gEngfuncs.pfnDrawConsoleString( bx, by, (char*) string ) - ( bx - sx );

	if ( scale == 1.0f )
		return end;
	return x + (int)( ( end - sx ) / scale + 0.5f );
}

inline int ConsoleStringLen( const char *string )
{
	int _width, _height;
	GetConsoleStringSize( string, &_width, &_height );
	return _width;
}

inline void ConsolePrint( const char *string )
{
	gEngfuncs.pfnConsolePrint( string );
}

inline void CenterPrint( const char *string )
{
	gEngfuncs.pfnCenterPrint( string );
}


inline char *safe_strcpy( char *dst, const char *src, int len_dst)
{
	if( len_dst <= 0 )
	{
		return NULL; // this is bad
	}

	strncpy(dst,src,len_dst);
	dst[ len_dst - 1 ] = '\0';

	return dst;
}

inline int safe_sprintf( char *dst, int len_dst, const char *format, ...)
{
	if( len_dst <= 0 )
	{
		return -1; // this is bad
	}

	va_list v;

    va_start(v, format);

	_vsnprintf(dst,len_dst,format,v);

	va_end(v);

	dst[ len_dst - 1 ] = '\0';

	return 0;
}

// sound functions
inline void PlaySound( char *szSound, float vol ) { if (MutatorEnabled(MUTATOR_TINNITUS)) vol *= 0.05f; gEngfuncs.pfnPlaySoundByName( szSound, vol ); }
inline void PlaySound( int iSound, float vol ) { gEngfuncs.pfnPlaySoundByIndex( iSound, vol ); }

//#define max(a, b)  (((a) > (b)) ? (a) : (b))
//#define min(a, b)  (((a) < (b)) ? (a) : (b))

void ScaleColors( int &r, int &g, int &b, int a );

#define DotProduct(x,y) ((x)[0]*(y)[0]+(x)[1]*(y)[1]+(x)[2]*(y)[2])
#define VectorSubtract(a,b,c) {(c)[0]=(a)[0]-(b)[0];(c)[1]=(a)[1]-(b)[1];(c)[2]=(a)[2]-(b)[2];}
#define VectorAdd(a,b,c) {(c)[0]=(a)[0]+(b)[0];(c)[1]=(a)[1]+(b)[1];(c)[2]=(a)[2]+(b)[2];}
#define VectorCopy(a,b) {(b)[0]=(a)[0];(b)[1]=(a)[1];(b)[2]=(a)[2];}
inline void VectorClear(float *a) { a[0]=0.0;a[1]=0.0;a[2]=0.0;}
float Length(const float *v);
void VectorMA (const float *veca, float scale, const float *vecb, float *vecc);
void VectorScale (const float *in, float scale, float *out);
float VectorNormalize (float *v);
void VectorInverse ( float *v );

extern vec3_t vec3_origin;

// disable 'possible loss of data converting float to int' warning message
#pragma warning( disable: 4244 )
// disable 'truncation from 'const double' to 'float' warning message
#pragma warning( disable: 4305 )

inline void UnpackRGB(int &r, int &g, int &b, unsigned long ulRGB)\
{\
	r = (ulRGB & 0xFF0000) >>16;\
	g = (ulRGB & 0xFF00) >> 8;\
	b = ulRGB & 0xFF;\
}

HSPRITE LoadSprite(const char *pszName);

unsigned long HudColor();
unsigned long StatusIconColor(const char *pszIconName);
bool IsHalfLifeModelOverrideActive();
int GetWeaponModelIndex();
int GetSleeveModelIndex();
int GetEffectiveWeaponModelIndex(const char *modelName, bool forViewModel);
int GetEffectiveSleeveModelIndex();
int GetCombinedViewModelSkinIndex(const char *modelName);
bool UseIceVisualStyle();

float lerp(float a, float b, float f);
bool ScoreBased( void );
bool SortByWins( void );
bool IndividualPlayer( void );
const char *GetServerName( void );
const char *GetMapName( void );
const char *GetGameName( void );

// In place: UTF-8 -> one byte per letter for VGUI1, Windows-1251 Cyrillic or Latin-1
// depending on VguiCharsetIsLatin (titles.txt CI_VguiCharset; see text_message.cpp).
char *Utf8ToVgui( char *text );
bool VguiCharsetIsLatin( void );

inline float GetWeaponMultipler()
{
	float multipler = 1;
	if (MutatorEnabled(MUTATOR_FASTWEAPONS) ||
		MutatorEnabled(MUTATOR_SILDENAFIL))
		multipler = 0.33;
	else if (MutatorEnabled(MUTATOR_SLOWWEAPONS))
		multipler = 3;
	return multipler;
}

#ifndef GL_TEXTURE_RECTANGLE_NV
#define GL_TEXTURE_RECTANGLE_NV 0x84F5
#endif

#endif		// _CLUTIL_H_
