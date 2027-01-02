//=========== (C) Copyright 1999 Valve, L.L.C. All rights reserved. ===========
//
// The copyright to the contents herein is the property of Valve, L.L.C.
// The contents may be used and/or copied only with the written permission of
// Valve, L.L.C., or in accordance with the terms and conditions stipulated in
// the agreement/contract under which the contents have been supplied.
//
// Purpose: Client DLL VGUI Viewport
//
// $Workfile:     $
// $Date:         $
//
//-----------------------------------------------------------------------------
// $Log: $
//
// $NoKeywords: $
//=============================================================================
#include<VGUI_Cursor.h>
#include<VGUI_Frame.h>
#include<VGUI_Label.h>
#include<VGUI_Surface.h>
#include<VGUI_BorderLayout.h>
#include<VGUI_Panel.h>
#include<VGUI_ImagePanel.h>
#include<VGUI_Button.h>
#include<VGUI_ActionSignal.h>
#include<VGUI_InputSignal.h>
#include<VGUI_MenuSeparator.h>
#include<VGUI_TextPanel.h>
#include<VGUI_LoweredBorder.h>
#include<VGUI_LineBorder.h>
#include<VGUI_Scheme.h>
#include<VGUI_Font.h>
#include<VGUI_App.h>
#include<VGUI_BuildGroup.h>

#include "hud.h"
#include "cl_util.h"
#include "camera.h"
#include "kbutton.h"
#include "cvardef.h"
#include "usercmd.h"
#include "const.h"
#include "camera.h"
#include "in_defs.h"
#include "parsemsg.h"
#include "pm_shared.h"
#include "keydefs.h"
#include "demo.h"
#include "demo_api.h"

#include "vgui_int.h"
#include "vgui_TeamFortressViewport.h"
#include "vgui_ServerBrowser.h"
#include "vgui_ScorePanel.h"
#include "vgui_SpectatorPanel.h"

#include "shake.h"
#include "screenfade.h"

extern int g_iVisibleMouse;
class CCommandMenu;
int g_iPlayerClass;
int g_iTeamNumber;
int g_iUser1 = 0;
int g_iUser2 = 0;
int g_iUser3 = 0;

// Scoreboard positions
#define SBOARD_INDENT_X			XRES(104)
#define SBOARD_INDENT_Y			YRES(40)
#define SBOARD_INDENT_Y_SHIFT	YRES(72)

// low-res scoreboard indents
#define SBOARD_INDENT_X_512		30
#define SBOARD_INDENT_Y_512		30

#define SBOARD_INDENT_X_400		0
#define SBOARD_INDENT_Y_400		20

void IN_ResetMouse( void );
extern CMenuPanel *CMessageWindowPanel_Create( const char *szMOTD, const char *szTitle, int iShadeFullscreen, int iRemoveMe, int x, int y, int wide, int tall );
extern float * GetClientColor( int clientIndex );

using namespace vgui;

// Team Colors
int iNumberOfTeamColors = 5;
int iTeamColors[5][3] =
{
	{ 200, 200, 200 },	// Grey
	{ 0, 160, 255 },	// Cold Ice
	{ 200, 90, 70 },	// Red
	{ 225, 205, 45 },	// Yellow
	{ 145, 215, 140 },	// Green
};


// Used for Class specific buttons
char *sTFClasses[] =
{
	"",
	"SCOUT",
	"SNIPER",
	"SOLDIER",
	"DEMOMAN",
	"MEDIC",
	"HWGUY",
	"PYRO",
	"SPY",
	"ENGINEER",
	"CIVILIAN",
};

char *sLocalisedClasses[] = 
{
	"#Civilian",
	"#Scout",
	"#Sniper",
	"#Soldier",
	"#Demoman",
	"#Medic",
	"#HWGuy",
	"#Pyro",
	"#Spy",
	"#Engineer",
	"#Random",
	"#Civilian",
};

char *sGameplayModes[] = 
{
	"ffa",
	"arena",
	"lms",
	"busters",
	"chilldemic",
	"coldskull",
	"coldspot",
	"ctc",
	"ctf",
	"gungame",
	"horde",
	"instagib",
	"jvs",
	"kts",
	"loot",
	"prophunt",
	"shidden",
	"snowball",
	"teamplay",
	"random",
};

// ---------------------------------------------------------------------------
// Dynamic client-side map list, populated by MsgFunc_MapList from server.
// Entry [0..g_iClientMapCount-1] are real maps; the synthetic RANDOM slot is
// not stored here -- vote menus always render RANDOM as the FIRST visible cell
// while assigning it the LAST array/vote index (== g_iClientMapCount + 1).
// ---------------------------------------------------------------------------
char g_szClientMaps[MAX_CLIENT_MAPS][32];
int  g_iClientMapSizes[MAX_CLIENT_MAPS];
int  g_iClientMapCount = 0;
bool g_bMapListReceived = false;
char g_szMapVoteModeClient[32] = "?";
char g_szMutatorVoteModeClient[32] = "?";

// ---------------------------------------------------------------------------
// Dynamic client-side game-options list, populated by MsgFunc_GameOpts.
// Mirrors the server's g_GameOptions[] (gameoptions.txt). Cvar names and
// values are NEVER stored client-side: the panel sends only "voteopt <item>
// <option>" and the server resolves to the actual cvar.
// ---------------------------------------------------------------------------
client_game_option_t g_GameOptionsClient[MAX_CLIENT_GAME_OPTIONS];
int                  g_iGameOptionsClientCount       = 0;
int                  g_iGameOptionsRevisionClient    = -1;
bool                 g_bGameOptionsReceived          = false;
int                  g_iActiveGameOptionsClient[MAX_CLIENT_GAME_OPTIONS];
int                  g_iActiveGameOptionsClientCount = 0;
int                  g_PlayerOptVote[MAX_PLAYERS + 1][MAX_CLIENT_GAME_OPTIONS];
bool                 g_bGameOptsResendRequested      = false;
bool                 g_bGameOptionsAutoCloseOnComplete = false;
char                 g_szGameOptionsVoteModeClient[32] = "?";

// ---------------------------------------------------------------------------
// Dynamic client-side server-options list, populated by MsgFunc_SrvOpts.
// Mirrors the server's g_ServerOptions[] (serveroptions.txt). Cvar names and
// values are never retained client-side beyond stream alignment drains.
// ---------------------------------------------------------------------------
client_server_option_t g_ServerOptionsClient[MAX_CLIENT_SERVER_OPTIONS];
int                    g_iServerOptionsClientCount       = 0;
int                    g_iServerOptionsRevisionClient    = -1;
bool                   g_bServerOptionsReceived          = false;
int                    g_iActiveServerOptionsClient[MAX_CLIENT_SERVER_OPTIONS];
int                    g_iActiveServerOptionsClientCount = 0;
int                    g_PlayerSrvOptVote[MAX_PLAYERS + 1][MAX_CLIENT_SERVER_OPTIONS];
bool                   g_bServerOptsResendRequested      = false;
bool                   g_bServerOptionsAutoCloseOnComplete = false;
char                   g_szServerOptionsVoteModeClient[32] = "?";

// ---------------------------------------------------------------------------
// Dynamic client-side bot-options list, populated by MsgFunc_BotOpts.
// Mirrors the server's g_BotOptions[] (botoptions.txt). Cvar names and values
// are drained for stream alignment and never retained client-side.
// ---------------------------------------------------------------------------
client_bot_option_t g_BotOptionsClient[MAX_CLIENT_BOT_OPTIONS];
int                 g_iBotOptionsClientCount       = 0;
int                 g_iBotOptionsRevisionClient    = -1;
bool                g_bBotOptionsReceived          = false;
int                 g_iActiveBotOptionsClient[MAX_CLIENT_BOT_OPTIONS];
int                 g_iActiveBotOptionsClientCount = 0;
int                 g_PlayerBotOptVote[MAX_PLAYERS + 1][MAX_CLIENT_BOT_OPTIONS];
bool                g_bBotOptsResendRequested      = false;
bool                g_bBotOptionsAutoCloseOnComplete = false;
char                g_szBotOptionsVoteModeClient[32] = "?";
int                 g_iBotOptionsVoteRevisionClient = -1;

static void SetVoteModeLabel( char *dst, int modeIndex )
{
	const int modeCount = (int)( sizeof( sGameplayModes ) / sizeof( sGameplayModes[0] ) );
	const char *token = ( modeIndex >= 0 && modeIndex < modeCount ) ? sGameplayModes[modeIndex] : NULL;
	const char *mode = "?";
	if ( token )
	{
		char key[64];
		_snprintf( key, sizeof( key ), "#%s", token );
		key[ sizeof( key ) - 1 ] = 0;
		const char *localized = CHudTextMessage::BufferedLocaliseVgui( key );
		if ( localized && localized[0] )
			mode = localized;
		else
			mode = token;
	}
	strncpy( dst, mode, 31 );
	dst[31] = 0;
}

// Returns NULL for a map the server sent without a valid \size\ key
// (MAP_SIZE_NONE, 255): the vote menu then shows the name alone.
const char *MapSizeLabel( int size )
{
	switch ( size )
	{
		case 0:  return "small";
		case 1:  return "medium";
		case 2:  return "large";
		case 3:  return "mega";
		default: return NULL;
	}
}

// Vote button text for a real map: " <map> (<size>)", or " <map>" when unsized.
void FormatMapVoteLabel( char *dst, int dstSize, int mapIndex )
{
	const char *size = MapSizeLabel( g_iClientMapSizes[mapIndex] );
	if ( size )
		_snprintf( dst, dstSize, " %s (%s)", g_szClientMaps[mapIndex], size );
	else
		_snprintf( dst, dstSize, " %s", g_szClientMaps[mapIndex] );
	dst[dstSize - 1] = 0;
}

MutatorInfo sMutators[] = {
	{ "CHAOS", "cycle all on a timer" },
	{ "999", "no one dies, really" },
	{ "amidead", "tilt to the left" },
	{ "ammoregen", "everyone slowly regenerates active weapon ammo" },
	{ "astronaut", "lightweight" },
	{ "autoaim", "its like cheating" },
	{ "autorun", "you can never stop running forward" },
	{ "backwards", "forward is back, left is right" },
	{ "barrels", "gravity gun of fun" },
	{ "berserker", "fists and chainsaws" },
	{ "bigfoot", "step over anything" },
	{ "bighead", "like Goldeneye" },
	{ "blur", "everything smears when it moves" },
	{ "busters", "i ain't afraid of no ghosts" },
	{ "cantaim", "007 enemies cannot aim" },
	{ "chumxplode", "that's a lot of chum" },
	{ "closeup", "everything is bigger up close" },
	{ "coolflesh", "like popsicles for everyone" },
	{ "cowboy", "yeehaw" },
	{ "crate", "boxed into nostalgia" },
	{ "credits", "watch the credits roll" },
	{ "dealter", "what's that smell?" },
	{ "discomode", "007 disco mode, psychedelic flashing colors" },
	{ "dontshoot", "no trigger fingers" },
	{ "drunk", "your view keeps swaying and spinning" },
	{ "ducked", "everyone is stuck crouching" },
	{ "expcrowbar", "crowbar swings detonate" },
	{ "exploder", "everyone is a walking time bomb" },
	{ "explosiveai", "explosiveai" },
	{ "fadetoblack", "lower health darkens vision and boosts your damage" },
	{ "fastanimation", "007 monsters move and attack at double speed" },
	{ "fastweapons", "pew pew pew" },
	{ "firebullets", "lead on fire" },
	{ "firestarter", "everything's on fire" },
	{ "floorislava", "the ground scorches your boots" },
	{ "fly", "fly like noclip, but walls still block" },
	{ "fog", "see nothing, shoot nothing" },
	{ "fragswap", "frag scores swap between attacker and victim" },
	{ "godmode", "invincibility" },
	{ "goldeneye", "classic 007 health and armor bars when hurt" },
	{ "goldenguns", "like Goldeneye" },
	{ "grenades", "more grenades, more fun" },
	{ "halflife", "back to the roots" },
	{ "headshot", "only headshots can kill" },
	{ "heavy", "double gravity, low jumps, hard landings" },
	{ "hitstun", "every hit freezes its victim for a moment" },
	{ "ice", "slippery as ever" },
	{ "infiniteammo", "no need to reload" },
	{ "instagib", "one hit kills, no weapons" },
	{ "inverse", "colorblind friendly" },
	{ "invisible", "see nothing, shoot nothing" },
	{ "itemsexplode", "itemsexplode" },
	{ "jack", "in the box" },
	{ "jeepathon", "drive all the jeeps" },
	{ "jope", "it's an inside thing" },
	{ "lightsout", "see nothing, shoot nothing" },
	{ "linemode", "007 line mode, black lines on white" },
	{ "loopback", "wormhole to your victims" },
	{ "marshmellow", "soft and squishy" },
	{ "maxpack", "more ammo, more fun" },
	{ "mcclane", "yippee-ki-yay" },
	{ "megarun", "faster than fast" },
	{ "minime", "small but mighty" },
	{ "mirror", "why does the map look weird?" },
	{ "myfavtexture", "every wall wears the same texture" },
	{ "napkinstory", "it's a napkin story" },
	{ "negativepi", "pi is now -1" },
	{ "nelliaschoice", "one random non-movement bind becomes lethal" },
	{ "nobackgrounds", "007 level geometry vanishes, objects stay" },
	{ "noclip", "walk through walls" },
	{ "noduck", "no one can crouch" },
	{ "nohud", "hide all hud elements except its own status icon" },
	{ "nojump", "no one can jump" },
	{ "nomouse", "alive players lose mouse input" },
	{ "noradar", "cannot see the radar" },
	{ "noreload", "no need to reload" },
	{ "notify", "where is my phone?" },
	{ "notthebees", "stings like a bee" },
	{ "oldtime", "aka boomer tv mode" },
	{ "pacifist", "frags reward the victim" },
	{ "paintball", "paint on the walls" },
	{ "paper", "everything's made of paper" },
	{ "pinball", "walls bounce you back" },
	{ "piratehat", "arrrr matey" },
	{ "planted", "you cannot move while firing" },
	{ "plumber", "it's a me, plumber!" },
	{ "pogo", "every landing jumps again" },
	{ "portal", "it's a portal gun!" },
	{ "predator", "thermal vision, like a 1987 hunter" },
	{ "pumpkin", "pumpkinheads!" },
	{ "pushy", "push everyone around" },
	{ "railguns", "shoot rails" },
	{ "randomweapon", "surprise me" },
	{ "rats", "more rats, more fun" },
	{ "regen", "everyone slowly regenerates health and armor" },
	{ "revive", "first lethal frag revives once per spawn" },
	{ "ricochet", "bounce shots" },
	{ "rocketbees", "explosive bees" },
	{ "rocketcrowbar", "rocket and crowbar combo" },
	{ "rocketenemies", "007 every enemy fires rockets" },
	{ "rocketjump", "minimal self rocket damage for high jumps" },
	{ "rockets", "more rockets, more fun" },
	{ "sanic", "wtf is going on" },
	{ "santahat", "festive headgear" },
	{ "sildenafil", "boost your blue game" },
	{ "skyhook", "the sky's the hard limit" },
	{ "sleepy", "fading blackout pulses" },
	{ "slide", "continuous selaco slide" },
	{ "slowbullets", "take it slow" },
	{ "slowmo", "slowmo" },
	{ "slowweapons", "weapons take their time" },
	{ "snarkbar", "thrown crowbar impacts release five snarks" },
	{ "snowballs", "it's snowball fight time" },
	{ "speedup", "speedup" },
	{ "stahp", "make it stop" },
	{ "stomponhead", "land on heads for instant gibs" },
	{ "superjump", "higher than ever" },
	{ "thirdperson", "see yourself die" },
	{ "three", "three mutators at once" },
	{ "tinnitus", "ringing in your ears" },
	{ "toilet", "why are there toilets?" },
	{ "topsyturvy", "topsyturvy" },
	{ "triplebang", "every trigger pulls three shots" },
	{ "turrets", "they shoot everyone" },
	{ "upsidedown", "why is everything upside down?" },
	{ "vampire", "deal damage to drain health" },
	{ "vested", "explosive fun for everyone" },
	{ "victor", "fragged drops fly only to the fragger" },
	{ "virtualboy", "red and black, like a 1995 headset" },
	{ "volatile", "things get crazy" },
	{ "vvvvvv", "jump flips your gravity" },
	{ "waterhurt", "touch water and explode" },
	{ "weakenemies", "every enemy dies in one hit" },
	{ "xray", "007 see-through walls, floors and ceilings" },
	{ "RANDOM", "don't make me think" },
};

char *sTFClassSelection[] = 
{
	"civilian",
	"scout",
	"sniper",
	"soldier",
	"demoman",
	"medic",
	"hwguy",
	"pyro",
	"spy",
	"engineer",
	"randompc",
	"civilian",
};

#ifdef _TFC
int iBuildingCosts[] =
{
	BUILD_COST_DISPENSER,
	BUILD_COST_SENTRYGUN,
	BUILD_COST_TELEPORTER
};

// This maps class numbers to the Invalid Class bit.
// This is needed for backwards compatability in maps that were finished before
// all the classes were in TF. Hence the wacky sequence.
int sTFValidClassInts[] =
{
	0,
	TF_ILL_SCOUT,
	TF_ILL_SNIPER,
	TF_ILL_SOLDIER,
	TF_ILL_DEMOMAN,
	TF_ILL_MEDIC,
	TF_ILL_HVYWEP,
	TF_ILL_PYRO,
	TF_ILL_SPY,
	TF_ILL_ENGINEER,
	TF_ILL_RANDOMPC,
};
#endif

// Get the name of TGA file, based on GameDir
char* GetVGUITGAName(const char *pszName)
{
	int i;
	char sz[256]; 
	static char gd[256]; 
	const char *gamedir;

	if (ScreenWidth < 640)
		i = 320;
	else
		i = 640;
	sprintf(sz, pszName, i);

	gamedir = gEngfuncs.pfnGetGameDirectory();
	sprintf(gd, "%s/gfx/vgui/%s.tga",gamedir,sz);

	return gd;
}

//================================================================
// COMMAND MENU
//================================================================
void CCommandMenu::AddButton( CommandButton *pButton )
{
	if (m_iButtons >= MAX_BUTTONS)
		return;

	m_aButtons[m_iButtons] = pButton;
	m_iButtons++;
	pButton->setParent( this );
	pButton->setFont( Scheme::sf_primary3 );

	// give the button a default key binding
	if ( m_iButtons < 10 )
	{
		pButton->setBoundKey( m_iButtons + '0' );
	}
	else if ( m_iButtons == 10 )
	{
		pButton->setBoundKey( '0' );
	}
}

void CCommandMenu::RemoveAllButtons(void)
{
	/*
	for(int i=0;i<m_iButtons;i++)
	{
		CommandButton *pTemp = m_aButtons[i]; 
		m_aButtons[i] = NULL;
		
		pTemp
		if(pTemp)
		{
			delete(pTemp);
		}
		
	}
	*/
	removeAllChildren();
	m_iButtons=0;
	
}

//-----------------------------------------------------------------------------
// Purpose: Tries to find a button that has a key bound to the input, and
//			presses the button if found
// Input  : keyNum - the character number of the input key
// Output : Returns true if the command menu should close, false otherwise
//-----------------------------------------------------------------------------
bool CCommandMenu::KeyInput( int keyNum )
{
	// loop through all our buttons looking for one bound to keyNum
	for ( int i = 0; i < m_iButtons; i++ )
	{
		if ( !m_aButtons[i]->IsNotValid() )
		{
			if ( m_aButtons[i]->getBoundKey() == keyNum )
			{
				// hit the button
				if ( m_aButtons[i]->GetSubMenu() )
				{
					// open the sub menu
					gViewPort->SetCurrentCommandMenu( m_aButtons[i]->GetSubMenu() );
					return false;
				}
				else
				{
					// run the bound command
					m_aButtons[i]->fireActionSignal();
					return true;
				}
			}
		}
	}

	return false;
}

//-----------------------------------------------------------------------------
// Purpose: clears the current menus buttons of any armed (highlighted) 
//			state, and all their sub buttons
//-----------------------------------------------------------------------------
void CCommandMenu::ClearButtonsOfArmedState( void )
{
	for ( int i = 0; i < GetNumButtons(); i++ )
	{
		m_aButtons[i]->setArmed( false );

		if ( m_aButtons[i]->GetSubMenu() )
		{
			m_aButtons[i]->GetSubMenu()->ClearButtonsOfArmedState();
		}
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pSubMenu - 
// Output : CommandButton
//-----------------------------------------------------------------------------
CommandButton *CCommandMenu::FindButtonWithSubmenu( CCommandMenu *pSubMenu )
{
	for ( int i = 0; i < GetNumButtons(); i++ )
	{
		if ( m_aButtons[i]->GetSubMenu() == pSubMenu )
			return m_aButtons[i];
	}

	return NULL;
}

// Recalculate the visible buttons
bool CCommandMenu::RecalculateVisibles( int iYOffset, bool bHideAll )
{
	int		i, iCurrentY = 0;
	int		iVisibleButtons = 0;

	// Cycle through all the buttons in this menu, and see which will be visible
	for (i = 0; i < m_iButtons; i++)
	{
		int iClass = m_aButtons[i]->GetPlayerClass();

		if ( (iClass && iClass != g_iPlayerClass ) || ( m_aButtons[i]->IsNotValid() ) || bHideAll )
		{
			m_aButtons[i]->setVisible( false );
			if ( m_aButtons[i]->GetSubMenu() != NULL )
			{
				(m_aButtons[i]->GetSubMenu())->RecalculateVisibles( 0, true );
			}
		}
		else
		{
 			// If it's got a submenu, force it to check visibilities
			if ( m_aButtons[i]->GetSubMenu() != NULL )
			{
				if ( !(m_aButtons[i]->GetSubMenu())->RecalculateVisibles( 0 , false ) )
				{
					// The submenu had no visible buttons, so don't display this button
					m_aButtons[i]->setVisible( false );
					continue;
				}
			}

			m_aButtons[i]->setVisible( true );
			iVisibleButtons++;
		}
	}

	// Set Size
	setSize( _size[0], (iVisibleButtons * (m_flButtonSizeY-1)) + 1 );

	if ( iYOffset )
	{
		m_iYOffset = iYOffset;
	}

	for (i = 0; i < m_iButtons; i++)
	{
		if ( m_aButtons[i]->isVisible() )
		{
			if ( m_aButtons[i]->GetSubMenu() != NULL )
				(m_aButtons[i]->GetSubMenu())->RecalculateVisibles( iCurrentY + m_iYOffset, false );
			

			// Make sure it's at the right Y position
			// m_aButtons[i]->getPos( iXPos, iYPos );

			if ( m_iDirection )
			{
				m_aButtons[i]->setPos( 0, (iVisibleButtons-1) * (m_flButtonSizeY-1) - iCurrentY );
			}
			else
			{
				m_aButtons[i]->setPos( 0, iCurrentY );
			}

			iCurrentY += (m_flButtonSizeY-1);
		}
	}

	return iVisibleButtons?true:false;
}

// Make sure all submenus can fit on the screen
void CCommandMenu::RecalculatePositions( int iYOffset )
{
	int iTop;
	int iAdjust = 0;

	m_iYOffset+= iYOffset;

	if ( m_iDirection )
		iTop = ScreenHeight - (m_iYOffset + _size[1] );
	else
		iTop = m_iYOffset;

	if ( iTop < 0 )
		iTop = 0;

	// Calculate if this is going to fit onscreen, and shuffle it up if it won't
	int iBottom = iTop + _size[1];

	if ( iBottom > ScreenHeight )
	{
		// Move in increments of button sizes
		while (iAdjust < (iBottom - ScreenHeight))
		{
			iAdjust += m_flButtonSizeY - 1;
		}

		iTop -= iAdjust;

		// Make sure it doesn't move off the top of the screen (the menu's too big to fit it all)
		if ( iTop < 0 )
		{
			iAdjust -= (0 - iTop);
			iTop = 0;
		}
	}

	setPos( _pos[0], iTop );

	// We need to force all menus below this one to update their positions now, because they
	// might have submenus riding off buttons in this menu that have just shifted.
	for (int i = 0; i < m_iButtons; i++)
		m_aButtons[i]->UpdateSubMenus( iAdjust );
}


// Make this menu and all menus above it in the chain visible
void CCommandMenu::MakeVisible( CCommandMenu *pChildMenu )
{
/*
	// Push down the button leading to the child menu
	for (int i = 0; i < m_iButtons; i++)
	{
		if ( (pChildMenu != NULL) && (m_aButtons[i]->GetSubMenu() == pChildMenu) )
		{
			m_aButtons[i]->setArmed( true );
		}
		else
		{
			m_aButtons[i]->setArmed( false );
		}
	}
*/

	setVisible(true);
	if (m_pParentMenu)
		m_pParentMenu->MakeVisible( this );
}

//================================================================
// CreateSubMenu
CCommandMenu *TeamFortressViewport::CreateSubMenu( CommandButton *pButton, CCommandMenu *pParentMenu, int iYOffset, int iXOffset )
{
	int iXPos = 0;
	int iYPos = 0;
	int iWide = CMENU_SIZE_X;
	int iTall = 0;
	int iDirection = 0;

	if (pParentMenu)
	{
		iXPos = m_pCurrentCommandMenu->GetXOffset() + (CMENU_SIZE_X - 1) + iXOffset;
		iYPos = m_pCurrentCommandMenu->GetYOffset() + iYOffset;
		iDirection = pParentMenu->GetDirection();
	}

	CCommandMenu *pMenu = new  CCommandMenu(pParentMenu, iDirection, iXPos, iYPos, iWide, iTall );
	pMenu->setParent(this);
	pButton->AddSubMenu( pMenu );
	pButton->setFont( Scheme::sf_primary3 );
	pMenu->m_flButtonSizeY = m_pCurrentCommandMenu->m_flButtonSizeY;

	// Create the Submenu-open signal
	InputSignal *pISignal = new CMenuHandler_PopupSubMenuInput(pButton, pMenu);
	pButton->addInputSignal(pISignal);

	// Put a > to show it's a submenu
	CImageLabel *pLabel = new CImageLabel( "arrowright", XRES(CMENU_SIZE_X - SUBMENU_SIZE_X), YRES(SUBMENU_SIZE_Y) );
	pLabel->setParent(pButton);
	pLabel->addInputSignal(pISignal);

	// Reposition
	pLabel->getPos( iXPos, iYPos );
	pLabel->setPos( pButton->getWide() - pLabel->getImageWide()-4,  -4  );

	// Create the mouse off signal for the Label too
	if (!pButton->m_bNoHighlight)
		pLabel->addInputSignal( new CHandler_CommandButtonHighlight(pButton) );

	return pMenu;
}

//-----------------------------------------------------------------------------
// Purpose: Makes sure the memory allocated for TeamFortressViewport is nulled out
// Input  : stAllocateBlock - 
// Output : void *
//-----------------------------------------------------------------------------
void *TeamFortressViewport::operator new( size_t stAllocateBlock )
{
//	void *mem = Panel::operator new( stAllocateBlock );
	void *mem = ::operator new( stAllocateBlock );
	memset( mem, 0, stAllocateBlock );
	return mem;
}

//-----------------------------------------------------------------------------
// Purpose: InputSignal handler for the main viewport
//-----------------------------------------------------------------------------
class CViewPortInputHandler : public InputSignal
{
public:
	bool bPressed;

	CViewPortInputHandler()
	{
	}

	virtual void cursorMoved(int x,int y,Panel* panel) {}
	virtual void cursorEntered(Panel* panel) {}
	virtual void cursorExited(Panel* panel) {}
	virtual void mousePressed(MouseCode code,Panel* panel) 
	{
		if ( code != MOUSE_LEFT )
		{
			// send a message to close the command menu
			// this needs to be a message, since a direct call screws the timing
			gEngfuncs.pfnClientCmd( "ForceCloseCommandMenu\n" );
		}
	}
	virtual void mouseReleased(MouseCode code,Panel* panel)
	{
	}

	virtual void mouseDoublePressed(MouseCode code,Panel* panel) {}
	virtual void mouseWheeled(int delta,Panel* panel)
	{
		if ( gViewPort && gViewPort->m_pCurrentMenu )
		{
			gViewPort->m_pCurrentMenu->MouseWheeled( delta );
		}
	}
	virtual void keyPressed(KeyCode code,Panel* panel) {}
	virtual void keyTyped(KeyCode code,Panel* panel) {}
	virtual void keyReleased(KeyCode code,Panel* panel) {}
	virtual void keyFocusTicked(Panel* panel) {}
};


//================================================================
TeamFortressViewport::TeamFortressViewport(int x,int y,int wide,int tall) : Panel(x,y,wide,tall), m_SchemeManager(wide,tall)
{
	gViewPort = this;
	m_iInitialized = false;
	m_pTeamMenu = NULL;
	m_pClassMenu = NULL;
	m_pScoreBoard = NULL;
	m_pSpectatorPanel = NULL;
	m_pCurrentMenu = NULL;
	m_pCurrentCommandMenu = NULL;
	m_pVoteGameplayMenu = NULL;
	m_pVoteMapMenu = NULL;
	m_pVoteMutatorMenu = NULL;
	m_pVoteGameOptionsMenu = NULL;
	m_pVoteServerOptionsMenu = NULL;
	m_pVoteBotOptionsMenu = NULL;
	m_pCookiesMenu = NULL;
	m_pBSODMenu = NULL;

	Initialize();
	addInputSignal( new CViewPortInputHandler );

	int r, g, b, a;
	
	Scheme* pScheme = App::getInstance()->getScheme();

	// primary text color
	// Get the colors
	//!! two different types of scheme here, need to integrate
	SchemeHandle_t hPrimaryScheme = m_SchemeManager.getSchemeHandle( "Primary Button Text" );
	{
		// font
		pScheme->setFont( Scheme::sf_primary1, m_SchemeManager.getFont(hPrimaryScheme) );

		// text color
		m_SchemeManager.getFgColor( hPrimaryScheme, r, g, b, a );
		pScheme->setColor(Scheme::sc_primary1, r, g, b, a );		// sc_primary1 is non-transparent orange

		// background color (transparent black)
		m_SchemeManager.getBgColor( hPrimaryScheme, r, g, b, a );
		pScheme->setColor(Scheme::sc_primary3, r, g, b, a );

		// armed foreground color
		m_SchemeManager.getFgArmedColor( hPrimaryScheme, r, g, b, a );
		pScheme->setColor(Scheme::sc_secondary2, r, g, b, a );

		// armed background color
		m_SchemeManager.getBgArmedColor( hPrimaryScheme, r, g, b, a );
		pScheme->setColor(Scheme::sc_primary2, r, g, b, a );

		//!! need to get this color from scheme file
		// used for orange borders around buttons
		m_SchemeManager.getBorderColor( hPrimaryScheme, r, g, b, a );
		pScheme->setColor(Scheme::sc_secondary1, r, g, b, a );
		//pScheme->setColor(Scheme::sc_secondary1, 255*0.7, 170*0.7, 0, 0);
	}

	// Change the second primary font (used in the scoreboard)
	SchemeHandle_t hScoreboardScheme = m_SchemeManager.getSchemeHandle( "Scoreboard Text" );
	{
		pScheme->setFont(Scheme::sf_primary2, m_SchemeManager.getFont(hScoreboardScheme) );
	}
	
	// Change the third primary font (used in command menu)
	SchemeHandle_t hCommandMenuScheme = m_SchemeManager.getSchemeHandle( "CommandMenu Text" );
	{
		pScheme->setFont(Scheme::sf_primary3, m_SchemeManager.getFont(hCommandMenuScheme) );
	}

	App::getInstance()->setScheme(pScheme);

	// VGUI MENUS
	CreateTeamMenu();
	CreateClassMenu();
	CreateSpectatorMenu();
	CreateScoreBoard();
	CreateVoteGameplayMenu();
	CreateVoteMapMenu();
	CreateVoteMutatorMenu();
	CreateVoteGameOptionsMenu();
	CreateVoteServerOptionsMenu();
	CreateVoteBotOptionsMenu();
	CreateCookiesMenu();
	CreateBSODMenu();

	// Init command menus
	m_iNumMenus = 0;
	m_iCurrentTeamNumber = m_iUser1 = m_iUser2 = m_iUser3 = 0;

	m_StandardMenu = CreateCommandMenu("commandmenu.txt", 0, CMENU_TOP, false, CMENU_SIZE_X, BUTTON_SIZE_Y, 0 );
	m_SpectatorOptionsMenu = CreateCommandMenu("spectatormenu.txt", 1, PANEL_HEIGHT, true, CMENU_SIZE_X, BUTTON_SIZE_Y / 2, 0 );	// above bottom bar, flat design
	m_SpectatorCameraMenu = CreateCommandMenu("spectcammenu.txt", 1, PANEL_HEIGHT, true, XRES( 200 ), BUTTON_SIZE_Y / 2, ScreenWidth - ( XRES ( 200 ) + 15 ) );	// above bottom bar, flat design

	m_PlayerMenu =  m_iNumMenus;
	m_iNumMenus++;

	float flLabelSize = ( (ScreenWidth - (XRES ( CAMOPTIONS_BUTTON_X ) + 15)) - XRES ( 24 + 15 ) ) - XRES( (15 + OPTIONS_BUTTON_X + 15) + 38 );

	m_pCommandMenus[m_PlayerMenu] = new CCommandMenu(NULL, 1, 
									XRES( ( 15 + OPTIONS_BUTTON_X + 15 ) + 31 ),PANEL_HEIGHT, flLabelSize,300);	
	m_pCommandMenus[m_PlayerMenu]->setParent(this);
	m_pCommandMenus[m_PlayerMenu]->setVisible(false);
	m_pCommandMenus[m_PlayerMenu]->m_flButtonSizeY = BUTTON_SIZE_Y /2;
	m_pCommandMenus[m_PlayerMenu]->m_iSpectCmdMenu = 1;

	UpdatePlayerMenu(m_PlayerMenu);

	CreateServerBrowser();


}

//-----------------------------------------------------------------------------
// Purpose: Called everytime a new level is started. Viewport clears out it's data.
//-----------------------------------------------------------------------------
void TeamFortressViewport::Initialize( void )
{
	// Force each menu to Initialize
	if (m_pTeamMenu)
	{
		m_pTeamMenu->Initialize();
	}
	if (m_pClassMenu)
	{
		m_pClassMenu->Initialize();
	}
	if (m_pVoteGameplayMenu)
	{
		m_pVoteGameplayMenu->Initialize();
	}
	if (m_pVoteMapMenu)
	{
		m_pVoteMapMenu->Initialize();
	}
	if (m_pVoteMutatorMenu)
	{
		m_pVoteMutatorMenu->Initialize();
	}
	if (m_pVoteGameOptionsMenu)
	{
		m_pVoteGameOptionsMenu->Initialize();
	}
	if (m_pVoteServerOptionsMenu)
	{
		m_pVoteServerOptionsMenu->Initialize();
	}
	if (m_pVoteBotOptionsMenu)
	{
		m_pVoteBotOptionsMenu->Initialize();
	}
	if (m_pScoreBoard)
	{
		m_pScoreBoard->Initialize();
		HideScoreBoard();
	}
	if (m_pSpectatorPanel)
	{
		// Spectator menu doesn't need initializing
		m_pSpectatorPanel->setVisible( false );
	}

	// Make sure all menus are hidden
	HideVGUIMenu();
	HideCommandMenu();

	// Clear out some data
	m_iGotAllMOTD = true;
	m_iRandomPC = false;
	m_flScoreBoardLastUpdated = 0;
	m_flSpectatorPanelLastUpdated = 0;

	// reset player info
	g_iPlayerClass = 0;
	g_iTeamNumber = 0;

	strcpy(m_sMapName, "");
	strcpy(m_szServerName, "");
	for (int i = 0; i < 5; i++)
	{
		m_iValidClasses[i] = 0;
		strcpy(m_sTeamNames[i], "");
	}

	App::getInstance()->setCursorOveride( App::getInstance()->getScheme()->getCursor(Scheme::scu_none) );
}

class CException;
//-----------------------------------------------------------------------------
// Purpose: Read the Command Menu structure from the txt file and create the menu.
//			Returns Index of menu in m_pCommandMenus
//-----------------------------------------------------------------------------
int TeamFortressViewport::CreateCommandMenu( char * menuFile, int direction, int yOffset, bool flatDesign, float flButtonSizeX, float flButtonSizeY, int xOffset )
{
	// COMMAND MENU
	// Create the root of this new Command Menu

	int newIndex = m_iNumMenus;
	
	m_pCommandMenus[newIndex] = new CCommandMenu(NULL, direction, xOffset, yOffset, flButtonSizeX, 300);	// This will be resized once we know how many items are in it
	m_pCommandMenus[newIndex]->setParent(this);
	m_pCommandMenus[newIndex]->setVisible(false);
	m_pCommandMenus[newIndex]->m_flButtonSizeY = flButtonSizeY;
	m_pCommandMenus[newIndex]->m_iSpectCmdMenu = direction;

	m_iNumMenus++;

	// Read Command Menu from the txt file
	char token[1024];
	char *pfile = (char*)gEngfuncs.COM_LoadFile( menuFile, 5, NULL);
	if (!pfile)
	{
		gEngfuncs.Con_DPrintf( "Unable to open %s\n", menuFile);
		SetCurrentCommandMenu( NULL );
		return newIndex;
	}

#ifdef _WIN32
try
{
#endif
	// First, read in the localisation strings

	// Detpack strings
	CHudTextMessage::LocaliseVgui( "#DetpackSet_For5Seconds",   m_sDetpackStrings[0], MAX_BUTTON_SIZE );
	CHudTextMessage::LocaliseVgui( "#DetpackSet_For20Seconds",   m_sDetpackStrings[1], MAX_BUTTON_SIZE );
	CHudTextMessage::LocaliseVgui( "#DetpackSet_For50Seconds",   m_sDetpackStrings[2], MAX_BUTTON_SIZE );

	// Now start parsing the menu structure
	m_pCurrentCommandMenu = m_pCommandMenus[newIndex];
	char szLastButtonText[32] = "file start";
	pfile = gEngfuncs.COM_ParseFile(pfile, token);
	while ( ( strlen ( token ) > 0 ) && ( m_iNumMenus < MAX_MENUS ) )
	{
		// Keep looping until we hit the end of this menu
		while ( token[0] != '}' && ( strlen( token ) > 0 ) )
		{
			char cText[32] = "";
			char cBoundKey[32] = "";
			char cCustom[32] = "";
			static const int cCommandLength = 128;
			char cCommand[cCommandLength] = "";
			char szMap[MAX_MAPNAME] = "";
			int	 iPlayerClass = 0;
			int  iCustom = false;
			int  iTeamOnly = -1;
			int  iToggle = 0;
			int  iButtonY;
			bool bGetExtraToken = true;
			CommandButton *pButton = NULL;
			
			// We should never be here without a Command Menu
			if (!m_pCurrentCommandMenu)
			{
				gEngfuncs.Con_Printf("Error in %s file after '%s'.\n",menuFile, szLastButtonText );
				m_iInitialized = false;
				return newIndex;
			}

			// token should already be the bound key, or the custom name
			strncpy( cCustom, token, 32 );
			cCustom[31] = '\0';

			// See if it's a custom button
			if (!strcmp(cCustom, "CUSTOM") )
			{
				iCustom = true;

				// Get the next token
				pfile = gEngfuncs.COM_ParseFile(pfile, token);
			}
			// See if it's a map
			else if (!strcmp(cCustom, "MAP") )
			{
				// Get the mapname
				pfile = gEngfuncs.COM_ParseFile(pfile, token);
				strncpy( szMap, token, MAX_MAPNAME );
				szMap[MAX_MAPNAME-1] = '\0';

				// Get the next token
				pfile = gEngfuncs.COM_ParseFile(pfile, token);
			}
			else if ( !strncmp(cCustom, "TEAM", 4) ) // TEAM1, TEAM2, TEAM3, TEAM4
			{
				// make it a team only button
				iTeamOnly = atoi( cCustom + 4 );
				
				// Get the next token
				pfile = gEngfuncs.COM_ParseFile(pfile, token);
			}
			else if ( !strncmp(cCustom, "TOGGLE", 6) ) 
			{
				iToggle = true;
				// Get the next token
				pfile = gEngfuncs.COM_ParseFile(pfile, token);
			}
			else
			{
				// See if it's a Class
#ifdef _TFC
				for (int i = 1; i <= PC_ENGINEER; i++)
				{
					if ( !strcmp(token, sTFClasses[i]) )
					{
						// Save it off
						iPlayerClass = i;

						// Get the button text
						pfile = gEngfuncs.COM_ParseFile(pfile, token);
						break;
					}
				}
#endif
			}

			// Get the button bound key
			strncpy( cBoundKey, token, 32 );
			cText[31] = '\0';

			// Get the button text
			pfile = gEngfuncs.COM_ParseFile(pfile, token);
			strncpy( cText, token, 32 );
			cText[31] = '\0';
			Utf8ToVgui( cText );

			// save off the last button text we've come across (for error reporting)
			strcpy( szLastButtonText, cText );

			// Get the button command
			pfile = gEngfuncs.COM_ParseFile(pfile, token);
			strncpy( cCommand, token, cCommandLength );
			cCommand[cCommandLength - 1] = '\0';

			iButtonY = (BUTTON_SIZE_Y-1) * m_pCurrentCommandMenu->GetNumButtons();
			
			// Custom button handling
			if ( iCustom )
			{
				pButton = CreateCustomButton( cText, cCommand, iButtonY );

				// Get the next token to see if we're a menu
				pfile = gEngfuncs.COM_ParseFile(pfile, token);

				if ( token[0] == '{' )
				{
					strcpy( cCommand, token );
				}
				else
				{
					bGetExtraToken = false;
				}
			}
			else if ( szMap[0] != '\0' )
			{
				// create a map button
				pButton = new MapButton(szMap, cText, xOffset, iButtonY, flButtonSizeX, flButtonSizeY );
			}
			else if ( iTeamOnly != -1)
			{
				// button that only shows up if the player is on team iTeamOnly
				pButton = new TeamOnlyCommandButton( iTeamOnly, cText, xOffset, iButtonY, flButtonSizeX, flButtonSizeY, flatDesign );
			}
			else if ( iToggle && direction == 0 )
			{
				pButton = new ToggleCommandButton( cCommand, cText, xOffset, iButtonY, flButtonSizeX, flButtonSizeY, flatDesign );
			}
			else if ( direction == 1 )
			{
				if ( iToggle )
					pButton = new SpectToggleButton( cCommand, cText, xOffset, iButtonY, flButtonSizeX, flButtonSizeY, flatDesign );
				else
					pButton = new SpectButton( iPlayerClass, cText, xOffset, iButtonY, flButtonSizeX, flButtonSizeY );
			}
			else
			{
				// normal button
				pButton = new CommandButton( iPlayerClass, cText, xOffset, iButtonY, flButtonSizeX, flButtonSizeY, flatDesign );
			}

			// add the button into the command menu
			if ( pButton )
			{
				m_pCurrentCommandMenu->AddButton( pButton );
				pButton->setBoundKey( cBoundKey[0] );
				pButton->setParentMenu( m_pCurrentCommandMenu );

				// Override font in CommandMenu
				pButton->setFont( Scheme::sf_primary3 );
			}

			// Find out if it's a submenu or a button we're dealing with
			if ( cCommand[0] == '{' )
			{
				if ( m_iNumMenus >= MAX_MENUS )
				{
					gEngfuncs.Con_Printf( "Too many menus in %s past '%s'\n",menuFile, szLastButtonText );
				}
				else
				{
					// Create the menu
					m_pCommandMenus[m_iNumMenus] = CreateSubMenu(pButton, m_pCurrentCommandMenu, iButtonY );
					m_pCurrentCommandMenu = m_pCommandMenus[m_iNumMenus];
					m_iNumMenus++;
				}
			}
			else if ( !iCustom )
			{
				// Create the button and attach it to the current menu
				if ( iToggle )
					pButton->addActionSignal(new CMenuHandler_ToggleCvar(cCommand));
				else
					pButton->addActionSignal(new CMenuHandler_StringCommand(cCommand));
				// Create an input signal that'll popup the current menu
				pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
			}

			// Get the next token
			if ( bGetExtraToken )
			{
				pfile = gEngfuncs.COM_ParseFile(pfile, token);
			}
		}

		// Move back up a menu
		m_pCurrentCommandMenu = m_pCurrentCommandMenu->GetParentMenu();

		pfile = gEngfuncs.COM_ParseFile(pfile, token);
	}
#ifdef _WIN32
}
catch( CException *e )
{
	e;
	//e->Delete();
	e = NULL;
	m_iInitialized = false;
	return newIndex;
}
#endif

	SetCurrentMenu( NULL );
	SetCurrentCommandMenu( NULL );
	gEngfuncs.COM_FreeFile( pfile );

	m_iInitialized = true;
	return newIndex;
}

//-----------------------------------------------------------------------------
// Purpose: Creates all the class choices under a spy's disguise menus, and
//			maps a command to them
// Output : CCommandMenu
//-----------------------------------------------------------------------------
CCommandMenu *TeamFortressViewport::CreateDisguiseSubmenu( CommandButton *pButton, CCommandMenu *pParentMenu, const char *commandText, int iYOffset, int iXOffset )
{
	// create the submenu, under which the class choices will be listed
	CCommandMenu *pMenu = CreateSubMenu( pButton, pParentMenu, iYOffset, iXOffset );
	m_pCommandMenus[m_iNumMenus] = pMenu;
	m_iNumMenus++;

	// create the class choice buttons
#ifdef _TFC
	for ( int i = PC_SCOUT; i <= PC_ENGINEER; i++ )
	{
		CommandButton *pDisguiseButton = new CommandButton( CHudTextMessage::BufferedLocaliseVgui( sLocalisedClasses[i] ), 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y );
		
		char sz[256]; 
		sprintf(sz, "%s %d", commandText, i );
		pDisguiseButton->addActionSignal(new CMenuHandler_StringCommand(sz));
		
		pMenu->AddButton( pDisguiseButton );
	}
#endif

	return pMenu;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pButtonText - 
//			*pButtonName - 
// Output : CommandButton
//-----------------------------------------------------------------------------
CommandButton *TeamFortressViewport::CreateCustomButton( char *pButtonText, char *pButtonName, int iYOffset )
{
	CommandButton *pButton = NULL;
	CCommandMenu  *pMenu = NULL;

	// ChangeTeam
	if ( !strcmp( pButtonName, "!CHANGETEAM" ) )
	{
		// ChangeTeam Submenu
		pButton = new CommandButton(pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);

		// Create the submenu
		pMenu = CreateSubMenu(pButton, m_pCurrentCommandMenu, iYOffset );
		m_pCommandMenus[m_iNumMenus] = pMenu;
		m_iNumMenus++;

		// ChangeTeam buttons
		for (int i = 0; i < 4; i++)
		{
			char sz[256]; 
			sprintf(sz, "jointeam %d", i+1);
			m_pTeamButtons[i] = new TeamButton(i+1, "teamname", 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y);
			m_pTeamButtons[i]->addActionSignal(new CMenuHandler_StringCommandWatch( sz ));
			pMenu->AddButton( m_pTeamButtons[i] ); 
		}

		// Auto Assign button
		m_pTeamButtons[4] = new TeamButton(5, CHudTextMessage::BufferedLocaliseVgui( "#Team_AutoAssign" ), 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y);
		m_pTeamButtons[4]->addActionSignal(new CMenuHandler_StringCommand( "jointeam 5" ));
		pMenu->AddButton( m_pTeamButtons[4] ); 

		// Spectate button
		m_pTeamButtons[5] = new SpectateButton( CHudTextMessage::BufferedLocaliseVgui( "#Menu_Spectate" ), 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y, false);
		m_pTeamButtons[5]->addActionSignal(new CMenuHandler_StringCommand( "spectate" ));
		pMenu->AddButton( m_pTeamButtons[5] ); 
	}
	// ChangeClass
	else if ( !strcmp( pButtonName, "!CHANGECLASS" ) )
	{
		// Create the Change class menu
		pButton = new ClassButton(-1, pButtonText, 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y, false);

		// ChangeClass Submenu
		pMenu = CreateSubMenu(pButton, m_pCurrentCommandMenu, iYOffset );
		m_pCommandMenus[m_iNumMenus] = pMenu;
		m_iNumMenus++;

#ifdef _TFC
		for (int i = PC_SCOUT; i <= PC_RANDOM; i++ )
		{
			char sz[256]; 

			// ChangeClass buttons
			CHudTextMessage::LocaliseVgui( sLocalisedClasses[i], sz, 256 );
			ClassButton *pClassButton = new ClassButton( i, sz, 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y, false);

			sprintf(sz, "%s", sTFClassSelection[i]);
			pClassButton->addActionSignal(new CMenuHandler_StringCommandClassSelect(sz));
			pMenu->AddButton( pClassButton );
		}
#endif
	}
#ifdef _TFC
	// Map Briefing
	else if ( !strcmp( pButtonName, "!MAPBRIEFING" ) )
	{
		pButton = new CommandButton(pButtonText, 0, BUTTON_SIZE_Y * m_pCurrentCommandMenu->GetNumButtons(), CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_TextWindow(MENU_MAPBRIEFING));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	// Class Descriptions
	else if ( !strcmp( pButtonName, "!CLASSDESC" ) )
	{
		pButton = new ClassButton(0, pButtonText, 0, BUTTON_SIZE_Y * m_pCurrentCommandMenu->GetNumButtons(), CMENU_SIZE_X, BUTTON_SIZE_Y, false);
		pButton->addActionSignal(new CMenuHandler_TextWindow(MENU_CLASSHELP));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	else if ( !strcmp( pButtonName, "!SERVERINFO" ) )
	{
		pButton = new ClassButton(0, pButtonText, 0, BUTTON_SIZE_Y * m_pCurrentCommandMenu->GetNumButtons(), CMENU_SIZE_X, BUTTON_SIZE_Y, false);
		pButton->addActionSignal(new CMenuHandler_TextWindow(MENU_INTRO));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	// Spy abilities
	else if ( !strcmp( pButtonName, "!SPY" ) )
	{
		pButton = new DisguiseButton( 0, pButtonText, 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y );
	}
	// Feign
	else if ( !strcmp( pButtonName, "!FEIGN" ) )
	{
		pButton = new FeignButton(FALSE, pButtonText, 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand( "feign" ));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	// Feign Silently
	else if ( !strcmp( pButtonName, "!FEIGNSILENT" ) )
	{
		pButton = new FeignButton(FALSE, pButtonText, 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand( "sfeign" ));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	// Stop Feigning
	else if ( !strcmp( pButtonName, "!FEIGNSTOP" ) )
	{
		pButton = new FeignButton(TRUE, pButtonText, 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand( "feign" ));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	// Disguise
	else if ( !strcmp( pButtonName, "!DISGUISEENEMY" ) )
	{
		// Create the disguise enemy button, which active only if there are 2 teams
		pButton = new DisguiseButton(DISGUISE_TEAM2, pButtonText, 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y);
		CreateDisguiseSubmenu( pButton, m_pCurrentCommandMenu, "disguise_enemy", iYOffset);
	}
	else if ( !strcmp( pButtonName, "!DISGUISEFRIENDLY" ) )
	{
		// Create the disguise friendly button, which active only if there are 1 or 2 teams
		pButton = new DisguiseButton(DISGUISE_TEAM1 | DISGUISE_TEAM2, pButtonText, 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y);
		CreateDisguiseSubmenu( pButton, m_pCurrentCommandMenu, "disguise_friendly", iYOffset );
	}
	else if ( !strcmp( pButtonName, "!DISGUISE" ) )
	{
		// Create the Disguise button
		pButton = new DisguiseButton( DISGUISE_TEAM3 | DISGUISE_TEAM4, pButtonText, 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y);
		CCommandMenu *pDisguiseMenu = CreateSubMenu( pButton, m_pCurrentCommandMenu, iYOffset );
		m_pCommandMenus[m_iNumMenus] = pDisguiseMenu;
		m_iNumMenus++;

		// Disguise Enemy submenu buttons
		for ( int i = 1; i <= 4; i++ )
		{
			// only show the 4th disguise button if we have 4 teams
			m_pDisguiseButtons[i] = new DisguiseButton( ((i < 4) ? DISGUISE_TEAM3 : 0) | DISGUISE_TEAM4, "Disguise", 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y);

			pDisguiseMenu->AddButton( m_pDisguiseButtons[i] );
			m_pDisguiseButtons[i]->setParentMenu( pDisguiseMenu );

			char sz[256]; 
			sprintf( sz, "disguise %d", i );
			CreateDisguiseSubmenu( m_pDisguiseButtons[i], pDisguiseMenu, sz, iYOffset, CMENU_SIZE_X - 1 );
		}
	}
	// Start setting a Detpack
	else if ( !strcmp( pButtonName, "!DETPACKSTART" ) )
	{
		// Detpack Submenu
		pButton = new DetpackButton(2, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);

		// Create the submenu
		pMenu = CreateSubMenu(pButton, m_pCurrentCommandMenu, iYOffset );
		m_pCommandMenus[m_iNumMenus] = pMenu;
		m_iNumMenus++;

		// Set detpack buttons
		CommandButton *pDetButton;
		pDetButton = new CommandButton(m_sDetpackStrings[0], 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pDetButton->addActionSignal(new CMenuHandler_StringCommand("detstart 5"));
		pMenu->AddButton( pDetButton );
		pDetButton = new CommandButton(m_sDetpackStrings[1], 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pDetButton->addActionSignal(new CMenuHandler_StringCommand("detstart 20"));
		pMenu->AddButton( pDetButton );
		pDetButton = new CommandButton(m_sDetpackStrings[2], 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pDetButton->addActionSignal(new CMenuHandler_StringCommand("detstart 50"));
		pMenu->AddButton( pDetButton );
	}
	// Stop setting a Detpack
	else if ( !strcmp( pButtonName, "!DETPACKSTOP" ) )
	{
		pButton = new DetpackButton(1, pButtonText, 0, BUTTON_SIZE_Y, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand( "detstop" ));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	// Engineer building
	else if ( !strcmp( pButtonName, "!BUILD" ) )
	{
		// only appears if the player is an engineer, and either they have built something or have enough metal to build
		pButton = new BuildButton( BUILDSTATE_BASE, 0, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);
	}
	else if ( !strcmp( pButtonName, "!BUILDSENTRY" ) )
	{
		pButton = new BuildButton( BUILDSTATE_CANBUILD, BuildButton::SENTRYGUN, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand("build 2"));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	else if ( !strcmp( pButtonName, "!BUILDDISPENSER" ) )
	{
		pButton = new BuildButton( BUILDSTATE_CANBUILD, BuildButton::DISPENSER, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand("build 1"));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	else if ( !strcmp( pButtonName, "!ROTATESENTRY180" ) )
	{
		pButton = new BuildButton( BUILDSTATE_HASBUILDING, BuildButton::SENTRYGUN, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand("rotatesentry180"));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	else if ( !strcmp( pButtonName, "!ROTATESENTRY" ) )
	{
		pButton = new BuildButton( BUILDSTATE_HASBUILDING, BuildButton::SENTRYGUN, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand("rotatesentry"));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	else if ( !strcmp( pButtonName, "!DISMANTLEDISPENSER" ) )
	{
		pButton = new BuildButton( BUILDSTATE_HASBUILDING, BuildButton::DISPENSER, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand("dismantle 1"));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	else if ( !strcmp( pButtonName, "!DISMANTLESENTRY" ) )
	{
		pButton = new BuildButton( BUILDSTATE_HASBUILDING, BuildButton::SENTRYGUN, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand("dismantle 2"));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	else if ( !strcmp( pButtonName, "!DETONATEDISPENSER" ) )
	{
		pButton = new BuildButton( BUILDSTATE_HASBUILDING, BuildButton::DISPENSER, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand("detdispenser"));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	else if ( !strcmp( pButtonName, "!DETONATESENTRY" ) )
	{
		pButton = new BuildButton( BUILDSTATE_HASBUILDING, BuildButton::SENTRYGUN, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand("detsentry"));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	else if ( !strcmp( pButtonName, "!BUILDENTRYTELEPORTER" ) )
	{
		pButton = new BuildButton( BUILDSTATE_CANBUILD, BuildButton::ENTRY_TELEPORTER, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand("build 4"));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	else if ( !strcmp( pButtonName, "!DISMANTLEENTRYTELEPORTER" ) )
	{
		pButton = new BuildButton( BUILDSTATE_HASBUILDING, BuildButton::ENTRY_TELEPORTER, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand("dismantle 4"));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	else if ( !strcmp( pButtonName, "!DETONATEENTRYTELEPORTER" ) )
	{
		pButton = new BuildButton( BUILDSTATE_HASBUILDING, BuildButton::ENTRY_TELEPORTER, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand("detentryteleporter"));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	else if ( !strcmp( pButtonName, "!BUILDEXITTELEPORTER" ) )
	{
		pButton = new BuildButton( BUILDSTATE_CANBUILD, BuildButton::EXIT_TELEPORTER, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand("build 5"));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	else if ( !strcmp( pButtonName, "!DISMANTLEEXITTELEPORTER" ) )
	{
		pButton = new BuildButton( BUILDSTATE_HASBUILDING, BuildButton::EXIT_TELEPORTER, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand("dismantle 5"));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}	
	else if ( !strcmp( pButtonName, "!DETONATEEXITTELEPORTER" ) )
	{
		pButton = new BuildButton( BUILDSTATE_HASBUILDING, BuildButton::EXIT_TELEPORTER, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand("detexitteleporter"));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
	// Stop building
	else if ( !strcmp( pButtonName, "!BUILDSTOP" ) )
	{
		pButton = new BuildButton( BUILDSTATE_BUILDING, 0, pButtonText, 0, BUTTON_SIZE_Y * 2, CMENU_SIZE_X, BUTTON_SIZE_Y);
		pButton->addActionSignal(new CMenuHandler_StringCommand("build"));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCurrentCommandMenu) );
	}
#endif

	return pButton;
}

void TeamFortressViewport::ToggleServerBrowser()
{
	if (!m_iInitialized)
		return;

	if ( !m_pServerBrowser )
		return;

	if ( m_pServerBrowser->isVisible() )
	{
		m_pServerBrowser->setVisible( false );
	}
	else
	{
		m_pServerBrowser->setVisible( true );
	}

	UpdateCursorState();
}

//=======================================================================
void TeamFortressViewport::ShowCommandMenu(int menuIndex)
{
	if (!m_iInitialized)
		return;

	//Already have a menu open.
	if ( m_pCurrentMenu )  
		return;

	// is the command menu open?
	if ( m_pCurrentCommandMenu == m_pCommandMenus[menuIndex] )
	{
		HideCommandMenu();
		return;
	}

	// Not visible while in intermission
	if ( gHUD.m_iIntermission )
		return;

	// Recalculate visible menus
	UpdateCommandMenu( menuIndex );
	HideVGUIMenu();

	SetCurrentCommandMenu( m_pCommandMenus[menuIndex] );
	m_flMenuOpenTime = gHUD.m_flTime;
	UpdateCursorState();

	// get command menu parameters
	for ( int i = 2; i < gEngfuncs.Cmd_Argc(); i++ )
	{
		const char *param = gEngfuncs.Cmd_Argv( i - 1 );
		if ( param )
		{
			if ( m_pCurrentCommandMenu->KeyInput(param[0]) )
			{
				// kill the menu open time, since the key input is final
				HideCommandMenu();
			}
		}
	}
}

//-----------------------------------------------------------------------------
// Purpose: Handles the key input of "-commandmenu"
// Input  : 
//-----------------------------------------------------------------------------
void TeamFortressViewport::InputSignalHideCommandMenu()
{
	if (!m_iInitialized)
		return;

	// if they've just tapped the command menu key, leave it open
	if ( (m_flMenuOpenTime + 0.3) > gHUD.m_flTime )
		return;

	HideCommandMenu();
}

//-----------------------------------------------------------------------------
// Purpose: Hides the command menu
//-----------------------------------------------------------------------------
void TeamFortressViewport::HideCommandMenu()
{
	if (!m_iInitialized)
		return;

	if ( m_pCommandMenus[m_StandardMenu] )
	{
		m_pCommandMenus[m_StandardMenu]->ClearButtonsOfArmedState();
	}

	if ( m_pCommandMenus[m_SpectatorOptionsMenu] )
	{
		m_pCommandMenus[m_SpectatorOptionsMenu]->ClearButtonsOfArmedState();
	}

	if ( m_pCommandMenus[m_SpectatorCameraMenu] )
	{
		m_pCommandMenus[m_SpectatorCameraMenu]->ClearButtonsOfArmedState();
	}

	if ( m_pCommandMenus[m_PlayerMenu] )
	{
		m_pCommandMenus[m_PlayerMenu]->ClearButtonsOfArmedState();
	}


	m_flMenuOpenTime = 0.0f;
	SetCurrentCommandMenu( NULL );
	UpdateCursorState();
}

//-----------------------------------------------------------------------------
// Purpose: Bring up the scoreboard
//-----------------------------------------------------------------------------
void TeamFortressViewport::ShowScoreBoard( void )
{
	if (m_pScoreBoard)
	{
		// No Scoreboard in single-player
		if ( gEngfuncs.GetMaxClients() > 1 )
		{
			if (g_iUser1)
				m_pScoreBoard->setPos(SBOARD_INDENT_X, SBOARD_INDENT_Y_SHIFT);
			else
				m_pScoreBoard->setPos(SBOARD_INDENT_X, SBOARD_INDENT_Y);

			m_pScoreBoard->Open();
			UpdateCursorState();
		}
	}
}

//-----------------------------------------------------------------------------
// Purpose: Returns true if the scoreboard is up
//-----------------------------------------------------------------------------
bool TeamFortressViewport::IsScoreBoardVisible( void )
{
	if (m_pScoreBoard)
		return m_pScoreBoard->isVisible();

	return false;
}

//-----------------------------------------------------------------------------
// Purpose: Hide the scoreboard
//-----------------------------------------------------------------------------
void TeamFortressViewport::HideScoreBoard( void )
{
	// Prevent removal of scoreboard during intermission
	if ( gHUD.m_iIntermission )
		return;

	if (m_pScoreBoard)
	{
		m_pScoreBoard->setVisible(false);

		GetClientVoiceMgr()->StopSquelchMode();

		UpdateCursorState();
	}
}

//-----------------------------------------------------------------------------
// Purpose: Activate's the player special ability
//			called when the player hits their "special" key
//-----------------------------------------------------------------------------
void TeamFortressViewport::InputPlayerSpecial( void )
{
	if (!m_iInitialized)
		return;

#ifdef _TFC
	if ( g_iPlayerClass == PC_ENGINEER || g_iPlayerClass == PC_SPY )
	{
		ShowCommandMenu( gViewPort->m_StandardMenu );

		if ( m_pCurrentCommandMenu )
		{
			m_pCurrentCommandMenu->KeyInput( '7' );
		}
	}
	else
#endif
	{
		// if it's any other class, just send the command down to the server
		EngineClientCmd( "_special" );
	}
}

// Set the submenu of the Command Menu
void TeamFortressViewport::SetCurrentCommandMenu( CCommandMenu *pNewMenu )
{
	for (int i = 0; i < m_iNumMenus; i++)
		m_pCommandMenus[i]->setVisible(false);

	m_pCurrentCommandMenu = pNewMenu;

	if (m_pCurrentCommandMenu)
		m_pCurrentCommandMenu->MakeVisible( NULL );
}

void TeamFortressViewport::UpdateCommandMenu(int menuIndex)
{
	// if its the player menu update the player list
	if(menuIndex==m_PlayerMenu)
	{
		m_pCommandMenus[m_PlayerMenu]->RemoveAllButtons();
		UpdatePlayerMenu(m_PlayerMenu);
	}

	m_pCommandMenus[menuIndex]->RecalculateVisibles( 0, false );
	m_pCommandMenus[menuIndex]->RecalculatePositions( 0 );

}

void TeamFortressViewport::UpdatePlayerMenu(int menuIndex)
{

	cl_entity_t * pEnt = NULL;
	float flLabelSize = ( (ScreenWidth - (XRES ( CAMOPTIONS_BUTTON_X ) + 15)) - XRES ( 24 + 15 ) ) - XRES( (15 + OPTIONS_BUTTON_X + 15) + 38 );
	gViewPort->GetAllPlayersInfo();


	for (int i = 1; i < MAX_PLAYERS; i++ )
	{
		//if ( g_PlayerInfoList[i].name == NULL )
		//	continue; // empty player slot, skip
	
		pEnt = gEngfuncs.GetEntityByIndex( i );

		if ( !gHUD.m_Spectator.IsActivePlayer( pEnt ) )
			continue;

		//if ( g_PlayerExtraInfo[i].teamname[0] == 0 )
		//	continue; // skip over players who are not in a team
	
		char szName[64];
		safe_strcpy( szName, g_PlayerInfoList[pEnt->index].name, sizeof( szName ) );
		Utf8ToVgui( szName );
		SpectButton *pButton = new SpectButton(1 , szName ,
							 XRES( ( 15 + OPTIONS_BUTTON_X + 15 ) + 31 ),PANEL_HEIGHT+(i-1)*CMENU_SIZE_X, flLabelSize, BUTTON_SIZE_Y /2 );

		pButton->setBoundKey( (char)255  );
		pButton->setContentAlignment( vgui::Label::a_center );
		m_pCommandMenus[menuIndex]->AddButton( pButton );
		pButton->setParentMenu( m_pCommandMenus[menuIndex] );

		// Override font in CommandMenu
		pButton->setFont( Scheme::sf_primary3 );

		pButton->addActionSignal(new CMenuHandler_SpectateFollow( g_PlayerInfoList[pEnt->index].name));
		// Create an input signal that'll popup the current menu
		pButton->addInputSignal( new CMenuHandler_PopupSubMenuInput(pButton, m_pCommandMenus[menuIndex]) );
	
	}

}



void COM_FileBase ( const char *in, char *out);

void TeamFortressViewport::UpdateSpectatorPanel()
{
	m_iUser1 = g_iUser1;
	m_iUser2 = g_iUser2;
	m_iUser3 = g_iUser3;
		
	if (!m_pSpectatorPanel)
		return;

	if ( g_iUser1 && gHUD.m_pCvarDraw->value && !gHUD.m_iIntermission)	// don't draw in dev_overview mode
	{
		char bottomText[128];
		char helpString2[128];
		char tempString[128];
		char * name;
		char *pBottomText = NULL;
		int player = 0;

		// check if spectator combinations are still valid
		gHUD.m_Spectator.CheckSettings();

		if ( !m_pSpectatorPanel->isVisible() )
		{
			m_pSpectatorPanel->setVisible( true );	// show spectator panel, but
			m_pSpectatorPanel->ShowMenu( false );	// dsiable all menus/buttons
			
			_snprintf( tempString, sizeof( tempString ) - 1, "%c%s", HUD_PRINTCENTER, CHudTextMessage::BufferedLocaliseVgui( "#Spec_Duck" ) );
			tempString[ sizeof( tempString ) - 1 ] = '\0';

			// gHUD.m_TextMessage.MsgFunc_TextMsg( NULL, strlen( tempString ) + 1, tempString );
		}

		// Show team selection options menu for undecided modes
		if ( g_iUser3 >= OBS_UNDECIDED_SIMPLE )
		{
			m_pSpectatorPanel->ShowOptions( true );
		}
		else
		{
			m_pSpectatorPanel->ShowOptions( false );
		}
		
		sprintf(bottomText,"#Spec_Mode%d", g_iUser1 );
		sprintf(helpString2,"#Spec_Mode%d", g_iUser1 );

		if ( gEngfuncs.IsSpectateOnly() )
			strcat(helpString2, " - HLTV");

		// check if we're locked onto a target, show the player's name
		if ( (g_iUser2 > 0) && (g_iUser2 <= gEngfuncs.GetMaxClients()) && (g_iUser1 != OBS_ROAMING) )
		{
			player = g_iUser2;
		}

		// special case in free map and inset off, don't show names
		if ( (g_iUser1 == OBS_MAP_FREE) && !gHUD.m_Spectator.m_pip->value )
			name = NULL;
		else
			name = g_PlayerInfoList[player].name;

		// create player & health string
		if ( player && name )
		{
			strncpy( bottomText, name, sizeof(bottomText) );
			bottomText[ sizeof(bottomText) - 1 ] = 0;
			pBottomText = bottomText;
		}
		else
		{
			pBottomText = CHudTextMessage::BufferedLocaliseVgui( bottomText );
		}

		// in first person mode colorize player names
		if ( (g_iUser1 == OBS_IN_EYE) && player )
		{
			float * color = GetClientColor( player );
			int r = color[0]*255;
			int g = color[1]*255;
			int b = color[2]*255;
			
			// set team color, a bit transparent
			m_pSpectatorPanel->m_BottomMainLabel->setFgColor(r,g,b,0);
			m_pSpectatorPanel->m_BottomMainButton->setFgColor(r,g,b,0);
		}
		else
		{	// restore GUI color
			int r, g, b;
			UnpackRGB(r, g, b, HudColor());
			m_pSpectatorPanel->m_BottomMainLabel->setFgColor( r, g, b, 0 );
			m_pSpectatorPanel->m_BottomMainButton->setFgColor( r, g, b, 0 );
		}

		// add sting auto if we are in auto directed mode
		if ( gHUD.m_Spectator.m_autoDirector->value )
		{
			char tempString[128];
			sprintf(tempString, "#Spec_Auto %s", helpString2);
			strcpy( helpString2, tempString );
		}

		m_pSpectatorPanel->m_BottomMainLabel->setText( "%s", pBottomText );
		m_pSpectatorPanel->m_BottomMainButton->setText( pBottomText );

		
		// update extra info field
		char szText[64];

		if ( gEngfuncs.IsSpectateOnly() )
		{
			// in HLTV mode show number of spectators
			_snprintf( szText, 63, "%s: %d", CHudTextMessage::BufferedLocaliseVgui( "#Spectators" ), gHUD.m_Spectator.m_iSpectatorNumber );
		}
		else
		{
			// otherwise show map name
			char szMapName[64];
			COM_FileBase( gEngfuncs.pfnGetLevelName(), szMapName );

			_snprintf ( szText, 63, "%s: %s",CHudTextMessage::BufferedLocaliseVgui( "#Spec_Map" ), szMapName );
		}

		szText[63] = 0;

		m_pSpectatorPanel->m_ExtraInfo->setText ( szText );
		

		int timer = (int)(CVAR_GET_FLOAT("mp_roundtimeleft") /* - gHUD.m_flTime */ );

		if ( timer < 0 )
			 timer	= 0;

		_snprintf ( szText, 63, "%d:%02d\n", (timer / 60), (timer % 60) );
		
		szText[63] = 0;
				
		m_pSpectatorPanel->m_CurrentTime->setText( szText );

		// update spectator panel
		gViewPort->m_pSpectatorPanel->Update();
	}
	else
	{
		if ( m_pSpectatorPanel->isVisible() )
		{
			m_pSpectatorPanel->setVisible( false );
			m_pSpectatorPanel->ShowMenu( false );	// dsiable all menus/buttons
			m_pSpectatorPanel->ShowOptions( false );	// hide team selection options
		}
	}

	m_flSpectatorPanelLastUpdated = gHUD.m_flTime + 1.0; // update every second
}

//======================================================================
void TeamFortressViewport::CreateScoreBoard( void )
{
	int xdent = SBOARD_INDENT_X, ydent = SBOARD_INDENT_Y;
	if (ScreenWidth == 512)
	{
		xdent = SBOARD_INDENT_X_512; 
		ydent = SBOARD_INDENT_Y_512;
	}
	else if (ScreenWidth == 400)
	{
		xdent = SBOARD_INDENT_X_400; 
		ydent = SBOARD_INDENT_Y_400;
	}

	m_pScoreBoard = new ScorePanel(xdent, ydent, ScreenWidth - ((xdent * 2) - 40), ScreenHeight - (ydent * 2));
	m_pScoreBoard->setParent(this);
	m_pScoreBoard->setVisible(false);
}

void TeamFortressViewport::CreateServerBrowser( void )
{
	m_pServerBrowser = new ServerBrowser( 0, 0, ScreenWidth, ScreenHeight );
	m_pServerBrowser->setParent(this);
	m_pServerBrowser->setVisible(false);
}


//======================================================================
// Set the VGUI Menu
void TeamFortressViewport::SetCurrentMenu( CMenuPanel *pMenu )
{
	m_pCurrentMenu = pMenu;
	if ( m_pCurrentMenu )
	{
		// Don't open menus in demo playback
		if ( gEngfuncs.pDemoAPI->IsPlayingback() )
			return;

		m_pCurrentMenu->Open();
	}
	else
	{
		gEngfuncs.pfnClientCmd( "closemenus;" );
	}
}

//================================================================
// Text Window
CMenuPanel* TeamFortressViewport::CreateTextWindow( int iTextToShow )
{
	char sz[256];
	char *cText;
	char *pfile = NULL;
	static const int MAX_TITLE_LENGTH = 64;
	char cTitle[MAX_TITLE_LENGTH];

	if ( iTextToShow == SHOW_MOTD )
	{
		if (!m_szServerName || !m_szServerName[0])
			strcpy( cTitle, "Cold Ice Remastered" );
		else
			strncpy( cTitle, m_szServerName, sizeof(cTitle) );
		cTitle[sizeof(cTitle)-1] = 0;
		static char szMOTD[sizeof( m_szMOTD )];
		safe_strcpy( szMOTD, m_szMOTD, sizeof( szMOTD ) );
		cText = Utf8ToVgui( szMOTD );
	}
	else if ( iTextToShow == SHOW_MAPBRIEFING )
	{
		// Get the current mapname, and open it's map briefing text
		if (m_sMapName && m_sMapName[0])
		{
			strcpy( sz, "maps/");
			strcat( sz, m_sMapName );
			strcat( sz, ".txt" );
		}
		else
		{
			const char *level = gEngfuncs.pfnGetLevelName();
			if (!level)
				return NULL;

			strcpy( sz, level );
			char *ch = strchr( sz, '.' );
			*ch = '\0';
			strcat( sz, ".txt" );

			// pull out the map name
			strcpy( m_sMapName, level );
			ch = strchr( m_sMapName, '.' );
			if ( ch )
			{
				*ch = 0;
			}

			ch = strchr( m_sMapName, '/' );
			if ( ch )
			{
				// move the string back over the '/'
				memmove( m_sMapName, ch+1, strlen(ch)+1 );
			}
		}

		pfile = (char*)gEngfuncs.COM_LoadFile( sz, 5, NULL );

		if (!pfile)
			return NULL;

		cText = Utf8ToVgui( pfile );

		strncpy( cTitle, m_sMapName, MAX_TITLE_LENGTH );
		cTitle[MAX_TITLE_LENGTH-1] = 0;
	}
#ifdef _TFC
	else if ( iTextToShow == SHOW_CLASSDESC )
	{
		switch ( g_iPlayerClass )
		{
		case PC_SCOUT:		cText = CHudTextMessage::BufferedLocaliseVgui( "#Help_scout" ); 
							CHudTextMessage::LocaliseVgui( "#Title_scout", cTitle, MAX_TITLE_LENGTH ); break;
		case PC_SNIPER:		cText = CHudTextMessage::BufferedLocaliseVgui( "#Help_sniper" );
							CHudTextMessage::LocaliseVgui( "#Title_sniper", cTitle, MAX_TITLE_LENGTH ); break;
		case PC_SOLDIER:	cText = CHudTextMessage::BufferedLocaliseVgui( "#Help_soldier" );
							CHudTextMessage::LocaliseVgui( "#Title_soldier", cTitle, MAX_TITLE_LENGTH ); break;
		case PC_DEMOMAN:	cText = CHudTextMessage::BufferedLocaliseVgui( "#Help_demoman" );
							CHudTextMessage::LocaliseVgui( "#Title_demoman", cTitle, MAX_TITLE_LENGTH ); break;
		case PC_MEDIC:		cText = CHudTextMessage::BufferedLocaliseVgui( "#Help_medic" );
							CHudTextMessage::LocaliseVgui( "#Title_medic", cTitle, MAX_TITLE_LENGTH ); break;
		case PC_HVYWEAP:	cText = CHudTextMessage::BufferedLocaliseVgui( "#Help_hwguy" );
							CHudTextMessage::LocaliseVgui( "#Title_hwguy", cTitle, MAX_TITLE_LENGTH ); break;
		case PC_PYRO:		cText = CHudTextMessage::BufferedLocaliseVgui( "#Help_pyro" );
							CHudTextMessage::LocaliseVgui( "#Title_pyro", cTitle, MAX_TITLE_LENGTH ); break;
		case PC_SPY:		cText = CHudTextMessage::BufferedLocaliseVgui( "#Help_spy" );
							CHudTextMessage::LocaliseVgui( "#Title_spy", cTitle, MAX_TITLE_LENGTH ); break;
		case PC_ENGINEER:	cText = CHudTextMessage::BufferedLocaliseVgui( "#Help_engineer" );
							CHudTextMessage::LocaliseVgui( "#Title_engineer", cTitle, MAX_TITLE_LENGTH ); break;
		case PC_CIVILIAN:	cText = CHudTextMessage::BufferedLocaliseVgui( "#Help_civilian" );
							CHudTextMessage::LocaliseVgui( "#Title_civilian", cTitle, MAX_TITLE_LENGTH ); break;
		default:
			return NULL;
		}

		if ( g_iPlayerClass == PC_CIVILIAN )
		{
			sprintf(sz, "classes/long_civilian.txt");
		}
		else
		{
			sprintf(sz, "classes/long_%s.txt", sTFClassSelection[ g_iPlayerClass ]);
		}
		char *pfile = (char*)gEngfuncs.COM_LoadFile( sz, 5, NULL );
		if (pfile)
		{
			cText = Utf8ToVgui( pfile );
		}
	}
#endif
	else if ( iTextToShow == SHOW_SPECHELP )
	{
		CHudTextMessage::LocaliseVgui( "#Spec_Help_Title", cTitle, MAX_TITLE_LENGTH );
		cTitle[MAX_TITLE_LENGTH-1] = 0;
		
		char *pfile = CHudTextMessage::BufferedLocaliseVgui( "#Spec_Help_Text" );
		if ( pfile )
		{
			cText = pfile;
		}
	}

	// if we're in the game (ie. have selected a class), flag the menu to be only grayed in the dialog box, instead of full screen
	CMenuPanel *pMOTDPanel = CMessageWindowPanel_Create( cText, cTitle, g_iPlayerClass == PC_UNDEFINED, false, 0, 0, ScreenWidth, ScreenHeight );
	pMOTDPanel->setParent( this );

	if ( pfile )
		gEngfuncs.COM_FreeFile( pfile );

	return pMOTDPanel;
}

//================================================================
// VGUI Menus
void TeamFortressViewport::ShowVGUIMenu( int iMenu, int timer )
{
	CMenuPanel *pNewMenu = NULL;

	// Don't open menus in demo playback
	if ( gEngfuncs.pDemoAPI->IsPlayingback() )
		return;

	// Don't open any menus except the MOTD during intermission
	// MOTD needs to be accepted because it's sent down to the client 
	// after map change, before intermission's turned off
	if ( gHUD.m_iIntermission && 
		(iMenu != MENU_INTRO 
		&& iMenu != MENU_VOTEGAMEPLAY && iMenu != MENU_VOTEMAP && iMenu != MENU_VOTEMUTATOR
		&& iMenu != MENU_VOTEGAMEOPTIONS && iMenu != MENU_VOTESERVEROPTIONS) )
		return;

	// Don't create one if it's already in the list
	if (m_pCurrentMenu)
	{
		CMenuPanel *pMenu = m_pCurrentMenu;
		while (pMenu != NULL)
		{
			if (pMenu->GetMenuID() == iMenu)
				return;
			pMenu = pMenu->GetNextMenu();
		}
	}

	// Gag menus must never hold a server-driven vote panel in the queue.
	if ( m_pCurrentMenu && ( m_pCurrentMenu->GetMenuID() == MENU_COOKIES || m_pCurrentMenu->GetMenuID() == MENU_BSOD ) &&
		( iMenu == MENU_VOTEGAMEPLAY || iMenu == MENU_VOTEMAP || iMenu == MENU_VOTEMUTATOR
		|| iMenu == MENU_VOTEGAMEOPTIONS || iMenu == MENU_VOTESERVEROPTIONS || iMenu == MENU_VOTEBOTOPTIONS ) )
	{
		HideTopMenu();
	}

	switch ( iMenu )
	{
	case MENU_TEAM:		
		pNewMenu = ShowTeamMenu(); 
		break;

	// Map Briefing removed now that it appears in the team menu
	case MENU_MAPBRIEFING:
		pNewMenu = CreateTextWindow( SHOW_MAPBRIEFING );
		break;

	case MENU_INTRO:
		pNewMenu = CreateTextWindow( SHOW_MOTD );
		break;

	case MENU_CLASSHELP:
		pNewMenu = CreateTextWindow( SHOW_CLASSDESC );
		break;

	case MENU_SPECHELP:
		pNewMenu = CreateTextWindow( SHOW_SPECHELP );
		break;
	case MENU_CLASS:
		pNewMenu = ShowClassMenu();
		break;

	case MENU_VOTEGAMEPLAY:
		pNewMenu = ShowVoteGameplayMenu(timer);
		break;

	case MENU_VOTEMAP:
		pNewMenu = ShowVoteMapMenu(timer);
		break;

	case MENU_VOTEMUTATOR:
		pNewMenu = ShowVoteMutatorMenu(timer);
		break;

	case MENU_VOTEGAMEOPTIONS:
		pNewMenu = ShowVoteGameOptionsMenu(timer);
		break;

	case MENU_VOTESERVEROPTIONS:
		pNewMenu = ShowVoteServerOptionsMenu(timer);
		break;

	case MENU_VOTEBOTOPTIONS:
		pNewMenu = ShowVoteBotOptionsMenu(timer);
		break;

	case MENU_COOKIES:
		pNewMenu = ShowCookiesMenu();
		break;

	case MENU_BSOD:
		pNewMenu = ShowBSODMenu();
		break;

	default:
		break;
	}

	if (!pNewMenu)
		return;

	// Close the Command Menu if it's open
	HideCommandMenu();

	pNewMenu->SetMenuID( iMenu );
	pNewMenu->SetActive( true );
	pNewMenu->setParent(this);

	// See if another menu is visible, and if so, cache this one for display once the other one's finished
	if (m_pCurrentMenu)
	{
		if ( m_pCurrentMenu->GetMenuID() == MENU_CLASS && iMenu == MENU_TEAM )
		{
			CMenuPanel *temp = m_pCurrentMenu;
			m_pCurrentMenu->Close();
			m_pCurrentMenu = pNewMenu;
			m_pCurrentMenu->SetNextMenu( temp );
			m_pCurrentMenu->Open();
			UpdateCursorState();
		}
		else
		{
			m_pCurrentMenu->SetNextMenu( pNewMenu );
		}
	}
	else
	{
		m_pCurrentMenu = pNewMenu;
		m_pCurrentMenu->Open();
		UpdateCursorState();
	}
}

// Removes all VGUI Menu's onscreen
void TeamFortressViewport::HideVGUIMenu()
{
	while (m_pCurrentMenu)
	{
		HideTopMenu();
	}
}

// Remove the top VGUI menu, and bring up the next one
void TeamFortressViewport::HideTopMenu()
{
	if (m_pCurrentMenu)
	{
		// Close the top one
		m_pCurrentMenu->Close();

		// Bring up the next one
		gViewPort->SetCurrentMenu( m_pCurrentMenu->GetNextMenu() );
	}

	UpdateCursorState();
}

// Return TRUE if the HUD's allowed to print text messages
bool TeamFortressViewport::AllowedToPrintText( void )
{
	// Prevent text messages when fullscreen menus are up
	if ( m_pCurrentMenu && g_iPlayerClass == 0 )
	{
		int iId = m_pCurrentMenu->GetMenuID();
		if ( iId == MENU_TEAM || iId == MENU_CLASS || iId == MENU_INTRO || iId == MENU_CLASSHELP )
			return FALSE;
	}

	return TRUE;
}

//======================================================================================
// TEAM MENU
//======================================================================================
// Bring up the Team selection Menu
CMenuPanel* TeamFortressViewport::ShowTeamMenu()
{
	// Don't open menus in demo playback
	if ( gEngfuncs.pDemoAPI->IsPlayingback() )
		return NULL;

	m_pTeamMenu->Reset();
	return m_pTeamMenu;
}

void TeamFortressViewport::CreateTeamMenu()
{
	// Create the panel
	m_pTeamMenu = new CTeamMenuPanel(100, false, 0, 0, ScreenWidth, ScreenHeight);
	m_pTeamMenu->setParent( this );
	m_pTeamMenu->setVisible( false );
}

//======================================================================================
// CLASS MENU
//======================================================================================
// Bring up the Class selection Menu
CMenuPanel* TeamFortressViewport::ShowClassMenu()
{
	// Don't open menus in demo playback
	if ( gEngfuncs.pDemoAPI->IsPlayingback() )
		return NULL;

	m_pClassMenu->Reset();
	return m_pClassMenu;
}

void TeamFortressViewport::CreateClassMenu()
{
	// Create the panel
	m_pClassMenu = new CClassMenuPanel(100, false, 0, 0, ScreenWidth, ScreenHeight);
	m_pClassMenu->setParent(this);
	m_pClassMenu->setVisible( false );
}

//======================================================================================

CMenuPanel* TeamFortressViewport::ShowVoteGameplayMenu(int timer)
{
	// Don't open menus in demo playback
	if ( gEngfuncs.pDemoAPI->IsPlayingback() )
		return NULL;

	m_pVoteGameplayMenu->Reset();
	m_pVoteGameplayMenu->m_iTime = timer;
	return m_pVoteGameplayMenu;
}

void TeamFortressViewport::CreateVoteGameplayMenu()
{
	// Create the panel
	m_pVoteGameplayMenu = new CVoteGameplayPanel(35, false, 0, 0, ScreenWidth, ScreenHeight);
	m_pVoteGameplayMenu->setParent(this);
	m_pVoteGameplayMenu->setVisible( false );
}

//======================================================================================

CMenuPanel* TeamFortressViewport::ShowVoteMapMenu(int timer)
{
	// Don't open menus in demo playback
	if ( gEngfuncs.pDemoAPI->IsPlayingback() )
		return NULL;

	m_pVoteMapMenu->Reset();
	m_pVoteMapMenu->m_iTime = timer;
	return m_pVoteMapMenu;
}

void TeamFortressViewport::CreateVoteMapMenu()
{
	// Create the panel
	m_pVoteMapMenu = new CVoteMapPanel(35, false, 0, 0, ScreenWidth, ScreenHeight);
	m_pVoteMapMenu->setParent(this);
	m_pVoteMapMenu->setVisible( false );
}

//======================================================================================

CMenuPanel* TeamFortressViewport::ShowVoteMutatorMenu(int timer)
{
	// Don't open menus in demo playback
	if ( gEngfuncs.pDemoAPI->IsPlayingback() )
		return NULL;

	m_pVoteMutatorMenu->Reset();
	m_pVoteMutatorMenu->m_iTime = timer;
	return m_pVoteMutatorMenu;
}

void TeamFortressViewport::CreateVoteMutatorMenu()
{
	// Create the panel
	m_pVoteMutatorMenu = new CVoteMutatorPanel(35, false, 0, 0, ScreenWidth, ScreenHeight);
	m_pVoteMutatorMenu->setParent(this);
	m_pVoteMutatorMenu->setVisible( false );
}

//======================================================================================
// VOTE GAME-OPTIONS MENU
//======================================================================================

CMenuPanel* TeamFortressViewport::ShowVoteGameOptionsMenu(int timer)
{
	// Don't open menus in demo playback
	if ( gEngfuncs.pDemoAPI->IsPlayingback() )
		return NULL;
	if ( !m_pVoteGameOptionsMenu )
		return NULL;

	m_pVoteGameOptionsMenu->Reset();
	m_pVoteGameOptionsMenu->m_iTime = timer;
	return m_pVoteGameOptionsMenu;
}

void TeamFortressViewport::CreateVoteGameOptionsMenu()
{
	m_pVoteGameOptionsMenu = new CVoteGameOptionsPanel(35, false, 0, 0, ScreenWidth, ScreenHeight);
	m_pVoteGameOptionsMenu->setParent(this);
	m_pVoteGameOptionsMenu->setVisible( false );
}

//======================================================================================
// VOTE SERVER-OPTIONS MENU
//======================================================================================

CMenuPanel* TeamFortressViewport::ShowVoteServerOptionsMenu(int timer)
{
	if ( gEngfuncs.pDemoAPI->IsPlayingback() )
		return NULL;
	if ( !m_pVoteServerOptionsMenu )
		return NULL;

	m_pVoteServerOptionsMenu->Reset();
	m_pVoteServerOptionsMenu->m_iTime = timer;
	return m_pVoteServerOptionsMenu;
}

void TeamFortressViewport::CreateVoteServerOptionsMenu()
{
	m_pVoteServerOptionsMenu = new CVoteServerOptionsPanel(35, false, 0, 0, ScreenWidth, ScreenHeight);
	m_pVoteServerOptionsMenu->setParent(this);
	m_pVoteServerOptionsMenu->setVisible( false );
}

//======================================================================================
// VOTE BOT-OPTIONS MENU (RTV only)
//======================================================================================

CMenuPanel* TeamFortressViewport::ShowVoteBotOptionsMenu(int timer)
{
	if ( gEngfuncs.pDemoAPI->IsPlayingback() )
		return NULL;
	if ( !m_pVoteBotOptionsMenu )
		return NULL;

	m_pVoteBotOptionsMenu->Reset();
	m_pVoteBotOptionsMenu->m_iTime = timer;
	return m_pVoteBotOptionsMenu;
}

void TeamFortressViewport::CreateVoteBotOptionsMenu()
{
	m_pVoteBotOptionsMenu = new CVoteBotOptionsPanel(35, false, 0, 0, ScreenWidth, ScreenHeight);
	m_pVoteBotOptionsMenu->setParent(this);
	m_pVoteBotOptionsMenu->setVisible( false );
}

//======================================================================================
// COOKIE WALL ("Accept All Cookies" instant mutator)
//======================================================================================

CMenuPanel* TeamFortressViewport::ShowCookiesMenu( void )
{
	if ( gEngfuncs.pDemoAPI->IsPlayingback() )
		return NULL;
	// Do not queue the cookie wall behind another menu.
	if ( !m_pCookiesMenu || m_pCurrentMenu )
		return NULL;

	m_pCookiesMenu->Reset();
	return m_pCookiesMenu;
}

void TeamFortressViewport::CreateCookiesMenu( void )
{
	m_pCookiesMenu = new CCookiesPanel(60, false, 0, 0, ScreenWidth, ScreenHeight);
	m_pCookiesMenu->setParent(this);
	m_pCookiesMenu->setVisible( false );
}

//======================================================================================
// BLUE SCREEN OF DEATH ("bsod" instant mutator)
//======================================================================================

CMenuPanel* TeamFortressViewport::ShowBSODMenu( void )
{
	if ( gEngfuncs.pDemoAPI->IsPlayingback() )
		return NULL;
	// Do not queue the crash screen behind another menu.
	if ( !m_pBSODMenu || m_pCurrentMenu )
		return NULL;

	m_pBSODMenu->Reset();
	return m_pBSODMenu;
}

void TeamFortressViewport::CreateBSODMenu( void )
{
	m_pBSODMenu = new CBSODPanel(0, false, 0, 0, ScreenWidth, ScreenHeight);
	m_pBSODMenu->setParent(this);
	m_pBSODMenu->setVisible( false );
}

//======================================================================================
//======================================================================================
// SPECTATOR MENU
//======================================================================================
// Spectator "Menu" explaining the Spectator buttons
void TeamFortressViewport::CreateSpectatorMenu()
{
	// Create the Panel
	m_pSpectatorPanel = new SpectatorPanel(0, 0, ScreenWidth, ScreenHeight);
	m_pSpectatorPanel->setParent(this);
	m_pSpectatorPanel->setVisible(false);
	m_pSpectatorPanel->Initialize();
}

//======================================================================================
// UPDATE HUD SECTIONS
//======================================================================================
// We've got an update on player info
// Recalculate any menus that use it.
void TeamFortressViewport::UpdateOnPlayerInfo()
{
	//if (m_pTeamMenu)
	//	m_pTeamMenu->Update();
	//if (m_pClassMenu)
	//	m_pClassMenu->Update();
	if (m_pVoteGameplayMenu && m_pVoteGameplayMenu->isVisible())
		m_pVoteGameplayMenu->Update();
	if (m_pVoteMapMenu && m_pVoteMapMenu->isVisible())
		m_pVoteMapMenu->Update();
	if (m_pVoteMutatorMenu && m_pVoteMutatorMenu->isVisible())
		m_pVoteMutatorMenu->Update();
	if (m_pVoteGameOptionsMenu && m_pVoteGameOptionsMenu->isVisible())
		m_pVoteGameOptionsMenu->Update();
	if (m_pVoteServerOptionsMenu && m_pVoteServerOptionsMenu->isVisible())
		m_pVoteServerOptionsMenu->Update();
	if (m_pVoteBotOptionsMenu && m_pVoteBotOptionsMenu->isVisible())
		m_pVoteBotOptionsMenu->Update();
	if (m_pScoreBoard)
		m_pScoreBoard->Update();
}

void TeamFortressViewport::UpdateCursorState()
{
	// Need cursor if any VGUI window is up
	if ( m_pSpectatorPanel->m_menuVisible || m_pSpectatorPanel->m_optionsVisible || m_pCurrentMenu || m_pTeamMenu->isVisible() || m_pServerBrowser->isVisible() || GetClientVoiceMgr()->IsInSquelchMode() )
	{
		g_iVisibleMouse = true;
		App::getInstance()->setCursorOveride( App::getInstance()->getScheme()->getCursor(Scheme::scu_arrow) );
		return;
	}
	else if ( m_pCurrentCommandMenu )
	{
		// commandmenu doesn't have cursor if hud_capturemouse is turned off
		if ( gHUD.m_pCvarStealMouse->value != 0.0f )
		{
			g_iVisibleMouse = true;
			App::getInstance()->setCursorOveride( App::getInstance()->getScheme()->getCursor(Scheme::scu_arrow) );
			return;
		}
	}

	// Don't reset mouse in demo playback
	if ( !gEngfuncs.pDemoAPI->IsPlayingback() )
	{
		IN_ResetMouse();
	}

	g_iVisibleMouse = false;
	App::getInstance()->setCursorOveride( App::getInstance()->getScheme()->getCursor(Scheme::scu_none) );
}

void TeamFortressViewport::UpdateHighlights()
{
	if (m_pCurrentCommandMenu)
		m_pCurrentCommandMenu->MakeVisible( NULL );
}

void TeamFortressViewport::GetAllPlayersInfo( void )
{
	for ( int i = 1; i < MAX_PLAYERS; i++ )
	{
		gEngfuncs.pfnGetPlayerInfo( i, &g_PlayerInfoList[i] );

		if ( g_PlayerInfoList[i].thisplayer )
			m_pScoreBoard->m_iPlayerNum = i;  // !!!HACK: this should be initialized elsewhere... maybe gotten from the engine
	}
}

void TeamFortressViewport::paintBackground()
{
	int wide, tall;
	getParent()->getSize( wide, tall );
	setSize( wide, tall );
	if (m_pScoreBoard)
	{
		int x, y;
		getApp()->getCursorPos(x, y);
		m_pScoreBoard->cursorMoved(x, y, m_pScoreBoard);
	}

	// See if the command menu is visible and needs recalculating due to some external change
	if ( g_iTeamNumber != m_iCurrentTeamNumber )
	{
		UpdateCommandMenu( m_StandardMenu );

		if ( m_pClassMenu )
		{
			m_pClassMenu->Update();
		}

		m_iCurrentTeamNumber = g_iTeamNumber;
	}

	if ( g_iPlayerClass != m_iCurrentPlayerClass )
	{
		UpdateCommandMenu( m_StandardMenu );

		m_iCurrentPlayerClass = g_iPlayerClass;
	}

	// See if the Spectator Menu needs to be update
	if (	( g_iUser1 != m_iUser1 || g_iUser2 != m_iUser2 ) ||
			( m_flSpectatorPanelLastUpdated < gHUD.m_flTime ) )
	{
		UpdateSpectatorPanel();
	}

	// Update the Scoreboard, if it's visible
	if ( m_pScoreBoard->isVisible() && (m_flScoreBoardLastUpdated < gHUD.m_flTime) )
	{
		m_pScoreBoard->Update();
		m_flScoreBoardLastUpdated = gHUD.m_flTime + 0.5;
	}

	if ( m_pVoteGameplayMenu->isVisible() )
	{
		m_pVoteGameplayMenu->Update();
	}

	if ( m_pVoteMapMenu->isVisible() )
	{
		m_pVoteMapMenu->Update();
	}

	if ( m_pVoteMutatorMenu->isVisible() )
	{
		m_pVoteMutatorMenu->Update();
	}

	if ( m_pVoteGameOptionsMenu && m_pVoteGameOptionsMenu->isVisible() )
	{
		m_pVoteGameOptionsMenu->Update();
	}
	if ( m_pVoteServerOptionsMenu && m_pVoteServerOptionsMenu->isVisible() )
	{
		m_pVoteServerOptionsMenu->Update();
	}
	if ( m_pVoteBotOptionsMenu && m_pVoteBotOptionsMenu->isVisible() )
	{
		m_pVoteBotOptionsMenu->Update();
	}

	int extents[4];
	getAbsExtents(extents[0],extents[1],extents[2],extents[3]);
	VGui_ViewportPaintBackground(extents);
}

//================================================================
// Input Handler for Drag N Drop panels
void CDragNDropHandler::cursorMoved(int x,int y,Panel* panel)
{
	if(m_bDragging)
	{
		App::getInstance()->getCursorPos(x,y);			
		m_pPanel->setPos(m_iaDragOrgPos[0]+(x-m_iaDragStart[0]),m_iaDragOrgPos[1]+(y-m_iaDragStart[1]));
		
		if(m_pPanel->getParent()!=null)
		{			
			m_pPanel->getParent()->repaint();
		}
	}
}

void CDragNDropHandler::mousePressed(MouseCode code,Panel* panel)
{
	int x,y;
	App::getInstance()->getCursorPos(x,y);
	m_bDragging=true;
	m_iaDragStart[0]=x;
	m_iaDragStart[1]=y;
	m_pPanel->getPos(m_iaDragOrgPos[0],m_iaDragOrgPos[1]);
	App::getInstance()->setMouseCapture(panel);

	m_pPanel->setDragged(m_bDragging);
	m_pPanel->requestFocus();
} 

void CDragNDropHandler::mouseReleased(MouseCode code,Panel* panel)
{
	m_bDragging=false;
	m_pPanel->setDragged(m_bDragging);
	App::getInstance()->setMouseCapture(null);
}

//================================================================
// Number Key Input
bool TeamFortressViewport::SlotInput( int iSlot )
{
	// If there's a menu up, give it the input
	if ( m_pCurrentMenu )
		return m_pCurrentMenu->SlotInput( iSlot );

	return FALSE;
}

// Direct Key Input
int	TeamFortressViewport::KeyInput( int down, int keynum, const char *pszCurrentBinding )
{
	// Enter gets out of Spectator Mode by bringing up the Team Menu
	if (m_iUser1 && gEngfuncs.Con_IsVisible() == false )
	{
		//if ( down && (keynum == K_ENTER || keynum == K_KP_ENTER) )
			//ShowVGUIMenu( MENU_TEAM );
	}

	// Open Text Window?
	if (m_pCurrentMenu && gEngfuncs.Con_IsVisible() == false)
	{
		int iMenuID = m_pCurrentMenu->GetMenuID();

		// Wheel fallback for legacy input paths where mouse wheel arrives as
		// key events instead of VGUI mouseWheeled callbacks.
		if ( down && ( keynum == K_MWHEELUP || keynum == K_MWHEELDOWN ) )
		{
			const int wheelDelta = ( keynum == K_MWHEELUP ) ? 1 : -1;
			m_pCurrentMenu->MouseWheeled( wheelDelta );
			return 0;
		}

		// Get number keys as Input for Team/Class menus
		if (iMenuID == MENU_TEAM || iMenuID == MENU_CLASS)
		{
			// Escape gets you out of Team/Class menus if the Cancel button is visible
			if ( keynum == K_ESCAPE )
			{
				if ( (iMenuID == MENU_TEAM && g_iTeamNumber) || (iMenuID == MENU_CLASS && g_iPlayerClass) )
				{
					HideTopMenu();
					return 0;
				}
			}

			for (int i = '0'; i <= '9'; i++)
			{
				if ( down && (keynum == i) )
				{
					SlotInput( i - '0' );
					return 0;
				}
			}
		}

		// Grab enter keys to close TextWindows
		if ( down && (keynum == K_ENTER || keynum == K_KP_ENTER || keynum == K_SPACE || keynum == K_ESCAPE) )
		{
			if ( iMenuID == MENU_MAPBRIEFING || iMenuID == MENU_INTRO || iMenuID == MENU_CLASSHELP )
			{
				HideTopMenu();
				return 0;
			}
		}

		// Grab jump key on Team Menu as autoassign
		if ( pszCurrentBinding && down && !strcmp(pszCurrentBinding, "+jump") )
		{
			if (iMenuID == MENU_TEAM)
			{
				m_pTeamMenu->SlotInput(5);
				return 0;
			}
		}

	}

	// if we're in a command menu, try hit one of it's buttons
	if ( down && m_pCurrentCommandMenu )
	{
		// Escape hides the command menu
		if ( keynum == K_ESCAPE )
		{
			HideCommandMenu();
			return 0;
		}

		// only trap the number keys
		if ( keynum >= '0' && keynum <= '9' )
		{
			if ( m_pCurrentCommandMenu->KeyInput(keynum) )
			{
				// a final command has been issued, so close the command menu
				HideCommandMenu();
			}

			return 0;
		}
	}

	return 1;
}

//================================================================
// Message Handlers
int TeamFortressViewport::MsgFunc_ValClass(const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	
	for (int i = 0; i < 5; i++)
		m_iValidClasses[i] = READ_SHORT();

	// Force the menu to update
	UpdateCommandMenu( m_StandardMenu );

	return 1;
}

int TeamFortressViewport::MsgFunc_TeamNames(const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	
	m_iNumberOfTeams = READ_BYTE();

	for (int i = 0; i < m_iNumberOfTeams; i++)
	{
		int teamNum = i + 1;

		CHudTextMessage::LocaliseVgui( READ_STRING(), m_sTeamNames[teamNum], MAX_TEAMNAME_SIZE );

		// Set the team name buttons
		if (m_pTeamButtons[i])
			m_pTeamButtons[i]->setText( m_sTeamNames[teamNum] );

		// range check this value...m_pDisguiseButtons[5];
		if ( teamNum < 5 )
		{
			// Set the disguise buttons
			if ( m_pDisguiseButtons[teamNum] )
				m_pDisguiseButtons[teamNum]->setText( m_sTeamNames[teamNum] );
		}
	}

	// Update the Team Menu
	if (m_pTeamMenu)
		m_pTeamMenu->Update();

	return 1;
}

int TeamFortressViewport::MsgFunc_Feign(const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	
	m_iIsFeigning = READ_BYTE();

	// Force the menu to update
	UpdateCommandMenu( m_StandardMenu );

	return 1;
}

int TeamFortressViewport::MsgFunc_Detpack(const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );

	m_iIsSettingDetpack = READ_BYTE();

	// Force the menu to update
	UpdateCommandMenu( m_StandardMenu );

	return 1;
}

int TeamFortressViewport::MsgFunc_VGUIMenu(const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );

	int iMenu = READ_BYTE();

	// Map briefing includes the name of the map (because it's sent down before the client knows what map it is)
	if (iMenu == MENU_MAPBRIEFING)
	{
		strncpy( m_sMapName, READ_STRING(), sizeof(m_sMapName) );
		m_sMapName[ sizeof(m_sMapName) - 1 ] = '\0';
	}

	// Bring up the menu6
	ShowVGUIMenu( iMenu );

	return 1;
}

int TeamFortressViewport::MsgFunc_MOTD( const char *pszName, int iSize, void *pbuf )
{
	if (m_iGotAllMOTD)
		m_szMOTD[0] = 0;

	BEGIN_READ( pbuf, iSize );

	m_iGotAllMOTD = READ_BYTE();

	int roomInArray = sizeof(m_szMOTD) - strlen(m_szMOTD) - 1;

	strncat( m_szMOTD, READ_STRING(), roomInArray >= 0 ? roomInArray : 0 );
	m_szMOTD[ sizeof(m_szMOTD)-1 ] = '\0';

	// don't show MOTD for HLTV spectators
	if ( m_iGotAllMOTD && !gEngfuncs.IsSpectateOnly() )
	{
		ShowVGUIMenu( MENU_INTRO );
	}

	return 1;
}

int TeamFortressViewport::MsgFunc_VoteGame( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	int timer = READ_BYTE();
	
	if (timer > 0)
		ShowVGUIMenu( MENU_VOTEGAMEPLAY, timer );
	else
	{
		// Clear old votes
		for ( int j = 1; j <= MAX_PLAYERS; j++ )
			g_PlayerExtraInfo[j].vote = 0;

		HideVGUIMenu();
	}

	return 1;
}

int TeamFortressViewport::MsgFunc_VoteFor( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	short cl = READ_BYTE();
	short vote = READ_SHORT();

	if ( cl > 0 && cl <= MAX_PLAYERS )
	{
		g_PlayerExtraInfo[cl].vote = vote;

		gViewPort->UpdateOnPlayerInfo();
	}

	return 1;
}

int TeamFortressViewport::MsgFunc_VoteMap( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	int timer = READ_BYTE();
	int modeIndex = -1;
	if ( iSize > 1 )
		modeIndex = READ_BYTE();
	
	if (timer > 0)
	{
		SetVoteModeLabel( g_szMapVoteModeClient, modeIndex );
		ShowVGUIMenu( MENU_VOTEMAP, timer );
	}
	else
	{
		// Clear old votes
		for ( int j = 1; j <= MAX_PLAYERS; j++ )
			g_PlayerExtraInfo[j].vote = 0;
		SetVoteModeLabel( g_szMapVoteModeClient, -1 );
		HideVGUIMenu();
	}

	return 1;
}

int TeamFortressViewport::MsgFunc_VoteMutator( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	int timer = READ_BYTE();
	int modeIndex = -1;
	if ( iSize > 1 )
		modeIndex = READ_BYTE();
	
	if (timer > 0)
	{
		SetVoteModeLabel( g_szMutatorVoteModeClient, modeIndex );
		ShowVGUIMenu( MENU_VOTEMUTATOR, timer );
	}
	else
	{
		// Clear old votes
		for ( int j = 1; j <= MAX_PLAYERS; j++ )
			g_PlayerExtraInfo[j].vote = 0;
		SetVoteModeLabel( g_szMutatorVoteModeClient, -1 );
		HideVGUIMenu();
	}

	return 1;
}

int TeamFortressViewport::MsgFunc_Cookies( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	int allowDisconnect = READ_BYTE();

	if ( !m_pCookiesMenu || gEngfuncs.IsSpectateOnly() )
		return 1;

	m_pCookiesMenu->SetAllowDisconnect( allowDisconnect != 0 );
	ShowVGUIMenu( MENU_COOKIES );

	return 1;
}

int TeamFortressViewport::MsgFunc_BSOD( const char *pszName, int iSize, void *pbuf )
{
	if ( !m_pBSODMenu || gEngfuncs.IsSpectateOnly() )
		return 1;

	ShowVGUIMenu( MENU_BSOD );

	return 1;
}

// Receive the server's dynamic map list. Format documented in
// CHalfLifeMultiplay::SendMapListToClient (multiplay_gamerules.cpp).
int TeamFortressViewport::MsgFunc_MapList( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	int seq        = READ_BYTE();
	int isLast     = READ_BYTE();
	int total      = READ_BYTE();
	int numInChunk = READ_BYTE();

	if ( seq == 0 )
	{
		// First chunk: reset our list using the announced total.
		g_iClientMapCount  = 0;
		g_bMapListReceived = false;
		if ( total < 0 ) total = 0;
		if ( total > MAX_CLIENT_MAPS - 1 ) total = MAX_CLIENT_MAPS - 1;
	}

	for ( int i = 0; i < numInChunk; i++ )
	{
		int size = READ_BYTE();
		const char *name = READ_STRING();
		if ( g_iClientMapCount < MAX_CLIENT_MAPS - 1 && name && name[0] )
		{
			strncpy( g_szClientMaps[g_iClientMapCount], name, sizeof(g_szClientMaps[0]) - 1 );
			g_szClientMaps[g_iClientMapCount][sizeof(g_szClientMaps[0]) - 1] = 0;
			g_iClientMapSizes[g_iClientMapCount] = size;
			g_iClientMapCount++;
		}
	}

	if ( isLast )
		g_bMapListReceived = true;

	return 1;
}

// ---------------------------------------------------------------------------
// MsgFunc_GameOpts -- receive chunked game-options manifest from server.
// Format (per chunk, matches CHalfLifeMultiplay::SendGameOptionsToClient):
//   BYTE  revision
//   BYTE  seq
//   BYTE  isLast
//   BYTE  total
//   BYTE  numInChunk
//   For each item in chunk:
//     STRING game (max 16)
//     STRING cvar (max 32)          -- server-only, drained here
//     STRING title (max 64)
//     BYTE   restart (0/1)
//     BYTE   numOptions
//     For each option:
//       STRING label (max 24)
//       STRING value (max 32)       -- server-only, drained here
// G6: every chunk carries the revision -- if it changes mid-stream we drop
// the partial buffer and request a resend.
// ---------------------------------------------------------------------------
int TeamFortressViewport::MsgFunc_GameOpts( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	int revision   = READ_BYTE();
	int seq        = READ_BYTE();
	int isLast     = READ_BYTE();
	int total      = READ_BYTE();
	int numInChunk = READ_BYTE();

	// G6: if revision shifted mid-stream, abort and re-request.
	if ( seq != 0 && revision != g_iGameOptionsRevisionClient )
	{
		g_iGameOptionsClientCount   = 0;
		g_bGameOptionsReceived      = false;
		if ( !g_bGameOptsResendRequested )
		{
			g_bGameOptsResendRequested = true;
			gEngfuncs.pfnClientCmd( "gameoptions_resend\n" );
		}
		return 1;
	}

	if ( seq == 0 )
	{
		g_iGameOptionsClientCount      = 0;
		g_iGameOptionsRevisionClient   = revision;
		g_bGameOptionsReceived         = false;
		g_bGameOptsResendRequested     = false;
		if ( total < 0 ) total = 0;
		if ( total > MAX_CLIENT_GAME_OPTIONS ) total = MAX_CLIENT_GAME_OPTIONS;
	}

	for ( int i = 0; i < numInChunk; i++ )
	{
		if ( g_iGameOptionsClientCount >= MAX_CLIENT_GAME_OPTIONS )
		{
			// Drain remaining fields in this slot so the parser stays aligned.
			READ_STRING(); READ_STRING(); READ_STRING(); READ_BYTE();
			int nopt = READ_BYTE();
			for ( int o = 0; o < nopt; o++ ) { READ_STRING(); READ_STRING(); }
			continue;
		}
		client_game_option_t &slot = g_GameOptionsClient[g_iGameOptionsClientCount];
		// READ_STRING returns a pointer to a shared static engine buffer that
		// the next READ_STRING call overwrites. Copy each token immediately.
		const char *tmp;
		tmp = READ_STRING();
		strncpy( slot.game, tmp ? tmp : "", sizeof(slot.game) - 1 );
		slot.game[sizeof(slot.game) - 1] = 0;
		READ_STRING();                          // cvar -- server-only
		tmp = READ_STRING();
		strncpy( slot.title, tmp ? tmp : "", sizeof(slot.title) - 1 );
		slot.title[sizeof(slot.title) - 1] = 0;
		int restart       = READ_BYTE();
		int nopt          = READ_BYTE();
		if ( nopt < 0 ) nopt = 0;
		if ( nopt > MAX_CLIENT_GAME_OPTION_VALUES ) nopt = MAX_CLIENT_GAME_OPTION_VALUES;

		slot.restart    = restart ? 1 : 0;
		slot.numOptions = nopt;

		for ( int o = 0; o < nopt; o++ )
		{
			tmp = READ_STRING();
			strncpy( slot.labels[o], tmp ? tmp : "", sizeof(slot.labels[o]) - 1 );
			slot.labels[o][sizeof(slot.labels[o]) - 1] = 0;
			READ_STRING();                      // value -- server-only
		}

		g_iGameOptionsClientCount++;
	}

	if ( isLast )
		g_bGameOptionsReceived = true;

	return 1;
}

// MsgFunc_VoteOpts -- open or close the per-item game-options vote panel.
// Format: BYTE revision, BYTE timer, BYTE activeCount, BYTE[activeCount] indices, [optional] BYTE flags
// flags bit 0: panel may auto-close once local player voted every row (RTV behavior).
// timer == 0 means close (clear votes + hide panel).
// G6: if revision doesn't match what we have, request a resend and skip open.
int TeamFortressViewport::MsgFunc_VoteOpts( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	int revision    = READ_BYTE();
	int timer       = READ_BYTE();
	int activeCount = READ_BYTE();

	if ( timer == 0 )
	{
		for ( int i = 0; i <= MAX_PLAYERS; i++ )
			for ( int k = 0; k < MAX_CLIENT_GAME_OPTIONS; k++ )
				g_PlayerOptVote[i][k] = -1;
		g_iActiveGameOptionsClientCount = 0;
		g_bGameOptionsAutoCloseOnComplete = false;
		SetVoteModeLabel( g_szGameOptionsVoteModeClient, -1 );
		HideVGUIMenu();
		return 1;
	}

	if ( activeCount < 0 ) activeCount = 0;
	if ( activeCount > MAX_CLIENT_GAME_OPTIONS ) activeCount = MAX_CLIENT_GAME_OPTIONS;
	g_iActiveGameOptionsClientCount = activeCount;
	for ( int k = 0; k < activeCount; k++ )
		g_iActiveGameOptionsClient[k] = READ_BYTE();

	// Backward-compatible optional payload:
	//   old:  BYTE flags
	//   new:  BYTE modeIndex, BYTE flags
	int modeIndex = -1;
	int flags = 0;
	int remaining = iSize - ( 3 + activeCount );
	if ( remaining >= 2 )
	{
		modeIndex = READ_BYTE();
		flags = READ_BYTE();
	}
	else if ( remaining >= 1 )
	{
		flags = READ_BYTE();
	}
	g_bGameOptionsAutoCloseOnComplete = ( flags & 0x01 ) ? true : false;
	SetVoteModeLabel( g_szGameOptionsVoteModeClient, modeIndex );

	for ( int i = 0; i <= MAX_PLAYERS; i++ )
		for ( int k = 0; k < MAX_CLIENT_GAME_OPTIONS; k++ )
			g_PlayerOptVote[i][k] = -1;

	if ( revision != g_iGameOptionsRevisionClient || !g_bGameOptionsReceived )
	{
		if ( !g_bGameOptsResendRequested )
		{
			g_bGameOptsResendRequested = true;
			gEngfuncs.pfnClientCmd( "gameoptions_resend\n" );
		}
		// G4: still open a placeholder panel so the user sees the timer.
	}

	ShowVGUIMenu( MENU_VOTEGAMEOPTIONS, timer );
	return 1;
}

// MsgFunc_VOptFor -- mirror one client's per-item vote to all clients for
// the live tally display. BYTE client, BYTE item (1-based), BYTE option (1-based).
int TeamFortressViewport::MsgFunc_VOptFor( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	int client = READ_BYTE();
	int item   = READ_BYTE();
	int option = READ_BYTE();

	if ( client < 1 || client > MAX_PLAYERS ) return 1;
	if ( item   < 1 || item   > g_iActiveGameOptionsClientCount ) return 1;
	if ( option < 1 || option > MAX_CLIENT_GAME_OPTION_VALUES )   return 1;

	g_PlayerOptVote[client][item - 1] = option - 1;
	return 1;
}

// MsgFunc_SrvOpts -- receive chunked server-options manifest from server.
// Format per chunk:
//   BYTE revision, BYTE seq, BYTE isLast, BYTE total, BYTE numInChunk
//   For each item:
//     STRING cvar (drained client-side)
//     STRING title
//     BYTE restart
//     BYTE numOptions
//     For each option: STRING label, STRING value (value drained client-side)
int TeamFortressViewport::MsgFunc_SrvOpts( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	int revision   = READ_BYTE();
	int seq        = READ_BYTE();
	int isLast     = READ_BYTE();
	int total      = READ_BYTE();
	int numInChunk = READ_BYTE();

	if ( seq != 0 && revision != g_iServerOptionsRevisionClient )
	{
		g_iServerOptionsClientCount = 0;
		g_bServerOptionsReceived = false;
		if ( !g_bServerOptsResendRequested )
		{
			g_bServerOptsResendRequested = true;
			gEngfuncs.pfnClientCmd( "serveroptions_resend\n" );
		}
		return 1;
	}

	if ( seq == 0 )
	{
		g_iServerOptionsClientCount = 0;
		g_iServerOptionsRevisionClient = revision;
		g_bServerOptionsReceived = false;
		g_bServerOptsResendRequested = false;
		if ( total < 0 ) total = 0;
		if ( total > MAX_CLIENT_SERVER_OPTIONS ) total = MAX_CLIENT_SERVER_OPTIONS;
	}

	for ( int i = 0; i < numInChunk; i++ )
	{
		if ( g_iServerOptionsClientCount >= MAX_CLIENT_SERVER_OPTIONS )
		{
			READ_STRING(); READ_STRING(); READ_BYTE();
			int nopt = READ_BYTE();
			for ( int o = 0; o < nopt; o++ ) { READ_STRING(); READ_STRING(); }
			continue;
		}
		client_server_option_t &slot = g_ServerOptionsClient[g_iServerOptionsClientCount];
		const char *tmp;

		READ_STRING(); // cvar -- server-only
		tmp = READ_STRING();
		strncpy( slot.title, tmp ? tmp : "", sizeof(slot.title) - 1 );
		slot.title[sizeof(slot.title) - 1] = 0;

		int restart = READ_BYTE();
		int nopt = READ_BYTE();
		if ( nopt < 0 ) nopt = 0;
		if ( nopt > MAX_CLIENT_SERVER_OPTION_VALUES ) nopt = MAX_CLIENT_SERVER_OPTION_VALUES;

		slot.restart = restart ? 1 : 0;
		slot.numOptions = nopt;

		for ( int o = 0; o < nopt; o++ )
		{
			tmp = READ_STRING();
			strncpy( slot.labels[o], tmp ? tmp : "", sizeof(slot.labels[o]) - 1 );
			slot.labels[o][sizeof(slot.labels[o]) - 1] = 0;
			READ_STRING(); // value -- server-only
		}

		g_iServerOptionsClientCount++;
	}

	if ( isLast )
		g_bServerOptionsReceived = true;

	return 1;
}

// MsgFunc_VoteSrvOp -- open or close the per-item server-options vote panel.
// Format: BYTE revision, BYTE timer, BYTE activeCount, BYTE[activeCount] indices, [optional] BYTE flags
int TeamFortressViewport::MsgFunc_VoteSrvOp( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	int revision    = READ_BYTE();
	int timer       = READ_BYTE();
	int activeCount = READ_BYTE();

	if ( timer == 0 )
	{
		for ( int i = 0; i <= MAX_PLAYERS; i++ )
			for ( int k = 0; k < MAX_CLIENT_SERVER_OPTIONS; k++ )
				g_PlayerSrvOptVote[i][k] = -1;
		g_iActiveServerOptionsClientCount = 0;
		g_bServerOptionsAutoCloseOnComplete = false;
		SetVoteModeLabel( g_szServerOptionsVoteModeClient, -1 );
		HideVGUIMenu();
		return 1;
	}

	if ( activeCount < 0 ) activeCount = 0;
	if ( activeCount > MAX_CLIENT_SERVER_OPTIONS ) activeCount = MAX_CLIENT_SERVER_OPTIONS;
	g_iActiveServerOptionsClientCount = activeCount;
	for ( int k = 0; k < activeCount; k++ )
		g_iActiveServerOptionsClient[k] = READ_BYTE();

	int modeIndex = -1;
	int flags = 0;
	int remaining = iSize - ( 3 + activeCount );
	if ( remaining >= 2 )
	{
		modeIndex = READ_BYTE();
		flags = READ_BYTE();
	}
	else if ( remaining >= 1 )
	{
		flags = READ_BYTE();
	}
	g_bServerOptionsAutoCloseOnComplete = ( flags & 0x01 ) ? true : false;
	SetVoteModeLabel( g_szServerOptionsVoteModeClient, modeIndex );

	for ( int i = 0; i <= MAX_PLAYERS; i++ )
		for ( int k = 0; k < MAX_CLIENT_SERVER_OPTIONS; k++ )
			g_PlayerSrvOptVote[i][k] = -1;

	if ( revision != g_iServerOptionsRevisionClient || !g_bServerOptionsReceived )
	{
		if ( !g_bServerOptsResendRequested )
		{
			g_bServerOptsResendRequested = true;
			gEngfuncs.pfnClientCmd( "serveroptions_resend\n" );
		}
	}

	ShowVGUIMenu( MENU_VOTESERVEROPTIONS, timer );
	return 1;
}

// MsgFunc_SOptFor -- mirror one client's per-item server-options vote.
int TeamFortressViewport::MsgFunc_SOptFor( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	int client = READ_BYTE();
	int item   = READ_BYTE();
	int option = READ_BYTE();

	if ( client < 1 || client > MAX_PLAYERS ) return 1;
	if ( item   < 1 || item   > g_iActiveServerOptionsClientCount ) return 1;
	if ( option < 1 || option > MAX_CLIENT_SERVER_OPTION_VALUES )   return 1;

	g_PlayerSrvOptVote[client][item - 1] = option - 1;
	return 1;
}

// MsgFunc_BotOpts -- receive chunked bot-options manifest from server.
// Same chunk layout as SrvOpts. The server streams it a few seconds after
// connect (or immediately when a bot-options RTV opens / a resend is asked).
int TeamFortressViewport::MsgFunc_BotOpts( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	int revision   = READ_BYTE();
	int seq        = READ_BYTE();
	int isLast     = READ_BYTE();
	int total      = READ_BYTE();
	int numInChunk = READ_BYTE();

	if ( seq != 0 && revision != g_iBotOptionsRevisionClient )
	{
		g_iBotOptionsClientCount = 0;
		g_bBotOptionsReceived = false;
		if ( !g_bBotOptsResendRequested )
		{
			g_bBotOptsResendRequested = true;
			gEngfuncs.pfnClientCmd( "botoptions_resend\n" );
		}
		return 1;
	}

	if ( seq == 0 )
	{
		g_iBotOptionsClientCount = 0;
		g_iBotOptionsRevisionClient = revision;
		g_bBotOptionsReceived = false;
		g_bBotOptsResendRequested = false;
	}

	for ( int i = 0; i < numInChunk; i++ )
	{
		if ( g_iBotOptionsClientCount >= MAX_CLIENT_BOT_OPTIONS )
		{
			READ_STRING(); READ_STRING(); READ_BYTE();
			int nopt = READ_BYTE();
			for ( int o = 0; o < nopt; o++ ) { READ_STRING(); READ_STRING(); }
			continue;
		}
		client_bot_option_t &slot = g_BotOptionsClient[g_iBotOptionsClientCount];
		const char *tmp;

		READ_STRING(); // cvar -- server-only
		tmp = READ_STRING();
		strncpy( slot.title, tmp ? tmp : "", sizeof(slot.title) - 1 );
		slot.title[sizeof(slot.title) - 1] = 0;

		int restart = READ_BYTE();
		int nopt = READ_BYTE();
		int keep = nopt;
		if ( keep < 0 ) keep = 0;
		if ( keep > MAX_CLIENT_SERVER_OPTION_VALUES ) keep = MAX_CLIENT_SERVER_OPTION_VALUES;

		slot.restart = restart ? 1 : 0;
		slot.numOptions = keep;

		for ( int o = 0; o < nopt; o++ )
		{
			tmp = READ_STRING();
			if ( o < keep )
			{
				strncpy( slot.labels[o], tmp ? tmp : "", sizeof(slot.labels[o]) - 1 );
				slot.labels[o][sizeof(slot.labels[o]) - 1] = 0;
			}
			READ_STRING(); // value -- server-only
		}

		g_iBotOptionsClientCount++;
	}

	if ( isLast )
		g_bBotOptionsReceived = true;

	return 1;
}

// MsgFunc_VoteBotOp -- open or close the bot-options RTV vote panel.
// Format: BYTE revision, BYTE timer, BYTE activeCount, BYTE[activeCount] indices,
//         [optional] BYTE modeIndex, BYTE flags (bit0: auto-close once all rows voted)
// timer == 0 closes the panel and clears the mirrored votes.
int TeamFortressViewport::MsgFunc_VoteBotOp( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	int revision    = READ_BYTE();
	int timer       = READ_BYTE();
	int activeCount = READ_BYTE();

	if ( timer == 0 )
	{
		for ( int i = 0; i <= MAX_PLAYERS; i++ )
			for ( int k = 0; k < MAX_CLIENT_BOT_OPTIONS; k++ )
				g_PlayerBotOptVote[i][k] = -1;
		g_iActiveBotOptionsClientCount = 0;
		g_bBotOptionsAutoCloseOnComplete = false;
		SetVoteModeLabel( g_szBotOptionsVoteModeClient, -1 );
		HideVGUIMenu();
		return 1;
	}

	if ( activeCount < 0 ) activeCount = 0;
	int readCount = activeCount;
	if ( activeCount > MAX_CLIENT_BOT_OPTIONS ) activeCount = MAX_CLIENT_BOT_OPTIONS;
	g_iActiveBotOptionsClientCount = activeCount;
	for ( int k = 0; k < readCount; k++ )
	{
		int realIdx = READ_BYTE();
		if ( k < activeCount )
			g_iActiveBotOptionsClient[k] = realIdx;
	}

	int modeIndex = -1;
	int flags = 0;
	int remaining = iSize - ( 3 + readCount );
	if ( remaining >= 2 )
	{
		modeIndex = READ_BYTE();
		flags = READ_BYTE();
	}
	else if ( remaining >= 1 )
	{
		flags = READ_BYTE();
	}
	g_bBotOptionsAutoCloseOnComplete = ( flags & 0x01 ) ? true : false;
	SetVoteModeLabel( g_szBotOptionsVoteModeClient, modeIndex );
	g_iBotOptionsVoteRevisionClient = revision;

	for ( int i = 0; i <= MAX_PLAYERS; i++ )
		for ( int k = 0; k < MAX_CLIENT_BOT_OPTIONS; k++ )
			g_PlayerBotOptVote[i][k] = -1;

	if ( revision != g_iBotOptionsRevisionClient || !g_bBotOptionsReceived )
	{
		if ( !g_bBotOptsResendRequested )
		{
			g_bBotOptsResendRequested = true;
			gEngfuncs.pfnClientCmd( "botoptions_resend\n" );
		}
		// G4: still open a placeholder panel; it rebuilds once the manifest lands.
	}

	ShowVGUIMenu( MENU_VOTEBOTOPTIONS, timer );
	return 1;
}

// MsgFunc_BOptFor -- mirror one client's per-item bot-options vote.
int TeamFortressViewport::MsgFunc_BOptFor( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	int client = READ_BYTE();
	int item   = READ_BYTE();
	int option = READ_BYTE();

	if ( client < 1 || client > MAX_PLAYERS ) return 1;
	if ( item   < 1 || item   > g_iActiveBotOptionsClientCount ) return 1;
	if ( option < 1 || option > MAX_CLIENT_SERVER_OPTION_VALUES ) return 1;

	g_PlayerBotOptVote[client][item - 1] = option - 1;
	return 1;
}

int TeamFortressViewport::MsgFunc_BuildSt( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );

	m_iBuildState = READ_SHORT();

	// Force the menu to update
	UpdateCommandMenu( m_StandardMenu );

	return 1;
}

int TeamFortressViewport::MsgFunc_RandomPC( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );

	m_iRandomPC = READ_BYTE();

	return 1;
}

int TeamFortressViewport::MsgFunc_ServerName( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );

	strncpy( m_szServerName, READ_STRING(), sizeof(m_szServerName) );
	m_szServerName[sizeof(m_szServerName) - 1] = 0;

	return 1;
}

int TeamFortressViewport::MsgFunc_ScoreInfo( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	short cl = READ_BYTE();
	short frags = READ_SHORT();
	short deaths = READ_SHORT();
	short playerclass = READ_SHORT();
	short teamnumber = READ_SHORT();

	if ( cl > 0 && cl <= MAX_PLAYERS )
	{
		g_PlayerExtraInfo[cl].frags = frags;
		g_PlayerExtraInfo[cl].deaths = deaths;
		g_PlayerExtraInfo[cl].playerclass = playerclass;
		g_PlayerExtraInfo[cl].teamnumber = teamnumber;

		//Dont go bellow 0!
		if ( g_PlayerExtraInfo[cl].teamnumber < 0 )
			 g_PlayerExtraInfo[cl].teamnumber = 0;

		UpdateOnPlayerInfo();
	}

	return 1;
}

// Message handler for TeamScore message
// accepts three values:
//		string: team name
//		short: teams kills
//		short: teams deaths 
// if this message is never received, then scores will simply be the combined totals of the players.
int TeamFortressViewport::MsgFunc_TeamScore( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	char *TeamName = READ_STRING();

	// find the team matching the name
	int i;
	for ( i = 1; i <= m_pScoreBoard->m_iNumTeams; i++ )
	{
		if ( !stricmp( TeamName, g_TeamInfo[i].name ) )
			break;
	}

	if ( i > m_pScoreBoard->m_iNumTeams )
		return 1;

	// use this new score data instead of combined player scoresw
	g_TeamInfo[i].scores_overriden = TRUE;
	g_TeamInfo[i].frags = READ_SHORT();
	g_TeamInfo[i].deaths = READ_SHORT();

	return 1;
}

// Message handler for TeamInfo message
// accepts two values:
//		byte: client number
//		string: client team name
int TeamFortressViewport::MsgFunc_TeamInfo( const char *pszName, int iSize, void *pbuf )
{
	if (!m_pScoreBoard)
		return 1;

	BEGIN_READ( pbuf, iSize );
	short cl = READ_BYTE();
	
	if ( cl > 0 && cl <= MAX_PLAYERS )
	{  
		// set the players team
		strncpy( g_PlayerExtraInfo[cl].teamname, READ_STRING(), MAX_TEAM_NAME );
	}

	// rebuild the list of teams
	m_pScoreBoard->RebuildTeams();

	return 1;
}

void TeamFortressViewport::DeathMsg( int killer, int victim )
{
	m_pScoreBoard->DeathMsg(killer,victim);
}

int TeamFortressViewport::MsgFunc_Spectator( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );

	short cl = READ_BYTE();
	if ( cl > 0 && cl <= MAX_PLAYERS )
	{
		g_IsSpectator[cl] = READ_BYTE();
	}

	return 1;
}

int TeamFortressViewport::MsgFunc_AllowSpec( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );

	m_iAllowSpectators = READ_BYTE();

	// Force the menu to update
	UpdateCommandMenu( m_StandardMenu );

	// If the team menu is up, update it too
	if (m_pTeamMenu)
		m_pTeamMenu->Update();

	return 1;
}

#if defined( _TFC )
const Vector& GetTeamColor( int team_no );
extern globalvars_t *gpGlobals;
#endif 

// used to reset the player's screen immediately
int TeamFortressViewport::MsgFunc_ResetFade( const char *pszName, int iSize, void *pbuf )
{
#if defined( _TFC )
	if ( !gpGlobals )
		return 0;

	screenfade_t sf;
	gEngfuncs.pfnGetScreenFade( &sf );

	sf.fader = 0;
	sf.fadeg = 0;
	sf.fadeb = 0;
	sf.fadealpha = 0;

	sf.fadeEnd = 0.1;
	sf.fadeReset = 0.0;
	sf.fadeSpeed = 0.0;

	sf.fadeFlags = FFADE_IN;

	sf.fadeReset += gpGlobals->time;
	sf.fadeEnd += sf.fadeReset;

	gEngfuncs.pfnSetScreenFade( &sf );
#endif

	return 1;
}

// used to fade a player's screen out/in when they're spectating someone who is teleported
int TeamFortressViewport::MsgFunc_SpecFade( const char *pszName, int iSize, void *pbuf )
{
#if defined( _TFC )
	BEGIN_READ( pbuf, iSize );

	int iIndex = READ_BYTE();

	// we're in first-person spectator mode (...not first-person in the PIP)
	if ( g_iUser1 == OBS_IN_EYE )
	{
		// this is the person we're watching
		if ( g_iUser2 == iIndex )
		{
			int iFade = READ_BYTE();
			int iTeam = READ_BYTE();
			float flTime = ( (float)READ_SHORT() / 100.0 );
			int iAlpha = READ_BYTE();

			Vector team = GetTeamColor( iTeam );

			screenfade_t sf;
			gEngfuncs.pfnGetScreenFade( &sf );

			sf.fader = team[0];
			sf.fadeg = team[1];
			sf.fadeb = team[2];
			sf.fadealpha = iAlpha;

			sf.fadeEnd = flTime;
			sf.fadeReset = 0.0;
			sf.fadeSpeed = 0.0;

			if ( iFade == BUILD_TELEPORTER_FADE_OUT )
			{
				sf.fadeFlags = FFADE_OUT;
				sf.fadeReset = flTime;

				if ( sf.fadeEnd )
					sf.fadeSpeed = -(float)sf.fadealpha / sf.fadeEnd;

				sf.fadeTotalEnd = sf.fadeEnd += gpGlobals->time;
				sf.fadeReset += sf.fadeEnd;
			}
			else
			{
				sf.fadeFlags = FFADE_IN;

				if ( sf.fadeEnd )
					sf.fadeSpeed = (float)sf.fadealpha / sf.fadeEnd;

				sf.fadeReset += gpGlobals->time;
				sf.fadeEnd += sf.fadeReset;
			}

			gEngfuncs.pfnSetScreenFade( &sf );
		}
	}
#endif

	return 1;
}
