#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"
#include <string.h>
#include <stdio.h>
#include "vgui_TeamFortressViewport.h"

DECLARE_MESSAGE( m_Objective, Objective );

extern cvar_t *cl_radar;
extern cvar_t *cl_objectives;

int CHudObjective::Init()
{
	m_iFlags |= HUD_ACTIVE;
	HOOK_MESSAGE(Objective);
	gHUD.AddHudElem(this);
	return 1;
}

int CHudObjective::VidInit()
{
	return 1;
}

// objectives.txt: one `Key "text"` per line, `//` comments. Loaded once; the language overlay
// (<gamedir>_<language>/objectives.txt) replaces the English file through the engine filesystem.
struct objective_text_t
{
	const char *key;
	const char *text;
};

static objective_text_t *s_pObjectiveTexts = NULL;
static int s_iObjectiveTextCount = 0;
static char *s_pObjectiveHeap = NULL;
static bool s_bObjectiveTextsLoaded = false;

static void LoadObjectiveTexts( void )
{
	s_bObjectiveTextsLoaded = true;

	int length = 0;
	char szPath[] = "objectives.txt";
	byte *pFile = gEngfuncs.COM_LoadFile( szPath, 5, &length );
	if ( !pFile || length <= 0 )
	{
		gEngfuncs.Con_DPrintf( "objectives.txt not found; objective lines show their keys\n" );
		return;
	}

	// Own copy: keys and texts are cut in place into it.
	s_pObjectiveHeap = new char[length + 1];
	memcpy( s_pObjectiveHeap, pFile, length );
	s_pObjectiveHeap[length] = '\0';
	gEngfuncs.COM_FreeFile( pFile );

	int lines = 1;
	for ( int i = 0; i < length; i++ )
	{
		if ( s_pObjectiveHeap[i] == '\n' )
			lines++;
	}
	s_pObjectiveTexts = new objective_text_t[lines];

	char *line = s_pObjectiveHeap;
	while ( line && *line )
	{
		char *next = strchr( line, '\n' );
		if ( next )
			*next++ = '\0';

		char *key = line;
		while ( *key == ' ' || *key == '\t' )
			key++;
		char *keyEnd = key;
		while ( *keyEnd && *keyEnd != ' ' && *keyEnd != '\t' && *keyEnd != '\r' )
			keyEnd++;
		char *open = strchr( keyEnd, '"' );
		char *close = open ? strrchr( open + 1, '"' ) : NULL;
		if ( key[0] != '/' && keyEnd > key && open && close && s_iObjectiveTextCount < lines )
		{
			*keyEnd = '\0';
			*close = '\0';
			s_pObjectiveTexts[s_iObjectiveTextCount].key = key;
			s_pObjectiveTexts[s_iObjectiveTextCount].text = open + 1;
			s_iObjectiveTextCount++;
		}
		line = next;
	}
}

static const char *FindObjectiveText( const char *key )
{
	if ( !s_bObjectiveTextsLoaded )
		LoadObjectiveTexts();

	for ( int i = 0; i < s_iObjectiveTextCount; i++ )
	{
		if ( !strcmp( s_pObjectiveTexts[i].key, key ) )
			return s_pObjectiveTexts[i].text;
	}
	return NULL;
}

// A '#' string is a key: objectives.txt first, then titles.txt; an unknown key shows its name.
static const char *LookupObjectiveKey( const char *key, char *scratch, int scratchSize )
{
	const char *text = FindObjectiveText( key );
	if ( text )
		return text;

	text = CHudTextMessage::LookupLine( key, NULL );
	if ( text )
	{
		strncpy( scratch, text, scratchSize - 1 );
		scratch[scratchSize - 1] = '\0';
		return scratch;
	}
	return key;
}

// in: plain text (shown as is) or "#<Key>" followed by up to four parameters, each after
// OBJ_PARAM_SEP ('\x01', dlls/util.h). Parameters that start with '#' are keys too. The
// template is filled by hand (only %s and %%), so a bad translation cannot crash printf.
void CHudObjective::ResolveText( const char *in, char *out, int outSize )
{
	if ( !in || in[0] != '#' )
	{
		strncpy( out, in ? in : "", outSize - 1 );
		out[outSize - 1] = '\0';
		return;
	}

	char work[192];
	strncpy( work, in + 1, sizeof( work ) - 1 );
	work[sizeof( work ) - 1] = '\0';

	const char *params[4] = { NULL, NULL, NULL, NULL };
	char paramScratch[4][128];
	int paramCount = 0;
	char *sep = strchr( work, '\x01' );
	if ( sep )
	{
		*sep = '\0';
		char *param = sep + 1;
		while ( param && paramCount < 4 )
		{
			char *nextParam = strchr( param, '\x01' );
			if ( nextParam )
				*nextParam++ = '\0';
			params[paramCount] = param[0] == '#' ? LookupObjectiveKey( param + 1, paramScratch[paramCount], sizeof( paramScratch[0] ) ) : param;
			paramCount++;
			param = nextParam;
		}
	}

	char keyScratch[192];
	const char *templ = LookupObjectiveKey( work, keyScratch, sizeof( keyScratch ) );

	int n = 0, next = 0;
	for ( const char *p = templ; *p && n < outSize - 1; p++ )
	{
		if ( p[0] == '%' && p[1] == 's' )
		{
			const char *param = next < paramCount ? params[next] : "";
			next++;
			while ( *param && n < outSize - 1 )
				out[n++] = *param++;
			p++;
		}
		else if ( p[0] == '%' && p[1] == '%' )
		{
			out[n++] = '%';
			p++;
		}
		else
			out[n++] = *p;
	}
	// Never end on a cut UTF-8 sequence.
	if ( n == outSize - 1 )
	{
		int lead = n;
		while ( lead > 0 && ( (unsigned char)out[lead - 1] & 0xC0 ) == 0x80 )
			lead--;
		if ( lead > 0 && (unsigned char)out[lead - 1] >= 0xC0 )
		{
			unsigned char c = (unsigned char)out[lead - 1];
			int need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
			if ( n - ( lead - 1 ) < need )
				n = lead - 1;
		}
	}
	out[n] = '\0';
}

int CHudObjective::MsgFunc_Objective(const char *pszName,  int iSize, void *pbuf)
{
	BEGIN_READ( pbuf, iSize );
	ResolveText( READ_STRING(), m_szGoalMessage, sizeof( m_szGoalMessage ) );
	ResolveText( READ_STRING(), m_szInfoMessage, sizeof( m_szInfoMessage ) );
	m_iPercent = READ_BYTE();
	ResolveText( READ_STRING(), m_szWinsMessage, sizeof( m_szWinsMessage ) );
	return 1;
}


int count = 1;
int g_TotalCount = 0;
int g_PositionCount = 0;

int CHudObjective::CalcPosition( )
{
	gHUD.m_Scoreboard.GetAllPlayersInfo();
	count = 1;
	if ( (!ScoreBased() || IndividualPlayer()) && gHUD.m_Teamplay != GAME_TEAMPLAY )
	{
		// it's not teamplay,  so just draw a simple player list
		CalcPlayer( );
		g_TotalCount = count;
		return 1;
	}

	int i = 0;
	// clear out team scores
	for ( i = 1; i <= gHUD.m_Scoreboard.m_iNumTeams; i++ )
	{
		if ( !g_TeamInfo[i].scores_overriden )
			g_TeamInfo[i].frags = g_TeamInfo[i].deaths = g_TeamInfo[i].score = 0;
		g_TeamInfo[i].ping = g_TeamInfo[i].packetloss = 0;
	}

	// recalc the team scores, then draw them
	for ( i = 1; i < MAX_PLAYERS; i++ )
	{
		if ( g_PlayerInfoList[i].name == NULL )
			continue; // empty player slot, skip

		if ( g_PlayerExtraInfo[i].teamname[0] == 0 )
			continue; // skip over players who are not in a team

		int j = 0;
		// find what team this player is in
		for ( j = 1; j <= gHUD.m_Scoreboard.m_iNumTeams; j++ )
		{
			if ( !stricmp( g_PlayerExtraInfo[i].teamname, g_TeamInfo[j].name ) )
				break;
		}
		if ( j > gHUD.m_Scoreboard.m_iNumTeams )  // player is not in a team, skip to the next guy
			continue;

		if ( !g_TeamInfo[j].scores_overriden )
		{
			g_TeamInfo[j].frags += g_PlayerExtraInfo[i].frags;
			g_TeamInfo[j].deaths += g_PlayerExtraInfo[i].deaths;
			g_TeamInfo[j].score += g_PlayerExtraInfo[i].playerclass;
		}

		g_TeamInfo[j].ping += g_PlayerInfoList[i].ping;
		g_TeamInfo[j].packetloss += g_PlayerInfoList[i].packetloss;

		if ( g_PlayerInfoList[i].thisplayer )
			g_TeamInfo[j].ownteam = TRUE;
		else
			g_TeamInfo[j].ownteam = FALSE;
	}

	// find team ping/packetloss averages
	for ( i = 1; i <= gHUD.m_Scoreboard.m_iNumTeams; i++ )
	{
		g_TeamInfo[i].already_drawn = FALSE;

		if ( g_TeamInfo[i].players > 0 )
		{
			g_TeamInfo[i].ping /= g_TeamInfo[i].players;  // use the average ping of all the players in the team as the teams ping
			g_TeamInfo[i].packetloss /= g_TeamInfo[i].players;  // use the average ping of all the players in the team as the teams ping
		}
	}

	// Draw the teams
	while ( 1 )
	{
		int highest = -99999; int lowest_deaths = 99999;
		int best_team = 0;
		int which = 0;

		for ( i = 1; i <= gHUD.m_Scoreboard.m_iNumTeams; i++ )
		{
			if ( g_TeamInfo[i].players < 0 )
				continue;

			which = SortByWins() ? g_TeamInfo[i].score : g_TeamInfo[i].frags;

			if ( !g_TeamInfo[i].already_drawn && which >= highest )
			{
				if ( which > highest || g_TeamInfo[i].deaths < lowest_deaths )
				{
					best_team = i;
					lowest_deaths = g_TeamInfo[i].deaths;
					if (SortByWins())
						highest = g_TeamInfo[i].score;
					else
						highest = g_TeamInfo[i].frags;
				}
			}
		}

		// draw the best team on the scoreboard
		if ( !best_team )
			break;

		// draw out the best team
		team_info_t *team_info = &g_TeamInfo[best_team];
		team_info->already_drawn = TRUE;  // set the already_drawn to be TRUE, so this team won't get drawn again

		// draw all the players that belong to this team, indented slightly
		CalcPlayer( team_info->name );
	}

	CalcPlayer("");

	return 1;
}

int CHudObjective::CalcPlayer( char *team )
{
	// draw the players, in order,  and restricted to team if set
	while ( 1 )
	{
		// Find the top ranking player
		int highest = -99999;	int lowest_deaths = 99999;
		int best_player = 0;

		for ( int i = 1; i < MAX_PLAYERS; i++ )
		{
			int which = SortByWins() && team != NULL && strlen(team) ? g_PlayerExtraInfo[i].playerclass : g_PlayerExtraInfo[i].frags;
			if ( g_PlayerInfoList[i].name && (which >= highest) )
			{
				if ( !(team && stricmp(g_PlayerExtraInfo[i].teamname, team)) )  // make sure it is the specified team
				{
					extra_player_info_t *pl_info = &g_PlayerExtraInfo[i];
					if ( which > highest || pl_info->deaths < lowest_deaths )
					{
						best_player = i;
						lowest_deaths = pl_info->deaths;
						if (SortByWins())
							highest = pl_info->playerclass;
						else
							highest = pl_info->frags;
					}
				}
			}
		}

		if ( !best_player )
			break;

		// draw out the best player
		hud_player_info_t *pl_info = &g_PlayerInfoList[best_player];

		if ( best_player == gHUD.m_Scoreboard.m_iLastKilledBy && 
			gHUD.m_Scoreboard.m_fLastKillTime && gHUD.m_Scoreboard.m_fLastKillTime > gHUD.m_flTime )
		{
			// noop
		}
		else if ( pl_info->thisplayer ) // if it is their name, draw it a different color
		{
			g_PositionCount = count;
		}

		count++;

		pl_info->name = NULL;  // set the name to be NULL, so this client won't get drawn again
	}

	return g_PositionCount;
}

extern float g_xP, g_yP;

int CHudObjective::Draw(float flTime)
{
	if (gHUD.m_Scoreboard.m_iShowscoresHeld)
		return 1;

	if (gHUD.m_Health.m_iHealth <= 0)
		return 1;

	if (gHUD.m_iIntermission)
		return 1;

	if (gHUD.m_iShowingWeaponMenu)
		return 1;

	if (gViewPort->IsScoreBoardVisible())
		return 1;

	// position
	extern float g_ScoreTime;
	extern cvar_t *cl_showposition;
	if (cl_showposition && cl_showposition->value)
	{
		if ( (!ScoreBased() || IndividualPlayer()) && gHUD.m_Teamplay != GAME_TEAMPLAY )
		{
			if (!g_iUser1 && strlen(m_szGoalMessage))
			{
				if (g_ScoreTime < gEngfuncs.GetClientTime())
				{
					int old = g_PositionCount;
					CalcPosition();
					//if (old != 1 && g_PositionCount == 1)
					//	PlaySound("takenlead.wav", 1);
					//if (old == 1 && g_PositionCount != 1)
					//	PlaySound("lostlead.wav", 1);
					g_ScoreTime = gEngfuncs.GetClientTime() + gEngfuncs.pfnRandomFloat(3, 5);
				}

				if (!gHUD.m_Health.m_bitsDamage)
				{
					int r, g, b;
					UnpackRGB(r, g, b, HudColor());
					ScaleColors(r, g, b, MIN_ALPHA);
					int y = ((ScreenHeight - gHUD.m_iFontHeight - gHUD.m_iFontHeight / 2) - 64) + g_yP;
					int x = 24 + g_xP;
					SPR_Set(gHUD.GetSprite(gHUD.GetSpriteIndex("item_ctfflagg")), r, g, b);
					SPR_DrawAdditive(0, x, y, &gHUD.GetSpriteRect(gHUD.GetSpriteIndex("item_ctfflagg")));
					gHUD.DrawHudNumber(x + 48, y + 12, DHN_2DIGITS | DHN_DRAWZERO, g_PositionCount, r, g, b);
					SPR_Set(gHUD.GetSprite(gHUD.GetSpriteIndex("item_ctfslash")), r, g, b);
					SPR_DrawAdditive(0, x + 96, y, &gHUD.GetSpriteRect(gHUD.GetSpriteIndex("item_ctfslash")));
					gHUD.DrawHudNumber(x + 126, y + 12, DHN_2DIGITS | DHN_DRAWZERO, g_TotalCount - 1, r, g, b);
				}
			}
		}
	}

	if (!cl_objectives->value)
		return 1;

	int r, g, b;
	int size = 0;
	int y = 16;
	int x = cl_radar->value ? 130 : 0;
	int padding = 32;

	// Shift for spectators
	if (g_iUser1)
	{
		x = 10;
		y += 56;
	}

	UnpackRGB(r, g, b, HudColor());

	// The goal / info / wins lines are engine text, which cannot follow cl_hudbend: keep the
	// icons and boxes flat so they stay behind their text
	CHudNoBend noBend;

	if (strlen(m_szGoalMessage))
	{
		size = ConsoleStringLen(m_szGoalMessage);
		SPR_Set(gHUD.GetSprite(gHUD.GetSpriteIndex("target")), r, g, b);
		SPR_DrawAdditive(0, x, y, &gHUD.GetSpriteRect(gHUD.GetSpriteIndex("target")));
		DrawConsoleString(x + (padding - 4), y + 6, m_szGoalMessage);
		FillRGBA(x, y, size + padding, gHUD.m_iFontHeight, r, g, b, 20);
	}

	if (strlen(m_szInfoMessage))
	{
		y += gHUD.m_iFontHeight;
		size = ConsoleStringLen(m_szInfoMessage);
		SPR_Set(gHUD.GetSprite(gHUD.GetSpriteIndex("info")), r, g, b);
		SPR_DrawAdditive(0, x, y, &gHUD.GetSpriteRect(gHUD.GetSpriteIndex("info")));
		DrawConsoleString(x + (padding - 4), y + 6, m_szInfoMessage);

		float result = (size + padding) * (float(m_iPercent) / 100);
		FillRGBA(x, y, size + padding, gHUD.m_iFontHeight, r, g, b, 20);
		FillRGBA(x, y + gHUD.m_iFontHeight + 2, (int)result, 2, r, g, b, 200);
	}

	if (strlen(m_szWinsMessage))
	{
		y += gHUD.m_iFontHeight;
		size = ConsoleStringLen(m_szWinsMessage);
		SPR_Set(gHUD.GetSprite(gHUD.GetSpriteIndex("trophy")), r, g, b);
		SPR_DrawAdditive(0, x, y, &gHUD.GetSpriteRect(gHUD.GetSpriteIndex("trophy")));
		DrawConsoleString(x + (padding - 4), y + 6, m_szWinsMessage);
		FillRGBA(x, y, size + padding, gHUD.m_iFontHeight, r, g, b, 20);
	}

	return 1;
}
