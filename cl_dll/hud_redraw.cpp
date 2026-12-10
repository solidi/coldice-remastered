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
// hud_redraw.cpp
//
#include <math.h>
#include "hud.h"
#include "cl_util.h"
#include "bench.h"
#include <string>

#include "vgui_TeamFortressViewport.h"

#ifndef __APPLE__
#include "GL/gl.h"
#endif

#define MAX_LOGO_FRAMES 56

int grgLogoFrame[MAX_LOGO_FRAMES] = 
{
	1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 13, 13, 13, 13, 13, 12, 11, 10, 9, 8, 14, 15,
	16, 17, 18, 19, 20, 20, 20, 20, 20, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 
	29, 29, 29, 29, 29, 28, 27, 26, 25, 24, 30, 31 
};


extern int g_iVisibleMouse;
extern float g_WallClimb;

float HUD_GetFOV( void );

extern cvar_t *sensitivity;
extern cvar_t *cl_showtips;
extern cvar_t *cl_hudbend;
extern cvar_t *cl_respawnbar;

extern float g_NotifyTime;

static int GetFadeToBlackOverlayAlpha()
{
	if (!MutatorEnabled(MUTATOR_FADETOBLACK))
		return 0;

	if (gEngfuncs.IsSpectateOnly())
		return 0;

	cl_entity_s *pLocal = gEngfuncs.GetLocalPlayer();
	if (!pLocal || !pLocal->player)
		return 0;

	if (g_iUser1 > 0 || pLocal->curstate.iuser1 > 0)
		return 0;

	int currentHealth = pLocal->curstate.health;
	if (currentHealth <= 0)
		currentHealth = gHUD.m_Health.m_iHealth;

	if (currentHealth <= 0)
		return 0;

	const int assumedMaxHealth = MutatorEnabled(MUTATOR_999) ? 999 : 100;
	float healthRatio = (float)currentHealth / (float)assumedMaxHealth;
	if (healthRatio < 0.0f)
		healthRatio = 0.0f;
	else if (healthRatio > 1.0f)
		healthRatio = 1.0f;

	const float missingHealth = 1.0f - healthRatio;
	// Blend linear + quadratic ramps so fade starts earlier but still gets severe near death.
	const float intensity = (missingHealth * 0.55f) + (missingHealth * missingHealth * 0.45f);
	int alpha = (int)(intensity * 235.0f);
	if (alpha < 0)
		alpha = 0;
	else if (alpha > 235)
		alpha = 235;

	return alpha;
}

static void DrawFadeToBlackOverlay(int alpha)
{
	if (alpha <= 0)
		return;

#ifndef __APPLE__
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glEnable(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_TEXTURE_RECTANGLE_NV);

	glMatrixMode(GL_MODELVIEW);
	glPushMatrix();
	glLoadIdentity();

	glMatrixMode(GL_PROJECTION);
	glPushMatrix();
	glLoadIdentity();
	glOrtho(0, 1, 1, 0, 0.1, 100);

	// linemode inverts the image back after the HUD, so black has to be drawn as white.
	const float shade = LineMode_HudInverted() ? 1.0f : 0.0f;
	glColor4f(shade, shade, shade, (float)alpha / 255.0f);

	glBegin(GL_QUADS);
	glVertex3f(0, 1, -1);
	glVertex3f(0, 0, -1);
	glVertex3f(1, 0, -1);
	glVertex3f(1, 1, -1);
	glEnd();

	glMatrixMode(GL_PROJECTION);
	glPopMatrix();

	glMatrixMode(GL_MODELVIEW);
	glPopMatrix();

	// Restore the state the HUD/VGUI passes that run after us expect.
	glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
	glEnable(GL_TEXTURE_2D);
	glEnable(GL_DEPTH_TEST);
	glDisable(GL_BLEND);
#else
	FillRGBA(0, 0, ScreenWidth, ScreenHeight, 0, 0, 0, alpha);
#endif
}

// Think
void CHud::Think(void)
{
	m_scrinfo.iSize = sizeof(m_scrinfo);
	GetScreenInfo(&m_scrinfo);

	int newfov;
	HUDLIST *pList = m_pHudList;

	while (pList)
	{
		if (pList->p->m_iFlags & HUD_ACTIVE)
			pList->p->Think();
		pList = pList->pNext;
	}

	newfov = HUD_GetFOV();
	if ( newfov == 0 )
	{
		m_iFOV = default_fov->value;
	}
	else
	{
		m_iFOV = newfov;
	}

	// the clients fov is actually set in the client data update section of the hud

	// Set a new sensitivity
	if ( m_iFOV == default_fov->value )
	{  
		// reset to saved sensitivity
		m_flMouseSensitivity = 0;
	}
	else
	{  
		// set a new sensitivity that is proportional to the change from the FOV default
		m_flMouseSensitivity = sensitivity->value * ((float)newfov / (float)default_fov->value) * CVAR_GET_FLOAT("zoom_sensitivity_ratio");
	}

	// think about default fov
	if ( m_iFOV == 0 )
	{  // only let players adjust up in fov,  and only if they are not overriden by something else
		m_iFOV = fmax( default_fov->value, 90 );  
	}
	
	if ( gEngfuncs.IsSpectateOnly() )
	{
		m_iFOV = gHUD.m_Spectator.GetFOV();	// default_fov->value;
	}

	Bench_CheckStart();

	ShowTextTips();

	if (MutatorEnabled(MUTATOR_NOTIFY)) {
		if (g_NotifyTime < gEngfuncs.GetClientTime()) {
			char soundPath[32];
			sprintf(soundPath, "notify%d.wav", gEngfuncs.pfnRandomLong(1, 23));
			PlaySound(soundPath, 2);
			g_NotifyTime = gEngfuncs.GetClientTime() + gEngfuncs.pfnRandomFloat(3, 6);
		}
	}
}

void HUD_DrawOrthoTriangles();

void CHud :: Mirror()
{
#ifndef __APPLE__
	extern cvar_t *cl_screeneffects;
	if (cl_screeneffects && !cl_screeneffects->value)
		return;

	int width = ScreenWidth;
	int height = ScreenHeight;

	glBlendFunc(GL_SRC_ALPHA, GL_ZERO);
	glEnable(GL_BLEND);

	// bind texture
	glBindTexture(GL_TEXTURE_RECTANGLE_NV, 32767);
	glCopyTexImage2D(GL_TEXTURE_RECTANGLE_NV, 0, GL_RGBA8, 0, 0, width, height, 0);

	// enable some OpenGL stuff
	glEnable(GL_TEXTURE_RECTANGLE_NV);
	glColor3f(1, 1, 1);
	glDisable(GL_DEPTH_TEST);

	glMatrixMode(GL_MODELVIEW);
	glPushMatrix();
	glLoadIdentity();

	glMatrixMode(GL_PROJECTION);
	glPushMatrix();
	glLoadIdentity();
	glOrtho(0, 1, 1, 0, 0.1, 100);

	glBindTexture(GL_TEXTURE_RECTANGLE_NV, 32767);

	glColor4f(1, 1, 1, 1);

	glBegin(GL_QUADS);

	glTexCoord2f(width, 0);
	glVertex3f(0, 1, -1);
	glTexCoord2f(width, height);
	glVertex3f(0, 0, -1);
	glTexCoord2f(0, height);
	glVertex3f(1, 0, -1);
	glTexCoord2f(0, 0);
	glVertex3f(1, 1, -1);

	glEnd();

	glMatrixMode(GL_PROJECTION);
	glPopMatrix();

	glMatrixMode(GL_MODELVIEW);
	glPopMatrix();

	glDisable(GL_TEXTURE_RECTANGLE_NV);
	glEnable(GL_DEPTH_TEST);


	glDisable(GL_BLEND);
#endif
}

// Redraw
// step through the local data,  placing the appropriate graphics & text as appropriate
// returns 1 if they've changed, 0 otherwise
int CHud :: Redraw( float flTime, int intermission )
{
#ifdef _WIN32
	extern cvar_t *cl_portalmirror;
	if (cl_portalmirror && cl_portalmirror->value)
	{
		std::string port1 = "Portal 1 origin: " + std::to_string(gHUD.portal1finalorg.x) + " " + std::to_string(gHUD.portal1finalorg.y) + " " + std::to_string(gHUD.portal1finalorg.z);
		std::string port2 = "Portal 2 origin: " + std::to_string(gHUD.portal2finalorg.x) + " " + std::to_string(gHUD.portal2finalorg.y) + " " + std::to_string(gHUD.portal2finalorg.z);
		gHUD.DrawHudString(100, 100, 512, (char *)port1.c_str(), 0, 0, 255);
		gHUD.DrawHudString(100, 130, 512, (char *)port2.c_str(), 255, 0, 0);
	}
#endif

	m_fOldTime = m_flTime;	// save time of previous redraw
	m_flTime = flTime;
	m_flTimeDelta = (double)m_flTime - m_fOldTime;
	static float m_flShotTime = 0;
	
	// Clock was reset, reset delta
	if ( m_flTimeDelta < 0 )
		m_flTimeDelta = 0;

	// Bring up the scoreboard during intermission
	if (gViewPort)
	{
		if ( m_iIntermission && !intermission )
		{
			// Have to do this here so the scoreboard goes away
			m_iIntermission = intermission;
			gViewPort->HideCommandMenu();
			gViewPort->HideScoreBoard();
			gViewPort->UpdateSpectatorPanel();
		}
		else if ( !m_iIntermission && intermission )
		{
			m_iIntermission = intermission;
			gViewPort->HideCommandMenu();
			// Allow GUI for voting at end of map
			// gViewPort->HideVGUIMenu();
			gViewPort->ShowScoreBoard();
			gViewPort->UpdateSpectatorPanel();

			// Take a screenshot if the client's got the cvar set
			if ( CVAR_GET_FLOAT( "hud_takesshots" ) != 0 )
				m_flShotTime = flTime + 1.0;	// Take a screenshot in a second
		}
	}

	if (m_flShotTime && m_flShotTime < flTime)
	{
		gEngfuncs.pfnClientCmd("snapshot\n");
		m_flShotTime = 0;
	}

	m_iIntermission = intermission;

	// if no redrawing is necessary
	// return 0;

#ifdef _WIN32
	if (cl_portalmirror && cl_portalmirror->value)
		glDepthRange(0.0f, 0.0f);
#endif

	int r, g, b;
	UnpackRGB(r, g, b, HudColor());
	const bool noHudMutator = MutatorEnabled(MUTATOR_NOHUD);
	
	// draw all registered HUD elements
	if ( m_pCvarDraw->value )
	{
		HUDLIST *pList = m_pHudList;

		while (pList)
		{
			if ( !Bench_Active() )
			{
				if ( !intermission )
				{
					if ( (pList->p->m_iFlags & HUD_ACTIVE) && !(m_iHideHUDDisplay & HIDEHUD_ALL) )
					{
						if (!noHudMutator || pList->p == &m_StatusIcons || pList->p == &m_Ammo)
							pList->p->Draw(flTime);
					}
				}
				else
				{  // it's an intermission,  so only draw hud elements that are set to draw during intermissions
					if ( pList->p->m_iFlags & HUD_INTERMISSION )
					{
						if (!noHudMutator || pList->p == &m_StatusIcons || pList->p == &m_Ammo)
							pList->p->Draw( flTime );
					}
				}
			}
			else
			{
				if ( ( pList->p == &m_Benchmark ) &&
					 ( pList->p->m_iFlags & HUD_ACTIVE ) &&
					 !( m_iHideHUDDisplay & HIDEHUD_ALL ) &&
					 !noHudMutator )
				{
					pList->p->Draw(flTime);
				}
			}

			pList = pList->pNext;
		}
	}

	m_TextMessage.DrawCenterPrint(flTime);

	if (MutatorEnabled(MUTATOR_MIRROR) && !g_iUser1)
		Mirror();

	HUD_DrawOrthoTriangles();

	// are we in demo mode? do we need to draw the logo in the top corner?
	if (m_iLogo && !noHudMutator)
	{
		int x, y, i;

		if (m_hsprLogo == 0)
			m_hsprLogo = LoadSprite("sprites/%d_logo.spr");

		SPR_Set(m_hsprLogo, 250, 250, 250 );
		
		x = SPR_Width(m_hsprLogo, 0);
		x = ScreenWidth - x;
		y = SPR_Height(m_hsprLogo, 0)/2;

		// Draw the logo at 20 fps
		int iFrame = (int)(flTime * 20) % MAX_LOGO_FRAMES;
		i = grgLogoFrame[iFrame] - 1;

		SPR_DrawAdditive(i, x, y, NULL);
	}

#ifdef _WIN32
	if (cl_portalmirror && cl_portalmirror->value)
		glDepthRange(0.0f, 1.0f);
#endif

	/*
	if ( g_iVisibleMouse )
	{
		void IN_GetMousePos( int *mx, int *my );
		int mx, my;

		IN_GetMousePos( &mx, &my );
		
		if (m_hsprCursor == 0)
		{
			char sz[256];
			sprintf( sz, "sprites/cursor.spr" );
			m_hsprCursor = SPR_Load( sz );
		}

		SPR_Set(m_hsprCursor, 250, 250, 250 );
		
		// Draw the logo at 20 fps
		SPR_DrawAdditive( 0, mx, my, NULL );
	}
	*/

	if (m_ShowKeyboard && !noHudMutator)
	{
		HSPRITE m_hStatic = SPR_Load("sprites/keyboard.spr");
		SPR_Set(m_hStatic, r, g, b);
		int w = SPR_Width(m_hStatic, 0);
		int h = SPR_Height(m_hStatic, 0);
		SPR_DrawAdditive(0, (ScreenWidth / 2) - 256, ((ScreenHeight / 2) - 128), NULL);
	}

	if (cl_respawnbar && cl_respawnbar->value)
	{
		if (m_fPlayerDeadTime && m_fPlayerDeadTime > gEngfuncs.GetClientTime())
		{
			int max = fmin(ScreenWidth / 2, 350), height = 18, w = 0, h = 0;
			float timeLeft = fmin((m_fPlayerDeadTime - gEngfuncs.GetClientTime()) * 100, max);
			char message[64];
			char seconds[16];
			sprintf(seconds, "%d", (int)m_fPlayerDeadTime - (int)gEngfuncs.GetClientTime());
			safe_sprintf(message, sizeof(message), CHudTextMessage::LookupLine("CI_Hud_Respawn", "Can respawn in %s ..."), seconds);
			GetConsoleStringSize(message, &w, &h);
			DrawConsoleString(ScreenWidth / 2 - (w / 2), ScreenHeight - (ScreenHeight * .2) + (height), message);
			FillRGBA(ScreenWidth / 2 - (max / 2), ScreenHeight - (ScreenHeight * .2), max, height, r, g, b, 20);
			FillRGBA(ScreenWidth / 2 - (timeLeft / 2), ScreenHeight - (ScreenHeight * .2), timeLeft, height, r, g, b, 164);
		}
	}

	const int fadeToBlackAlpha = GetFadeToBlackOverlayAlpha();
	if (fadeToBlackAlpha > 0)
	{
		DrawFadeToBlackOverlay(fadeToBlackAlpha);
	}

	if (g_WallClimb && g_WallClimb < gEngfuncs.GetClientTime())
	{
		gHUD.m_WallClimb.m_iFlags &= ~HUD_ACTIVE;
		g_WallClimb = 0;
	}

	if (!g_WallClimb && gHUD.m_WallClimb.m_iFlags & HUD_ACTIVE)
		gHUD.m_WallClimb.m_iFlags &= ~HUD_ACTIVE;

	local_player_index = gEngfuncs.GetLocalPlayer()->index;

	return 1;
}

void ScaleColors( int &r, int &g, int &b, int a )
{
	float x = (float)a / 255;
	r = (int)(r * x);
	g = (int)(g * x);
	b = (int)(b * x);
}

int CHud :: DrawHudString(int xpos, int ypos, int iMaxX, char *szIt, int r, int g, int b )
{
	return xpos + gEngfuncs.pfnDrawString( xpos, ypos, szIt, r, g, b);
}

// Width of the first iLength bytes (-1 = all) as DrawHudString draws them. ASCII uses the
// screen-info widths. The engine font decodes UTF-8, which those per-byte widths cannot
// measure, so other text is measured by drawing it, unlit, below the visible screen.
int CHud :: HudStringWidth( const char *szString, int iLength )
{
	if ( !szString )
		return 0;
	if ( iLength < 0 )
		iLength = strlen( szString );

	int width = 0;
	bool bAscii = true;
	for ( int i = 0; i < iLength && szString[i]; i++ )
	{
		const unsigned char c = (unsigned char)szString[i];
		if ( c >= 0x80 )
			bAscii = false;
		if ( ( c & 0xC0 ) != 0x80 )
			width += m_scrinfo.charWidths[c];
	}
	if ( bAscii )
		return width;

	char szLine[512];
	const int n = iLength < (int)sizeof( szLine ) - 1 ? iLength : (int)sizeof( szLine ) - 1;
	memcpy( szLine, szString, n );
	szLine[n] = 0;
	const int measured = gEngfuncs.pfnDrawString( 0, ScreenHeight + 64, szLine, 0, 0, 0 );
	return measured > 0 ? measured : width;
}

int CHud :: DrawHudNumberString( int xpos, int ypos, int iMinX, int iNumber, int r, int g, int b )
{
	char szString[32];
	sprintf( szString, "%d", iNumber );
	// TRI_SprAdjustSize(&xpos, &ypos, 0, 0);
	return DrawHudStringReverse( xpos, ypos, iMinX, szString, r, g, b );

}

// draws a string from right to left (right-aligned)
int CHud :: DrawHudStringReverse( int xpos, int ypos, int iMinX, char *szString, int r, int g, int b )
{
	return xpos - gEngfuncs.pfnDrawStringReverse( xpos, ypos, szString, r, g, b);
}

int CHud :: DrawHudNumber( int x, int y, int iFlags, int iNumber, int r, int g, int b)
{
	int iWidth = GetSpriteRect(m_HUD_number_0).right - GetSpriteRect(m_HUD_number_0).left;
	int k;
	float drift = 1;
	if (x > (ScreenWidth / 2))
		drift *= -1;
	// No drift when off
	if (!cl_hudbend->value)
		drift = 0;
	float numScale = 24 * cl_hudbend->value;
	
	if (iNumber > 0)
	{
		// 4th digit 
		if (iNumber >= 1000)
		{
			k = iNumber / 1000;
			SPR_Set(GetSprite(m_HUD_number_0 + k), r, g, b );
			SPR_DrawAdditive( 0, x, y, &GetSpriteRect(m_HUD_number_0 + k));
			x += iWidth;
		}
		else if (iFlags & (DHN_4DIGITS))
		{
			//SPR_DrawAdditive( 0, x, y, &rc );
			x += iWidth;
		}

		// SPR_Draw 100's
		if (iNumber >= 100)
		{
			k = (iNumber % 1000) / 100;
			SPR_Set(GetSprite(m_HUD_number_0 + k), r, g, b );
			SPR_DrawAdditive( 0, x, y - (drift), &GetSpriteRect(m_HUD_number_0 + k));
			x += iWidth;
		}
		else if (iFlags & (DHN_3DIGITS))
		{
			//SPR_DrawAdditive( 0, x, y, &rc );
			x += iWidth;
		}

		// SPR_Draw 10's
		if (iNumber >= 10)
		{
			k = (iNumber % 100)/10;
			SPR_Set(GetSprite(m_HUD_number_0 + k), r, g, b );
			SPR_DrawAdditive( 0, x, y - (drift * numScale), &GetSpriteRect(m_HUD_number_0 + k));
			x += iWidth;
		}
		else if (iFlags & (DHN_3DIGITS | DHN_2DIGITS))
		{
			if (iFlags & DHN_PADZERO)
			{
				SPR_Set(GetSprite(m_HUD_number_0), r, g, b);
				SPR_DrawAdditive(0, x, y, &GetSpriteRect(m_HUD_number_0));
			}
			x += iWidth;
		}

		// SPR_Draw ones
		k = iNumber % 10;
		SPR_Set(GetSprite(m_HUD_number_0 + k), r, g, b );
		SPR_DrawAdditive(0,  x, y - (drift * (numScale * 2)), &GetSpriteRect(m_HUD_number_0 + k));
		x += iWidth;
	} 
	else if (iFlags & DHN_DRAWZERO) 
	{
		SPR_Set(GetSprite(m_HUD_number_0), r, g, b );

		if (iFlags & (DHN_4DIGITS))
		{
			//SPR_DrawAdditive( 0, x, y, &rc );
			x += iWidth;
		}

		// SPR_Draw 100's
		if (iFlags & (DHN_3DIGITS))
		{
			//SPR_DrawAdditive( 0, x, y, &rc );
			x += iWidth;
		}

		if (iFlags & (DHN_3DIGITS | DHN_2DIGITS))
		{
			if (iFlags & DHN_PADZERO)
			{
				SPR_Set(GetSprite(m_HUD_number_0), r, g, b);
				SPR_DrawAdditive(0, x, y, &GetSpriteRect(m_HUD_number_0));
			}
			x += iWidth;
		}

		// SPR_Draw ones
		
		SPR_DrawAdditive( 0,  x, y - (drift * (numScale * 2)), &GetSpriteRect(m_HUD_number_0));
		x += iWidth;
	}

	return x;
}


int CHud::GetNumWidth( int iNumber, int iFlags )
{
	if (iFlags & (DHN_4DIGITS))
		return 4;

	if (iFlags & (DHN_3DIGITS))
		return 3;

	if (iFlags & (DHN_2DIGITS))
		return 2;

	if (iNumber <= 0)
	{
		if (iFlags & (DHN_DRAWZERO))
			return 1;
		else
			return 0;
	}

	if (iNumber < 10)
		return 1;

	if (iNumber < 100)
		return 2;

	if (iNumber < 1000)
		return 3;

	return 4;

}	


void CHud::ShowTextTips( void ) {
	if (cl_showtips && !cl_showtips->value) {
		return;
	}

	// titles.txt token and English fallback; the text is drawn in chat (UTF-8).
	static const char *const s_szTextTips[][2] = {
		{ "CI_TextTip_01", "Tired of blue skins? Type \"cl_weaponmodel 0\" in the console switches to real-life skins." },
		{ "CI_TextTip_02", "To five-high your friend with your leg, bind \"impulse 206\" to a button to kick." },
		{ "CI_TextTip_03", "Did you know you can shut off the humour? Type \"cl_announcehumor 0\" to make them shut up." },
		{ "CI_TextTip_04", "To stop these tips, type \"cl_showtips 0\"." },
		{ "CI_TextTip_05", "For updates to this mod, see http://moddb.com/mods/cold-ice-remastered" },
		{ "CI_TextTip_06", "This mod supports a grappling hook. If allowed by the server, bind \"+hook\" to deploy." },
		{ "CI_TextTip_07", "Cold Ice Remastered contains works from the community. For all credits, see readme.txt." },
		{ "CI_TextTip_08", "Swap between single and dual weapons, if available, bind \"impulse 205\"." },
		{ "CI_TextTip_09", "To enable experimental model shadows, type \"r_shadows 1\"." },
		{ "CI_TextTip_10", "To five-high your friend with your hand, bind \"impulse 207\" to a button to punch." },
		{ "CI_TextTip_11", "While looking ahead, tap \"+forward\" three times to perform a slide kick." },
		{ "CI_TextTip_12", "Did you know you can pick up live grenades? Look at a live grenade and tap \"+use\"." },
		{ "CI_TextTip_13", "Did you know you can kick live grenades? Walk up to a live grenade and kick it!" },
		{ "CI_TextTip_14", "Type \"cl_righthand 0\" for weapons held in the left hand." },
		{ "CI_TextTip_15", "To drop a rune, type \"drop_rune\" in the console or bind it to a key." },
		{ "CI_TextTip_16", "To turn off lifemeters/damage numbers of other players, type \"cl_lifemeters 0\" in the console." },
		{ "CI_TextTip_17", "Fast fragging announcements can be reduced by typing \"cl_achievements 1\" in the console." },
		{ "CI_TextTip_18", "To turn off weapon and rune messages, type \"cl_minfo 0\" in the console." },
		{ "CI_TextTip_19", "Throw a grenade if you have one, bind \"impulse 209\" to a button." },
		{ "CI_TextTip_20", "To turn off keyboard flips and slide, type \"cl_kacro 0\"." },
		{ "CI_TextTip_21", "To turn screen roll while flipping, type \"cl_antivomit 0\" in the console." },
		{ "CI_TextTip_22", "Bind \"impulse 210\" to a button to perform a right flip." },
		{ "CI_TextTip_23", "Tap \"+back\" three times to perform a backflip." },
		{ "CI_TextTip_24", "Tap \"+jump\" against a wall to perform a wall climb." },
		{ "CI_TextTip_25", "To turn off weather effects, type \"cl_weather 0\" into the console." },
		{ "CI_TextTip_26", "Type \"cl_wallclimbindicator 0\" to turn off the hint above." },
		{ "CI_TextTip_27", "Join our Cold Ice Discord at discord.com/invite/Hu2Q6pcJn3" },
		{ "CI_TextTip_28", "To fake your death, type \"feign\" in the console or bind it to a key." },
		{ "CI_TextTip_29", "Custom voiceover support is available. Try cl_voiceoverpath \"hev\"." },
		{ "CI_TextTip_30", "Type \"cl_weaponmodel 0\" and \"cl_sleevemodel 1\" for real-life skins with blue sleeves." },
		{ "CI_TextTip_31", "Tap \"+jump\" two times to perform a double jump." },
		{ "CI_TextTip_32", "Tap \"+jump\" three times while running to perform a frontflip." },
		{ "CI_TextTip_33", "Bind \"impulse 211\" to a button to perform a left flip." },
		{ "CI_TextTip_34", "Tap \"semicolon (;)\" to show a menu of useful client commands." },
		{ "CI_TextTip_35", "Bind \"impulse 212\" to a button to perform a back flip." },
		{ "CI_TextTip_36", "Bind \"impulse 213\" to a button to perform a front flip." },
		{ "CI_TextTip_37", "Bind \"feign\" to pass out, at least for a minute." },
		{ "CI_TextTip_38", "Type \"vote\" in the chat to start a vote request." },
		{ "CI_TextTip_39", "Bind \"taunt\" to let the competition know how you feel." },
		{ "CI_TextTip_40", "Type \"mutators\" in the chat to start a rtv request." },
		{ "CI_TextTip_41", "Type \"cl_thirdcamera 0\" to turn off thirdperson in gamemodes." },
		{ "CI_TextTip_42", "Type \"gameoptions\" in the chat to start an option rtv request." },
		{ "CI_TextTip_43", "Type \"serveroptions\" in the chat to start an option rtv request." },
		{ "CI_TextTip_44", "Type \"botoptions\" in the chat to start a bot option rtv request." },
		{ "CI_TextTip_45", "Type \"gamemodes\" in the chat to start a game mode rtv request." },
		{ "CI_TextTip_46", "Type \"maps\" in the chat to start a map rtv request." },
		{ "CI_TextTip_47", "Holster your weapon to calm monsters and still kick or punch, press MOUSE3 or bind \"impulse 219\"." },
	};
	const int MESSAGE_SIZE = sizeof( s_szTextTips ) / sizeof( s_szTextTips[0] );

	// Unstick after a level change
	if  (m_iShownHelpMessage > (m_flTime + 300)) {
		m_iShownHelpMessage = gEngfuncs.pfnRandomFloat(15, 30);
	}

	if (m_iShownHelpMessage < m_flTime) {
		const char *const *tip = s_szTextTips[gEngfuncs.pfnRandomLong(0, MESSAGE_SIZE - 1)];
		char szTip[256];
		safe_sprintf(szTip, sizeof(szTip), "%s\n", CHudTextMessage::LookupLine(tip[0], tip[1]));
		gHUD.m_SayText.SayTextPrint(szTip, sizeof(szTip));
		m_iShownHelpMessage = m_flTime + gEngfuncs.pfnRandomFloat( 120, 240 );
	}
}

