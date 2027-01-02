/***
*
*	Copyright (c) 1996-2001, Valve LLC. All rights reserved.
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
// teamplay_gamerules.cpp
//
#include	"extdll.h"
#include	"util.h"
#include	"cbase.h"
#include	"player.h"
#include	"weapons.h"
#include	"gamerules.h"
#include	"trains.h"
 
#include	"skill.h"
#include	"game.h"
#include	"items.h"
#include	"voice_gamemgr.h"
#include	"hltv.h"
#include	"shake.h"

#include	"pm_shared.h"

#if !defined ( _WIN32 )
#include <ctype.h>
#endif

extern DLL_GLOBAL CGameRules	*g_pGameRules;
extern DLL_GLOBAL BOOL	g_fGameOver;

extern int gmsgDeathMsg;	// client dll messages
extern int gmsgScoreInfo;
extern int gmsgTeamInfo;
extern int gmsgMOTD;
extern int gmsgServerName;
extern int gmsgObjective;

extern int gmsgVoteGameplay;
extern int gmsgVoteMap;
extern int gmsgVoteMutator;
extern int gmsgShowTimer;
extern int gmsgRoundTime;
extern int gmsgAddMutator;
extern int gmsgBanner;
extern int gmsgGameOpts;
extern int gmsgVoteOpts;
extern int gmsgVOptFor;
extern int gmsgSrvOpts;
extern int gmsgVoteSrvOp;
extern int gmsgSOptFor;
extern int gmsgBotOpts;
extern int gmsgVoteBotOp;
extern int gmsgBOptFor;

extern DLL_GLOBAL int g_GameMode;
extern int gmsgPlayClientSound;

extern int g_teamplay;

#define ITEM_RESPAWN_TIME	30
#define WEAPON_RESPAWN_TIME	20
#define AMMO_RESPAWN_TIME	20

float g_flIntermissionStartTime = 0;

CVoiceGameMgr	g_VoiceGameMgr;

#ifdef _DEBUG
DLL_GLOBAL float g_iKickSomeone;
#endif

class CMultiplayGameMgrHelper : public IVoiceGameMgrHelper
{
public:
	virtual bool		CanPlayerHearPlayer(CBasePlayer *pListener, CBasePlayer *pTalker)
	{
		if ( g_teamplay )
		{
			if ( g_pGameRules->PlayerRelationship( pListener, pTalker ) != GR_TEAMMATE )
			{
				return false;
			}
		}

		return true;
	}
};
static CMultiplayGameMgrHelper g_GameMgrHelper;

//*********************************************************
// Rules for the half-life multiplayer game.
//*********************************************************

CHalfLifeMultiplay :: CHalfLifeMultiplay()
{
	g_VoiceGameMgr.Init(&g_GameMgrHelper, gpGlobals->maxClients);

	RefreshSkillData();
	m_flIntermissionEndTime = 0;
	m_flIntermissionVoteShift = 0;
	m_iFirstBloodDecided = FALSE;
	g_flIntermissionStartTime = 0;
	memset(m_iVoteCount, -1, sizeof(m_iVoteCount));
	m_iVoteUnderway = 0;
	m_iDecidedMapIndex = -1;
	m_fMutatorVoteTime = 0;

	// Game-options voting state. -1 in m_iGameOptionsVotes means "unvoted".
	m_iActiveGameOptionsCount = 0;
	memset(m_iActiveGameOptions, 0, sizeof(m_iActiveGameOptions));
	memset(m_iGameOptionsVotes, -1, sizeof(m_iGameOptionsVotes));
	memset(m_fGameOptionsLastSent, 0, sizeof(m_fGameOptionsLastSent));
	memset(m_iGameOptionsRevisionSent, 0, sizeof(m_iGameOptionsRevisionSent));
	m_iActiveServerOptionsCount = 0;
	memset(m_iActiveServerOptions, 0, sizeof(m_iActiveServerOptions));
	memset(m_iServerOptionsVotes, -1, sizeof(m_iServerOptionsVotes));
	memset(m_fServerOptionsLastSent, 0, sizeof(m_fServerOptionsLastSent));
	memset(m_iServerOptionsRevisionSent, 0, sizeof(m_iServerOptionsRevisionSent));
	m_iActiveBotOptionsCount = 0;
	memset(m_iActiveBotOptions, 0, sizeof(m_iActiveBotOptions));
	memset(m_iBotOptionsVotes, -1, sizeof(m_iBotOptionsVotes));
	memset(m_fBotOptionsLastSent, 0, sizeof(m_fBotOptionsLastSent));
	memset(m_iBotOptionsRevisionSent, 0, sizeof(m_iBotOptionsRevisionSent));
	for ( int i = 0; i < 32; i++ )
	{
		m_iMapListStreamNext[i] = -1;
		m_iMapListStreamSeq[i] = 0;
		m_iGameOptionsStreamNext[i] = -1;
		m_iGameOptionsStreamSeq[i] = 0;
		m_iServerOptionsStreamNext[i] = -1;
		m_iServerOptionsStreamSeq[i] = 0;
		m_iBotOptionsStreamNext[i] = -1;
		m_iBotOptionsStreamSeq[i] = 0;
		m_fBotOptionsStreamStart[i] = 0;
		m_fManifestNextSend[i] = 0;
	}
	m_bGameOptionsRTVOnly = FALSE;
	m_pGameOptionsRTVInitiator = NULL;
	m_fGameOptionsVoteTime = 0;
	m_bServerOptionsRTVOnly = FALSE;
	m_pServerOptionsRTVInitiator = NULL;
	m_fServerOptionsVoteTime = 0;
	m_pBotOptionsRTVInitiator = NULL;
	m_fBotOptionsVoteTime = 0;
	m_iElectedGameMode = -1;
	m_fGameplayVoteTime = 0;
	m_fMapVoteTime = 0;
	m_bSkipIntermissionVoting = FALSE;
	m_fLastVoteCastTime = 0;
	m_fEarlyCloseNoticeEnd = 0;
	m_fIdleCloseNoticeEnd = 0;
	m_iBotVoteKind = BOT_VOTE_NONE;
	m_fBotVoteDeadline = 0;
	memset(m_fBotVoteNext, 0, sizeof(m_fBotVoteNext));
	memset(m_iBotVoteRow, 0, sizeof(m_iBotVoteRow));
	
	// 11/8/98
	// Modified by YWB:  Server .cfg file is now a cvar, so that 
	//  server ops can run multiple game servers, with different server .cfg files,
	//  from a single installed directory.
	// Mapcyclefile is already a cvar.

	// 3/31/99
	// Added lservercfg file cvar, since listen and dedicated servers should not
	// share a single config file. (sjb)
	if ( IS_DEDICATED_SERVER() )
	{
		// this code has been moved into engine, to only run server.cfg once
	}
	else
	{
		// listen server
		char *lservercfgfile = (char *)CVAR_GET_STRING( "lservercfgfile" );

		if ( lservercfgfile && lservercfgfile[0] )
		{
			char szCommand[256];
			
			ALERT( at_console, "Executing listen server config file\n" );
			sprintf( szCommand, "exec %s\n", lservercfgfile );
			SERVER_COMMAND( szCommand );
		}
	}

	ResetGameMode();

#ifdef _DEBUG
	g_iKickSomeone = gpGlobals->time + debug_disconnects_time.value;
#endif
}

BOOL CHalfLifeMultiplay::ClientCommand( CBasePlayer *pPlayer, const char *pcmd )
{
	if(g_VoiceGameMgr.ClientCommand(pPlayer, pcmd))
		return TRUE;

	return CGameRules::ClientCommand(pPlayer, pcmd);
}

//=========================================================
//=========================================================
void CHalfLifeMultiplay::RefreshSkillData( void )
{
// load all default values
	CGameRules::RefreshSkillData();

// override some values for multiplay.

	// Snowball
	if (g_GameMode == GAME_SNOWBALL)
		gSkillData.plrDmgSnowball = 250;

	if (MutatorEnabled(MUTATOR_GOLDENGUNS))
	{
		float damage = 900.0;
		gSkillData.plrDmg9MM = damage;
		gSkillData.plrDmg357 = damage;
		gSkillData.plrDmgSniperRifle = damage;
		gSkillData.plrDmgMP5 = damage;
		gSkillData.plrDmgM203Grenade = damage;
		gSkillData.plrDmgBuckshot = damage;
		gSkillData.plrDmgExpBuckshot = damage;
		gSkillData.plrDmgCrossbowClient = damage;
		gSkillData.plrDmgRPG = damage;
		gSkillData.plrDmgGauss = damage;
		gSkillData.plrDmgEgonNarrow = damage;
		gSkillData.plrDmgEgonWide = damage;
		gSkillData.plrDmgHandGrenade = damage;
		gSkillData.plrDmgSatchel = damage;
		gSkillData.plrDmgTripmine = damage;
		gSkillData.plrDmgVest = damage;
		gSkillData.plrDmgClusterGrenade = damage;
		gSkillData.plrDmgRailgun = damage;
		gSkillData.plrDmgFlak = damage;
		gSkillData.plrDmgFlakBomb = damage;
		gSkillData.plrDmgPlasma = damage;
		gSkillData.plrDmgKnifeSnipe = damage;
		gSkillData.plrDmgNuke = damage;
		gSkillData.plrDmgHornet = damage;
		gSkillData.plrDmgKnife = damage;
		gSkillData.plrDmgFlyingKnife = damage;
		gSkillData.plrDmgFlyingCrowbar = damage;
		gSkillData.chumtoadDmgBite = damage;
		gSkillData.chumtoadDmgPop = damage;
		gSkillData.plrDmgWrench = damage;
		gSkillData.plrDmgFlyingWrench = damage;
		gSkillData.plrDmgSnowball = damage;
		gSkillData.plrDmgChainsaw = damage;
		gSkillData.plrDmgGravityGun = damage;
		gSkillData.plrDmgFlameThrower = damage;
	}

	if (g_GameMode == GAME_GUNGAME)
		gSkillData.plrDmgKnife = 900;
}

// longest the intermission can last, in seconds
#define MAX_INTERMISSION_TIME		120

extern cvar_t timeleft, fragsleft, roundtimeleft;

extern cvar_t mp_chattime;

// Dynamic server map list (built from mapcyclefile at runtime).
// See gamerules.h for details. RANDOM is appended client-side at index g_iServerMapCount.
char g_szServerMaps[MAX_SERVER_MAPS][32];
int  g_iServerMapSizes[MAX_SERVER_MAPS];
int  g_iServerMapCount = 0;
static char g_szPreviousMapListFile[64] = "";

// Dynamic game-options manifest (built from gameoptions.txt at runtime).
// See gamerules.h for the struct and workspace/ai/game_options_system.md for
// the full file-format spec. Manifest is broadcast to clients on connect and
// every time the active subset changes.
game_option_t g_GameOptions[MAX_GAME_OPTIONS];
int           g_iGameOptionsCount = 0;
int           g_iGameOptionsRevision = 0;
int           g_iGameOptionsParseErrors = 0;
char          g_szGameOptionsParseLog[GAME_OPTIONS_PARSE_LOG_LINES][GAME_OPTIONS_PARSE_LOG_WIDTH];
int           g_iGameOptionsParseLogCount = 0;
static char   g_szPreviousGameOptionsFile[64] = "";

// Dynamic server-options manifest (built from serveroptions.txt at runtime).
// Format is the same as game-options except there is no per-row "game" filter.
server_option_t g_ServerOptions[MAX_SERVER_OPTIONS];
int             g_iServerOptionsCount = 0;
int             g_iServerOptionsRevision = 0;
int             g_iServerOptionsParseErrors = 0;
char            g_szServerOptionsParseLog[SERVER_OPTIONS_PARSE_LOG_LINES][SERVER_OPTIONS_PARSE_LOG_WIDTH];
int             g_iServerOptionsParseLogCount = 0;

// Dynamic bot-options manifest (built from botoptions.txt at runtime).
// Same row format and parser as server-options; RTV-only vote.
bot_option_t    g_BotOptions[MAX_BOT_OPTIONS];
int             g_iBotOptionsCount = 0;
int             g_iBotOptionsRevision = 0;
int             g_iBotOptionsParseErrors = 0;
char            g_szBotOptionsParseLog[SERVER_OPTIONS_PARSE_LOG_LINES][SERVER_OPTIONS_PARSE_LOG_WIDTH];
int             g_iBotOptionsParseLogCount = 0;

// Manifest stream pacing (see PumpClientManifestSends). Each human client gets
// at most one manifest chunk per interval, streams are served one at a time in
// priority order, and the bot manifest waits until the connect burst settles.
#define MANIFEST_STREAM_INTERVAL 0.1f   // seconds between manifest chunks to one client (~1.9 KB/s worst case)
#define BOT_OPTIONS_SEND_DELAY   5.0f   // seconds after InitHUD before the bot manifest may stream

char *gamePlayModes[] = {
	"Deathmatch",		// 0  GAME_FFA
	"1 vs. 1",			// 1  GAME_ARENA
	"Battle Royale",	// 2 GAME_LMS
	"Busters",			// 3  GAME_BUSTERS
	"Chilldemic",		// 4  GAME_CHILLDEMIC
	"Cold Skulls",		// 5  GAME_COLDSKULL
	"Cold Spot",		// 6  GAME_COLDSPOT
	"Capture The Chumtoad",	// 7  GAME_CTC
	"Capture The Flag",	// 8  GAME_CTF
	"GunGame",			// 9  GAME_GUNGAME
	"Horde",			// 10  GAME_HORDE
	"Instagib",			// 11 GAME_INSTAGIB
	"Jesus vs. Santa",	// 12 GAME_ICEMAN
	"Kick the Snowball",	// 13 GAME_KTS
	"Loot",				// 14 GAME_LOOT
	"Prop Hunt",		// 15 GAME_PROPHUNT
	"Shidden",			// 16 GAME_SHIDDEN
	"Snowball Fight",	// 17 GAME_SNOWBALL
	"Teamplay",			// 18 GAME_TEAMPLAY
};

extern void Vote( CBasePlayer *pPlayer, int vote );
extern const char *szGameModeList[TOTAL_GAME_MODES];

/*
==============
TallyMutatorVotes

Shared by the end-of-game mutator phase and the mutator RTV. Counts
m_iVoteCount[] (vote IDs 1..MUTATOR_VOTE_SLOTS, see const.h) and ranks the
top three of the real mutators, RANDOM and INSTANT MUTATORS (0-based slot =
vote ID - 1; -1 when nobody voted for it). CLEAR is not ranked: it wins when it
has votes and ties or beats the most-voted other slot, which cancels every
mutator (including INSTANT MUTATORS).
==============
*/
// The synthetic vote IDs in const.h assume RANDOM sits right after the last real mutator.
typedef char mutator_vote_ids_follow_max_mutators[ ( MUTATOR_VOTE_RANDOM == MAX_MUTATORS + 1 ) ? 1 : -1 ];

struct mutator_vote_tally_t
{
	int first, second, third;     // vote counts, -1 = no such slot
	int fIndex, sIndex, tIndex;   // 0-based slots
	int clearVotes;
	BOOL clearWins;
};

static mutator_vote_tally_t TallyMutatorVotes( const int *voteCount )
{
	int vote[MUTATOR_VOTE_SLOTS];
	memset( vote, -1, sizeof(vote) );

	for ( int j = 1; j <= gpGlobals->maxClients; j++ )
	{
		int slot = voteCount[j - 1] - 1;
		if ( slot >= 0 && slot < MUTATOR_VOTE_SLOTS )
		{
			if ( vote[slot] == -1 ) vote[slot] = 0;
			vote[slot]++;
		}
	}

	mutator_vote_tally_t t;
	t.clearVotes = ( vote[MUTATOR_VOTE_CLEAR - 1] > 0 ) ? vote[MUTATOR_VOTE_CLEAR - 1] : 0;
	vote[MUTATOR_VOTE_CLEAR - 1] = -1;

	t.first = t.second = t.third = -1;
	t.fIndex = t.sIndex = t.tIndex = -1;
	for ( int i = 0; i < MUTATOR_VOTE_SLOTS; i++ )
	{
		if ( vote[i] > t.first )
		{
			t.tIndex = t.sIndex;
			t.third = t.second;
			t.sIndex = t.fIndex;
			t.second = t.first;
			t.fIndex = i;
			t.first = vote[i];
		}
		else if ( vote[i] > t.second )
		{
			t.tIndex = t.sIndex;
			t.third = t.second;
			t.sIndex = i;
			t.second = vote[i];
		}
		else if ( vote[i] > t.third )
		{
			t.tIndex = i;
			t.third = vote[i];
		}
	}

	t.clearWins = ( t.clearVotes > 0 && t.clearVotes >= t.first ) ? TRUE : FALSE;
	return t;
}

int CHalfLifeMultiplay::RandomizeMutator( void )
{
	int attempts = 3, mutatorVote = 1;
	while (attempts > 0)
	{
		// When randomizing a RANDOM slot, only pick from real mutators (vote ids 1..MAX_MUTATORS).
		mutatorVote = RANDOM_LONG( MUTATOR_CHAOS, MAX_MUTATORS );
		const char *tryIt = g_szMutators[mutatorVote - 1];

		// If gamerules disallows it
		if (!g_pGameRules->MutatorAllowed(tryIt))
		{
			mutatorVote = 1; // if it fails, default is chaos
			attempts--;
		}
		else if (strlen(chaosfilter.string) > 2 && strstr(chaosfilter.string, tryIt))
		{
			mutatorVote = 1; // if it fails, default is chaos
			attempts--;
		}
		else
		{
			break;
		}
	}
	return mutatorVote;
}

//=========================================================
//=========================================================
void CHalfLifeMultiplay :: Think ( void )
{
	g_VoiceGameMgr.Update(gpGlobals->frametime);

	// No checks during intermission
	if ( !m_flIntermissionEndTime )
	{
		g_pGameRules->MutatorsThink();
		g_pGameRules->CheckGameMode();
	}

	///// Check game rules /////
	static int last_frags;
	static int last_time;

	int frags_remaining = 0;
	int time_remaining = 0;

	VoteThink();

	if ( g_fGameOver )   // someone else quit the game already
	{
		// bounds check
		int time = (int)CVAR_GET_FLOAT( "mp_chattime" );
		if ( time < 1 )
			CVAR_SET_STRING( "mp_chattime", "1" );
		else if ( time > MAX_INTERMISSION_TIME )
			CVAR_SET_STRING( "mp_chattime", UTIL_dtos1( MAX_INTERMISSION_TIME ) );

		// Recomputed every frame, so schedule cuts (early close, skipped phases)
		// live in m_flIntermissionVoteShift rather than in this value.
		int timeLeft = m_bSkipIntermissionVoting ? 0 : (int)(voting.value * 5) + (VOTE_TRANSITION_TIME * 5);
		m_flIntermissionEndTime = g_flIntermissionStartTime + mp_chattime.value + timeLeft - m_flIntermissionVoteShift;

		if (voting.value >= 10 && !m_bSkipIntermissionVoting)
		{
			CheckIntermissionVoteEarlyClose( timeLeft );

			if (m_iVoteUnderway == VOTE_GAMEPLAY_TRANSITION &&
				((m_flIntermissionEndTime - mp_chattime.value - (timeLeft - VOTE_TRANSITION_TIME)) < gpGlobals->time))
			{
				m_iVoteUnderway = VOTE_GAMEPLAY_OPEN;
				memset(m_iVoteCount, -1, sizeof(m_iVoteCount));

				MESSAGE_BEGIN(MSG_ALL, gmsgVoteGameplay);
					WRITE_BYTE(voting.value);
				MESSAGE_END();
				MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
					WRITE_BYTE(CLIENT_SOUND_VOTEGAME);
				MESSAGE_END();

				ScheduleBotVotes(BOT_VOTE_GAMEPLAY);
			}
			// Game mode vote ended
			else if (m_iVoteUnderway == VOTE_GAMEPLAY_OPEN &&
				((m_flIntermissionEndTime - mp_chattime.value - (timeLeft - voting.value - VOTE_TRANSITION_TIME)) < gpGlobals->time))
			{
				m_iVoteUnderway = VOTE_GAMEOPTIONS_TRANSITION;

				MESSAGE_BEGIN(MSG_ALL, gmsgVoteGameplay);
					WRITE_BYTE(0);
				MESSAGE_END();

				// tally votes
				int vote[TOTAL_GAME_MODES + 2]; //+1, +1 RANDOM
				memset(vote, 0, sizeof(vote));

				for (int j = 1; j <= gpGlobals->maxClients; j++)
				{
					int gameIndex = g_pGameRules->m_iVoteCount[j-1];
					if ((gameIndex-1) >= GAME_FFA && (gameIndex-1) <= TOTAL_GAME_MODES + 1 /*random*/)
						vote[gameIndex-1]++;
					// ALERT(at_console, "gameIndex=%d vote[%d]=%d\n", gameIndex-1, gameIndex-1, vote[gameIndex-1]);
				}

				int highest = -9999;
				int gameIndex = GAME_FFA;
				for (int i = 0; i <= TOTAL_GAME_MODES + 1 /*random*/; i++)
				{
					if (highest <= vote[i])
					{
						// Tie, determine random if this index should be selected instead.
						if (highest == vote[i]) {
							if (RANDOM_LONG(0, 1)) {
								gameIndex = i;
							}
						}
						else
						{
							highest = vote[i];
							gameIndex = i;
						}
						// ALERT(at_console, "highest=%d, vote[i]=%d, gameIndex=%d\n", highest, vote[i], gameIndex);
					}
				}

				memset(m_iVoteCount, -1, sizeof(m_iVoteCount));
				m_iElectedGameMode = -1;

				if (highest <= 0)
				{
					UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_NotEnoughVotesReceived");
				}
				else
				{
					if (gameIndex == TOTAL_GAME_MODES + 1 /*random*/)
					{
						UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_RandomizingGameplayMode");
						gameIndex = RANDOM_LONG(GAME_FFA, TOTAL_GAME_MODES);
					}

					UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_IsTheNextGameplay", gamePlayModes[gameIndex], UTIL_dtos1(highest));

					// Remember the elected mode so the upcoming game-options vote
					// filters against it instead of stale g_GameMode (intermission
					// skips CheckGameMode() until the next map loads).
					m_iElectedGameMode = gameIndex;

					if (gameIndex == GAME_TEAMPLAY)
					{
						SERVER_COMMAND("mp_gamemode teamplay\n"); // by name: CWorld::SetGameMode reads "0" as GAME_FFA and resets mp_teamplay
						SERVER_COMMAND("mp_teamplay 1\n");
					}
					else
					{
						SERVER_COMMAND("mp_teamplay 0\n");
						SERVER_COMMAND(UTIL_VarArgs("mp_gamemode %s\n", szGameModeList[gameIndex]));
					}
				}
			}

			// Game-options vote STARTED
			if (m_iVoteUnderway == VOTE_GAMEOPTIONS_TRANSITION &&
				((m_flIntermissionEndTime - mp_chattime.value - (timeLeft - voting.value - (VOTE_TRANSITION_TIME * 2))) < gpGlobals->time))
			{
				EnsureGameOptionsList();

				// Build active subset for the just-elected gameplay mode.
				BuildActiveGameOptions();

				if (m_iActiveGameOptionsCount == 0)
				{
					// G8: nothing to vote on; skip directly to server-options and give the
					// time back so we don't have dead air.
					UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_NoGameOptionsTo");
					m_iVoteUnderway = VOTE_SERVEROPTIONS_TRANSITION;
					m_flIntermissionVoteShift += voting.value;
					m_flIntermissionEndTime -= voting.value;
				}
				else
				{
					m_iVoteUnderway = VOTE_GAMEOPTIONS_OPEN;
					int modeForVote = ( m_iElectedGameMode >= 0 ) ? m_iElectedGameMode : g_GameMode;
					if ( modeForVote < 0 ) modeForVote = GAME_FFA;
					if ( modeForVote > TOTAL_GAME_MODES ) modeForVote = TOTAL_GAME_MODES;

					// G5: resend manifest to any client whose stored revision is stale
					// before the vote-open message is broadcast.
					for (int i = 1; i <= gpGlobals->maxClients; i++)
					{
						CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex(i);
						if (pPlayer && !FBitSet(pPlayer->pev->flags, FL_FAKECLIENT) && !pPlayer->HasDisconnected
							&& m_iGameOptionsRevisionSent[i - 1] != g_iGameOptionsRevision)
						{
							m_iGameOptionsStreamNext[i - 1] = 0;
							m_iGameOptionsStreamSeq[i - 1] = 0;
						}
					}

					// Open the panel: revision + timer + activeCount + active indices.
					MESSAGE_BEGIN(MSG_ALL, gmsgVoteOpts);
						WRITE_BYTE(g_iGameOptionsRevision & 0xFF);
						WRITE_BYTE((int)voting.value);
						WRITE_BYTE(m_iActiveGameOptionsCount);
						for (int k = 0; k < m_iActiveGameOptionsCount; k++)
							WRITE_BYTE(m_iActiveGameOptions[k]);
						WRITE_BYTE(modeForVote); // mode context for panel title
						WRITE_BYTE(0); // flags: intermission vote keeps panel open until closed by next panel
					MESSAGE_END();
					MESSAGE_BEGIN(MSG_BROADCAST, gmsgPlayClientSound);
						WRITE_BYTE(CLIENT_SOUND_VOTEGAMEOPTIONS);  // shared opening tone
					MESSAGE_END();

					// Reset tally; bots vote each row shortly after (ProcessBotVotes).
					memset(m_iGameOptionsVotes, -1, sizeof(m_iGameOptionsVotes));
					ScheduleBotVotes(BOT_VOTE_GAMEOPTIONS);
				}
			}

			// Game-options vote ended
			if (m_iVoteUnderway == VOTE_GAMEOPTIONS_OPEN &&
				((m_flIntermissionEndTime - mp_chattime.value - (timeLeft - (voting.value * 2) - (VOTE_TRANSITION_TIME * 2))) < gpGlobals->time))
			{
				m_iVoteUnderway = VOTE_SERVEROPTIONS_TRANSITION;

				MESSAGE_BEGIN(MSG_ALL, gmsgVoteOpts);
					WRITE_BYTE(g_iGameOptionsRevision & 0xFF);
					WRITE_BYTE(0);                  // timer=0 closes the panel
					WRITE_BYTE(0);
				MESSAGE_END();

				TallyGameOptionsVote(FALSE);
			}

			// Server-options vote STARTED
			if (m_iVoteUnderway == VOTE_SERVEROPTIONS_TRANSITION &&
				((m_flIntermissionEndTime - mp_chattime.value - (timeLeft - (voting.value * 2) - (VOTE_TRANSITION_TIME * 3))) < gpGlobals->time))
			{
				EnsureServerOptionsList();
				BuildActiveServerOptions();

				if (m_iActiveServerOptionsCount == 0)
				{
					UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_NoServerOptionsTo");
					m_iVoteUnderway = VOTE_MUTATORS_TRANSITION;
					m_flIntermissionVoteShift += voting.value;
					m_flIntermissionEndTime -= voting.value;
				}
				else
				{
					m_iVoteUnderway = VOTE_SERVEROPTIONS_OPEN;
					int modeForVote = ( m_iElectedGameMode >= 0 ) ? m_iElectedGameMode : g_GameMode;
					if ( modeForVote < 0 ) modeForVote = GAME_FFA;
					if ( modeForVote > TOTAL_GAME_MODES ) modeForVote = TOTAL_GAME_MODES;

					for (int i = 1; i <= gpGlobals->maxClients; i++)
					{
						CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex(i);
						if (pPlayer && !FBitSet(pPlayer->pev->flags, FL_FAKECLIENT) && !pPlayer->HasDisconnected
							&& m_iServerOptionsRevisionSent[i - 1] != g_iServerOptionsRevision)
						{
							m_iServerOptionsStreamNext[i - 1] = 0;
							m_iServerOptionsStreamSeq[i - 1] = 0;
						}
					}

					MESSAGE_BEGIN(MSG_ALL, gmsgVoteSrvOp);
						WRITE_BYTE(g_iServerOptionsRevision & 0xFF);
						WRITE_BYTE((int)voting.value);
						WRITE_BYTE(m_iActiveServerOptionsCount);
						for (int k = 0; k < m_iActiveServerOptionsCount; k++)
							WRITE_BYTE(m_iActiveServerOptions[k]);
						WRITE_BYTE(modeForVote); // mode context for panel title
						WRITE_BYTE(0); // flags: intermission vote keeps panel open until closed by next panel
					MESSAGE_END();
					MESSAGE_BEGIN(MSG_BROADCAST, gmsgPlayClientSound);
						WRITE_BYTE(CLIENT_SOUND_VOTEGAMEOPTIONS);
					MESSAGE_END();

					memset(m_iServerOptionsVotes, -1, sizeof(m_iServerOptionsVotes));
					ScheduleBotVotes(BOT_VOTE_SERVEROPTIONS);
				}
			}

			// Server-options vote ended
			if (m_iVoteUnderway == VOTE_SERVEROPTIONS_OPEN &&
				((m_flIntermissionEndTime - mp_chattime.value - (timeLeft - (voting.value * 3) - (VOTE_TRANSITION_TIME * 3))) < gpGlobals->time))
			{
				m_iVoteUnderway = VOTE_MUTATORS_TRANSITION;

				MESSAGE_BEGIN(MSG_ALL, gmsgVoteSrvOp);
					WRITE_BYTE(g_iServerOptionsRevision & 0xFF);
					WRITE_BYTE(0);                  // timer=0 closes the panel
					WRITE_BYTE(0);
				MESSAGE_END();

				TallyServerOptionsVote(FALSE);
			}

			// Mutator vote STARTED
			if (m_iVoteUnderway == VOTE_MUTATORS_TRANSITION &&
				((m_flIntermissionEndTime - mp_chattime.value - (timeLeft - (voting.value * 3) - (VOTE_TRANSITION_TIME * 4))) < gpGlobals->time))
			{
				m_iVoteUnderway = VOTE_MUTATORS_OPEN;
				memset(m_iVoteCount, -1, sizeof(m_iVoteCount));
				int modeForVote = ( m_iElectedGameMode >= 0 ) ? m_iElectedGameMode : g_GameMode;
				if ( modeForVote < 0 ) modeForVote = GAME_FFA;
				if ( modeForVote > TOTAL_GAME_MODES ) modeForVote = TOTAL_GAME_MODES;

				MESSAGE_BEGIN(MSG_ALL, gmsgVoteMutator);
					WRITE_BYTE(voting.value);
					WRITE_BYTE(modeForVote);
				MESSAGE_END();
				MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
					WRITE_BYTE(CLIENT_SOUND_VOTEMUTATOR);
				MESSAGE_END();

				ScheduleBotVotes(BOT_VOTE_MUTATOR);
			}

			// Mutator vote ended
			if (m_iVoteUnderway == VOTE_MUTATORS_OPEN &&
				((m_flIntermissionEndTime - mp_chattime.value - (timeLeft - (voting.value * 4) - (VOTE_TRANSITION_TIME * 4))) < gpGlobals->time))
			{
				m_iVoteUnderway = VOTE_MAPS_TRANSITION;

				MESSAGE_BEGIN(MSG_ALL, gmsgVoteMutator);
					WRITE_BYTE(0);
				MESSAGE_END();

				mutator_vote_tally_t tally = TallyMutatorVotes(m_iVoteCount);
				int first = tally.first, second = tally.second, third = tally.third;
				int fIndex = tally.fIndex, sIndex = tally.sIndex, tIndex = tally.tIndex;

				memset(m_iVoteCount, -1, sizeof(m_iVoteCount));

				ALERT(at_aiconsole, "first=%d, fIndex=%d, second=%d, sIndex=%d, third=%d, tIndex=%d, clear=%d\n", first, fIndex, second, sIndex, third, tIndex, tally.clearVotes);

				const int kRandomIndex = MUTATOR_VOTE_RANDOM - 1;
				const int kInstantIndex = MUTATOR_VOTE_INSTANT - 1;

				if (tally.clearWins)
				{
					SERVER_COMMAND("sv_instantmutators 0\n");
					SERVER_COMMAND("sv_mutatorlist \"\"\n");
					UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_ClearWinsWithVotes", UTIL_dtos1(tally.clearVotes));
				}
				else if (first < 0 && second < 0 && third < 0)
				{
					UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_NotEnoughVotesReceived2");
					SERVER_COMMAND("sv_instantmutators 0\n");
				}
				else
				{
					if (fIndex == kRandomIndex /*random*/)
					{
						UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_RandomizingMutatorMode1");
						fIndex = RandomizeMutator() - 1;
					}

					if (sIndex == kRandomIndex /*random*/)
					{
						UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_RandomizingMutatorMode2");
						sIndex = RandomizeMutator() - 1;
					}

					if (tIndex == kRandomIndex /*random*/)
					{
						UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_RandomizingMutatorMode3");
						tIndex = RandomizeMutator() - 1;
					}

					const BOOL instantEnabled = (fIndex == kInstantIndex) || (sIndex == kInstantIndex) || (tIndex == kInstantIndex);
					SERVER_COMMAND( instantEnabled ? "sv_instantmutators 1\n" : "sv_instantmutators 0\n" );

					int chosen[3];
					int chosenCount = 0;
					int top[3] = { fIndex, sIndex, tIndex };
					for ( int n = 0; n < 3; n++ )
					{
						if ( top[n] >= 0 && top[n] < MAX_MUTATORS )
							chosen[chosenCount++] = top[n];
					}

					ALERT(at_aiconsole, "fIndex=%d, sIndex=%d, tIndex=%d\n", fIndex, sIndex, tIndex);

					if (chosenCount >= 3)
					{
						UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_AndAreTheNext", g_szMutators[chosen[0]], g_szMutators[chosen[1]], g_szMutators[chosen[2]]);
						SERVER_COMMAND(UTIL_VarArgs("sv_mutatorlist \"%s 0;%s 0;%s 0\"\n",
							g_szMutators[chosen[0]], g_szMutators[chosen[1]], g_szMutators[chosen[2]]));
					}
					else if (chosenCount == 2)
					{
						UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_AndAreTheNext2", g_szMutators[chosen[0]], g_szMutators[chosen[1]]);
						SERVER_COMMAND(UTIL_VarArgs("sv_mutatorlist \"%s 0;%s 0\"\n",
							g_szMutators[chosen[0]], g_szMutators[chosen[1]]));
					}
					else if (chosenCount == 1)
					{
						UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_IsTheNextMutator", g_szMutators[chosen[0]], UTIL_dtos1(first));
						SERVER_COMMAND(UTIL_VarArgs("sv_mutatorlist \"%s 0\"\n", g_szMutators[chosen[0]]));
					}
					else
					{
						SERVER_COMMAND("sv_mutatorlist \"\"\n");
						if (instantEnabled)
							UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_InstantMutatorsEnabledFor");
						else
							UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_NoMutatorSelectedFor");
					}

					if (instantEnabled && chosenCount > 0)
						UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_InstantMutatorsEnabledFor");
				}
			}

			// Map vote STARTED
			if (m_iVoteUnderway == VOTE_MAPS_TRANSITION &&
				((m_flIntermissionEndTime - mp_chattime.value - (timeLeft - (voting.value * 4) - (VOTE_TRANSITION_TIME * 5))) < gpGlobals->time))
			{
				m_iVoteUnderway = VOTE_MAPS_OPEN;
				memset(m_iVoteCount, -1, sizeof(m_iVoteCount));
				int modeForVote = ( m_iElectedGameMode >= 0 ) ? m_iElectedGameMode : g_GameMode;
				if ( modeForVote < 0 ) modeForVote = GAME_FFA;
				if ( modeForVote > TOTAL_GAME_MODES ) modeForVote = TOTAL_GAME_MODES;

				// Make sure the dynamic map list is up to date before opening voting.
				EnsureServerMapList();

				MESSAGE_BEGIN(MSG_ALL, gmsgVoteMap);
					WRITE_BYTE(voting.value);
					WRITE_BYTE(modeForVote);
				MESSAGE_END();
				MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
					WRITE_BYTE(CLIENT_SOUND_VOTEMAP);
				MESSAGE_END();

				ScheduleBotVotes(BOT_VOTE_MAP);
			}

			// Map vote ended
			if (m_iVoteUnderway == VOTE_MAPS_OPEN &&
				(((m_flIntermissionEndTime - mp_chattime.value) - (timeLeft - (voting.value * 5) - (VOTE_TRANSITION_TIME * 5))) < gpGlobals->time))
			{
				m_iVoteUnderway = 0;

				MESSAGE_BEGIN(MSG_ALL, gmsgVoteMap);
					WRITE_BYTE(0);
				MESSAGE_END();

				// tally votes (slots 0..count-1 are real maps; slot count is RANDOM)
				int slots = g_iServerMapCount + 1;
				int vote[MAX_SERVER_MAPS + 1];
				memset(vote, 0, sizeof(vote));

				for (int j = 1; j <= gpGlobals->maxClients; j++)
				{
					int mapIndex = g_pGameRules->m_iVoteCount[j-1];
					if ((mapIndex-1) >= 0 && (mapIndex-1) < slots)
						vote[mapIndex-1]++;
				}

				int highest = -9999;
				int mapIndex = 0;
				for (int i = 0; i < slots; i++)
				{
					if (highest <= vote[i])
					{
						// Tie: 50/50 whether to switch.
						if (highest == vote[i]) {
							if (RANDOM_LONG(0, 1)) {
								m_iDecidedMapIndex = mapIndex = i;
							}
						}
						else
						{
							highest = vote[i];
							m_iDecidedMapIndex = mapIndex = i;
						}
					}
				}

				if (highest <= 0)
				{
					m_iDecidedMapIndex = -1;
					UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_NotEnoughVotesReceived3");
				}
				else
				{
					ALERT(at_console, "m_iDecidedMapIndex=%d\n", m_iDecidedMapIndex);

					if (m_iDecidedMapIndex == g_iServerMapCount /*random*/)
					{
						UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_RandomizingMap");
						if (g_iServerMapCount > 0)
							m_iDecidedMapIndex = RANDOM_LONG(0, g_iServerMapCount - 1);
						else
							m_iDecidedMapIndex = -1;
					}

					if (m_iDecidedMapIndex >= 0 && m_iDecidedMapIndex < g_iServerMapCount)
						UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_IsTheNextMap", g_szServerMaps[m_iDecidedMapIndex], UTIL_dtos1(highest));
				}

				m_iElectedGameMode = -1;
			}
		}

		// check to see if we should change levels now
		if ( m_flIntermissionEndTime < gpGlobals->time )
		{
			if ( (m_iEndIntermissionButtonHit && !m_iVoteUnderway)  // check that someone has pressed a key, or the max intermission time is over
				|| ( ( g_flIntermissionStartTime + MAX_INTERMISSION_TIME ) < gpGlobals->time) ) 
				ChangeLevel(); // intermission is over
		}

		return;
	}

	float flTimeLimit = timelimit.value * 60;
	float flFragLimit = fraglimit.value;
	if (g_GameMode == GAME_BUSTERS ||
		g_GameMode == GAME_CTC ||
		g_GameMode == GAME_CTF ||
		g_GameMode == GAME_COLDSPOT ||
		g_GameMode == GAME_GUNGAME)
		flFragLimit = 0;

	time_remaining = (int)(flTimeLimit ? ( flTimeLimit - gpGlobals->time ) : 0);
	
	if ( flTimeLimit != 0 && gpGlobals->time >= flTimeLimit )
	{
		GoToIntermission();
		return;
	}

	if ( flFragLimit )
	{
		int bestfrags = 9999;
		int remain;

		// check if any player is over the frag limit
		for ( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );

			if ( pPlayer && pPlayer->pev->frags >= flFragLimit )
			{
				GoToIntermission();
				return;
			}


			if ( pPlayer )
			{
				remain = flFragLimit - pPlayer->pev->frags;
				if ( remain < bestfrags )
				{
					bestfrags = remain;
				}
			}

		}
		frags_remaining = bestfrags;
	}

	// Updates when frags change
	if ( frags_remaining != last_frags )
	{
		g_engfuncs.pfnCvar_DirectSet( &fragsleft, UTIL_VarArgs( "%i", frags_remaining ) );
	}

	// Updates once per second
	if ( timeleft.value != last_time )
	{
#ifdef _DEBUG
		ALERT(at_console, "[NUMBER_OF_ENTITIES()=%d, gpGlobals->maxEntities=%d]\n", NUMBER_OF_ENTITIES(), gpGlobals->maxEntities);
		ALERT(at_aiconsole, "timeleft.value=%.2f map=%s\n", timeleft.value, STRING(gpGlobals->mapname));
#endif
		g_engfuncs.pfnCvar_DirectSet( &timeleft, UTIL_VarArgs( "%i", time_remaining ) );

		if (!IsRoundBased())
		{
			if (m_fShowTimer != timelimit.value)
			{
				if (time_remaining > 0)
				{
					MESSAGE_BEGIN(MSG_BROADCAST, gmsgRoundTime);
						WRITE_SHORT(time_remaining);
					MESSAGE_END();
				}
				else
				{
					MESSAGE_BEGIN(MSG_BROADCAST, gmsgShowTimer);
						WRITE_BYTE(0);
					MESSAGE_END();
				}

				m_fShowTimer = timelimit.value;
			}
		}
	}

	if (!IsRoundBased())
	{
		if (m_fShowTimer != timelimit.value)
		{
			if (time_remaining > 0)
			{
				MESSAGE_BEGIN(MSG_BROADCAST, gmsgRoundTime);
					WRITE_SHORT(time_remaining);
				MESSAGE_END();
			}
			else
			{
				MESSAGE_BEGIN(MSG_BROADCAST, gmsgShowTimer);
					WRITE_BYTE(0);
				MESSAGE_END();
			}

			m_fShowTimer = timelimit.value;
		}

		if ((g_GameMode == GAME_FFA || g_GameMode == GAME_SNOWBALL) && m_fShowFrags != fraglimit.value)
		{
			if (fraglimit.value > 0)
			{
				MESSAGE_BEGIN(MSG_ALL, gmsgObjective);
					if (g_GameMode == GAME_FFA)
						WRITE_STRING("#O_FragEm");
					else if (g_GameMode == GAME_SNOWBALL)
						WRITE_STRING("#O_SnowballEm");
					WRITE_STRING(UTIL_ObjStr("#O_Fraglimit", UTIL_dtos1((int)((fraglimit.value) + 0.5f))));
					WRITE_BYTE(0);
					WRITE_STRING("");
				MESSAGE_END();
			}
			else
			{
				MESSAGE_BEGIN(MSG_ALL, gmsgObjective);
					if (g_GameMode == GAME_FFA)
						WRITE_STRING("#O_FragEm");
					else if (g_GameMode == GAME_SNOWBALL)
						WRITE_STRING("#O_SnowballEm");
					WRITE_STRING("#O_NoLimit");
					WRITE_BYTE(0);
					WRITE_STRING("");
				MESSAGE_END();
			}

			ALERT(at_console, "m_fShowFrags has changed!\n");
			m_fShowFrags = fraglimit.value;
		}
	}

	last_frags = frags_remaining;
	last_time  = time_remaining;

#ifdef _DEBUG
	if (NUMBER_OF_ENTITIES() > 1024)
		ALERT(at_console, "NUMBER_OF_ENTITIES(): %d | gpGlobals->maxEntities: %d\n", NUMBER_OF_ENTITIES(), gpGlobals->maxEntities);
#endif
}

// ---------------------------------------------------------------------------
// Early vote close. Once every eligible human (RTVIsEligibleHumanVoter) has a
// full ballot in the open vote, it closes VOTE_EARLY_CLOSE_DELAY seconds after
// the last vote was cast, or at its normal end if that comes first. Revising a
// vote counts as casting one. Applies to every RTV vote and every end-of-game
// vote phase. Bots are ignored (they vote when a panel opens), and a vote with
// no eligible humans runs its full length.
//
// Idle close: with VOTE_IDLE_CLOSE_MIN_VOTERS or more eligible humans, one
// holdout does not hold the vote for everyone. Once all but one have a full
// ballot, the vote closes mp_voteidleclose seconds after the last vote cast
// (0 turns this off). A holdout who is still picking rows stamps
// m_fLastVoteCastTime too, so an active voter is never cut off mid-ballot.
// ---------------------------------------------------------------------------

#define VOTE_EARLY_CLOSE_DELAY 2.0f
#define VOTE_IDLE_CLOSE_MIN_VOTERS 3 // a 1v1 always waits for both players

enum vote_ballot_e
{
	VOTE_BALLOT_SINGLE = 0,      // one pick in m_iVoteCount (gameplay, mutator, map)
	VOTE_BALLOT_GAMEOPTIONS,     // every active row in m_iGameOptionsVotes
	VOTE_BALLOT_SERVEROPTIONS,   // every active row in m_iServerOptionsVotes
	VOTE_BALLOT_BOTOPTIONS       // every active row in m_iBotOptionsVotes
};

static BOOL BallotRowsVoted( const int *rowVotes, int rowCount )
{
	if ( rowCount <= 0 )
		return FALSE;
	for ( int k = 0; k < rowCount; k++ )
	{
		if ( rowVotes[k] < 0 )
			return FALSE;
	}
	return TRUE;
}

// Returns the number of eligible human voters; *pVoted gets how many of them
// have a full ballot in the open vote.
int CHalfLifeMultiplay::CountEligibleVoters( int ballot, int *pVoted )
{
	int eligible = 0;
	int votedCount = 0;

	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if ( !RTVIsEligibleHumanVoter( pPlayer ) )
			continue;

		eligible++;
		int idx = i - 1;
		BOOL voted = FALSE;
		switch ( ballot )
		{
		case VOTE_BALLOT_SINGLE:
			voted = ( m_iVoteCount[idx] >= 1 ) ? TRUE : FALSE;
			break;
		case VOTE_BALLOT_GAMEOPTIONS:
			voted = BallotRowsVoted( m_iGameOptionsVotes[idx], m_iActiveGameOptionsCount );
			break;
		case VOTE_BALLOT_SERVEROPTIONS:
			voted = BallotRowsVoted( m_iServerOptionsVotes[idx], m_iActiveServerOptionsCount );
			break;
		case VOTE_BALLOT_BOTOPTIONS:
			voted = BallotRowsVoted( m_iBotOptionsVotes[idx], m_iActiveBotOptionsCount );
			break;
		}
		if ( voted )
			votedCount++;
	}

	if ( pVoted )
		*pVoted = votedCount;
	return eligible;
}

// Returns when the open vote with this ballot and nominal end should close.
float CHalfLifeMultiplay::VoteEarlyCloseTime( int ballot, float nominalEnd )
{
	// Bots vote a few seconds after the panel opens; wait for them too.
	if ( BotVotesPending() )
		return nominalEnd;

	int voted = 0;
	int eligible = CountEligibleVoters( ballot, &voted );
	if ( eligible <= 0 )
		return nominalEnd;

	if ( voted >= eligible )
	{
		float closeAt = m_fLastVoteCastTime + VOTE_EARLY_CLOSE_DELAY;
		if ( closeAt >= nominalEnd )
			return nominalEnd;

		// Announce once per vote window, and only when it saves real time.
		if ( fabs( m_fEarlyCloseNoticeEnd - nominalEnd ) > 0.01f )
		{
			m_fEarlyCloseNoticeEnd = nominalEnd;
			if ( nominalEnd - closeAt >= 1.0f )
				UTIL_ClientPrintAll( HUD_PRINTTALK, "#CI_Vote_AllVotesAreIn" );
		}

		return closeAt;
	}

	// Idle close: everyone but one holdout has voted. Ballots are reset when
	// the vote opens, so at least two votes landed in this window and
	// m_fLastVoteCastTime belongs to it.
	int idleDelay = (int)voteidleclose.value;
	if ( idleDelay <= 0 || eligible < VOTE_IDLE_CLOSE_MIN_VOTERS || voted != eligible - 1 )
		return nominalEnd;

	float closeAt = m_fLastVoteCastTime + idleDelay;
	if ( closeAt >= nominalEnd )
		return nominalEnd;

	if ( fabs( m_fIdleCloseNoticeEnd - nominalEnd ) > 0.01f )
	{
		m_fIdleCloseNoticeEnd = nominalEnd;
		if ( nominalEnd - closeAt >= 1.0f )
			UTIL_ClientPrintAll( HUD_PRINTTALK, "#CI_Vote_IdleClose", UTIL_dtos1( idleDelay ) );
	}

	return closeAt;
}

// Pulls an open RTV vote's end time in to now when it is due to close early,
// so its Check*RTV() tallies this frame. voteEnd is that RTV's m_f*VoteTime.
void CHalfLifeMultiplay::EarlyCloseRTVWindow( float &voteEnd, int ballot )
{
	if ( voteEnd <= gpGlobals->time )
		return; // not open, or already closing this frame

	if ( gpGlobals->time < VoteEarlyCloseTime( ballot, voteEnd ) )
		return;

	voteEnd = gpGlobals->time;
	RTVGateVoteClosedEarly( voteEnd );
}

void CHalfLifeMultiplay::CheckRTVVoteEarlyClose( void )
{
	EarlyCloseRTVWindow( m_fGameplayVoteTime, VOTE_BALLOT_SINGLE );
	EarlyCloseRTVWindow( m_fMapVoteTime, VOTE_BALLOT_SINGLE );
	EarlyCloseRTVWindow( m_fMutatorVoteTime, VOTE_BALLOT_SINGLE );
	EarlyCloseRTVWindow( m_fGameOptionsVoteTime, VOTE_BALLOT_GAMEOPTIONS );
	EarlyCloseRTVWindow( m_fServerOptionsVoteTime, VOTE_BALLOT_SERVEROPTIONS );
	EarlyCloseRTVWindow( m_fBotOptionsVoteTime, VOTE_BALLOT_BOTOPTIONS );
}

/*
==============
CheckIntermissionVoteEarlyClose

End-of-game phase k (1 gameplay, 2 game-options, 3 server-options, 4 mutator,
5 map) ends at the same time the "vote ended" checks in Think() use:
  m_flIntermissionEndTime - mp_chattime - (timeLeft - voting*k - gap*k)
Closing early cuts the remaining time from the whole schedule, so the current
phase ends this frame and the VOTE_TRANSITION_TIME gaps, later phases and the post-vote
chat time keep their lengths.
==============
*/
void CHalfLifeMultiplay::CheckIntermissionVoteEarlyClose( int timeLeft )
{
	int phase, ballot;
	switch ( m_iVoteUnderway )
	{
	case VOTE_GAMEPLAY_OPEN:      phase = 1; ballot = VOTE_BALLOT_SINGLE; break;
	case VOTE_GAMEOPTIONS_OPEN:   phase = 2; ballot = VOTE_BALLOT_GAMEOPTIONS; break;
	case VOTE_SERVEROPTIONS_OPEN: phase = 3; ballot = VOTE_BALLOT_SERVEROPTIONS; break;
	case VOTE_MUTATORS_OPEN:      phase = 4; ballot = VOTE_BALLOT_SINGLE; break;
	case VOTE_MAPS_OPEN:          phase = 5; ballot = VOTE_BALLOT_SINGLE; break;
	default: return;
	}

	float phaseEnd = m_flIntermissionEndTime - mp_chattime.value - ( timeLeft - ( voting.value * phase ) - ( VOTE_TRANSITION_TIME * phase ) );
	if ( phaseEnd <= gpGlobals->time )
		return;

	if ( gpGlobals->time < VoteEarlyCloseTime( ballot, phaseEnd ) )
		return;

	// The phase-end checks use a strict '<', so land just before now.
	float cut = ( phaseEnd - gpGlobals->time ) + 0.001f;
	m_flIntermissionVoteShift += cut;
	m_flIntermissionEndTime -= cut;
}

/*
==============
VoteThink

Per-frame vote work that must run in every game mode, mid-match and during
intermission: early close of RTV votes, the RTV vote timers, and paced
manifest streaming. Called from Think(); mode Think() overrides that skip the
base Think() mid-match (Teamplay, GunGame) call it directly.
==============
*/
void CHalfLifeMultiplay::VoteThink( void )
{
	ProcessBotVotes();
	CheckRTVVoteEarlyClose();
	CheckMutatorRTV();
	CheckGameplayRTV();
	CheckMapRTV();
	CheckGameOptionsRTV();
	CheckServerOptionsRTV();
	CheckBotOptionsRTV();
	PumpClientManifestSends();
}

/*
==============
SettleOpenRTVVotes

RTV votes are in-match only. GoToIntermission() calls this before it sets up
the end-of-game votes so no RTV vote stays open into intermission, where it
would share ballots and panels with the matching end-of-game phase (and,
with early close, could overlap it). Each open RTV closes and tallies now:
options apply without a map restart, and a winning gameplay/map RTV skips
the end-of-game votes instead of ending the game a second time.
==============
*/
void CHalfLifeMultiplay::SettleOpenRTVVotes( void )
{
	BOOL settled = FALSE;

	if ( m_fGameplayVoteTime > 0 )
	{
		CheckGameplayRTV( TRUE );
		settled = TRUE;
	}
	if ( m_fMapVoteTime > 0 )
	{
		CheckMapRTV( TRUE );
		settled = TRUE;
	}
	if ( m_fMutatorVoteTime > 0 )
	{
		CheckMutatorRTV( TRUE );
		settled = TRUE;
	}
	if ( m_fGameOptionsVoteTime > 0 )
	{
		CheckGameOptionsRTV( TRUE );
		settled = TRUE;
	}
	if ( m_fServerOptionsVoteTime > 0 )
	{
		CheckServerOptionsRTV( TRUE );
		settled = TRUE;
	}
	if ( m_fBotOptionsVoteTime > 0 )
	{
		CheckBotOptionsRTV( TRUE );
		settled = TRUE;
	}

	if ( settled )
		RTVGateVoteClosedEarly( gpGlobals->time );
}

// ---------------------------------------------------------------------------
// Bot voting. Every vote panel (RTV and end-of-game) calls ScheduleBotVotes()
// when it opens; ProcessBotVotes() (VoteThink) then casts each bot's vote like
// a human would: a short random "reading" delay, then for option ballots one
// row at a time with small gaps. Every bot has finished within
// BOT_VOTE_MAX_DELAY of the panel opening. sv_botsvote 0 keeps bots out.
// ---------------------------------------------------------------------------

#define BOT_VOTE_MIN_DELAY 0.75f   // fastest first pick after a panel opens
#define BOT_VOTE_MAX_DELAY 4.5f    // every bot has voted (all rows) by this long after opening
#define BOT_VOTE_ROW_GAP_MIN 0.25f // gap between a bot's picks on an option ballot
#define BOT_VOTE_ROW_GAP_MAX 0.7f
#define BOT_VOTE_CLEAR_CHANCE 5    // percent of mutator votes a bot spends on CLEAR

static BOOL IsVotingBot( CBasePlayer *pPlayer )
{
	return ( pPlayer && FBitSet( pPlayer->pev->flags, FL_FAKECLIENT ) && !pPlayer->HasDisconnected ) ? TRUE : FALSE;
}

// TRUE while the vote this kind belongs to is still taking votes.
BOOL CHalfLifeMultiplay::BotVoteKindOpen( int kind )
{
	float now = gpGlobals->time;
	switch ( kind )
	{
	case BOT_VOTE_GAMEPLAY:      return m_iVoteUnderway == VOTE_GAMEPLAY_OPEN || m_fGameplayVoteTime > now;
	case BOT_VOTE_MAP:           return m_iVoteUnderway == VOTE_MAPS_OPEN || m_fMapVoteTime > now;
	case BOT_VOTE_MUTATOR:       return m_iVoteUnderway == VOTE_MUTATORS_OPEN || m_fMutatorVoteTime > now;
	case BOT_VOTE_GAMEOPTIONS:   return m_iVoteUnderway == VOTE_GAMEOPTIONS_OPEN || m_fGameOptionsVoteTime > now;
	case BOT_VOTE_SERVEROPTIONS: return m_iVoteUnderway == VOTE_SERVEROPTIONS_OPEN || m_fServerOptionsVoteTime > now;
	case BOT_VOTE_BOTOPTIONS:    return m_fBotOptionsVoteTime > now;
	}
	return FALSE;
}

void CHalfLifeMultiplay::ScheduleBotVotes( int kind )
{
	m_iBotVoteKind = BOT_VOTE_NONE;
	memset( m_fBotVoteNext, 0, sizeof(m_fBotVoteNext) );
	memset( m_iBotVoteRow, 0, sizeof(m_iBotVoteRow) );

	if ( botsvote.value <= 0 || kind == BOT_VOTE_NONE )
		return;

	// Keep short RTV windows (mp_voting < 9) votable: finish within half the window.
	float maxDelay = BOT_VOTE_MAX_DELAY;
	if ( maxDelay > voting.value * 0.5f )
		maxDelay = voting.value * 0.5f;
	if ( maxDelay < 0.5f )
		maxDelay = 0.5f;
	float minDelay = BOT_VOTE_MIN_DELAY;
	if ( minDelay > maxDelay * 0.5f )
		minDelay = maxDelay * 0.5f;

	m_fBotVoteDeadline = gpGlobals->time + maxDelay;

	BOOL anyBot = FALSE;
	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		if ( !IsVotingBot( (CBasePlayer *)UTIL_PlayerByIndex( i ) ) )
			continue;

		// Average of two rolls: most bots pick mid-window, a few are quick or slow.
		float spread = ( RANDOM_FLOAT( 0, 1 ) + RANDOM_FLOAT( 0, 1 ) ) * 0.5f;
		m_fBotVoteNext[i - 1] = gpGlobals->time + minDelay + ( maxDelay - minDelay ) * spread;
		anyBot = TRUE;
	}

	if ( anyBot )
		m_iBotVoteKind = kind;
}

BOOL CHalfLifeMultiplay::BotVotesPending( void )
{
	if ( m_iBotVoteKind == BOT_VOTE_NONE || botsvote.value <= 0 || !BotVoteKindOpen( m_iBotVoteKind ) )
		return FALSE;

	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		if ( m_fBotVoteNext[i - 1] > 0 && IsVotingBot( (CBasePlayer *)UTIL_PlayerByIndex( i ) ) )
			return TRUE;
	}
	return FALSE;
}

void CHalfLifeMultiplay::ProcessBotVotes( void )
{
	if ( m_iBotVoteKind == BOT_VOTE_NONE )
		return;

	// The vote closed (or bots were switched off): drop whatever is left.
	if ( botsvote.value <= 0 || !BotVoteKindOpen( m_iBotVoteKind ) )
	{
		m_iBotVoteKind = BOT_VOTE_NONE;
		memset( m_fBotVoteNext, 0, sizeof(m_fBotVoteNext) );
		return;
	}

	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		int idx = i - 1;
		if ( m_fBotVoteNext[idx] <= 0 || m_fBotVoteNext[idx] > gpGlobals->time )
			continue;

		CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if ( !IsVotingBot( pPlayer ) )
		{
			m_fBotVoteNext[idx] = 0;
			continue;
		}

		if ( m_iBotVoteKind == BOT_VOTE_GAMEPLAY || m_iBotVoteKind == BOT_VOTE_MAP || m_iBotVoteKind == BOT_VOTE_MUTATOR )
		{
			// Single pick; same choice ranges as a human's panel (last id is RANDOM).
			int pick;
			if ( m_iBotVoteKind == BOT_VOTE_GAMEPLAY )
				pick = RANDOM_LONG( 1, TOTAL_GAME_MODES + 2 );
			else if ( m_iBotVoteKind == BOT_VOTE_MAP )
				pick = RANDOM_LONG( 1, ( g_iServerMapCount > 0 ? g_iServerMapCount : 1 ) + 1 );
			else if ( RANDOM_LONG( 1, 100 ) <= BOT_VOTE_CLEAR_CHANCE )
				pick = MUTATOR_VOTE_CLEAR;
			else
				pick = RandomizeMutator(); // a real mutator the current mode allows

			pPlayer->m_fVoteCoolDown = 0;
			::Vote( pPlayer, pick );
			m_fBotVoteNext[idx] = 0;
			continue;
		}

		// Option ballots: vote rows in order. Rows due after the deadline are
		// all cast on the deadline so the bot is never later than that.
		int *votes;
		const int *active;
		int rowCount, msgType;
		switch ( m_iBotVoteKind )
		{
		case BOT_VOTE_GAMEOPTIONS:
			votes = m_iGameOptionsVotes[idx]; active = m_iActiveGameOptions;
			rowCount = m_iActiveGameOptionsCount; msgType = gmsgVOptFor;
			break;
		case BOT_VOTE_SERVEROPTIONS:
			votes = m_iServerOptionsVotes[idx]; active = m_iActiveServerOptions;
			rowCount = m_iActiveServerOptionsCount; msgType = gmsgSOptFor;
			break;
		default: // BOT_VOTE_BOTOPTIONS
			votes = m_iBotOptionsVotes[idx]; active = m_iActiveBotOptions;
			rowCount = m_iActiveBotOptionsCount; msgType = gmsgBOptFor;
			break;
		}

		while ( m_fBotVoteNext[idx] > 0 && m_fBotVoteNext[idx] <= gpGlobals->time )
		{
			int row = m_iBotVoteRow[idx];
			if ( row >= rowCount )
			{
				m_fBotVoteNext[idx] = 0;
				break;
			}

			int realIdx = active[row];
			int numOpts;
			if ( m_iBotVoteKind == BOT_VOTE_GAMEOPTIONS )
				numOpts = ( realIdx >= 0 && realIdx < g_iGameOptionsCount ) ? g_GameOptions[realIdx].numOptions : 0;
			else if ( m_iBotVoteKind == BOT_VOTE_SERVEROPTIONS )
				numOpts = ( realIdx >= 0 && realIdx < g_iServerOptionsCount ) ? g_ServerOptions[realIdx].numOptions : 0;
			else
				numOpts = ( realIdx >= 0 && realIdx < g_iBotOptionsCount ) ? g_BotOptions[realIdx].numOptions : 0;

			if ( numOpts >= 2 )
			{
				int pick = RANDOM_LONG( 0, numOpts - 1 );
				votes[row] = pick;
				m_fLastVoteCastTime = gpGlobals->time;

				// Mirror to every client's live tally, as VoteOption() does for humans.
				MESSAGE_BEGIN( MSG_ALL, msgType );
					WRITE_BYTE( i );         // client index, 1-based
					WRITE_BYTE( row + 1 );   // item, 1-based
					WRITE_BYTE( pick + 1 );  // option, 1-based
				MESSAGE_END();
			}

			m_iBotVoteRow[idx] = row + 1;
			if ( row + 1 >= rowCount )
			{
				m_fBotVoteNext[idx] = 0;
				break;
			}

			float next = gpGlobals->time + RANDOM_FLOAT( BOT_VOTE_ROW_GAP_MIN, BOT_VOTE_ROW_GAP_MAX );
			if ( next > m_fBotVoteDeadline )
				next = ( m_fBotVoteDeadline > gpGlobals->time ) ? m_fBotVoteDeadline : gpGlobals->time;
			m_fBotVoteNext[idx] = next;
		}
	}
}

void CHalfLifeMultiplay::CheckMutatorRTV( BOOL forceClose )
{
	if ( m_fMutatorVoteTime )
	{
		for (int i = 1; i <= gpGlobals->maxClients; i++)
		{
			CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if (pPlayer && !FBitSet(pPlayer->pev->flags, FL_FAKECLIENT) && !pPlayer->HasDisconnected &&
				(pPlayer->m_fVoteCoolDown && (pPlayer->m_fVoteCoolDown + 1 <= gpGlobals->time)))
			{
				MESSAGE_BEGIN(MSG_ONE, gmsgVoteMutator, NULL, pPlayer->edict());
					WRITE_BYTE(0);
				MESSAGE_END();
				pPlayer->m_fVoteCoolDown = 0;
			}
		}

		if ( forceClose || m_fMutatorVoteTime <= gpGlobals->time )
		{
			MESSAGE_BEGIN(MSG_ALL, gmsgVoteMutator);
				WRITE_BYTE(0);
			MESSAGE_END();

			MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
				WRITE_BYTE( CLIENT_SOUND_EBELL );
			MESSAGE_END();

			mutator_vote_tally_t tally = TallyMutatorVotes(m_iVoteCount);
			int first = tally.first, second = tally.second, third = tally.third;
			int fIndex = tally.fIndex, sIndex = tally.sIndex, tIndex = tally.tIndex;

			memset(m_iVoteCount, -1, sizeof(m_iVoteCount));

			const int kRandomIndex = MUTATOR_VOTE_RANDOM - 1;
			const int kInstantIndex = MUTATOR_VOTE_INSTANT - 1;

			if (tally.clearWins)
			{
				// VoteForMutator() already cleared the running mutators; keep it that way.
				CVAR_SET_STRING("sv_instantmutators", "0");
				SERVER_COMMAND("sv_mutatorlist \"\"\n");
				UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_ClearWinsWithVotes2", UTIL_dtos1(tally.clearVotes));
			}
			else if (first < 0 && second < 0 && third < 0)
			{
				UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_NotEnoughVotesReceived2");
				CVAR_SET_STRING("sv_instantmutators", "0");
			}
			else
			{
				if (fIndex == kRandomIndex /*random*/)
				{
					UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_RandomizingMutatorMode1");
					fIndex = RandomizeMutator() - 1;
				}

				if (sIndex == kRandomIndex /*random*/)
				{
					UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_RandomizingMutatorMode2");
					sIndex = RandomizeMutator() - 1;
				}

				if (tIndex == kRandomIndex /*random*/)
				{
					UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_RandomizingMutatorMode3");
					tIndex = RandomizeMutator() - 1;
				}

				const BOOL instantEnabled = (fIndex == kInstantIndex) || (sIndex == kInstantIndex) || (tIndex == kInstantIndex);
				CVAR_SET_STRING("sv_instantmutators", instantEnabled ? "1" : "0");
				// forceClose: the match is ending, so don't fire an instant mutator now.
				if (instantEnabled && !forceClose)
					g_pGameRules->AddInstantMutator();

				int chosen[3];
				int chosenCount = 0;
				int top[3] = { fIndex, sIndex, tIndex };
				for ( int n = 0; n < 3; n++ )
				{
					if ( top[n] >= 0 && top[n] < MAX_MUTATORS )
						chosen[chosenCount++] = top[n];
				}

				ALERT(at_aiconsole, "fIndex=%d, sIndex=%d, tIndex=%d\n", fIndex, sIndex, tIndex);

				if (chosenCount >= 3)
				{
					UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_AndAreTheNew", g_szMutators[chosen[0]], g_szMutators[chosen[1]], g_szMutators[chosen[2]]);
					SERVER_COMMAND(UTIL_VarArgs("sv_mutatorlist \"%s 0;%s 0;%s 0\"\n",
						g_szMutators[chosen[0]], g_szMutators[chosen[1]], g_szMutators[chosen[2]]));
				}
				else if (chosenCount == 2)
				{
					UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_AndAreTheNew2", g_szMutators[chosen[0]], g_szMutators[chosen[1]]);
					SERVER_COMMAND(UTIL_VarArgs("sv_mutatorlist \"%s 0;%s 0\"\n",
						g_szMutators[chosen[0]], g_szMutators[chosen[1]]));
				}
				else if (chosenCount == 1)
				{
					UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_IsTheNewMutator", g_szMutators[chosen[0]]);
					SERVER_COMMAND(UTIL_VarArgs("sv_mutatorlist \"%s 0\"\n", g_szMutators[chosen[0]]));
				}
				else
				{
					SERVER_COMMAND("sv_mutatorlist \"\"\n");
					if (!instantEnabled)
						UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_NoMutatorSelected");
				}

				if (instantEnabled)
					UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_InstantMutatorsEnabled");
			}

			m_fMutatorVoteTime = 0;
		}
	}
}

void CHalfLifeMultiplay::CheckGameplayRTV( BOOL forceClose )
{
	if ( m_fGameplayVoteTime <= 0 )
		return;
	if ( !forceClose && gpGlobals->time < m_fGameplayVoteTime )
		return;

	// Cleared before the tally: a winning vote ends the game, and
	// GoToIntermission() settles any RTV that still looks open.
	m_fGameplayVoteTime = 0;

	MESSAGE_BEGIN(MSG_ALL, gmsgVoteGameplay);
		WRITE_BYTE(0);
	MESSAGE_END();

	int vote[TOTAL_GAME_MODES + 2]; // +1 random slot
	memset(vote, 0, sizeof(vote));

	for (int j = 1; j <= gpGlobals->maxClients; j++)
	{
		int gameIndex = g_pGameRules->m_iVoteCount[j-1];
		if ((gameIndex-1) >= GAME_FFA && (gameIndex-1) <= TOTAL_GAME_MODES + 1 /*random*/)
			vote[gameIndex-1]++;
	}

	int highest = -9999;
	int gameIndex = GAME_FFA;
	for (int i = 0; i <= TOTAL_GAME_MODES + 1 /*random*/; i++)
	{
		if (highest <= vote[i])
		{
			if (highest == vote[i])
			{
				if (RANDOM_LONG(0, 1))
					gameIndex = i;
			}
			else
			{
				highest = vote[i];
				gameIndex = i;
			}
		}
	}

	memset(m_iVoteCount, -1, sizeof(m_iVoteCount));

	if (highest <= 0)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_NotEnoughVotesReceived4");
	}
	else
	{
		if (gameIndex == TOTAL_GAME_MODES + 1 /*random*/)
		{
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_RandomizingGameplayMode");
			gameIndex = RANDOM_LONG(GAME_FFA, TOTAL_GAME_MODES);
		}

		m_iElectedGameMode = gameIndex;

		if (gameIndex == GAME_TEAMPLAY)
		{
			SERVER_COMMAND("mp_gamemode teamplay\n"); // by name: CWorld::SetGameMode reads "0" as GAME_FFA and resets mp_teamplay
			SERVER_COMMAND("mp_teamplay 1\n");
		}
		else
		{
			SERVER_COMMAND("mp_teamplay 0\n");
			SERVER_COMMAND(UTIL_VarArgs("mp_gamemode %s\n", szGameModeList[gameIndex]));
		}

		UTIL_ClientPrintAll(HUD_PRINTTALK,
			"#CI_Vote_RtvSuccessGameplayMode", gamePlayModes[gameIndex]);
		m_bSkipIntermissionVoting = TRUE;
		if ( !forceClose ) // forceClose: GoToIntermission() is already ending the game
			EndMultiplayerGame();
	}

	MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
		WRITE_BYTE( CLIENT_SOUND_EBELL );
	MESSAGE_END();
}

void CHalfLifeMultiplay::CheckMapRTV( BOOL forceClose )
{
	if ( m_fMapVoteTime <= 0 )
		return;
	if ( !forceClose && gpGlobals->time < m_fMapVoteTime )
		return;

	// Cleared before the tally: a winning vote ends the game, and
	// GoToIntermission() settles any RTV that still looks open.
	m_fMapVoteTime = 0;

	MESSAGE_BEGIN(MSG_ALL, gmsgVoteMap);
		WRITE_BYTE(0);
	MESSAGE_END();

	int slots = g_iServerMapCount + 1; // +1 random
	int vote[MAX_SERVER_MAPS + 1];
	memset(vote, 0, sizeof(vote));

	for (int j = 1; j <= gpGlobals->maxClients; j++)
	{
		int mapIndex = g_pGameRules->m_iVoteCount[j-1];
		if ((mapIndex-1) >= 0 && (mapIndex-1) < slots)
			vote[mapIndex-1]++;
	}

	int highest = -9999;
	int mapIndex = 0;
	for (int i = 0; i < slots; i++)
	{
		if (highest <= vote[i])
		{
			if (highest == vote[i])
			{
				if (RANDOM_LONG(0, 1))
					m_iDecidedMapIndex = mapIndex = i;
			}
			else
			{
				highest = vote[i];
				m_iDecidedMapIndex = mapIndex = i;
			}
		}
	}

	memset(m_iVoteCount, -1, sizeof(m_iVoteCount));

	if (highest <= 0)
	{
		m_iDecidedMapIndex = -1;
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_NotEnoughVotesReceived5");
	}
	else
	{
		if (m_iDecidedMapIndex == g_iServerMapCount /*random*/)
		{
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_RandomizingMap");
			if (g_iServerMapCount > 0)
				m_iDecidedMapIndex = RANDOM_LONG(0, g_iServerMapCount - 1);
			else
				m_iDecidedMapIndex = -1;
		}

		if (m_iDecidedMapIndex >= 0 && m_iDecidedMapIndex < g_iServerMapCount)
		{
			UTIL_ClientPrintAll(HUD_PRINTTALK,
				"#CI_Vote_RtvSuccessMapChanging", g_szServerMaps[m_iDecidedMapIndex]);
			m_bSkipIntermissionVoting = TRUE;
			if ( !forceClose ) // forceClose: GoToIntermission() is already ending the game
				EndMultiplayerGame();
		}
	}

	MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
		WRITE_BYTE( CLIENT_SOUND_EBELL );
	MESSAGE_END();
}

void CHalfLifeMultiplay::VoteForGameplayRTV( void )
{
	if (m_fGameplayVoteTime > gpGlobals->time)
		return;

	m_iElectedGameMode = -1;
	memset(m_iVoteCount, -1, sizeof(m_iVoteCount));

	MESSAGE_BEGIN( MSG_ALL, gmsgVoteGameplay );
		WRITE_BYTE(voting.value);
	MESSAGE_END();
	MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
		WRITE_BYTE(CLIENT_SOUND_VOTEGAME);
	MESSAGE_END();

	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if (pPlayer && !pPlayer->HasDisconnected)
			pPlayer->m_fVoteCoolDown = 0;
	}

	m_fGameplayVoteTime = gpGlobals->time + voting.value;
	ScheduleBotVotes(BOT_VOTE_GAMEPLAY);
}

void CHalfLifeMultiplay::VoteForMapRTV( void )
{
	if (m_fMapVoteTime > gpGlobals->time)
		return;

	EnsureServerMapList();
	if (g_iServerMapCount <= 0)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Vote_NoMapsAvailableTo");
		return;
	}

	memset(m_iVoteCount, -1, sizeof(m_iVoteCount));

	int modeForVote = ( m_iElectedGameMode >= 0 ) ? m_iElectedGameMode : g_GameMode;
	if ( modeForVote < 0 ) modeForVote = GAME_FFA;
	if ( modeForVote > TOTAL_GAME_MODES ) modeForVote = TOTAL_GAME_MODES;

	MESSAGE_BEGIN(MSG_ALL, gmsgVoteMap);
		WRITE_BYTE(voting.value);
		WRITE_BYTE(modeForVote);
	MESSAGE_END();
	MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
		WRITE_BYTE(CLIENT_SOUND_VOTEMAP);
	MESSAGE_END();

	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if (pPlayer && !pPlayer->HasDisconnected)
			pPlayer->m_fVoteCoolDown = 0;
	}

	m_fMapVoteTime = gpGlobals->time + voting.value;
	ScheduleBotVotes(BOT_VOTE_MAP);
}

void CHalfLifeMultiplay::VoteForMutator( void )
{
	if (m_fMutatorVoteTime > gpGlobals->time)
		return;
	int modeForVote = g_GameMode;
	if ( modeForVote < 0 ) modeForVote = GAME_FFA;
	if ( modeForVote > TOTAL_GAME_MODES ) modeForVote = TOTAL_GAME_MODES;

	SERVER_COMMAND("sv_addmutator \"clear\"\n");
	CVAR_SET_STRING("sv_instantmutators", "0");
	memset(m_iVoteCount, -1, sizeof(m_iVoteCount));

	MESSAGE_BEGIN( MSG_ALL, gmsgVoteMutator );
		WRITE_BYTE(voting.value);
		WRITE_BYTE(modeForVote);
	MESSAGE_END();
	MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
		WRITE_BYTE(CLIENT_SOUND_VOTEMUTATOR);
	MESSAGE_END();

	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if (pPlayer && !pPlayer->HasDisconnected)
			pPlayer->m_fVoteCoolDown = 0;
	}

	m_fMutatorVoteTime = gpGlobals->time + voting.value;
	ScheduleBotVotes(BOT_VOTE_MUTATOR);
}

int CHalfLifeMultiplay::CheckClients( void )
{
	int clients = 0;

	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		m_iPlayersInArena[i-1] = 0;

		CBasePlayer *plr = (CBasePlayer *)UTIL_PlayerByIndex( i );
		// Limbo gating: only count players who have committed to play. Limbo (menu open)
		// and Chose-Spectate players are not eligible for round admission.
		if ( plr && plr->IsPlayer() && plr->IsCommittedToPlay() )
		{
#ifdef _DEBUG
			ALERT(at_aiconsole, "%s[%d] is accounted for\n", STRING(plr->pev->netname), i);
#endif
			clients++;
			plr->IsInArena = FALSE;
			plr->IsArmoredMan = FALSE;
			plr->pev->fuser4 = 0;
			plr->m_flForceToObserverTime = 0;
			m_iPlayersInArena[clients-1] = i;
		}
	}

	return clients;
}

void CHalfLifeMultiplay::InsertClientsIntoArena(float fragcount)
{
	m_iPlayersInGame = 0;

	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *plr = (CBasePlayer *)UTIL_PlayerByIndex( i );

		// Limbo gating: only admit committed players. Limbo + Chose-Spectate stay observers.
		if ( plr && plr->IsPlayer() && plr->IsCommittedToPlay() )
		{ 
			// Joining spectators do not get game mode message.
			UpdateGameMode( plr );

			// Must be all, to reset frags.
			MESSAGE_BEGIN(MSG_ALL, gmsgScoreInfo);
				WRITE_BYTE( ENTINDEX(plr->edict()) );
				WRITE_SHORT( plr->pev->frags = fragcount );
				WRITE_SHORT( plr->m_iDeaths = 0 );
				if (g_GameMode == GAME_TEAMPLAY)
					WRITE_SHORT( plr->m_iAssists );
				else if (g_GameMode == GAME_GUNGAME )
					WRITE_SHORT( plr->m_iRoundWins + 1 );
				else
					WRITE_SHORT( plr->m_iRoundWins );
				WRITE_SHORT( GetTeamIndex( plr->m_szTeamName ) + 1 );
			MESSAGE_END();
			plr->m_iAssists = 0;

			if (!FBitSet(plr->pev->flags, FL_FAKECLIENT))
			{
				MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, gmsgObjective, NULL, plr->edict() );
					WRITE_STRING("");
					WRITE_STRING("");
					WRITE_BYTE(0);
					WRITE_STRING("");
				MESSAGE_END();
			}

			plr->IsInArena = TRUE;
			plr->ExitObserver();
			plr->m_iRoundPlays++;
			m_iPlayersInGame++;
		}
	}
}

BOOL CHalfLifeMultiplay::HasGameTimerExpired( void )
{
	g_engfuncs.pfnCvar_DirectSet(&roundtimeleft, UTIL_VarArgs( "%i", int(m_flRoundTimeLimit) - int(gpGlobals->time)));

	if ( !_30secwarning && (m_flRoundTimeLimit - 30) < gpGlobals->time )
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_SecondWarning", "30");
		_30secwarning = TRUE;
	}
	else if ( !_15secwarning && (m_flRoundTimeLimit - 15) < gpGlobals->time )
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_SecondWarning", "15");
		_15secwarning = TRUE;
	}
	else if ( !_3secwarning && (m_flRoundTimeLimit - 3) < gpGlobals->time )
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_SecondWarning", "3");
		_3secwarning = TRUE;
	}

	return m_flRoundTimeLimit < gpGlobals->time;
}

void CHalfLifeMultiplay::SetRoundLimits( void )
{
	//enforce a timelimit if given proper value
	if ( roundtimelimit.value > 0 )
	{
		m_flRoundTimeLimit = gpGlobals->time + (roundtimelimit.value * 60.0);

		MESSAGE_BEGIN(MSG_ALL, gmsgShowTimer);
			WRITE_BYTE(1);
		MESSAGE_END();

		MESSAGE_BEGIN(MSG_ALL, gmsgRoundTime);
			WRITE_SHORT(roundtimelimit.value * 60.0);
		MESSAGE_END();
	}

	_30secwarning	= FALSE;
	_15secwarning	= FALSE;
	_3secwarning	= FALSE;
}

void CHalfLifeMultiplay::CheckRounds( void )
{
	if ( CVAR_GET_FLOAT("mp_roundlimit") > 0 )
	{
#ifdef _DEBUG
		//ALERT( at_notice, UTIL_VarArgs("SuccessfulRounds = %i\n", m_iSuccessfulRounds ));
#endif
		if ( m_iSuccessfulRounds >= CVAR_GET_FLOAT("mp_roundlimit") )
			GoToIntermission();
	}
}

void CHalfLifeMultiplay::RemoveAndFillItems( void )
{
	const char *pRemoveThese[] =
	{
		"monster_satchel",
		"monster_tripmine",
		"monster_proxmine",
		"monster_chumtoad",
		"monster_snark",
		"monster_barrel",
		"monster_sentry",
		"nuke_rocket",
		"rpg_rocket",
		"freezegrenade",
		"napalm_pool",
		"grenade",
		"gib",
		"weaponbox",
		"rune_frag",
		"rune_haste",
		"rune_vampire",
		"rune_protect",
		"rune_regen",
		"rune_gravity",
		"rune_cloak",
		"rune_strength",
		"disc",
		"hornet",
		"monster_goldenplayer",
	};

	CBaseEntity *pEntity = NULL;
	for (int itemIndex = 0; itemIndex < ARRAYSIZE(pRemoveThese); itemIndex++)
	{
		while ((pEntity = UTIL_FindEntityByClassname(pEntity, pRemoveThese[itemIndex])) != NULL)
		{			
			// Clean up tripmine beam before removal
			if (strcmp(pRemoveThese[itemIndex], "monster_tripmine") == 0)
			{
				((CTripmineGrenade *)pEntity)->SetThink( &CTripmineGrenade::SUB_Remove );
				((CTripmineGrenade *)pEntity)->KillBeam();
				((CTripmineGrenade *)pEntity)->pev->nextthink = gpGlobals->time + 0.1;
			}
			else if (strcmp(pRemoveThese[itemIndex], "monster_proxmine") == 0)
			{
				((CProxMine *)pEntity)->SetThink( &CProxMine::SUB_Remove );
				((CProxMine *)pEntity)->KillIndicator();
				((CProxMine *)pEntity)->pev->nextthink = gpGlobals->time + 0.1;
			}
			else
			{
				UTIL_Remove(pEntity);
			}
		}
	}

	// Insurrection grunts would otherwise camp the spawn points into the next round.
	edict_t *pInsurgent = FIND_ENTITY_BY_STRING(NULL, "message", INSURRECTION_TAG);
	while (!FNullEnt(pInsurgent))
	{
		UTIL_Remove(CBaseEntity::Instance(pInsurgent));
		pInsurgent = FIND_ENTITY_BY_STRING(pInsurgent, "message", INSURRECTION_TAG);
	}

	const char *pRechargeThese[] =
	{
		"func_recharge",
		"func_healthcharger",
	};

	pEntity = NULL;
	for (int itemIndex = 0; itemIndex < ARRAYSIZE(pRechargeThese); itemIndex++)
	{
		while ((pEntity = UTIL_FindEntityByClassname(pEntity, pRechargeThese[itemIndex])) != NULL)
		{
			pEntity->OverrideReset();
		}
	}
}

void CHalfLifeMultiplay::SuckToSpectator( CBasePlayer *pPlayer )
{
	if ( pPlayer && pPlayer->IsPlayer() && !pPlayer->IsSpectator() && !pPlayer->HasDisconnected )
	{
		strcpy(pPlayer->m_szTeamName, "");
		MESSAGE_BEGIN( MSG_ALL, gmsgTeamInfo );
			WRITE_BYTE( ENTINDEX(pPlayer->edict()) );
			WRITE_STRING( pPlayer->m_szTeamName );
		MESSAGE_END();
		MESSAGE_BEGIN( MSG_ALL, gmsgScoreInfo );
			WRITE_BYTE( ENTINDEX(pPlayer->edict()) );
			WRITE_SHORT( pPlayer->pev->frags = 0 );
			WRITE_SHORT( pPlayer->m_iDeaths = 0 );
			if (g_GameMode == GAME_TEAMPLAY)
				WRITE_SHORT( pPlayer->m_iAssists );
			else if (g_GameMode == GAME_GUNGAME )
				WRITE_SHORT( pPlayer->m_iRoundWins + 1 );
			else
				WRITE_SHORT( pPlayer->m_iRoundWins );
			WRITE_SHORT( 0 );
		MESSAGE_END();

		// If is in middle of the game, reset observer
		pPlayer->m_iObserverLastMode = OBS_ROAMING;
		edict_t *pentSpawnSpot = g_pGameRules->GetPlayerSpawnSpot( pPlayer );
		pPlayer->StartObserver(pentSpawnSpot->v.origin, VARS(pentSpawnSpot)->angles);
	}
}

void CHalfLifeMultiplay::SuckAllToSpectator( void )
{
	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex( i );

		SuckToSpectator( pPlayer );

		// Spectator fix if client is in eye of another during round end.
		if (!g_GameInProgress && pPlayer && pPlayer->IsSpectator())
		{
			if (pPlayer->m_iObserverLastMode == OBS_IN_EYE)
			{
				pPlayer->m_iObserverLastMode = OBS_ROAMING;
				pPlayer->Observer_SetMode(OBS_ROAMING);
			}
		}
	}

	if (m_iPlayRoundOver != m_iSuccessfulRounds && m_fWaitForPlayersTime < ((gpGlobals->time + roundwaittime.value) - 1))
	{
		MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
			WRITE_BYTE(CLIENT_SOUND_ROUND_OVER);
		MESSAGE_END();
		m_iPlayRoundOver = m_iSuccessfulRounds;
	}
}

void CHalfLifeMultiplay::DisplayWinnersGoods( CBasePlayer *pPlayer )
{
	//increase his win count
	pPlayer->m_iRoundWins++;

	//animate!
	pPlayer->Celebrate();

	//and display to the world what he does best!
	if (roundlimit.value > 0)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_WonRoundOf", STRING(pPlayer->pev->netname), UTIL_dtos1(m_iSuccessfulRounds+1), UTIL_dtos2((int)roundlimit.value));
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Game_RecordIsFor", STRING(pPlayer->pev->netname), UTIL_dtos1(pPlayer->m_iRoundWins), UTIL_dtos2(pPlayer->m_iRoundPlays), UTIL_VarArgs("%.1f", ((float)pPlayer->m_iRoundWins / (float)pPlayer->m_iRoundPlays) * 100));
	}
	else
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_WonRound", STRING(pPlayer->pev->netname));
}

void CHalfLifeMultiplay::ResetGameMode( void )
{
	g_GameInProgress = FALSE;

	m_iCountDown = 5;
	m_fWaitForPlayersTime = -1;

	_30secwarning = FALSE;
	_15secwarning = FALSE;
	_3secwarning = FALSE;

	m_iSuccessfulRounds = 0;
	m_iPlayRoundOver = 0;
	flUpdateTime = 0;
	m_flRoundTimeLimit = 0;
}

//=========================================================
//=========================================================
BOOL CHalfLifeMultiplay::IsMultiplayer( void )
{
	return TRUE;
}

//=========================================================
//=========================================================
BOOL CHalfLifeMultiplay::IsDeathmatch( void )
{
	return TRUE;
}

//=========================================================
//=========================================================
BOOL CHalfLifeMultiplay::IsCoOp( void )
{
	return gpGlobals->coop;
}

BOOL CHalfLifeMultiplay::IsRoundBased( void )
{
	return FALSE;
}

BOOL CHalfLifeMultiplay::AllowMeleeDrop( void )
{
	return meleedrop.value;
}

float CHalfLifeMultiplay::WeaponMultipler( void )
{
	if (g_pGameRules->MutatorEnabled(MUTATOR_FASTWEAPONS) ||
		g_pGameRules->MutatorEnabled(MUTATOR_SILDENAFIL))
		return 0.33;

	if (g_pGameRules->MutatorEnabled(MUTATOR_SLOWWEAPONS))
		return 3;

	return 1;
}

BOOL CHalfLifeMultiplay::AllowRuneSpawn( const char *szRune )
{
	return TRUE;
}

//=========================================================
//=========================================================
BOOL CHalfLifeMultiplay::FShouldSwitchWeapon( CBasePlayer *pPlayer, CBasePlayerItem *pWeapon )
{
	// Bot patch
	if ( !pWeapon->m_pPlayer ) {
		return FALSE;
	}

	if ( !pWeapon->CanDeploy() )
	{
		// that weapon can't deploy anyway.
		return FALSE;
	}

	if ( !pPlayer->m_pActiveItem )
	{
		// player doesn't have an active item!
		return TRUE;
	}

	if ( !pPlayer->m_pActiveItem->CanHolster() )
	{
		// can't put away the active item.
		return FALSE;
	}

	if ( pPlayer->ShouldWeaponSwitch() && pWeapon->iWeight() > pPlayer->m_pActiveItem->iWeight() )
	{
		return TRUE;
	}

	return FALSE;
}

BOOL CHalfLifeMultiplay :: GetNextBestWeapon( CBasePlayer *pPlayer, CBasePlayerItem *pCurrentWeapon, BOOL dropBox, BOOL explode )
{

	CBasePlayerItem *pCheck;
	CBasePlayerItem *pBest;// this will be used in the event that we don't find a weapon in the same category.
	int iBestWeight;
	int i;

	iBestWeight = -1;// no weapon lower than -1 can be autoswitched to
	pBest = NULL;

	if ( !pCurrentWeapon->CanHolster() )
	{
		// can't put this gun away right now, so can't switch.
		return FALSE;
	}

	if (!dropBox && explode && pPlayer->ShouldWeaponThrow() && 
		((CBasePlayerWeapon *)pCurrentWeapon)->pszAmmo1() != NULL &&
		!(((CBasePlayerWeapon *)pCurrentWeapon)->iFlags() & ITEM_FLAG_LIMITINWORLD))
	{
		((CBasePlayerWeapon *)pCurrentWeapon)->ThrowWeapon(TRUE);
	}

	for ( i = 0 ; i < MAX_ITEM_TYPES ; i++ )
	{
		pCheck = pPlayer->m_rgpPlayerItems[ i ];

		while ( pCheck && pCheck->m_pPlayer == pPlayer )
		{
			if ( pCheck->iWeight() > -1 && pCheck->iWeight() == pCurrentWeapon->iWeight() && pCheck != pCurrentWeapon )
			{
				// this weapon is from the same category. 
				if ( pCheck->CanDeploy() )
				{
					if ( pPlayer->SwitchWeapon( pCheck ) )
					{
						return TRUE;
					}
				}
			}
			else if ( pCheck->iWeight() > iBestWeight && pCheck != pCurrentWeapon )// don't reselect the weapon we're trying to get rid of
			{
				//ALERT ( at_console, "Considering %s\n", STRING( pCheck->pev->classname ) );
				// we keep updating the 'best' weapon just in case we can't find a weapon of the same weight
				// that the player was using. This will end up leaving the player with his heaviest-weighted 
				// weapon. 
				if ( pCheck->CanDeploy() )
				{
					// if this weapon is useable, flag it as the best
					iBestWeight = pCheck->iWeight();
					pBest = pCheck;
				}
			}

			pCheck = pCheck->m_pNext;
		}
	}

	// if we make it here, we've checked all the weapons and found no useable 
	// weapon in the same catagory as the current weapon. 
	
	// if pBest is null, we didn't find ANYTHING. Shouldn't be possible- should always 
	// at least get the crowbar, but ya never know.
	if ( !pBest )
	{
		return FALSE;
	}

	pPlayer->SwitchWeapon( pBest );

	return TRUE;
}

//=========================================================
//=========================================================
BOOL CHalfLifeMultiplay :: ClientConnected( edict_t *pEntity, const char *pszName, const char *pszAddress, char szRejectReason[ 128 ] )
{
	if ( pEntity )
	{
		CBasePlayer *pPlayer = (CBasePlayer *)CBaseEntity::Instance( pEntity );
		if ( pPlayer )
		{
			pPlayer->IsInArena = FALSE;
			pPlayer->HasDisconnected = TRUE; // The client is connecting, so set this to true until they have fully connected.
		}

		// Ballots are stored per slot. A client taking over a slot mid-vote must
		// not inherit the previous occupant's votes (tally and early close).
		int idx = ENTINDEX( pEntity );
		if ( idx >= 1 && idx <= 32 )
		{
			m_iVoteCount[idx - 1] = -1;
			memset( m_iGameOptionsVotes[idx - 1], -1, sizeof(m_iGameOptionsVotes[0]) );
			memset( m_iServerOptionsVotes[idx - 1], -1, sizeof(m_iServerOptionsVotes[0]) );
			memset( m_iBotOptionsVotes[idx - 1], -1, sizeof(m_iBotOptionsVotes[0]) );
			m_fBotVoteNext[idx - 1] = 0;
			m_iBotVoteRow[idx - 1] = 0;
		}
	}

	g_VoiceGameMgr.ClientConnected(pEntity);
	return TRUE;
}

extern int gmsgSayText;
extern int gmsgGameMode;

void CHalfLifeMultiplay :: UpdateGameMode( CBasePlayer *pPlayer )
{
	MESSAGE_BEGIN( MSG_ONE, gmsgGameMode, NULL, pPlayer->edict() );
		WRITE_BYTE( g_GameMode );  // game mode none
	MESSAGE_END();
}

void CHalfLifeMultiplay :: InitHUD( CBasePlayer *pl )
{
	// notify other clients of player joining the game
	UTIL_ClientPrintAll( HUD_PRINTNOTIFY, "#CI_Joined",
		( pl->pev->netname && STRING(pl->pev->netname)[0] != 0 ) ? STRING(pl->pev->netname) : "unconnected" );

	// team match?
	if ( g_teamplay )
	{
		UTIL_LogPrintf( "\"%s<%i><%s><%s>\" entered the game\n",  
			STRING( pl->pev->netname ), 
			GETPLAYERUSERID( pl->edict() ),
			GETPLAYERAUTHID( pl->edict() ),
			g_engfuncs.pfnInfoKeyValue( g_engfuncs.pfnGetInfoKeyBuffer( pl->edict() ), "model" ) );
	}
	else
	{
		UTIL_LogPrintf( "\"%s<%i><%s><%i>\" entered the game\n",  
			STRING( pl->pev->netname ), 
			GETPLAYERUSERID( pl->edict() ),
			GETPLAYERAUTHID( pl->edict() ),
			GETPLAYERUSERID( pl->edict() ) );
	}

	if (!FBitSet(pl->pev->flags, FL_FAKECLIENT))
	{
		UpdateGameMode( pl );

		// set or clear timer
		if (!IsRoundBased() && timelimit.value > 0)
		{
			float flTimeLimit = timelimit.value * 60;
			float time_remaining = (int)( flTimeLimit - gpGlobals->time );

			if (time_remaining > 0)
			{
				MESSAGE_BEGIN(MSG_ONE, gmsgRoundTime, NULL, pl->edict());
					WRITE_SHORT(time_remaining);
				MESSAGE_END();
			}
			else
			{
				MESSAGE_BEGIN(MSG_ONE, gmsgShowTimer, NULL, pl->edict());
					WRITE_BYTE(0);
				MESSAGE_END();
			}
		}
		else
		{
			MESSAGE_BEGIN(MSG_ONE, gmsgShowTimer, NULL, pl->edict());
				WRITE_BYTE(0);
			MESSAGE_END();
		}

		// Update mutators
		MESSAGE_BEGIN(MSG_ONE, gmsgAddMutator, NULL, pl->edict());
			mutators_t *t = GetMutators();
			while (t != NULL)
			{
				WRITE_BYTE(t->mutatorId);
				// 0 = permanent; otherwise send remaining seconds
				int remaining = (t->timeToLive == -1) ? 0 : fmax(1, (int)(t->timeToLive - gpGlobals->time));
				WRITE_SHORT(remaining);
				t = t->next;
			}
		MESSAGE_END();

		if (!g_GameMode)
		{
			MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, gmsgObjective, NULL, pl->edict());
				WRITE_STRING("#O_FragEm");
				if (fraglimit.value > 0)
					WRITE_STRING(UTIL_ObjStr("#O_Fraglimit", UTIL_dtos1((int)((fraglimit.value) + 0.5f))));
				else
					WRITE_STRING("#O_NoLimit");
				WRITE_BYTE(0);
				WRITE_STRING("");
			MESSAGE_END();
		}
		else if (g_GameMode == GAME_SNOWBALL)
		{
			MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, gmsgObjective, NULL,  pl->edict());
				WRITE_STRING("#O_SnowballEm");
				if (fraglimit.value > 0)
					WRITE_STRING(UTIL_ObjStr("#O_Fraglimit", UTIL_dtos1((int)((fraglimit.value) + 0.5f))));
				else
					WRITE_STRING("#O_NoLimit");
				WRITE_BYTE(0);
				WRITE_STRING("");
			MESSAGE_END();
		}
	}

	// sending just one score makes the hud scoreboard active;  otherwise
	// it is just disabled for single play
	MESSAGE_BEGIN( MSG_ONE, gmsgScoreInfo, NULL, pl->edict() );
		WRITE_BYTE( ENTINDEX(pl->edict()) );
		WRITE_SHORT( 0 );
		WRITE_SHORT( 0 );
		WRITE_SHORT( 0 );
		WRITE_SHORT( 0 );
	MESSAGE_END();

	if (!FBitSet(pl->pev->flags, FL_FAKECLIENT))
	{
		// send the server name
		MESSAGE_BEGIN( MSG_ONE, gmsgServerName, NULL, pl->edict() );
			WRITE_STRING( CVAR_GET_STRING("hostname") );
		MESSAGE_END();
	}

	// Don't send the MOTD since there is always a spectator menu.
	// SendMOTDToClient( pl->edict() );

	// Queue the dynamic map list and option manifests for the new client. They
	// are streamed by PumpClientManifestSends() one paced chunk at a time, in
	// priority order, so connecting never floods the client's reliable channel.
	// Bot options are not needed at connect and are held back a few seconds.
	// Re-queued on every InitHUD in case the files changed between connections.
	if (!FBitSet(pl->pev->flags, FL_FAKECLIENT))
	{
		int idx = ENTINDEX( pl->edict() );
		if ( idx >= 1 && idx <= 32 )
		{
			m_iMapListStreamNext[idx - 1] = 0;
			m_iMapListStreamSeq[idx - 1] = 0;
			m_iGameOptionsStreamNext[idx - 1] = 0;
			m_iGameOptionsStreamSeq[idx - 1] = 0;
			m_iServerOptionsStreamNext[idx - 1] = 0;
			m_iServerOptionsStreamSeq[idx - 1] = 0;
			m_iBotOptionsStreamNext[idx - 1] = 0;
			m_iBotOptionsStreamSeq[idx - 1] = 0;
			m_fBotOptionsStreamStart[idx - 1] = gpGlobals->time + BOT_OPTIONS_SEND_DELAY;
			m_fManifestNextSend[idx - 1] = 0;
		}
	}

	// loop through all active players and send their score info to the new client
	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		// FIXME:  Probably don't need to cast this just to read m_iDeaths
		CBasePlayer *plr = (CBasePlayer *)UTIL_PlayerByIndex( i );

		if ( plr )
		{
			MESSAGE_BEGIN( MSG_ONE, gmsgScoreInfo, NULL, pl->edict() );
				WRITE_BYTE( i );	// client number
				WRITE_SHORT( plr->pev->frags );
				WRITE_SHORT( plr->m_iDeaths );
				if (g_GameMode == GAME_TEAMPLAY)
					WRITE_SHORT( plr->m_iAssists );
				else if (g_GameMode == GAME_GUNGAME )
					WRITE_SHORT( plr->m_iRoundWins + 1 );
				else
					WRITE_SHORT( plr->m_iRoundWins );
				WRITE_SHORT( GetTeamIndex( plr->m_szTeamName ) + 1 );
			MESSAGE_END();
		}
	}

	pl->m_iShownWelcomeMessage = gpGlobals->time + 4.0;
	pl->m_iShowMutatorMessage = gpGlobals->time + 2.0;

	if ( g_fGameOver )
	{
		MESSAGE_BEGIN( MSG_ONE, SVC_INTERMISSION, NULL, pl->edict() );
		MESSAGE_END();

		if (pl->pev->flags & FL_FAKECLIENT)
			pl->EnableControl(FALSE);
	}
}

//=========================================================
//=========================================================
void CHalfLifeMultiplay :: ClientDisconnected( edict_t *pClient )
{
	if ( pClient )
	{
		CBasePlayer *pPlayer = (CBasePlayer *)CBaseEntity::Instance( pClient );
		int idx = ENTINDEX( pClient );
		if ( idx >= 1 && idx <= 32 )
		{
			m_iMapListStreamNext[idx - 1] = -1;
			m_iMapListStreamSeq[idx - 1] = 0;
			m_iGameOptionsStreamNext[idx - 1] = -1;
			m_iGameOptionsStreamSeq[idx - 1] = 0;
			m_iServerOptionsStreamNext[idx - 1] = -1;
			m_iServerOptionsStreamSeq[idx - 1] = 0;
			m_iBotOptionsStreamNext[idx - 1] = -1;
			m_iBotOptionsStreamSeq[idx - 1] = 0;
			m_fBotOptionsStreamStart[idx - 1] = 0;
			m_fManifestNextSend[idx - 1] = 0;
			m_fBotOptionsLastSent[idx - 1] = 0;
			m_iBotOptionsRevisionSent[idx - 1] = 0;
		}

		if ( pPlayer )
		{
			FireTargets( "game_playerleave", pPlayer, pPlayer, USE_TOGGLE, 0 );

			ResetPlayerSettings(pPlayer);

			// team match?
			if ( g_teamplay )
			{
				UTIL_LogPrintf( "\"%s<%i><%s><%s>\" disconnected\n",  
					STRING( pPlayer->pev->netname ), 
					GETPLAYERUSERID( pPlayer->edict() ),
					GETPLAYERAUTHID( pPlayer->edict() ),
					g_engfuncs.pfnInfoKeyValue( g_engfuncs.pfnGetInfoKeyBuffer( pPlayer->edict() ), "model" ) );
			}
			else
			{
				UTIL_LogPrintf( "\"%s<%i><%s><%i>\" disconnected\n",  
					STRING( pPlayer->pev->netname ), 
					GETPLAYERUSERID( pPlayer->edict() ),
					GETPLAYERAUTHID( pPlayer->edict() ),
					GETPLAYERUSERID( pPlayer->edict() ) );
			}

			// Cold Ice Remastered Game mode stuff
			pPlayer->HasDisconnected = TRUE;
			pPlayer->IsInArena = FALSE;

			if (pPlayer->pev->flags & FL_FAKECLIENT)
			{
				pPlayer->pev->frags = 0;
				pPlayer->m_iDeaths = 0;
				pPlayer->m_iAssists = 0;
				pPlayer->m_iRoundWins = 0;
				pPlayer->pev->fuser4 = 0;
				strcpy(pPlayer->m_szTeamName, "");
				extern int gmsgTeamInfo;
				MESSAGE_BEGIN( MSG_ALL, gmsgTeamInfo );
					WRITE_BYTE( ENTINDEX(pPlayer->edict()) );
					WRITE_STRING( pPlayer->m_szTeamName );
				MESSAGE_END();

				MESSAGE_BEGIN( MSG_ALL, gmsgScoreInfo );
					WRITE_BYTE( ENTINDEX(pPlayer->edict()) );
					WRITE_SHORT( pPlayer->pev->frags );
					WRITE_SHORT( pPlayer->m_iDeaths );
					if (g_GameMode == GAME_TEAMPLAY)
						WRITE_SHORT( pPlayer->m_iAssists );
					else if (g_GameMode == GAME_GUNGAME )
						WRITE_SHORT( pPlayer->m_iRoundWins + 1 );
					else
						WRITE_SHORT( pPlayer->m_iRoundWins );
					WRITE_SHORT( GetTeamIndex( pPlayer->m_szTeamName ) + 1 );
				MESSAGE_END();
			}

			if ( !pPlayer->IsSpectator() )
			{
				MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
					WRITE_BYTE( TE_TELEPORT	);
					WRITE_COORD(pPlayer->pev->origin.x);
					WRITE_COORD(pPlayer->pev->origin.y);
					WRITE_COORD(pPlayer->pev->origin.z);
				MESSAGE_END();

				DeactivateSatchels(pPlayer);
				if (g_pGameRules->FAllowMonsters())
					DeactivateItems(pPlayer, "monster_human_assassin");
				DeactivatePortals(pPlayer);

				pPlayer->RemoveAllItems( TRUE );// destroy all of the players weapons and items
			}
		}
	}
}

//=========================================================
//=========================================================
float CHalfLifeMultiplay :: FlPlayerFallDamage( CBasePlayer *pPlayer )
{
	int iFallDamage = (int)falldamage.value;

	// Mutators
	if (g_pGameRules->MutatorEnabled(MUTATOR_SUPERJUMP))
	{
		return 0;
	}

	switch ( iFallDamage )
	{
	case 1://progressive
		pPlayer->m_flFallVelocity -= PLAYER_MAX_SAFE_FALL_SPEED;
		return pPlayer->m_flFallVelocity * DAMAGE_FOR_FALL_SPEED;
		break;
	default:
	case 0:// fixed
		return 10;
		break;
	}
} 

//=========================================================
//=========================================================
BOOL CHalfLifeMultiplay::FPlayerCanTakeDamage( CBasePlayer *pPlayer, CBaseEntity *pAttacker )
{
	if (pPlayer->m_fLastSpawnTime && pPlayer->m_fLastSpawnTime > gpGlobals->time)
		return FALSE;

	return TRUE;
}

//=========================================================
//=========================================================
#define TO_STRING_AUX( ... ) "" #__VA_ARGS__
#define TO_STRING( x ) TO_STRING_AUX( x )

void CHalfLifeMultiplay :: PlayerThink( CBasePlayer *pPlayer )
{
	if (g_pGameRules->IsSnowballFight())
	{
		if (pPlayer->m_iShowGameModeMessage > -1 &&
			pPlayer->m_iShowGameModeMessage < gpGlobals->time &&
			!FBitSet(pPlayer->pev->flags, FL_FAKECLIENT))
		{
			MESSAGE_BEGIN(MSG_ONE, gmsgBanner, NULL, pPlayer->edict());
				WRITE_STRING("Snowball Fight");
				WRITE_STRING("Lots of balls, sometimes with launchers.");
				WRITE_BYTE(80);
			MESSAGE_END();
			pPlayer->m_iShowGameModeMessage = -1;
		}
	}

	if (g_pGameRules->MutatorEnabled(MUTATOR_LIGHTSOUT))
	{
		// Everready
		if (pPlayer->IsAlive())
			pPlayer->m_iFlashBattery = 100;
	}

	if ( g_fGameOver )
	{
		// check for button presses
		if ( pPlayer->m_afButtonPressed & ( IN_DUCK | IN_ATTACK | IN_ATTACK2 | IN_USE | IN_JUMP ) )
			m_iEndIntermissionButtonHit = TRUE;

		// clear attack/use commands from player
		pPlayer->m_afButtonPressed = 0;
		pPlayer->pev->button = 0;
		pPlayer->m_afButtonReleased = 0;
	}

	if (pPlayer->m_iShownWelcomeMessage != -1 && pPlayer->m_iShownWelcomeMessage < gpGlobals->time) {
#ifdef GIT
		ClientPrint(pPlayer->pev, HUD_PRINTTALK, "#CI_WelcomeVersion", TO_STRING(GIT));
#else
		ClientPrint(pPlayer->pev, HUD_PRINTTALK, "#CI_Welcome");
#endif

		CBaseEntity *pT = UTIL_FindEntityByClassname( NULL, "trigger_mp3audio");
		if ( pT && pT->edict() )
		{
			pT->Use(pPlayer, pPlayer, USE_ON, pPlayer->m_iPlayMusic);
		}

		pPlayer->m_iShownWelcomeMessage = -1;
	}

	// Always play, never spectate
	if (FBitSet(pPlayer->pev->flags, FL_FAKECLIENT) && pPlayer->pev->iuser3 > 0)
	{
		pPlayer->m_bWantsToPlay = TRUE;	// bots always commit to play
		pPlayer->m_iObserverWeapon = 2; // always auto join
		pPlayer->ExitObserver();
	}

	if (pPlayer->m_fLastSpawnTime && pPlayer->m_fLastSpawnTime <= gpGlobals->time)
		pPlayer->ExpireSpawnProtection();

	if (pPlayer->m_fEffectTime && pPlayer->m_fEffectTime <= gpGlobals->time)
	{
		if (pPlayer->m_fLastSpawnTime && pPlayer->m_fLastSpawnTime > gpGlobals->time)
		{
			pPlayer->pev->rendermode = kRenderTransAdd;
			pPlayer->pev->renderfx = kRenderFxStrobeFaster;
			pPlayer->pev->renderamt = 125;
		}
		pPlayer->m_fEffectTime = 0;
	}

	g_pGameRules->UpdateMutatorMessage(pPlayer);
	g_pGameRules->UpdateGameModeMessage(pPlayer);

#ifdef _DEBUG
	if (debug_disconnects.value && g_iKickSomeone < gpGlobals->time) {

		int bot_clients = 0;
		for ( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *plr = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if ( plr && plr->pev->flags & FL_FAKECLIENT )
			{
				bot_clients++;
			}
		}

		CBasePlayer *plr = (CBasePlayer *)UTIL_PlayerByIndex( RANDOM_LONG(1, bot_clients) );

		if (RANDOM_LONG(0,1) == 1)
		{
			if ( plr && plr->pev->flags & FL_FAKECLIENT )
			{
				if (RANDOM_LONG(0,9) == 0)
				{
					SERVER_COMMAND("kickall\n");
				}
				else
				{
					char cmd[80];
					strcpy(cmd, "");
					if (RANDOM_LONG(0,1))
					{
						sprintf(cmd, "kick \"%s\"\n", STRING(plr->pev->netname));
						SERVER_COMMAND(cmd);
						ALERT(at_aiconsole, "rotate client: %s", cmd);
					}
					else
					{
						ClearMultiDamage();
						plr->pev->health = 0;
						plr->Killed( plr->pev, GIB_NEVER );
					}
				}
			}
		}
		else
		{
			ALERT(at_aiconsole, "adding bot...\n");
			SERVER_COMMAND("addbot\n");
		}

		g_iKickSomeone = gpGlobals->time + debug_disconnects_time.value;
	}
#endif
}

//=========================================================
//=========================================================
void CHalfLifeMultiplay :: PlayerSpawn( CBasePlayer *pPlayer )
{
	// Place player in spectator mode if joining during a game
	// Or if the game begins that requires spectators
	if ((g_GameInProgress && !pPlayer->IsInArena) || 
		(!g_GameInProgress && IsRoundBased()) ||
		pPlayer->pev->iuser3 > 0)
	{
		// Immediately move the late-joiner to observer instead of leaving them
		// solid + visible in the world until the next gamerules Think tick
		// picks them up via m_flForceToObserverTime.  Without this, connecting
		// clients (bots especially) flash into the playfield for ~0.5-1.5 s
		// before being sucked to spectator — observed in PropHunt but
		// applies to every round-based mode (Arena, Horde, Chilldemic, JVS,
		// LMS, PropHunt, Shidden, Loot) that shares this early-return guard.
		if (IsRoundBased() && !pPlayer->IsSpectator() && !pPlayer->HasDisconnected)
			SuckToSpectator( pPlayer );
		return;
	}

	// New player
	if (g_pGameRules->IsSnowballFight())
	{
		if (pPlayer->pev->iuser3 == 0) // Spectator now joining
		{
			pPlayer->pev->iuser3 = -1;
			pPlayer->m_iObserverWeapon = 0; // Used as the menu option
			pPlayer->m_iShowGameModeMessage = gpGlobals->time + 0.5;
		}
	}

	// Pause player during voting
	if (m_iVoteUnderway)
	{
		pPlayer->EnableControl(FALSE);

		// Send the currently active vote menu to a late-joining player so they
		// see the same vote screen as everyone else instead of being frozen with
		// a blank display until the next MSG_ALL broadcast.
		// Transition states (1, 3, 5) have no open menu, so nothing is sent;
		// the player will receive the next phase via the normal MSG_ALL send.
		if (m_iVoteUnderway == VOTE_GAMEPLAY_OPEN || m_iVoteUnderway == VOTE_GAMEOPTIONS_OPEN ||
			m_iVoteUnderway == VOTE_SERVEROPTIONS_OPEN || m_iVoteUnderway == VOTE_MUTATORS_OPEN ||
			m_iVoteUnderway == VOTE_MAPS_OPEN)
		{
			int timeLeft = (int)(voting.value * 5) + (VOTE_TRANSITION_TIME * 5);
			float voteEndTime;
			int msgId = 0;

			if (m_iVoteUnderway == VOTE_GAMEPLAY_OPEN)
			{
				// Gameplay vote active
				voteEndTime = m_flIntermissionEndTime - mp_chattime.value
				              - (timeLeft - (int)voting.value - VOTE_TRANSITION_TIME);
				msgId = gmsgVoteGameplay;
			}
			else if (m_iVoteUnderway == VOTE_GAMEOPTIONS_OPEN)
			{
				// Game-options vote active
				voteEndTime = m_flIntermissionEndTime - mp_chattime.value
				              - (timeLeft - (int)(voting.value * 2) - (VOTE_TRANSITION_TIME * 2));
			}
			else if (m_iVoteUnderway == VOTE_SERVEROPTIONS_OPEN)
			{
				// Server-options vote active
				voteEndTime = m_flIntermissionEndTime - mp_chattime.value
				              - (timeLeft - (int)(voting.value * 3) - (VOTE_TRANSITION_TIME * 3));
			}
			else if (m_iVoteUnderway == VOTE_MUTATORS_OPEN)
			{
				// Mutator vote active
				voteEndTime = m_flIntermissionEndTime - mp_chattime.value
				              - (timeLeft - (int)(voting.value * 4) - (VOTE_TRANSITION_TIME * 4));
				msgId = gmsgVoteMutator;
			}
			else // m_iVoteUnderway == VOTE_MAPS_OPEN
			{
				// Map vote active
				voteEndTime = (m_flIntermissionEndTime - mp_chattime.value)
				              - (timeLeft - (int)(voting.value * 5) - (VOTE_TRANSITION_TIME * 5));
				msgId = gmsgVoteMap;
			}

			int remainingSeconds = (int)(voteEndTime - gpGlobals->time);
			if (remainingSeconds < 1)   remainingSeconds = 1;
			if (remainingSeconds > 255) remainingSeconds = 255;

			if ( m_iVoteUnderway == VOTE_GAMEOPTIONS_OPEN )
			{
				int modeForVote = ( m_iElectedGameMode >= 0 ) ? m_iElectedGameMode : g_GameMode;
				if ( modeForVote < 0 ) modeForVote = GAME_FFA;
				if ( modeForVote > TOTAL_GAME_MODES ) modeForVote = TOTAL_GAME_MODES;

				MESSAGE_BEGIN(MSG_ONE, gmsgVoteOpts, NULL, pPlayer->edict());
					WRITE_BYTE(g_iGameOptionsRevision & 0xFF);
					WRITE_BYTE(remainingSeconds);
					WRITE_BYTE(m_iActiveGameOptionsCount);
					for (int k = 0; k < m_iActiveGameOptionsCount; k++)
						WRITE_BYTE(m_iActiveGameOptions[k]);
					WRITE_BYTE(modeForVote);
					WRITE_BYTE(0);
				MESSAGE_END();
			}
			else if ( m_iVoteUnderway == VOTE_SERVEROPTIONS_OPEN )
			{
				int modeForVote = ( m_iElectedGameMode >= 0 ) ? m_iElectedGameMode : g_GameMode;
				if ( modeForVote < 0 ) modeForVote = GAME_FFA;
				if ( modeForVote > TOTAL_GAME_MODES ) modeForVote = TOTAL_GAME_MODES;

				MESSAGE_BEGIN(MSG_ONE, gmsgVoteSrvOp, NULL, pPlayer->edict());
					WRITE_BYTE(g_iServerOptionsRevision & 0xFF);
					WRITE_BYTE(remainingSeconds);
					WRITE_BYTE(m_iActiveServerOptionsCount);
					for (int k = 0; k < m_iActiveServerOptionsCount; k++)
						WRITE_BYTE(m_iActiveServerOptions[k]);
					WRITE_BYTE(modeForVote);
					WRITE_BYTE(0);
				MESSAGE_END();
			}
			else if ( m_iVoteUnderway == VOTE_MUTATORS_OPEN )
			{
				int modeForVote = ( m_iElectedGameMode >= 0 ) ? m_iElectedGameMode : g_GameMode;
				if ( modeForVote < 0 ) modeForVote = GAME_FFA;
				if ( modeForVote > TOTAL_GAME_MODES ) modeForVote = TOTAL_GAME_MODES;

				MESSAGE_BEGIN(MSG_ONE, gmsgVoteMutator, NULL, pPlayer->edict());
					WRITE_BYTE(remainingSeconds);
					WRITE_BYTE(modeForVote);
				MESSAGE_END();
			}
			else if ( m_iVoteUnderway == VOTE_MAPS_OPEN )
			{
				int modeForVote = ( m_iElectedGameMode >= 0 ) ? m_iElectedGameMode : g_GameMode;
				if ( modeForVote < 0 ) modeForVote = GAME_FFA;
				if ( modeForVote > TOTAL_GAME_MODES ) modeForVote = TOTAL_GAME_MODES;

				MESSAGE_BEGIN(MSG_ONE, gmsgVoteMap, NULL, pPlayer->edict());
					WRITE_BYTE(remainingSeconds);
					WRITE_BYTE(modeForVote);
				MESSAGE_END();
			}
			else
			{
				MESSAGE_BEGIN(MSG_ONE, msgId, NULL, pPlayer->edict());
					WRITE_BYTE(remainingSeconds);
				MESSAGE_END();
			}
		}
	}

	BOOL		addDefault;
	CBaseEntity	*pWeaponEntity = NULL;

	pPlayer->pev->weapons |= (1<<WEAPON_SUIT);
	
	addDefault = TRUE;

	pPlayer->GiveNamedItem("weapon_fists");

	while ( pWeaponEntity = UTIL_FindEntityByClassname( pWeaponEntity, "game_player_equip" ))
	{
		pWeaponEntity->Touch( pPlayer );
		addDefault = FALSE;
	}

	if (startwithall.value) {
		pPlayer->CheatImpulseCommands(101, FALSE);
	}
	else if ( addDefault )
	{
		if (g_GameMode == GAME_SNOWBALL)
		{
			pPlayer->GiveNamedItem("weapon_vice");
			pPlayer->GiveNamedItem("weapon_snowball");
		}
		else
		{
			// Give a random melee
			char *meleeWeapon = "weapon_crowbar";
			if (g_GameMode == GAME_FFA) {
				int whichWeapon = RANDOM_LONG(0,3);
				if (!whichWeapon) {
					meleeWeapon = "weapon_chainsaw";
				} else if (whichWeapon == 1) {
					meleeWeapon = "weapon_knife";
				} else if (whichWeapon == 2 && !g_pGameRules->MutatorEnabled(MUTATOR_PLUMBER)) {
					meleeWeapon = "weapon_wrench";
				}
			}
			if (!pPlayer->HasNamedPlayerItem(meleeWeapon))
				pPlayer->GiveNamedItem(STRING(ALLOC_STRING(meleeWeapon)));
		}

		char *pWeaponName;
		char list[1024];
		strcpy(list, spawnweaponlist.string);
		pWeaponName = list;
		pWeaponName = strtok( pWeaponName, ";" );
		while ( pWeaponName != NULL && *pWeaponName )
		{
			const char *newWeapon = STRING(ALLOC_STRING(pWeaponName));
			if (!pPlayer->HasNamedPlayerItem(newWeapon))
				pPlayer->GiveNamedItem(newWeapon);
			pWeaponName = strtok( NULL, ";" );
		}
		pPlayer->GiveAmmo( 68, "9mm", _9MM_MAX_CARRY );// 4 full reloads
	}

	g_pGameRules->SpawnMutators(pPlayer);

	if (spawnprotectiontime.value > 0)
	{
		pPlayer->pev->flags |= FL_GODMODE;
		// pPlayer->pev->solid = SOLID_NOT;
		pPlayer->m_fEffectTime = gpGlobals->time + 0.25;
	}
}

//=========================================================
//=========================================================
BOOL CHalfLifeMultiplay :: FPlayerCanRespawn( CBasePlayer *pPlayer )
{
	return TRUE;
}

//=========================================================
//=========================================================
float CHalfLifeMultiplay :: FlPlayerSpawnTime( CBasePlayer *pPlayer )
{
	return gpGlobals->time;//now!
}

BOOL CHalfLifeMultiplay :: AllowAutoTargetCrosshair( void )
{
	return ( aimcrosshair.value != 0 );
}

BOOL CHalfLifeMultiplay::ShouldAutoAim( CBasePlayer *pPlayer, edict_t *target )
{
	// players, only
	CBaseEntity *pTgt = CBaseEntity::Instance( target );
	if ( pTgt && pTgt->IsPlayer() )
		return TRUE;

	return FALSE;
}

//=========================================================
// IPointsForKill - how many points awarded to anyone
// that kills this player?
//=========================================================
int CHalfLifeMultiplay :: IPointsForKill( CBasePlayer *pAttacker, CBasePlayer *pKilled )
{
	if ( pAttacker->m_fHasRune == RUNE_FRAG )
		return 2;
	else
		return 1;
}


//=========================================================
// PlayerKilled - someone/something killed this player
//=========================================================
#define	HITGROUP_HEAD 1

static BOOL IsHeadshotFragEligible( CBasePlayer *pVictim, CBaseEntity *pKiller )
{
	if ( !pVictim || !pKiller || !pKiller->IsPlayer() )
		return FALSE;

	if ( pVictim->m_hLastPvpHitAttacker != pKiller )
		return FALSE;

	if ( pVictim->m_iLastPvpHitGroup != HITGROUP_HEAD )
		return FALSE;

	if ( pVictim->m_flLastPvpHitTime <= 0.0f )
		return FALSE;

	return ( gpGlobals->time - pVictim->m_flLastPvpHitTime ) <= 0.30f;
}

void CHalfLifeMultiplay :: PlayerKilled( CBasePlayer *pVictim, entvars_t *pKiller, entvars_t *pInflictor )
{
	DeathNotice( pVictim, pKiller, pInflictor );

	CBasePlayer *peKiller = NULL;
	CBaseEntity *ktmp = CBaseEntity::Instance( pKiller );
	BOOL fragSwapEnabled = MutatorEnabled(MUTATOR_FRAGSWAP);
	BOOL pacifistEnabled = MutatorEnabled(MUTATOR_PACIFIST);
	BOOL headshotEnabled = MutatorEnabled(MUTATOR_HEADSHOT);
	BOOL reviveEnabled = MutatorEnabled(MUTATOR_REVIVE);
	BOOL pacifistPlayerKill = FALSE;
	BOOL headshotPlayerKill = FALSE;
	BOOL revivePlayerKill = FALSE;


	FireTargets( "game_playerdie", pVictim, pVictim, USE_TOGGLE, 0 );

	if ( ktmp && (ktmp->Classify() == CLASS_PLAYER) )
		peKiller = (CBasePlayer*)ktmp;
	else if ( ktmp && ktmp->Classify() == CLASS_VEHICLE )
	{
		CBasePlayer *pDriver = (CBasePlayer *)( (CFuncVehicle *)ktmp )->m_pDriver;

		if ( pDriver != NULL )
		{
			pKiller = pDriver->pev;
			ktmp = peKiller = (CBasePlayer *)pDriver;
		}
	}

	if (reviveEnabled && ktmp && ktmp->IsPlayer() && pVictim->pev != pKiller && pVictim->m_bMutatorPendingRevive)
		revivePlayerKill = TRUE;

	if (!revivePlayerKill && headshotEnabled && ktmp && ktmp->IsPlayer() && pVictim->pev != pKiller)
		headshotPlayerKill = IsHeadshotFragEligible(pVictim, ktmp);

	BOOL headshotFragCreditAllowed = (!headshotEnabled || headshotPlayerKill);

	if (!fragSwapEnabled && !revivePlayerKill && pacifistEnabled && ktmp && ktmp->IsPlayer() && pVictim->pev != pKiller && headshotFragCreditAllowed)
		pacifistPlayerKill = TRUE;

	if (!pacifistPlayerKill && !revivePlayerKill)
		pVictim->m_iDeaths += 1;

	if ( pVictim->pev == pKiller )
	{  // killed self
		int fragsToRemove = 1;
		if ((pInflictor && FClassnameIs(pInflictor, "weapon_vest")) || g_GameMode == GAME_GUNGAME)
			fragsToRemove = 0;
		pKiller->frags -= fragsToRemove;
	}
	else if ( ktmp && ktmp->IsPlayer() )
	{
		int attackerFragsBefore = (int)pKiller->frags;
		int victimFragsBefore = (int)pVictim->pev->frags;
		int attackerFragDelta = 0;
		BOOL fragSwapPlayerKill = fragSwapEnabled && !revivePlayerKill && headshotFragCreditAllowed;

		if (pacifistPlayerKill)
		{
			// Pacifist reverses PvP frag credit and does not count as a death on the victim.
			pVictim->pev->frags += 1;
		}
		else if (!revivePlayerKill && headshotFragCreditAllowed)
		{
			// if a player dies in a deathmatch game and the killer is a client, award the killer some points
			int fragReward = IPointsForKill( peKiller, pVictim );
			pKiller->frags += fragReward;
			attackerFragDelta += fragReward;
			if (peKiller->m_iAssists && (peKiller->m_iAssists % 3 == 0))
			{
				fragReward = IPointsForKill( peKiller, pVictim );
				pKiller->frags += fragReward;
				attackerFragDelta += fragReward;
			}
		}
		else if (!revivePlayerKill && headshotEnabled && !headshotPlayerKill)
		{
			if (!FBitSet(pKiller->flags, FL_FAKECLIENT))
				ClientPrint(pKiller, HUD_PRINTCENTER, "#CI_Headshot");
		}

		if (!revivePlayerKill &&
			!UTIL_GetAlivePlayersInSphere(peKiller, 1024) &&
			peKiller->m_iAutoTaunt &&
			peKiller->m_pActiveItem &&
			FBitSet(peKiller->m_pActiveItem->iFlags(), ITEM_FLAG_SINGLE_HAND))
			peKiller->m_fTauntTime = gpGlobals->time + 0.75;

		if (!revivePlayerKill && headshotFragCreditAllowed && !m_iFirstBloodDecided && PlayerRelationship( pVictim, peKiller ) != GR_TEAMMATE)
		{
			UTIL_ClientPrintAll(HUD_PRINTCENTER, "#CI_FirstBlood", STRING(pKiller->netname));
			MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
				WRITE_BYTE(CLIENT_SOUND_FIRSTBLOOD);
			MESSAGE_END();
			if (!pacifistPlayerKill && !revivePlayerKill)
			{
				int firstBloodReward = IPointsForKill( peKiller, pVictim );
				pKiller->frags += firstBloodReward;
				attackerFragDelta += firstBloodReward;
			}
			m_iFirstBloodDecided = TRUE;
		}
		else if (!revivePlayerKill && ((headshotEnabled && headshotPlayerKill) || (!headshotEnabled && pVictim->m_LastHitGroup == HITGROUP_HEAD)))
		{
			if (!FBitSet(pKiller->flags, FL_FAKECLIENT))
			{
				MESSAGE_BEGIN( MSG_ONE_UNRELIABLE, gmsgPlayClientSound, NULL, pKiller );
					WRITE_BYTE(CLIENT_SOUND_HEADSHOT);
				MESSAGE_END();
			}
			pKiller->health += 5;
		}

		if (fragSwapPlayerKill)
		{
			// Redirect normal killer frag gain to the victim and give the killer the victim's pre-kill frag total.
			pVictim->pev->frags = attackerFragsBefore + attackerFragDelta;
			pKiller->frags = victimFragsBefore;
		}

		if (!revivePlayerKill && g_pGameRules->MutatorEnabled(MUTATOR_LOOPBACK))
		{
			MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
				WRITE_BYTE( TE_TELEPORT	); 
				WRITE_COORD(pKiller->origin.x);
				WRITE_COORD(pKiller->origin.y);
				WRITE_COORD(pKiller->origin.z);
			MESSAGE_END();
			UTIL_ScreenFade(peKiller, Vector(200,200,200), .15, .15, 200, FFADE_IN);

			pKiller->origin = pVictim->pev->origin;
			pKiller->angles = pVictim->pev->angles;
			pKiller->v_angle = pVictim->pev->v_angle;
			pKiller->fixangle = TRUE;

			MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
				WRITE_BYTE( TE_TELEPORT	); 
				WRITE_COORD(pKiller->origin.x);
				WRITE_COORD(pKiller->origin.y);
				WRITE_COORD(pKiller->origin.z);
			MESSAGE_END();
		}

		if (!revivePlayerKill)
			FireTargets( "game_playerkill", ktmp, ktmp, USE_TOGGLE, 0 );
	}
	else
	{  // killed by the world
		if (g_GameMode != GAME_GUNGAME)
			pKiller->frags -= 1;
	}

	// update the scores
	// killed scores
	MESSAGE_BEGIN( MSG_ALL, gmsgScoreInfo );
		WRITE_BYTE( ENTINDEX(pVictim->edict()) );
		WRITE_SHORT( pVictim->pev->frags );
		WRITE_SHORT( pVictim->m_iDeaths );
		if (g_GameMode == GAME_TEAMPLAY)
			WRITE_SHORT( pVictim->m_iAssists );
		else if (g_GameMode == GAME_GUNGAME )
			WRITE_SHORT( pVictim->m_iRoundWins + 1 );
		else
			WRITE_SHORT( pVictim->m_iRoundWins );
		WRITE_SHORT( GetTeamIndex( pVictim->m_szTeamName ) + 1 );
	MESSAGE_END();

	// killers score, if it's a player
	CBaseEntity *ep = CBaseEntity::Instance( pKiller );
	if ( ep && ep->Classify() == CLASS_PLAYER )
	{
		CBasePlayer *PK = (CBasePlayer*)ep;

		MESSAGE_BEGIN( MSG_ALL, gmsgScoreInfo );
			WRITE_BYTE( ENTINDEX(PK->edict()) );
			WRITE_SHORT( PK->pev->frags );
			WRITE_SHORT( PK->m_iDeaths );
			if (g_GameMode == GAME_TEAMPLAY)
				WRITE_SHORT( PK->m_iAssists );
			else if (g_GameMode == GAME_GUNGAME )
				WRITE_SHORT( PK->m_iRoundWins + 1 );
			else
				WRITE_SHORT( PK->m_iRoundWins );
			WRITE_SHORT( GetTeamIndex( PK->m_szTeamName) + 1 );
		MESSAGE_END();

		// let the killer paint another decal as soon as he'd like.
		PK->m_flNextDecalTime = gpGlobals->time;
	}
#ifndef HLDEMO_BUILD
	if ( pVictim->HasNamedPlayerItem("weapon_satchel") )
		DeactivateSatchels( pVictim );
	if (g_pGameRules->FAllowMonsters())
		DeactivateItems(pVictim, "monster_human_assassin");
	DeactivatePortals( pVictim );
	DeactivateItems(pVictim, "disc");
#endif

	if (m_iVolatile ||
		(pVictim->m_pActiveItem && pVictim->m_pActiveItem->m_iId == WEAPON_VEST)) {
		// No echo boom
		if (pInflictor && FClassnameIs(pInflictor, "weapon_vest"))
			return;
		CGrenade::Vest( pVictim->pev, pVictim->pev->origin, gSkillData.plrDmgVest );
		pVictim->pev->solid = SOLID_NOT;
		pVictim->GibMonster();
		pVictim->pev->effects |= EF_NODRAW;
	}

	if (!FBitSet(pVictim->pev->effects, EF_NODRAW) && m_iNotTheBees)
	{
		Vector angles;
		BOOL isOtherPlayer = peKiller && pKiller != pVictim->pev;
		if (isOtherPlayer) 
			angles = UTIL_VecToAngles((pKiller->origin + pKiller->view_ofs ) - pVictim->pev->origin);

		CBaseEntity *hornet = CBaseEntity::Create( "hornet", pVictim->GetGunPosition( ) + gpGlobals->v_up * -16, isOtherPlayer ? angles : gpGlobals->v_up, pVictim->edict() );
		if (hornet != NULL)
		{
			if (isOtherPlayer)
			{
				hornet->pev->velocity = ( ( pKiller->origin + pKiller->view_ofs ) - hornet->pev->origin ).Normalize() * RANDOM_LONG(100, 200);
				hornet->pev->velocity.z += 50;
			}
			else
				hornet->pev->velocity = gpGlobals->v_up * RANDOM_LONG(100, 200);
		}

		hornet = CBaseEntity::Create( "hornet", pVictim->GetGunPosition( ) + gpGlobals->v_up * 8, isOtherPlayer ? angles : gpGlobals->v_up, pVictim->edict() );
		if (hornet != NULL)
		{
			if (isOtherPlayer)
			{
				hornet->pev->velocity = ( ( pKiller->origin + pKiller->view_ofs ) - hornet->pev->origin ).Normalize() * RANDOM_LONG(100, 200);
				hornet->pev->velocity.z += 50;
			}
			else
				hornet->pev->velocity = gpGlobals->v_up * RANDOM_LONG(100, 200);
		}

		hornet = CBaseEntity::Create( "hornet", pVictim->GetGunPosition( ) + gpGlobals->v_up * -16 + gpGlobals->v_forward * 24, isOtherPlayer ? angles : gpGlobals->v_forward, pVictim->edict() );
		if (hornet != NULL)
		{
			if (isOtherPlayer)
			{
				hornet->pev->velocity = ( ( pKiller->origin + pKiller->view_ofs ) - hornet->pev->origin ).Normalize() * RANDOM_LONG(100, 200);
				hornet->pev->velocity.z += 50;
			}
			else
				hornet->pev->velocity = gpGlobals->v_forward * RANDOM_LONG(100, 200);
		}

		hornet = CBaseEntity::Create( "hornet", pVictim->GetGunPosition( ) + gpGlobals->v_up * -16 + gpGlobals->v_forward * -24, isOtherPlayer ? angles : gpGlobals->v_forward * -1, pVictim->edict() );
		if (hornet != NULL)
		{
			if (isOtherPlayer)
			{
				hornet->pev->velocity = ( ( pKiller->origin + pKiller->view_ofs ) - hornet->pev->origin ).Normalize() * RANDOM_LONG(100, 200);
				hornet->pev->velocity.z += 50;
			}
			else
				hornet->pev->velocity = (gpGlobals->v_forward * -1) * RANDOM_LONG(100, 200);
		}

		hornet = CBaseEntity::Create( "hornet", pVictim->GetGunPosition( ) + gpGlobals->v_up * -16 + gpGlobals->v_right * 24, isOtherPlayer ? angles : gpGlobals->v_right, pVictim->edict() );
		if (hornet != NULL)
		{
			if (isOtherPlayer)
			{
				hornet->pev->velocity = ( ( pKiller->origin + pKiller->view_ofs ) - hornet->pev->origin ).Normalize() * RANDOM_LONG(100, 200);
				hornet->pev->velocity.z += 50;
			}
			else
				hornet->pev->velocity = gpGlobals->v_right * RANDOM_LONG(100, 200);
		}

		hornet = CBaseEntity::Create( "hornet", pVictim->GetGunPosition( ) + gpGlobals->v_up * -16 + gpGlobals->v_right * -24, isOtherPlayer ? angles : gpGlobals->v_right * -1, pVictim->edict() );
		if (hornet != NULL)
		{
			if (isOtherPlayer)
			{
				hornet->pev->velocity = ( ( pKiller->origin + pKiller->view_ofs ) - hornet->pev->origin ).Normalize() * RANDOM_LONG(100, 200);
				hornet->pev->velocity.z += 50;
			}
			else
				hornet->pev->velocity = (gpGlobals->v_right * -1) * RANDOM_LONG(100, 200);
		}
	}
}

//=========================================================
// Deathnotice. 
//=========================================================
void CHalfLifeMultiplay::DeathNotice( CBasePlayer *pVictim, entvars_t *pKiller, entvars_t *pevInflictor )
{
	// Work out what killed the player, and send a message to all clients about it
	CBaseEntity *Killer = CBaseEntity::Instance( pKiller );

	const char *killer_weapon_name = "world";		// by default, the player is killed by the world
	int killer_index = 0;
	int assist_index = 0;
	
	// Hack to fix name change
	char *tau = "tau_cannon";
	char *gluon = "gluon gun";

	// For assassin kills
	if (Killer && pevInflictor != NULL 
		&& strncmp(STRING( pevInflictor->classname ), "monster_human_assassin", 22) == 0)
	{
		if (VARS(Killer->pev->owner))
			pKiller = VARS(Killer->pev->owner);
	}

	if ( pKiller->flags & FL_CLIENT )
	{
		killer_index = ENTINDEX(ENT(pKiller));

		// Check for assist
		if (g_pGameRules->IsTeamplay() && pVictim->pLastAssist)
		{
			assist_index = pVictim->pLastAssist->entindex();

			// **FIX: Only award assist if assister is on same team as killer**
			if (assist_index != killer_index)
			{
				CBasePlayer *peKiller = (CBasePlayer*)CBaseEntity::Instance( pKiller );
				CBasePlayer *plrAssist = (CBasePlayer *)UTIL_PlayerByIndex(assist_index);
				if (plrAssist && peKiller &&
					g_pGameRules->PlayerRelationship(peKiller, plrAssist) != GR_TEAMMATE)
				{
					// Not on same team, don't give assist credit
					assist_index = -1;
				}
				else if (plrAssist)
				{
					plrAssist->m_iAssists += 1;
				}
				else
				{
					assist_index = -1;
				}
			}
			else
			{
				assist_index = -1; // Killer and assister are the same person
			}
			pVictim->pLastAssist = NULL;
		}
		
		if ( pevInflictor )
		{
			if ( pevInflictor == pKiller )
			{
				// If the inflictor is the killer,  then it must be their current weapon doing the damage
				CBasePlayer *pPlayer = (CBasePlayer*)CBaseEntity::Instance( pKiller );
				
				if ( pPlayer && pPlayer->m_pActiveItem )
				{
					killer_weapon_name = pPlayer->m_pActiveItem->pszName();
				}
			}
			else
			{
				killer_weapon_name = STRING( pevInflictor->classname );  // it's just that easy
			}
		}
	}
	else
	{
		if (pevInflictor)
			killer_weapon_name = STRING( pevInflictor->classname );
	}

	if (gMultiDamage.pEntity == pVictim &&
		(gMultiDamage.type & DMG_KICK) &&
		(pKiller->flags & FL_CLIENT) && 
		gMultiDamage.time > gpGlobals->time - 0.5)
	{
		killer_weapon_name = "kick";
	}

	if (gMultiDamage.pEntity == pVictim &&
		(gMultiDamage.type & DMG_PUNCH) &&
		(pKiller->flags & FL_CLIENT) && 
		gMultiDamage.time > gpGlobals->time - 0.5)
	{
		killer_weapon_name = "fists";
	}

	// Tracer weapon id
	if (pevInflictor && pevInflictor->noise3 > 0)
	{
		killer_weapon_name = STRING(pevInflictor->noise3);
		pevInflictor->noise3 = 0;
	}

	// strip the monster_* or weapon_* from the inflictor's classname
	if ( strncmp( killer_weapon_name, "weapon_", 7 ) == 0 )
		killer_weapon_name += 7;
	else if ( strncmp( killer_weapon_name, "monster_", 8 ) == 0 )
		killer_weapon_name += 8;
	else if ( strncmp( killer_weapon_name, "func_", 5 ) == 0 )
		killer_weapon_name += 5;
	else if ( strncmp( killer_weapon_name, "player", 6 ) == 0 )
		killer_weapon_name = "flamethrower";

	if ( strncmp( killer_weapon_name, "human_assassin", 14 ) == 0 )
		killer_weapon_name = "vest";

	MESSAGE_BEGIN( MSG_ALL, gmsgDeathMsg );
		WRITE_BYTE( killer_index );						// the killer
		WRITE_BYTE( assist_index != killer_index ? assist_index : -1 );						// the assist
		WRITE_BYTE( ENTINDEX(pVictim->edict()) );		// the victim
		WRITE_STRING( killer_weapon_name );		// what they were killed by (should this be a string?)
		WRITE_BYTE( (killer_index && pVictim->m_LastHitGroup == HITGROUP_HEAD) ? 1 : -1);
	MESSAGE_END();

	// replace the code names with the 'real' names
	if ( !strcmp( killer_weapon_name, "egon" ) )
		killer_weapon_name = gluon;
	else if ( !strcmp( killer_weapon_name, "gauss" ) )
		killer_weapon_name = tau;

	if ( pVictim->pev == pKiller )  
	{
		// killed self

		// team match?
		if ( g_teamplay )
		{
			UTIL_LogPrintf( "\"%s<%i><%s><%s>\" committed suicide with \"%s\"\n",  
				STRING( pVictim->pev->netname ), 
				GETPLAYERUSERID( pVictim->edict() ),
				GETPLAYERAUTHID( pVictim->edict() ),
				g_engfuncs.pfnInfoKeyValue( g_engfuncs.pfnGetInfoKeyBuffer( pVictim->edict() ), "model" ),
				killer_weapon_name );		
		}
		else
		{
			UTIL_LogPrintf( "\"%s<%i><%s><%i>\" committed suicide with \"%s\"\n",  
				STRING( pVictim->pev->netname ), 
				GETPLAYERUSERID( pVictim->edict() ),
				GETPLAYERAUTHID( pVictim->edict() ),
				GETPLAYERUSERID( pVictim->edict() ),
				killer_weapon_name );		
		}
	}
	else if ( pKiller->flags & FL_CLIENT )
	{
		// team match?
		if ( g_teamplay )
		{
			UTIL_LogPrintf( "\"%s<%i><%s><%s>\" killed \"%s<%i><%s><%s>\" with \"%s\"\n",  
				STRING( pKiller->netname ),
				GETPLAYERUSERID( ENT(pKiller) ),
				GETPLAYERAUTHID( ENT(pKiller) ),
				g_engfuncs.pfnInfoKeyValue( g_engfuncs.pfnGetInfoKeyBuffer( ENT(pKiller) ), "model" ),
				STRING( pVictim->pev->netname ),
				GETPLAYERUSERID( pVictim->edict() ),
				GETPLAYERAUTHID( pVictim->edict() ),
				g_engfuncs.pfnInfoKeyValue( g_engfuncs.pfnGetInfoKeyBuffer( pVictim->edict() ), "model" ),
				killer_weapon_name );
		}
		else
		{
			UTIL_LogPrintf( "\"%s<%i><%s><%i>\" killed \"%s<%i><%s><%i>\" with \"%s\"\n",  
				STRING( pKiller->netname ),
				GETPLAYERUSERID( ENT(pKiller) ),
				GETPLAYERAUTHID( ENT(pKiller) ),
				GETPLAYERUSERID( ENT(pKiller) ),
				STRING( pVictim->pev->netname ),
				GETPLAYERUSERID( pVictim->edict() ),
				GETPLAYERAUTHID( pVictim->edict() ),
				GETPLAYERUSERID( pVictim->edict() ),
				killer_weapon_name );
		}
	}
	else
	{ 
		// killed by the world

		// team match?
		if ( g_teamplay )
		{
			UTIL_LogPrintf( "\"%s<%i><%s><%s>\" committed suicide with \"%s\" (world)\n",
				STRING( pVictim->pev->netname ), 
				GETPLAYERUSERID( pVictim->edict() ), 
				GETPLAYERAUTHID( pVictim->edict() ),
				g_engfuncs.pfnInfoKeyValue( g_engfuncs.pfnGetInfoKeyBuffer( pVictim->edict() ), "model" ),
				killer_weapon_name );		
		}
		else
		{
			UTIL_LogPrintf( "\"%s<%i><%s><%i>\" committed suicide with \"%s\" (world)\n",
				STRING( pVictim->pev->netname ), 
				GETPLAYERUSERID( pVictim->edict() ), 
				GETPLAYERAUTHID( pVictim->edict() ),
				GETPLAYERUSERID( pVictim->edict() ),
				killer_weapon_name );		
		}
	}

	MESSAGE_BEGIN( MSG_SPEC, SVC_DIRECTOR );
		WRITE_BYTE ( 9 );	// command length in bytes
		WRITE_BYTE ( DRC_CMD_EVENT );	// player killed
		WRITE_SHORT( ENTINDEX(pVictim->edict()) );	// index number of primary entity
		if (pevInflictor)
			WRITE_SHORT( ENTINDEX(ENT(pevInflictor)) );	// index number of secondary entity
		else
			WRITE_SHORT( ENTINDEX(ENT(pKiller)) );	// index number of secondary entity
		WRITE_LONG( 7 | DRC_FLAG_DRAMATIC);   // eventflags (priority and flags)
	MESSAGE_END();

//  Print a standard message
	// TODO: make this go direct to console
	return; // just remove for now
/*
	char	szText[ 128 ];

	if ( pKiller->flags & FL_MONSTER )
	{
		// killed by a monster
		strcpy ( szText, STRING( pVictim->pev->netname ) );
		strcat ( szText, " was killed by a monster.\n" );
		return;
	}

	if ( pKiller == pVictim->pev )
	{
		strcpy ( szText, STRING( pVictim->pev->netname ) );
		strcat ( szText, " commited suicide.\n" );
	}
	else if ( pKiller->flags & FL_CLIENT )
	{
		strcpy ( szText, STRING( pKiller->netname ) );

		strcat( szText, " : " );
		strcat( szText, killer_weapon_name );
		strcat( szText, " : " );

		strcat ( szText, STRING( pVictim->pev->netname ) );
		strcat ( szText, "\n" );
	}
	else if ( FClassnameIs ( pKiller, "worldspawn" ) )
	{
		strcpy ( szText, STRING( pVictim->pev->netname ) );
		strcat ( szText, " fell or drowned or something.\n" );
	}
	else if ( pKiller->solid == SOLID_BSP )
	{
		strcpy ( szText, STRING( pVictim->pev->netname ) );
		strcat ( szText, " was mooshed.\n" );
	}
	else
	{
		strcpy ( szText, STRING( pVictim->pev->netname ) );
		strcat ( szText, " died mysteriously.\n" );
	}

	UTIL_ClientPrintAll( szText );
*/
}

//=========================================================
// PlayerGotWeapon - player has grabbed a weapon that was
// sitting in the world
//=========================================================
void CHalfLifeMultiplay :: PlayerGotWeapon( CBasePlayer *pPlayer, CBasePlayerItem *pWeapon )
{
}

//=========================================================
// FlWeaponRespawnTime - what is the time in the future
// at which this weapon may spawn?
//=========================================================
float CHalfLifeMultiplay :: FlWeaponRespawnTime( CBasePlayerItem *pWeapon )
{
	if ( weaponstay.value > 0 )
	{
		// make sure it's only certain weapons
		if ( !(pWeapon->iFlags() & ITEM_FLAG_LIMITINWORLD) )
		{
			return gpGlobals->time + 0;		// weapon respawns almost instantly
		}
	}

	return gpGlobals->time + WEAPON_RESPAWN_TIME;
}

// when we are within this close to running out of entities,  items 
// marked with the ITEM_FLAG_LIMITINWORLD will delay their respawn
#define ENTITY_INTOLERANCE	100

//=========================================================
// FlWeaponRespawnTime - Returns 0 if the weapon can respawn 
// now,  otherwise it returns the time at which it can try
// to spawn again.
//=========================================================
float CHalfLifeMultiplay :: FlWeaponTryRespawn( CBasePlayerItem *pWeapon )
{
	if ( pWeapon && (pWeapon->m_iId > 0 && pWeapon->m_iId < MAX_WEAPONS) && (pWeapon->iFlags() & ITEM_FLAG_LIMITINWORLD) )
	{
		if ( NUMBER_OF_ENTITIES() < (gpGlobals->maxEntities - ENTITY_INTOLERANCE) )
			return 0;

		// we're past the entity tolerance level,  so delay the respawn
		return FlWeaponRespawnTime( pWeapon );
	}

	return 0;
}

//=========================================================
// VecWeaponRespawnSpot - where should this weapon spawn?
// Some game variations may choose to randomize spawn locations
//=========================================================
Vector CHalfLifeMultiplay :: VecWeaponRespawnSpot( CBasePlayerItem *pWeapon )
{
	return pWeapon->pev->origin;
}

//=========================================================
// WeaponShouldRespawn - any conditions inhibiting the
// respawning of this weapon?
//=========================================================
int CHalfLifeMultiplay :: WeaponShouldRespawn( CBasePlayerItem *pWeapon )
{
	if ( pWeapon->pev->spawnflags & SF_NORESPAWN )
	{
		return GR_WEAPON_RESPAWN_NO;
	}

	return GR_WEAPON_RESPAWN_YES;
}

//=========================================================
// CanHaveWeapon - returns FALSE if the player is not allowed
// to pick up this weapon
//=========================================================
BOOL CHalfLifeMultiplay::CanHavePlayerItem( CBasePlayer *pPlayer, CBasePlayerItem *pItem )
{
	if ( weaponstay.value > 0 )
	{
		if ( pItem->iFlags() & ITEM_FLAG_LIMITINWORLD )
			return CGameRules::CanHavePlayerItem( pPlayer, pItem );

		// check if the player already has this weapon
		for ( int i = 0 ; i < MAX_ITEM_TYPES ; i++ )
		{
			CBasePlayerItem *it = pPlayer->m_rgpPlayerItems[i];

			while ( it != NULL )
			{
				if ( it->m_iId == pItem->m_iId )
				{
					return FALSE;
				}

				it = it->m_pNext;
			}
		}
	}

	return CGameRules::CanHavePlayerItem( pPlayer, pItem );
}

BOOL CHalfLifeMultiplay::CanHavePlayerAmmo( CBasePlayer *pPlayer, CBasePlayerAmmo *pAmmo )
{
	return CGameRules::CanHavePlayerAmmo( pPlayer, pAmmo );
}

//=========================================================
//=========================================================
BOOL CHalfLifeMultiplay::CanHaveNamedItem( CBasePlayer *pPlayer, const char *pszItemName )
{
	if (disallowlist.string && strstr(disallowlist.string, pszItemName)) {
		ALERT(at_aiconsole, "%s has been disallowed on the server.\n", pszItemName);
		return FALSE;
	}

	// Do not allow giving items in dualsonly mode
	if (dualsonly.value) {
		if (strncmp(pszItemName, "weapon_fists", 12) != 0 && 
			strncmp(pszItemName, "weapon_dual_", 12) != 0) {
			return FALSE;
		}
	}

	if (g_pGameRules->IsSnowballFight()) {
		if (strncmp(pszItemName, "weapon_fists", 12) != 0 &&
			strncmp(pszItemName, "weapon_snowball", 15) != 0 &&
			strncmp(pszItemName, "weapon_vice", 11) != 0 &&
			strncmp(pszItemName, "weapon_glauncher", 16) != 0) {
			return FALSE;
		}
	}

	return TRUE;
}

//=========================================================
//=========================================================
BOOL CHalfLifeMultiplay::CanHaveItem( CBasePlayer *pPlayer, CItem *pItem )
{
	return TRUE;
}

//=========================================================
//=========================================================
void CHalfLifeMultiplay::PlayerGotItem( CBasePlayer *pPlayer, CItem *pItem )
{
}

//=========================================================
//=========================================================
int CHalfLifeMultiplay::ItemShouldRespawn( CItem *pItem )
{
	if ( pItem->pev->spawnflags & SF_NORESPAWN )
	{
		return GR_ITEM_RESPAWN_NO;
	}

	return GR_ITEM_RESPAWN_YES;
}


//=========================================================
// At what time in the future may this Item respawn?
//=========================================================
float CHalfLifeMultiplay::FlItemRespawnTime( CItem *pItem )
{
	return gpGlobals->time + ITEM_RESPAWN_TIME;
}

//=========================================================
// Where should this item respawn?
// Some game variations may choose to randomize spawn locations
//=========================================================
Vector CHalfLifeMultiplay::VecItemRespawnSpot( CItem *pItem )
{
	return pItem->pev->origin;
}

//=========================================================
//=========================================================
void CHalfLifeMultiplay::PlayerGotAmmo( CBasePlayer *pPlayer, char *szName, int iCount )
{
}

//=========================================================
//=========================================================
BOOL CHalfLifeMultiplay::IsAllowedToSpawn( CBaseEntity *pEntity )
{
//	if ( pEntity->pev->flags & FL_MONSTER )
//		return FALSE;

	if (g_GameInProgress == TRUE && pEntity->IsPlayer()) {
		return FALSE;
	}

	if (!spawnweapons.value &&
		(strncmp(STRING(pEntity->pev->classname), "weapon_", 7) == 0 || strncmp(STRING(pEntity->pev->classname), "ammo_", 5) == 0))
	{
		return FALSE;
	}

	if (!spawnitems.value &&
		strncmp(STRING(pEntity->pev->classname), "item_", 5) == 0)
	{
		return FALSE;
	}

	if (disallowlist.string && strstr(disallowlist.string, STRING(pEntity->pev->classname))) {
		ALERT(at_aiconsole, "%s has been disallowed on the server.\n", STRING(pEntity->pev->classname));
		return FALSE;
	}

	const char* dualWeaponList[] = {
		"weapon_dual_wrench",
		"weapon_dual_glock",
		"weapon_dual_deagle",
		"weapon_dual_mag60",
		"weapon_dual_smg",
		"weapon_dual_usas",
		"weapon_dual_rpg",
		"weapon_dual_flamethrower"
	};

	if (dualsonly.value && strncmp(STRING(pEntity->pev->classname), "weapon_", 7) == 0)
	{
		// Allow addition weapons that are thrown
		if (strncmp(STRING(pEntity->pev->classname), "weapon_fists", 12) == 0 ||
			strncmp(STRING(pEntity->pev->classname), "weapon_wrench", 12) == 0 ||
			strncmp(STRING(pEntity->pev->classname), "weapon_crowbar", 14) == 0 ||
			strncmp(STRING(pEntity->pev->classname), "weapon_knife", 12) == 0)
			return TRUE;

		if (strncmp(STRING(pEntity->pev->classname), "weapon_dual_", 12) != 0)
		{
			CBaseEntity::Create((char *)dualWeaponList[RANDOM_LONG(0,ARRAYSIZE(dualWeaponList)-1)], pEntity->pev->origin, pEntity->pev->angles, pEntity->pev->owner);
			return FALSE;
		}

		return TRUE;
	}

	if (g_GameMode == GAME_SNOWBALL && 
		(strncmp(STRING(pEntity->pev->classname), "weapon_", 7) == 0 ||
		strncmp(STRING(pEntity->pev->classname), "ammo_", 5) == 0))
	{
		if (!stricmp(STRING(pEntity->pev->classname), "weapon_fists") ||
			!stricmp(STRING(pEntity->pev->classname), "weapon_vice")) {
			return TRUE;
		}

		if (strncmp(STRING(pEntity->pev->classname), "weapon_snowball", 15) != 0)
		{
			if (RANDOM_LONG(0, 8) == 0)
				CBaseEntity::Create("rune_ammo", pEntity->pev->origin, pEntity->pev->angles, pEntity->pev->owner);
			else
				CBaseEntity::Create("weapon_snowball", pEntity->pev->origin, pEntity->pev->angles, pEntity->pev->owner);
			return FALSE;
		}
	}

	return TRUE;
}

//=========================================================
//=========================================================
int CHalfLifeMultiplay::AmmoShouldRespawn( CBasePlayerAmmo *pAmmo )
{
	if ( pAmmo->pev->spawnflags & SF_NORESPAWN )
	{
		return GR_AMMO_RESPAWN_NO;
	}

	return GR_AMMO_RESPAWN_YES;
}

//=========================================================
//=========================================================
float CHalfLifeMultiplay::FlAmmoRespawnTime( CBasePlayerAmmo *pAmmo )
{
	return gpGlobals->time + AMMO_RESPAWN_TIME;
}

//=========================================================
//=========================================================
Vector CHalfLifeMultiplay::VecAmmoRespawnSpot( CBasePlayerAmmo *pAmmo )
{
	return pAmmo->pev->origin;
}

//=========================================================
//=========================================================
float CHalfLifeMultiplay::FlHealthChargerRechargeTime( void )
{
	return 60;
}


float CHalfLifeMultiplay::FlHEVChargerRechargeTime( void )
{
	return 30;
}

//=========================================================
//=========================================================
int CHalfLifeMultiplay::DeadPlayerWeapons( CBasePlayer *pPlayer )
{
	if (g_pGameRules->MutatorEnabled(MUTATOR_MAXPACK))
		return GR_PLR_DROP_GUN_ALL;
	else if (g_pGameRules->IsSnowballFight())
		return GR_PLR_DROP_GUN_NO;
	else
		return GR_PLR_DROP_GUN_ACTIVE;
}

//=========================================================
//=========================================================
int CHalfLifeMultiplay::DeadPlayerAmmo( CBasePlayer *pPlayer )
{
	if (g_pGameRules->MutatorEnabled(MUTATOR_MAXPACK))
		return GR_PLR_DROP_AMMO_ALL;
	else if (g_pGameRules->IsSnowballFight())
		return GR_PLR_DROP_AMMO_NO;
	else
		return GR_PLR_DROP_AMMO_ACTIVE;
}

BOOL CHalfLifeMultiplay::IsAllowedSingleWeapon( CBaseEntity *pEntity )
{
	return TRUE;
}

BOOL CHalfLifeMultiplay::IsAllowedToDropWeapon( CBasePlayer *pPlayer )
{
	if (g_pGameRules->IsSnowballFight())
		return FALSE;
	else
		return TRUE;
}

BOOL CHalfLifeMultiplay::IsAllowedToHolsterWeapon( void )
{
	return holsterweapons.value;
}

edict_t *CHalfLifeMultiplay::GetPlayerSpawnSpot( CBasePlayer *pPlayer )
{
	edict_t *pentSpawnSpot = CGameRules::GetPlayerSpawnSpot( pPlayer );	
	if ( IsMultiplayer() && pentSpawnSpot->v.target )
	{
		FireTargets( STRING(pentSpawnSpot->v.target), pPlayer, pPlayer, USE_TOGGLE, 0 );
	}

	return pentSpawnSpot;
}


//=========================================================
//=========================================================
int CHalfLifeMultiplay::PlayerRelationship( CBaseEntity *pPlayer, CBaseEntity *pTarget )
{
	// half life deathmatch has only enemies
	return GR_NOTTEAMMATE;
}

BOOL CHalfLifeMultiplay :: PlayFootstepSounds( CBasePlayer *pl, float fvol )
{
	if ( g_footsteps && g_footsteps->value == 0 )
		return FALSE;

	if ( pl->IsOnLadder() || pl->pev->velocity.Length2D() > 220 )
		return TRUE;  // only make step sounds in multiplayer if the player is moving fast enough

	return TRUE;
}

BOOL CHalfLifeMultiplay :: FAllowFlashlight( void ) 
{ 
	return flashlight.value != 0; 
}

//=========================================================
//=========================================================
BOOL CHalfLifeMultiplay :: FAllowMonsters( void )
{
	return ( allowmonsters.value != 0 );
}

//=========================================================
//=========================================================
#if defined( GRAPPLING_HOOK )
BOOL CHalfLifeMultiplay :: AllowGrapplingHook( CBasePlayer *pPlayer )
{
	return ( grapplinghook.value );
}
# endif

//=========================================================
//======== CHalfLifeMultiplay private functions ===========
#define INTERMISSION_TIME		6

void CHalfLifeMultiplay :: GoToIntermission( void )
{
	if ( g_fGameOver )
		return;  // intermission has already been triggered, so ignore.

	PauseMutators();

	// RTV votes are in-match only: settle any still open so none overlaps (and
	// swallows) the end-of-game vote phases. Must run before the voting setup
	// below, since a winning gameplay/map RTV sets m_bSkipIntermissionVoting.
	SettleOpenRTVVotes();

	MESSAGE_BEGIN(MSG_ALL, SVC_INTERMISSION);
	MESSAGE_END();

	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *plr = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if ( plr )
		{
			if ( plr->pev->flags & FL_FAKECLIENT )
				plr->EnableControl(FALSE);
			
			plr->m_fHasRune = 0;
			ResetPlayerSettings(plr);
		}
	}

	// bounds check
	int time = (int)CVAR_GET_FLOAT( "mp_chattime" );
	if ( time < 1 )
		CVAR_SET_STRING( "mp_chattime", "1" );
	else if ( time > MAX_INTERMISSION_TIME )
		CVAR_SET_STRING( "mp_chattime", UTIL_dtos1( MAX_INTERMISSION_TIME ) );

	m_flIntermissionEndTime = gpGlobals->time + ( (int)mp_chattime.value );
	g_flIntermissionStartTime = gpGlobals->time;
	m_flIntermissionVoteShift = 0;
	m_fEarlyCloseNoticeEnd = 0;
	m_fIdleCloseNoticeEnd = 0;

	if (voting.value >= 10 && !m_bSkipIntermissionVoting)
	{
		m_flIntermissionEndTime += (voting.value * 5) + (VOTE_TRANSITION_TIME * 5);
		m_iVoteUnderway = VOTE_GAMEPLAY_TRANSITION;
	}
	else
	{
		m_iVoteUnderway = 0;
	}

	// Clear previous message at intermission
	UTIL_ClientPrintAll(HUD_PRINTCENTER, "");

	g_fGameOver = TRUE;
	m_iEndIntermissionButtonHit = FALSE;
}

#define MAX_RULE_BUFFER 1024

typedef struct mapcycle_item_s
{
	struct mapcycle_item_s *next;

	char mapname[ 32 ];
	int  minplayers, maxplayers;
	char rulebuffer[ MAX_RULE_BUFFER ];
} mapcycle_item_t;

typedef struct mapcycle_s
{
	struct mapcycle_item_s *items;
	struct mapcycle_item_s *next_item;
} mapcycle_t;

/*
==============
DestroyMapCycle

Clean up memory used by mapcycle when switching it
==============
*/
void DestroyMapCycle( mapcycle_t *cycle )
{
	mapcycle_item_t *p, *n, *start;
	p = cycle->items;
	if ( p )
	{
		start = p;
		p = p->next;
		while ( p != start )
		{
			n = p->next;
			delete p;
			p = n;
		}
		
		delete cycle->items;
	}
	cycle->items = NULL;
	cycle->next_item = NULL;
}

static char com_token[ 1500 ];

/*
==============
COM_Parse

Parse a token out of a string
==============
*/
char *COM_Parse (char *data)
{
	int             c;
	int             len;
	
	len = 0;
	com_token[0] = 0;
	
	if (!data)
		return NULL;
		
// skip whitespace
skipwhite:
	while ( (c = *data) <= ' ')
	{
		if (c == 0)
			return NULL;                    // end of file;
		data++;
	}
	
// skip // comments
	if (c=='/' && data[1] == '/')
	{
		while (*data && *data != '\n')
			data++;
		goto skipwhite;
	}
	

// handle quoted strings specially
	if (c == '\"')
	{
		data++;
		while (1)
		{
			c = *data++;
			if (c=='\"' || !c)
			{
				com_token[len] = 0;
				return data;
			}
			com_token[len] = c;
			len++;
		}
	}

// parse single characters
	if (c=='{' || c=='}'|| c==')'|| c=='(' || c=='\'' || c == ',' )
	{
		com_token[len] = c;
		len++;
		com_token[len] = 0;
		return data+1;
	}

// parse a regular word
	do
	{
		com_token[len] = c;
		data++;
		len++;
		c = *data;
	if (c=='{' || c=='}'|| c==')'|| c=='(' || c=='\'' || c == ',' )
			break;
	} while (c>32);
	
	com_token[len] = 0;
	return data;
}

/*
==============
COM_TokenWaiting

Returns 1 if additional data is waiting to be processed on this line
==============
*/
int COM_TokenWaiting( char *buffer )
{
	char *p;

	p = buffer;
	while ( *p && *p!='\n')
	{
		if ( !isspace( *p ) || isalnum( *p ) )
			return 1;

		p++;
	}

	return 0;
}



/*
==============
ReloadMapCycleFile


Parses mapcycle.txt file into mapcycle_t structure
==============
*/
int ReloadMapCycleFile( char *filename, mapcycle_t *cycle )
{
	char szBuffer[ MAX_RULE_BUFFER ];
	char szMap[ 32 ];
	int length;
	char *pFileList;
	char *aFileList = pFileList = (char*)LOAD_FILE_FOR_ME( filename, &length );
	int hasbuffer;
	mapcycle_item_s *item, *newlist = NULL, *next;

	if ( pFileList && length )
	{
		// the first map name in the file becomes the default
		while ( 1 )
		{
			hasbuffer = 0;
			memset( szBuffer, 0, MAX_RULE_BUFFER );

			pFileList = COM_Parse( pFileList );
			if ( strlen( com_token ) <= 0 )
				break;

			strcpy( szMap, com_token );

			// Any more tokens on this line?
			if ( COM_TokenWaiting( pFileList ) )
			{
				pFileList = COM_Parse( pFileList );
				if ( strlen( com_token ) > 0 )
				{
					hasbuffer = 1;
					strcpy( szBuffer, com_token );
				}
			}

			// Check map
			if ( IS_MAP_VALID( szMap ) )
			{
				// Create entry
				char *s;

				item = new mapcycle_item_s;

				strcpy( item->mapname, szMap );

				item->minplayers = 0;
				item->maxplayers = 0;

				memset( item->rulebuffer, 0, MAX_RULE_BUFFER );

				if ( hasbuffer )
				{
					s = g_engfuncs.pfnInfoKeyValue( szBuffer, "minplayers" );
					if ( s && s[0] )
					{
						item->minplayers = atoi( s );
						item->minplayers = fmax( item->minplayers, 0 );
						item->minplayers = fmin( item->minplayers, gpGlobals->maxClients );
					}
					s = g_engfuncs.pfnInfoKeyValue( szBuffer, "maxplayers" );
					if ( s && s[0] )
					{
						item->maxplayers = atoi( s );
						item->maxplayers = fmax( item->maxplayers, 0 );
						item->maxplayers = fmin( item->maxplayers, gpGlobals->maxClients );
					}

					// Remove keys
					//
					g_engfuncs.pfnInfo_RemoveKey( szBuffer, "minplayers" );
					g_engfuncs.pfnInfo_RemoveKey( szBuffer, "maxplayers" );

					strcpy( item->rulebuffer, szBuffer );
				}

				item->next = cycle->items;
				cycle->items = item;
			}
			else
			{
				ALERT( at_console, "Skipping %s from mapcycle, not a valid map\n", szMap );
			}

		}

		FREE_FILE( aFileList );
	}

	// Fixup circular list pointer
	item = cycle->items;

	// Reverse it to get original order
	while ( item )
	{
		next = item->next;
		item->next = newlist;
		newlist = item;
		item = next;
	}
	cycle->items = newlist;
	item = cycle->items;

	// Didn't parse anything
	if ( !item )
	{
		return 0;
	}

	while ( item->next )
	{
		item = item->next;
	}
	item->next = cycle->items;
	
	cycle->next_item = item->next;

	return 1;
}

/*
==============
CountPlayers

Determine the current # of active players on the server for map cycling logic
==============
*/
int CountPlayers( void )
{
	int	num = 0;

	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBaseEntity *pEnt = UTIL_PlayerByIndex( i );

		if ( pEnt )
		{
			num = num + 1;
		}
	}

	return num;
}

/*
==============
ExtractCommandString

Parse commands/key value pairs to issue right after map xxx command is issued on server
 level transition
==============
*/
void ExtractCommandString( char *s, char *szCommand )
{
	// Now make rules happen
	char	pkey[512];
	char	value[512];	// use two buffers so compares
								// work without stomping on each other
	char	*o;
	
	if ( *s == '\\' )
		s++;

	while (1)
	{
		o = pkey;
		while ( *s != '\\' )
		{
			if ( !*s )
				return;
			*o++ = *s++;
		}
		*o = 0;
		s++;

		o = value;

		while (*s != '\\' && *s)
		{
			if (!*s)
				return;
			*o++ = *s++;
		}
		*o = 0;

		strcat( szCommand, pkey );
		if ( strlen( value ) > 0 )
		{
			strcat( szCommand, " " );
			strcat( szCommand, value );
		}
		strcat( szCommand, "\n" );

		if (!*s)
			return;
		s++;
	}
}

/*
==============
ParseMapSize

Map a "small"/"medium"/"large"/"mega" string to MAP_SIZE_* constant.
A missing or unknown value returns MAP_SIZE_NONE and warns in the console,
so the vote menu shows no size label instead of a guessed one.
==============
*/
static int ParseMapSize( const char *map, const char *s )
{
	if ( !s || !s[0] )
	{
		ALERT( at_console, "Warning: mapcycle entry %s has no \\size\\ key (small, medium, large or mega); the map vote shows no size for it\n", map );
		return MAP_SIZE_NONE;
	}
	if ( !stricmp( s, "small" ) )  return MAP_SIZE_SMALL;
	if ( !stricmp( s, "medium" ) ) return MAP_SIZE_MEDIUM;
	if ( !stricmp( s, "large" ) )  return MAP_SIZE_LARGE;
	if ( !stricmp( s, "mega" ) )   return MAP_SIZE_MEGA;
	ALERT( at_console, "Warning: mapcycle entry %s has unknown \\size\\%s (use small, medium, large or mega); the map vote shows no size for it\n", map, s );
	return MAP_SIZE_NONE;
}

static int CompareMapNames( const void *a, const void *b )
{
	return stricmp( (const char *)a, (const char *)b );
}

/*
==============
BuildServerMapList

Re-parses the current mapcyclefile cvar into g_szServerMaps[] / g_iServerMapSizes[].
Validates each map (IS_MAP_VALID), reads the optional "\size\" info-string key,
de-duplicates, sorts case-insensitively, and caps at MAX_SERVER_MAPS entries.
==============
*/
void BuildServerMapList( void )
{
	const char *filename = CVAR_GET_STRING( "mapcyclefile" );
	int length;
	char *pFileList = (char *)LOAD_FILE_FOR_ME( (char *)filename, &length );

	g_iServerMapCount = 0;

	if ( pFileList && length )
	{
		// Pair arrays so we can sort name+size together.
		struct entry_t { char name[32]; int size; };
		entry_t entries[MAX_SERVER_MAPS];
		int count = 0;

		char *cursor = pFileList;
		while ( count < MAX_SERVER_MAPS )
		{
			char szMap[32];
			char szRule[MAX_RULE_BUFFER];
			memset( szRule, 0, sizeof(szRule) );

			cursor = COM_Parse( cursor );
			if ( strlen( com_token ) <= 0 )
				break;
			strncpy( szMap, com_token, sizeof(szMap) - 1 );
			szMap[sizeof(szMap) - 1] = 0;

			// Optional info-string buffer on the same line.
			if ( COM_TokenWaiting( cursor ) )
			{
				cursor = COM_Parse( cursor );
				if ( strlen( com_token ) > 0 )
					strncpy( szRule, com_token, sizeof(szRule) - 1 );
			}

			if ( !IS_MAP_VALID( szMap ) )
			{
				ALERT( at_console, "Skipping %s from mapcycle, not a valid map\n", szMap );
				continue;
			}

			// De-dupe (case-insensitive).
			BOOL duplicate = FALSE;
			for ( int i = 0; i < count; i++ )
			{
				if ( !stricmp( entries[i].name, szMap ) )
				{
					duplicate = TRUE;
					break;
				}
			}
			if ( duplicate )
				continue;

			// Parsed after the de-dupe so a repeated line warns only once.
			int size = ParseMapSize( szMap, szRule[0] ? g_engfuncs.pfnInfoKeyValue( szRule, "size" ) : NULL );

			strcpy( entries[count].name, szMap );
			entries[count].size = size;
			count++;
		}

		FREE_FILE( pFileList );

		// Sort alphabetically, case-insensitive, by name.
		// Each entry is sizeof(entry_t); name is at offset 0 so we can pass CompareMapNames.
		qsort( entries, count, sizeof(entry_t), CompareMapNames );

		for ( int i = 0; i < count; i++ )
		{
			strcpy( g_szServerMaps[i], entries[i].name );
			g_iServerMapSizes[i] = entries[i].size;
		}
		g_iServerMapCount = count;
	}

	strncpy( g_szPreviousMapListFile, filename, sizeof(g_szPreviousMapListFile) - 1 );
	g_szPreviousMapListFile[sizeof(g_szPreviousMapListFile) - 1] = 0;

	ALERT( at_console, "BuildServerMapList: %d maps loaded from %s\n", g_iServerMapCount, filename );
}

void EnsureServerMapList( void )
{
	const char *filename = CVAR_GET_STRING( "mapcyclefile" );
	if ( g_iServerMapCount == 0 || strcmp( filename, g_szPreviousMapListFile ) != 0 )
		BuildServerMapList();
}

/*
==============
ChangeLevel

Server is changing to a new level, check mapcycle.txt for map name and setup info
==============
*/
void CHalfLifeMultiplay :: ChangeLevel( void )
{
	static char szPreviousMapCycleFile[ 256 ];
	static mapcycle_t mapcycle;

	char szNextMap[32];
	char szFirstMapInList[32];
	char szCommands[ 1500 ];
	char szRules[ 1500 ];
	int minplayers = 0, maxplayers = 0;
	strcpy( szFirstMapInList, "hldm1" );  // the absolute default level is hldm1

	int	curplayers;
	BOOL do_cycle = TRUE;

	// find the map to change to
	char *mapcfile = (char*)CVAR_GET_STRING( "mapcyclefile" );
	ASSERT( mapcfile != NULL );

	szCommands[ 0 ] = '\0';
	szRules[ 0 ] = '\0';

	curplayers = CountPlayers();

#ifdef _DEBUG
	g_iKickSomeone = 0;
#endif

	// Has the map cycle filename changed?
	if ( stricmp( mapcfile, szPreviousMapCycleFile ) )
	{
		strcpy( szPreviousMapCycleFile, mapcfile );

		DestroyMapCycle( &mapcycle );

		if ( !ReloadMapCycleFile( mapcfile, &mapcycle ) || ( !mapcycle.items ) )
		{
			ALERT( at_console, "Unable to load map cycle file %s\n", mapcfile );
			do_cycle = FALSE;
		}
	}

	if ( do_cycle && mapcycle.items )
	{
		BOOL keeplooking = FALSE;
		BOOL found = FALSE;
		mapcycle_item_s *item;

		// Assume current map
		strcpy( szNextMap, STRING(gpGlobals->mapname) );
		strcpy( szFirstMapInList, STRING(gpGlobals->mapname) );

		// Traverse list
		for ( item = mapcycle.next_item; item->next != mapcycle.next_item; item = item->next )
		{
			keeplooking = FALSE;

			ASSERT( item != NULL );

			if ( item->minplayers != 0 )
			{
				if ( curplayers >= item->minplayers )
				{
					found = TRUE;
					minplayers = item->minplayers;
				}
				else
				{
					keeplooking = TRUE;
				}
			}

			if ( item->maxplayers != 0 )
			{
				if ( curplayers <= item->maxplayers )
				{
					found = TRUE;
					maxplayers = item->maxplayers;
				}
				else
				{
					keeplooking = TRUE;
				}
			}

			if ( keeplooking )
				continue;

			found = TRUE;
			break;
		}

		if ( !found )
		{
			item = mapcycle.next_item;
		}			
		
		// Increment next item pointer
		mapcycle.next_item = item->next;

		// Perform logic on current item
		strcpy( szNextMap, item->mapname );

		ExtractCommandString( item->rulebuffer, szCommands );
		strcpy( szRules, item->rulebuffer );
	}

	if ( !IS_MAP_VALID(szNextMap) )
	{
		strcpy( szNextMap, szFirstMapInList );
	}

	g_fGameOver = TRUE;

	// Intercept map vote
	if (m_iDecidedMapIndex > -1 && m_iDecidedMapIndex < g_iServerMapCount)
	{
		strcpy(szNextMap, g_szServerMaps[m_iDecidedMapIndex]);
	}

	ALERT( at_console, "CHANGE LEVEL: %s\n", szNextMap );
	if ( minplayers || maxplayers )
	{
		ALERT( at_console, "PLAYER COUNT:  min %i max %i current %i\n", minplayers, maxplayers, curplayers );
	}
	if ( strlen( szRules ) > 0 )
	{
		ALERT( at_console, "RULES:  %s\n", szRules );
	}
	
	CHANGE_LEVEL( szNextMap, NULL );
	if ( strlen( szCommands ) > 0 )
	{
		SERVER_COMMAND( szCommands );
	}
}

#define MAX_MOTD_CHUNK	  60
#define MAX_MOTD_LENGTH   1536 // (MAX_MOTD_CHUNK * 4)

void CHalfLifeMultiplay :: SendMOTDToClient( edict_t *client )
{
	// read from the MOTD.txt file
	int length, char_count = 0;
	char *pFileList;
	char *aFileList = pFileList = (char*)LOAD_FILE_FOR_ME( (char *)CVAR_GET_STRING( "motdfile" ), &length );

	// Send the message of the day
	// read it chunk-by-chunk,  and send it in parts

	while ( pFileList && *pFileList && char_count < MAX_MOTD_LENGTH )
	{
		char chunk[MAX_MOTD_CHUNK+1];
		
		if ( strlen( pFileList ) < MAX_MOTD_CHUNK )
		{
			strcpy( chunk, pFileList );
		}
		else
		{
			strncpy( chunk, pFileList, MAX_MOTD_CHUNK );
			chunk[MAX_MOTD_CHUNK] = 0;		// strncpy doesn't always append the null terminator
		}

		char_count += strlen( chunk );
		if ( char_count < MAX_MOTD_LENGTH )
			pFileList = aFileList + char_count; 
		else
			*pFileList = 0;

		MESSAGE_BEGIN( MSG_ONE, gmsgMOTD, NULL, client );
			WRITE_BYTE( *pFileList ? FALSE : TRUE );	// FALSE means there is still more message to come
			WRITE_STRING( chunk );
		MESSAGE_END();
	}

	FREE_FILE( aFileList );
}

extern int gmsgMapList;

#define MAP_LIST_MAPS_PER_CHUNK 4   // header(4) + 4*(name<=32 + size byte) ~= 136 bytes; well under 192-byte cap

/*
==============
SendMapListToClient

Streams the dynamic server map list to one client in chunks. Format per chunk:
  BYTE  seq          // chunk index, 0-based
  BYTE  isLast       // 1 on the final chunk, 0 otherwise
  BYTE  total        // total map count (only meaningful on seq==0)
  BYTE  numInChunk   // number of map entries packed into this chunk (1..MAP_LIST_MAPS_PER_CHUNK)
  repeat numInChunk times:
    BYTE   size      // MAP_SIZE_*
    STRING name      // null-terminated map name
==============
*/
void CHalfLifeMultiplay :: SendMapListToClient( edict_t *client )
{
	if ( !client )
		return;

	EnsureServerMapList();

	int total = g_iServerMapCount;
	int seq = 0;
	int sent = 0;

	// Always send at least one (possibly empty) chunk so the client knows the list arrived.
	do
	{
		int remaining = total - sent;
		int chunkSize = remaining;
		if ( chunkSize > MAP_LIST_MAPS_PER_CHUNK )
			chunkSize = MAP_LIST_MAPS_PER_CHUNK;
		if ( chunkSize < 0 )
			chunkSize = 0;

		BOOL isLast = ( sent + chunkSize >= total ) ? TRUE : FALSE;

		MESSAGE_BEGIN( MSG_ONE, gmsgMapList, NULL, client );
			WRITE_BYTE( seq );
			WRITE_BYTE( isLast ? 1 : 0 );
			WRITE_BYTE( total );
			WRITE_BYTE( chunkSize );
			for ( int i = 0; i < chunkSize; i++ )
			{
				WRITE_BYTE( g_iServerMapSizes[sent + i] );
				WRITE_STRING( g_szServerMaps[sent + i] );
			}
		MESSAGE_END();

		sent += chunkSize;
		seq++;
	}
	while ( sent < total );

	int idx = ENTINDEX( client );
	if ( idx >= 1 && idx <= 32 )
	{
		m_iMapListStreamNext[idx - 1] = -1;
		m_iMapListStreamSeq[idx - 1] = 0;
	}
}

// ---------------------------------------------------------------------------
// Game-options manifest: parser, cache, broadcast, and active-subset builder.
// Mirrors the BuildServerMapList / SendMapListToClient pattern in this file.
// File-format spec lives in workspace/ai/game_options_system.md.
// ---------------------------------------------------------------------------

#define GAME_OPTIONS_MAX_MSG_BYTES      192
#define GAME_OPTIONS_CHUNK_HEADER_BYTES 5    // revision, seq, isLast, total, numInChunk
#define GAME_OPTIONS_CHUNK_BUDGET_BYTES (GAME_OPTIONS_MAX_MSG_BYTES - 4)  // leave a small cushion under cap

static void GameOptionsLogf( int line, const char *fmt, ... )
{
	if ( g_iGameOptionsParseLogCount >= GAME_OPTIONS_PARSE_LOG_LINES )
	{
		g_iGameOptionsParseErrors++;
		return;
	}
	char body[GAME_OPTIONS_PARSE_LOG_WIDTH];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( body, sizeof(body), fmt, ap );
	va_end( ap );
	snprintf( g_szGameOptionsParseLog[g_iGameOptionsParseLogCount], GAME_OPTIONS_PARSE_LOG_WIDTH,
		"line %d: %s", line, body );
	g_iGameOptionsParseLogCount++;
	g_iGameOptionsParseErrors++;
}

// Serialized payload size for one manifest item as written by SendGameOptionsToClient().
static int GameOptionsWireSize( const game_option_t &it )
{
	int bytes = 0;
	bytes += (int)strlen( it.game ) + 1;
	bytes += (int)strlen( it.cvar ) + 1;
	bytes += (int)strlen( it.title ) + 1;
	bytes += 2; // restart + numOptions

	int nopt = it.numOptions;
	if ( nopt < 0 ) nopt = 0;
	if ( nopt > MAX_GAME_OPTION_VALUES ) nopt = MAX_GAME_OPTION_VALUES;
	for ( int o = 0; o < nopt; o++ )
	{
		bytes += (int)strlen( it.labels[o] ) + 1;
		bytes += (int)strlen( it.values[o] ) + 1;
	}

	return bytes;
}

// G1.h forbidden-character guard for option values: the apply step uses
// CVAR_SET_STRING (not SERVER_COMMAND) but we still scrub at parse time so
// operators don't ship a config that silently rejects a row at vote time.
static BOOL GameOptionsValueClean( const char *s )
{
	if ( !s )
		return FALSE;
	for ( const char *p = s; *p; p++ )
	{
		if ( *p == ';' || *p == '\n' || *p == '\r' ||
		     *p == '\"' || *p == '\\' || *p == '$' )
			return FALSE;
	}
	return TRUE;
}

// G1.b: cvar names allow only [A-Za-z0-9_].
static BOOL GameOptionsCvarNameClean( const char *s )
{
	if ( !s || !s[0] )
		return FALSE;
	for ( const char *p = s; *p; p++ )
	{
		char c = *p;
		if ( !( (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
		        (c >= '0' && c <= '9') || c == '_' ) )
			return FALSE;
	}
	return TRUE;
}

// Returns TRUE if `tag` is "*" or matches one of the entries in szGameModeList[].
static BOOL GameOptionsGameTagValid( const char *tag )
{
	if ( !tag || !tag[0] )
		return FALSE;
	if ( !strcmp( tag, "*" ) )
		return TRUE;
	for ( int i = 0; i < TOTAL_GAME_MODES + 1; i++ )
	{
		if ( !stricmp( tag, szGameModeList[i] ) )
			return TRUE;
	}
	return FALSE;
}

// Wraps COM_Parse and tracks 1-based source line numbers for log messages.
// Caller maintains `line`; we count '\n' between the input cursor and the
// freshly-returned token position. com_token receives the parsed token.
static char *GameOptionsParse( char *cursor, int *line )
{
	if ( !cursor )
		return NULL;
	char *next = COM_Parse( cursor );
	// Count newlines we just stepped over (cursor -> com_token start).
	// com_token start isn't exposed, so scan cursor through next and count.
	for ( char *p = cursor; p && p < next; p++ )
	{
		if ( *p == '\n' )
			(*line)++;
	}
	return next;
}

void BuildGameOptionsList( void )
{
	const char *filename = "gameoptions.txt";
	int length = 0;
	char *pFile = (char *)LOAD_FILE_FOR_ME( (char *)filename, &length );

	g_iGameOptionsCount = 0;
	g_iGameOptionsParseErrors = 0;
	g_iGameOptionsParseLogCount = 0;
	memset( g_GameOptions, 0, sizeof(g_GameOptions) );

	strncpy( g_szPreviousGameOptionsFile, filename, sizeof(g_szPreviousGameOptionsFile) - 1 );
	g_szPreviousGameOptionsFile[sizeof(g_szPreviousGameOptionsFile) - 1] = 0;

	if ( !pFile || length <= 0 )
	{
		if ( pFile )
			FREE_FILE( pFile );
		// G2.5: missing file is not an error.
		ALERT( at_notice, "[GameOptions] gameoptions.txt not present; vote phase disabled.\n" );
		return;
	}

	g_iGameOptionsRevision++;

	int line = 1;
	int itemSerial = 0;
	char *cursor = pFile;
	BOOL capped = FALSE;

	while ( cursor )
	{
		cursor = GameOptionsParse( cursor, &line );
		if ( !cursor || !com_token[0] )
			break;

		// Source-style block header: the leading token is the item title.
		// Reject anything that looks like stray punctuation so we resync on
		// malformed files instead of swallowing a brace as a title.
		if ( !strcmp( com_token, "{" ) || !strcmp( com_token, "}" ) )
		{
			GameOptionsLogf( line, "expected item title, got \"%s\"", com_token );
			continue;
		}

		char headerTitle[MAX_GAME_OPTION_TITLE];
		strncpy( headerTitle, com_token, sizeof(headerTitle) - 1 );
		headerTitle[sizeof(headerTitle) - 1] = 0;

		int itemLine = line;
		itemSerial++;

		// G1.j cap: stop reading further items but keep parser well-behaved.
		if ( g_iGameOptionsCount >= MAX_GAME_OPTIONS )
		{
			if ( !capped )
			{
				GameOptionsLogf( itemLine, "reached %d-item cap, ignoring remaining entries", MAX_GAME_OPTIONS );
				capped = TRUE;
			}
			// Skip this whole item block.
			int depth = 0;
			do {
				cursor = GameOptionsParse( cursor, &line );
				if ( !cursor || !com_token[0] )
					break;
				if ( !strcmp( com_token, "{" ) ) depth++;
				else if ( !strcmp( com_token, "}" ) ) depth--;
			} while ( depth > 0 );
			continue;
		}

		// Open brace.
		cursor = GameOptionsParse( cursor, &line );
		if ( !cursor || strcmp( com_token, "{" ) != 0 )
		{
			GameOptionsLogf( itemLine, "item #%d: expected '{'", itemSerial );
			break;
		}

		game_option_t item;
		memset( &item, 0, sizeof(item) );
		item.restart = FALSE;
		item.numOptions = 0;
		BOOL haveCvar = FALSE, haveTitle = TRUE, haveGame = FALSE;
		BOOL itemBad = FALSE;
		strncpy( item.title, headerTitle, MAX_GAME_OPTION_TITLE - 1 );

		while ( cursor )
		{
			cursor = GameOptionsParse( cursor, &line );
			if ( !cursor || !com_token[0] )
			{
				GameOptionsLogf( itemLine, "item #%d: EOF inside block", itemSerial );
				itemBad = TRUE;
				break;
			}
			if ( !strcmp( com_token, "}" ) )
				break;

			char key[64];
			strncpy( key, com_token, sizeof(key) - 1 );
			key[sizeof(key) - 1] = 0;

			if ( !stricmp( key, "options" ) )
			{
				// Expect '{', then label/value pairs until '}'.
				cursor = GameOptionsParse( cursor, &line );
				if ( !cursor || strcmp( com_token, "{" ) != 0 )
				{
					GameOptionsLogf( itemLine, "item #%d: options block missing '{'", itemSerial );
					itemBad = TRUE;
					break;
				}
				while ( cursor )
				{
					cursor = GameOptionsParse( cursor, &line );
					if ( !cursor || !com_token[0] )
					{
						GameOptionsLogf( itemLine, "item #%d: EOF inside options block", itemSerial );
						itemBad = TRUE;
						break;
					}
					if ( !strcmp( com_token, "}" ) )
						break;

					char label[MAX_GAME_OPTION_LABEL];
					strncpy( label, com_token, sizeof(label) - 1 );
					label[sizeof(label) - 1] = 0;

					cursor = GameOptionsParse( cursor, &line );
					if ( !cursor )
					{
						GameOptionsLogf( itemLine, "item #%d: EOF after option label \"%s\"", itemSerial, label );
						itemBad = TRUE;
						break;
					}
					const char *rawValue = com_token; // may be empty string when value omitted as ""

					if ( item.numOptions >= MAX_GAME_OPTION_VALUES )
					{
						GameOptionsLogf( itemLine, "item #%d: more than %d options, extras ignored", itemSerial, MAX_GAME_OPTION_VALUES );
						continue;
					}
					if ( !label[0] || strlen( label ) >= MAX_GAME_OPTION_LABEL )
					{
						GameOptionsLogf( itemLine, "item #%d: option label \"%s\" too long or empty, skipped", itemSerial, label );
						continue;
					}
					const char *effective = ( rawValue && rawValue[0] ) ? rawValue : label;
					if ( strlen( effective ) >= MAX_GAME_OPTION_VALUE )
					{
						GameOptionsLogf( itemLine, "item #%d: option value \"%s\" too long, skipped", itemSerial, effective );
						continue;
					}
					if ( !GameOptionsValueClean( effective ) )
					{
						GameOptionsLogf( itemLine, "item #%d: option value \"%s\" contains forbidden character, skipped", itemSerial, effective );
						continue;
					}
					strncpy( item.labels[item.numOptions], label, MAX_GAME_OPTION_LABEL - 1 );
					strncpy( item.values[item.numOptions], effective, MAX_GAME_OPTION_VALUE - 1 );
					item.numOptions++;
				}
				if ( itemBad ) break;
				continue;
			}

			// All other keys take exactly one value token.
			cursor = GameOptionsParse( cursor, &line );
			if ( !cursor )
			{
				GameOptionsLogf( itemLine, "item #%d: EOF after key \"%s\"", itemSerial, key );
				itemBad = TRUE;
				break;
			}
			const char *value = com_token;

			if ( !stricmp( key, "cvar" ) )
			{
				if ( !value || !value[0] )
				{
					GameOptionsLogf( itemLine, "item #%d: empty cvar field, skipped", itemSerial );
					itemBad = TRUE;
				}
				else if ( strlen( value ) >= MAX_GAME_OPTION_CVAR )
				{
					GameOptionsLogf( itemLine, "item #%d: cvar \"%s\" too long, skipped", itemSerial, value );
					itemBad = TRUE;
				}
				else if ( !GameOptionsCvarNameClean( value ) )
				{
					GameOptionsLogf( itemLine, "item #%d: cvar \"%s\" has invalid characters, skipped", itemSerial, value );
					itemBad = TRUE;
				}
				else
				{
					strncpy( item.cvar, value, MAX_GAME_OPTION_CVAR - 1 );
					haveCvar = TRUE;
				}
			}
			else if ( !stricmp( key, "title" ) )
			{
				// Legacy override: explicit "title" key replaces the block header.
				if ( value && value[0] && strlen( value ) < MAX_GAME_OPTION_TITLE )
				{
					strncpy( item.title, value, MAX_GAME_OPTION_TITLE - 1 );
					haveTitle = TRUE;
				}
				else
				{
					GameOptionsLogf( itemLine, "item #%d: title \"%s\" empty or too long, ignored", itemSerial, value ? value : "" );
				}
			}
			else if ( !stricmp( key, "game" ) )
			{
				if ( !GameOptionsGameTagValid( value ) )
				{
					GameOptionsLogf( itemLine, "item #%d: unknown game tag \"%s\", skipped", itemSerial, value ? value : "" );
					itemBad = TRUE;
				}
				else
				{
					strncpy( item.game, value, MAX_GAME_OPTION_GAME - 1 );
					haveGame = TRUE;
				}
			}
			else if ( !stricmp( key, "restart" ) )
			{
				item.restart = ( atoi( value ) != 0 ) ? TRUE : FALSE;
			}
			else
			{
				// Source-style format: any other key is a vote-option label/value pair.
				const char *effective = ( value && value[0] ) ? value : key;
				if ( item.numOptions >= MAX_GAME_OPTION_VALUES )
				{
					GameOptionsLogf( itemLine, "item #%d: more than %d options, \"%s\" ignored", itemSerial, MAX_GAME_OPTION_VALUES, key );
				}
				else if ( strlen( key ) >= MAX_GAME_OPTION_LABEL )
				{
					GameOptionsLogf( itemLine, "item #%d: option label \"%s\" too long, skipped", itemSerial, key );
				}
				else if ( strlen( effective ) >= MAX_GAME_OPTION_VALUE )
				{
					GameOptionsLogf( itemLine, "item #%d: option value \"%s\" too long, skipped", itemSerial, effective );
				}
				else if ( !GameOptionsValueClean( effective ) )
				{
					GameOptionsLogf( itemLine, "item #%d: option value \"%s\" contains forbidden character, skipped", itemSerial, effective );
				}
				else
				{
					strncpy( item.labels[item.numOptions], key, MAX_GAME_OPTION_LABEL - 1 );
					strncpy( item.values[item.numOptions], effective, MAX_GAME_OPTION_VALUE - 1 );
					item.numOptions++;
				}
			}
		}

		if ( itemBad )
			continue;

		// G1 final checks per accepted item.
		if ( !haveCvar )
		{
			GameOptionsLogf( itemLine, "item #%d: missing cvar field, skipped", itemSerial );
			continue;
		}
		if ( !haveTitle )
		{
			GameOptionsLogf( itemLine, "item #%d (%s): missing title, skipped", itemSerial, item.cvar );
			continue;
		}
		if ( !haveGame )
		{
			GameOptionsLogf( itemLine, "item #%d (%s): missing game tag, skipped", itemSerial, item.cvar );
			continue;
		}
		if ( item.numOptions < 2 )
		{
			GameOptionsLogf( itemLine, "item #%d (%s): need 2-5 options, got %d, skipped", itemSerial, item.cvar, item.numOptions );
			continue;
		}
		int wireBytes = GameOptionsWireSize( item ) + GAME_OPTIONS_CHUNK_HEADER_BYTES;
		if ( wireBytes > GAME_OPTIONS_CHUNK_BUDGET_BYTES )
		{
			GameOptionsLogf( itemLine,
				"item #%d (%s): serialized size %d exceeds %d-byte message budget, skipped",
				itemSerial, item.cvar, wireBytes, GAME_OPTIONS_CHUNK_BUDGET_BYTES );
			continue;
		}
		// G1.c: cvar must be registered with the engine.
		if ( !CVAR_GET_POINTER( item.cvar ) )
		{
			GameOptionsLogf( itemLine, "item #%d: cvar \"%s\" is not registered, skipped", itemSerial, item.cvar );
			continue;
		}
		// G1.i: no duplicate cvar.
		BOOL dup = FALSE;
		for ( int k = 0; k < g_iGameOptionsCount; k++ )
		{
			if ( !stricmp( g_GameOptions[k].cvar, item.cvar ) && !stricmp( g_GameOptions[k].game, item.game ) )
			{
				GameOptionsLogf( itemLine, "item #%d: duplicate cvar \"%s\" already at item %d, skipped", itemSerial, item.cvar, k + 1 );
				dup = TRUE;
				break;
			}
		}
		if ( dup )
			continue;

		g_GameOptions[g_iGameOptionsCount] = item;
		g_iGameOptionsCount++;
	}

	FREE_FILE( pFile );

	int warns = 0;
	int errs = g_iGameOptionsParseErrors;
	ALERT( at_notice, "[GameOptions] Loaded %d item(s) from gameoptions.txt (%d error(s), %d warning(s))\n",
		g_iGameOptionsCount, errs, warns );
	if ( errs > 0 )
		ALERT( at_notice, "[GameOptions] Use 'gameoptions_status' for details.\n" );
	if ( g_iGameOptionsCount == 0 && length > 0 )
		ALERT( at_notice, "[GameOptions] WARNING: no valid items loaded; vote phase will be skipped.\n" );
}

void EnsureGameOptionsList( void )
{
	if ( g_iGameOptionsCount == 0 && g_iGameOptionsRevision == 0 )
		BuildGameOptionsList();
}

// ---------------------------------------------------------------------------
// Global option manifests: serveroptions.txt and botoptions.txt.
// Both share one row format (server_option_t), parser, wire layout and tally;
// they differ only in file name, row cap and storage. Mirrors game-options but
// has no per-row game-mode filter key.
// File-format specs live in workspace/ai/server_options_system.md and
// workspace/ai/bot_options_system.md.
// ---------------------------------------------------------------------------

#define SERVER_OPTIONS_MAX_MSG_BYTES      192
#define SERVER_OPTIONS_CHUNK_HEADER_BYTES 5
#define SERVER_OPTIONS_CHUNK_BUDGET_BYTES (SERVER_OPTIONS_MAX_MSG_BYTES - 4)

struct global_option_manifest_t
{
	const char      *filename;    // parsed with LOAD_FILE_FOR_ME
	const char      *tag;         // log prefix, e.g. "ServerOptions"
	const char      *statusCmd;   // diagnostic console command named in logs
	server_option_t *items;
	int              maxItems;
	int             *count;
	int             *revision;
	int             *parseErrors;
	char           (*parseLog)[SERVER_OPTIONS_PARSE_LOG_WIDTH];
	int             *parseLogCount;
};

static const global_option_manifest_t g_ServerOptionsManifest =
{
	"serveroptions.txt", "ServerOptions", "serveroptions_status",
	g_ServerOptions, MAX_SERVER_OPTIONS,
	&g_iServerOptionsCount, &g_iServerOptionsRevision, &g_iServerOptionsParseErrors,
	g_szServerOptionsParseLog, &g_iServerOptionsParseLogCount
};

static const global_option_manifest_t g_BotOptionsManifest =
{
	"botoptions.txt", "BotOptions", "botoptions_status",
	g_BotOptions, MAX_BOT_OPTIONS,
	&g_iBotOptionsCount, &g_iBotOptionsRevision, &g_iBotOptionsParseErrors,
	g_szBotOptionsParseLog, &g_iBotOptionsParseLogCount
};

static void GlobalOptionsLogf( const global_option_manifest_t &m, int line, const char *fmt, ... )
{
	if ( *m.parseLogCount >= SERVER_OPTIONS_PARSE_LOG_LINES )
	{
		(*m.parseErrors)++;
		return;
	}
	char body[SERVER_OPTIONS_PARSE_LOG_WIDTH];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( body, sizeof(body), fmt, ap );
	va_end( ap );
	snprintf( m.parseLog[*m.parseLogCount], SERVER_OPTIONS_PARSE_LOG_WIDTH,
		"line %d: %s", line, body );
	(*m.parseLogCount)++;
	(*m.parseErrors)++;
}

static int ServerOptionsWireSize( const server_option_t &it )
{
	int bytes = 0;
	bytes += (int)strlen( it.cvar ) + 1;
	bytes += (int)strlen( it.title ) + 1;
	bytes += 2; // restart + numOptions

	int nopt = it.numOptions;
	if ( nopt < 0 ) nopt = 0;
	if ( nopt > MAX_SERVER_OPTION_VALUES ) nopt = MAX_SERVER_OPTION_VALUES;
	for ( int o = 0; o < nopt; o++ )
	{
		bytes += (int)strlen( it.labels[o] ) + 1;
		bytes += (int)strlen( it.values[o] ) + 1;
	}

	return bytes;
}

static void BuildGlobalOptionsList( const global_option_manifest_t &m )
{
	int length = 0;
	char *pFile = (char *)LOAD_FILE_FOR_ME( (char *)m.filename, &length );

	*m.count = 0;
	*m.parseErrors = 0;
	*m.parseLogCount = 0;
	memset( m.items, 0, sizeof(server_option_t) * m.maxItems );

	if ( !pFile || length <= 0 )
	{
		if ( pFile )
			FREE_FILE( pFile );
		ALERT( at_notice, "[%s] %s not present; vote phase disabled.\n", m.tag, m.filename );
		return;
	}

	(*m.revision)++;

	int line = 1;
	int itemSerial = 0;
	char *cursor = pFile;
	BOOL capped = FALSE;

	while ( cursor )
	{
		cursor = GameOptionsParse( cursor, &line );
		if ( !cursor || !com_token[0] )
			break;

		if ( !strcmp( com_token, "{" ) || !strcmp( com_token, "}" ) )
		{
			GlobalOptionsLogf( m, line, "expected item title, got \"%s\"", com_token );
			continue;
		}

		char headerTitle[MAX_SERVER_OPTION_TITLE];
		strncpy( headerTitle, com_token, sizeof(headerTitle) - 1 );
		headerTitle[sizeof(headerTitle) - 1] = 0;

		int itemLine = line;
		itemSerial++;

		if ( *m.count >= m.maxItems )
		{
			if ( !capped )
			{
				GlobalOptionsLogf( m, itemLine, "reached %d-item cap, ignoring remaining entries", m.maxItems );
				capped = TRUE;
			}
			int depth = 0;
			do {
				cursor = GameOptionsParse( cursor, &line );
				if ( !cursor || !com_token[0] )
					break;
				if ( !strcmp( com_token, "{" ) ) depth++;
				else if ( !strcmp( com_token, "}" ) ) depth--;
			} while ( depth > 0 );
			continue;
		}

		cursor = GameOptionsParse( cursor, &line );
		if ( !cursor || strcmp( com_token, "{" ) != 0 )
		{
			GlobalOptionsLogf( m, itemLine, "item #%d: expected '{'", itemSerial );
			break;
		}

		server_option_t item;
		memset( &item, 0, sizeof(item) );
		item.restart = FALSE;
		item.numOptions = 0;
		BOOL haveCvar = FALSE, haveTitle = TRUE;
		BOOL itemBad = FALSE;
		strncpy( item.title, headerTitle, MAX_SERVER_OPTION_TITLE - 1 );

		while ( cursor )
		{
			cursor = GameOptionsParse( cursor, &line );
			if ( !cursor || !com_token[0] )
			{
				GlobalOptionsLogf( m, itemLine, "item #%d: EOF inside block", itemSerial );
				itemBad = TRUE;
				break;
			}
			if ( !strcmp( com_token, "}" ) )
				break;

			char key[64];
			strncpy( key, com_token, sizeof(key) - 1 );
			key[sizeof(key) - 1] = 0;

			if ( !stricmp( key, "options" ) )
			{
				cursor = GameOptionsParse( cursor, &line );
				if ( !cursor || strcmp( com_token, "{" ) != 0 )
				{
					GlobalOptionsLogf( m, itemLine, "item #%d: options block missing '{'", itemSerial );
					itemBad = TRUE;
					break;
				}
				while ( cursor )
				{
					cursor = GameOptionsParse( cursor, &line );
					if ( !cursor || !com_token[0] )
					{
						GlobalOptionsLogf( m, itemLine, "item #%d: EOF inside options block", itemSerial );
						itemBad = TRUE;
						break;
					}
					if ( !strcmp( com_token, "}" ) )
						break;

					char label[MAX_SERVER_OPTION_LABEL];
					strncpy( label, com_token, sizeof(label) - 1 );
					label[sizeof(label) - 1] = 0;

					cursor = GameOptionsParse( cursor, &line );
					if ( !cursor )
					{
						GlobalOptionsLogf( m, itemLine, "item #%d: EOF after option label \"%s\"", itemSerial, label );
						itemBad = TRUE;
						break;
					}
					const char *rawValue = com_token;

					if ( item.numOptions >= MAX_SERVER_OPTION_VALUES )
					{
						GlobalOptionsLogf( m, itemLine, "item #%d: more than %d options, extras ignored", itemSerial, MAX_SERVER_OPTION_VALUES );
						continue;
					}
					if ( !label[0] || strlen( label ) >= MAX_SERVER_OPTION_LABEL )
					{
						GlobalOptionsLogf( m, itemLine, "item #%d: option label \"%s\" too long or empty, skipped", itemSerial, label );
						continue;
					}
					const char *effective = ( rawValue && rawValue[0] ) ? rawValue : label;
					if ( strlen( effective ) >= MAX_SERVER_OPTION_VALUE )
					{
						GlobalOptionsLogf( m, itemLine, "item #%d: option value \"%s\" too long, skipped", itemSerial, effective );
						continue;
					}
					if ( !GameOptionsValueClean( effective ) )
					{
						GlobalOptionsLogf( m, itemLine, "item #%d: option value \"%s\" contains forbidden character, skipped", itemSerial, effective );
						continue;
					}
					strncpy( item.labels[item.numOptions], label, MAX_SERVER_OPTION_LABEL - 1 );
					strncpy( item.values[item.numOptions], effective, MAX_SERVER_OPTION_VALUE - 1 );
					item.numOptions++;
				}
				if ( itemBad ) break;
				continue;
			}

			cursor = GameOptionsParse( cursor, &line );
			if ( !cursor )
			{
				GlobalOptionsLogf( m, itemLine, "item #%d: EOF after key \"%s\"", itemSerial, key );
				itemBad = TRUE;
				break;
			}
			const char *value = com_token;

			if ( !stricmp( key, "cvar" ) )
			{
				if ( !value || !value[0] )
				{
					GlobalOptionsLogf( m, itemLine, "item #%d: empty cvar field, skipped", itemSerial );
					itemBad = TRUE;
				}
				else if ( strlen( value ) >= MAX_SERVER_OPTION_CVAR )
				{
					GlobalOptionsLogf( m, itemLine, "item #%d: cvar \"%s\" too long, skipped", itemSerial, value );
					itemBad = TRUE;
				}
				else if ( !GameOptionsCvarNameClean( value ) )
				{
					GlobalOptionsLogf( m, itemLine, "item #%d: cvar \"%s\" has invalid characters, skipped", itemSerial, value );
					itemBad = TRUE;
				}
				else
				{
					strncpy( item.cvar, value, MAX_SERVER_OPTION_CVAR - 1 );
					haveCvar = TRUE;
				}
			}
			else if ( !stricmp( key, "title" ) )
			{
				if ( value && value[0] && strlen( value ) < MAX_SERVER_OPTION_TITLE )
				{
					strncpy( item.title, value, MAX_SERVER_OPTION_TITLE - 1 );
					haveTitle = TRUE;
				}
				else
				{
					GlobalOptionsLogf( m, itemLine, "item #%d: title \"%s\" empty or too long, ignored", itemSerial, value ? value : "" );
				}
			}
			else if ( !stricmp( key, "restart" ) )
			{
				item.restart = ( atoi( value ) != 0 ) ? TRUE : FALSE;
			}
			else if ( !stricmp( key, "game" ) )
			{
				GlobalOptionsLogf( m, itemLine, "item #%d: key \"game\" is not supported in %s", itemSerial, m.filename );
				itemBad = TRUE;
			}
			else
			{
				const char *effective = ( value && value[0] ) ? value : key;
				if ( item.numOptions >= MAX_SERVER_OPTION_VALUES )
				{
					GlobalOptionsLogf( m, itemLine, "item #%d: more than %d options, \"%s\" ignored", itemSerial, MAX_SERVER_OPTION_VALUES, key );
				}
				else if ( strlen( key ) >= MAX_SERVER_OPTION_LABEL )
				{
					GlobalOptionsLogf( m, itemLine, "item #%d: option label \"%s\" too long, skipped", itemSerial, key );
				}
				else if ( strlen( effective ) >= MAX_SERVER_OPTION_VALUE )
				{
					GlobalOptionsLogf( m, itemLine, "item #%d: option value \"%s\" too long, skipped", itemSerial, effective );
				}
				else if ( !GameOptionsValueClean( effective ) )
				{
					GlobalOptionsLogf( m, itemLine, "item #%d: option value \"%s\" contains forbidden character, skipped", itemSerial, effective );
				}
				else
				{
					strncpy( item.labels[item.numOptions], key, MAX_SERVER_OPTION_LABEL - 1 );
					strncpy( item.values[item.numOptions], effective, MAX_SERVER_OPTION_VALUE - 1 );
					item.numOptions++;
				}
			}
		}

		if ( itemBad )
			continue;

		if ( !haveCvar )
		{
			GlobalOptionsLogf( m, itemLine, "item #%d: missing cvar field, skipped", itemSerial );
			continue;
		}
		if ( !haveTitle )
		{
			GlobalOptionsLogf( m, itemLine, "item #%d (%s): missing title, skipped", itemSerial, item.cvar );
			continue;
		}
		if ( item.numOptions < 2 )
		{
			GlobalOptionsLogf( m, itemLine, "item #%d (%s): need 2-5 options, got %d, skipped", itemSerial, item.cvar, item.numOptions );
			continue;
		}
		int wireBytes = ServerOptionsWireSize( item ) + SERVER_OPTIONS_CHUNK_HEADER_BYTES;
		if ( wireBytes > SERVER_OPTIONS_CHUNK_BUDGET_BYTES )
		{
			GlobalOptionsLogf( m, itemLine,
				"item #%d (%s): serialized size %d exceeds %d-byte message budget, skipped",
				itemSerial, item.cvar, wireBytes, SERVER_OPTIONS_CHUNK_BUDGET_BYTES );
			continue;
		}
		if ( !CVAR_GET_POINTER( item.cvar ) )
		{
			GlobalOptionsLogf( m, itemLine, "item #%d: cvar \"%s\" is not registered, skipped", itemSerial, item.cvar );
			continue;
		}
		BOOL dup = FALSE;
		for ( int k = 0; k < *m.count; k++ )
		{
			if ( !stricmp( m.items[k].cvar, item.cvar ) )
			{
				GlobalOptionsLogf( m, itemLine, "item #%d: duplicate cvar \"%s\" already at item %d, skipped", itemSerial, item.cvar, k + 1 );
				dup = TRUE;
				break;
			}
		}
		if ( dup )
			continue;

		m.items[*m.count] = item;
		(*m.count)++;
	}

	FREE_FILE( pFile );

	int errs = *m.parseErrors;
	ALERT( at_notice, "[%s] Loaded %d item(s) from %s (%d error(s), %d warning(s))\n",
		m.tag, *m.count, m.filename, errs, 0 );
	if ( errs > 0 )
		ALERT( at_notice, "[%s] Use '%s' for details.\n", m.tag, m.statusCmd );
	if ( *m.count == 0 && length > 0 )
		ALERT( at_notice, "[%s] WARNING: no valid items loaded; vote phase will be skipped.\n", m.tag );
}

void BuildServerOptionsList( void )
{
	BuildGlobalOptionsList( g_ServerOptionsManifest );
}

void EnsureServerOptionsList( void )
{
	if ( g_iServerOptionsCount == 0 && g_iServerOptionsRevision == 0 )
		BuildServerOptionsList();
}

void BuildBotOptionsList( void )
{
	BuildGlobalOptionsList( g_BotOptionsManifest );
}

void EnsureBotOptionsList( void )
{
	if ( g_iBotOptionsCount == 0 && g_iBotOptionsRevision == 0 )
		BuildBotOptionsList();
}

/*
==============
WriteGlobalOptionsChunk

Writes one byte-budgeted chunk of a global options manifest (SrvOpts and
BotOpts share this layout) starting at item `sent`. Returns the number of
items written and reports whether the chunk was the final one.
  BYTE  revision     // stamped on every chunk
  BYTE  seq          // chunk index, 0-based
  BYTE  isLast       // 1 on the final chunk, 0 otherwise
  BYTE  total        // total item count (only meaningful on seq==0)
  BYTE  numInChunk   // byte-budgeted dynamic count; may be 0 on empty manifest
  repeat numInChunk:
    STRING cvar
    STRING title
    BYTE   restart
    BYTE   numOptions
    repeat numOptions:
      STRING label
      STRING value
==============
*/
static int WriteGlobalOptionsChunk( edict_t *client, int msgType, int revision,
	const server_option_t *items, int total, int sent, int seq, BOOL *pIsLast )
{
	if ( total < 0 ) total = 0;
	if ( sent < 0 ) sent = 0;
	if ( sent > total ) sent = total;

	int chunkSize = 0;
	int bytesUsed = SERVER_OPTIONS_CHUNK_HEADER_BYTES;
	while ( sent + chunkSize < total )
	{
		int itemBytes = ServerOptionsWireSize( items[sent + chunkSize] );
		if ( bytesUsed + itemBytes > SERVER_OPTIONS_CHUNK_BUDGET_BYTES )
			break;
		bytesUsed += itemBytes;
		chunkSize++;
	}
	if ( chunkSize == 0 && sent < total )
		chunkSize = 1; // oversized items are filtered during parse; this is a safety fallback

	BOOL isLast = ( sent + chunkSize >= total ) ? TRUE : FALSE;

	MESSAGE_BEGIN( MSG_ONE, msgType, NULL, client );
		WRITE_BYTE( revision & 0xFF );
		WRITE_BYTE( seq );
		WRITE_BYTE( isLast ? 1 : 0 );
		WRITE_BYTE( total );
		WRITE_BYTE( chunkSize );
		for ( int g = 0; g < chunkSize; g++ )
		{
			const server_option_t &it = items[sent + g];
			WRITE_STRING( it.cvar );
			WRITE_STRING( it.title );
			WRITE_BYTE( it.restart ? 1 : 0 );
			WRITE_BYTE( it.numOptions );
			for ( int o = 0; o < it.numOptions; o++ )
			{
				WRITE_STRING( it.labels[o] );
				WRITE_STRING( it.values[o] );
			}
		}
	MESSAGE_END();

	if ( pIsLast )
		*pIsLast = isLast;
	return chunkSize;
}

/*
==============
SendGameOptionsToClient / SendServerOptionsToClient / SendBotOptionsToClient

Resend requests (gameoptions_resend, serveroptions_resend, botoptions_resend)
restart the client's manifest stream instead of bursting every chunk in one
frame; PumpClientManifestSends() delivers it at the paced rate. An explicit
bot-options resend skips the connect delay because the client asked for it.
==============
*/
void CHalfLifeMultiplay::SendGameOptionsToClient( edict_t *client )
{
	int idx = client ? ENTINDEX( client ) : 0;
	if ( idx < 1 || idx > 32 )
		return;
	m_iGameOptionsStreamNext[idx - 1] = 0;
	m_iGameOptionsStreamSeq[idx - 1] = 0;
}

void CHalfLifeMultiplay::SendServerOptionsToClient( edict_t *client )
{
	int idx = client ? ENTINDEX( client ) : 0;
	if ( idx < 1 || idx > 32 )
		return;
	m_iServerOptionsStreamNext[idx - 1] = 0;
	m_iServerOptionsStreamSeq[idx - 1] = 0;
}

void CHalfLifeMultiplay::SendBotOptionsToClient( edict_t *client )
{
	int idx = client ? ENTINDEX( client ) : 0;
	if ( idx < 1 || idx > 32 )
		return;
	m_iBotOptionsStreamNext[idx - 1] = 0;
	m_iBotOptionsStreamSeq[idx - 1] = 0;
	m_fBotOptionsStreamStart[idx - 1] = 0;
}

/*
==============
PumpClientManifestSends

Streams the dynamic manifests (MapList, GameOpts, SrvOpts, BotOpts) to human
clients. So connecting or opening a vote never floods a client's reliable
channel, each client gets at most one chunk per MANIFEST_STREAM_INTERVAL and
only one manifest streams at a time, in priority order: map list, game
options, server options, then bot options. The bot manifest is also held
until m_fBotOptionsStreamStart (BOT_OPTIONS_SEND_DELAY after InitHUD) since it
is only needed for a mid-game RTV.

GameOpts chunk layout (SrvOpts/BotOpts: see WriteGlobalOptionsChunk):
  BYTE  revision, seq, isLast, total, numInChunk
  repeat numInChunk:
    STRING game, cvar, title; BYTE restart; BYTE numOptions
    repeat numOptions: STRING label, STRING value
==============
*/
void CHalfLifeMultiplay::PumpClientManifestSends( void )
{
	BOOL ensuredMapList = FALSE;
	BOOL ensuredGameOpts = FALSE;
	BOOL ensuredServerOpts = FALSE;
	BOOL ensuredBotOpts = FALSE;

	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		int idx = i - 1;
		if ( m_fManifestNextSend[idx] > gpGlobals->time )
			continue;

		BOOL botReady = ( m_iBotOptionsStreamNext[idx] >= 0 && gpGlobals->time >= m_fBotOptionsStreamStart[idx] ) ? TRUE : FALSE;
		if ( m_iMapListStreamNext[idx] < 0 && m_iGameOptionsStreamNext[idx] < 0 &&
			m_iServerOptionsStreamNext[idx] < 0 && !botReady )
			continue;

		CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if ( !pPlayer || FBitSet( pPlayer->pev->flags, FL_FAKECLIENT ) || pPlayer->HasDisconnected )
			continue;

		edict_t *client = pPlayer->edict();

		if ( m_iMapListStreamNext[idx] >= 0 )
		{
			if ( !ensuredMapList ) { EnsureServerMapList(); ensuredMapList = TRUE; }

			int total = g_iServerMapCount;
			int sent = m_iMapListStreamNext[idx];
			int seq = m_iMapListStreamSeq[idx];

			int chunkSize = 0;
			BOOL isLast = FALSE;
			if ( total <= 0 )
			{
				chunkSize = 0;
				isLast = TRUE;
			}
			else
			{
				if ( sent > total ) sent = total;
				chunkSize = total - sent;
				if ( chunkSize > MAP_LIST_MAPS_PER_CHUNK )
					chunkSize = MAP_LIST_MAPS_PER_CHUNK;
				if ( chunkSize < 0 )
					chunkSize = 0;
				isLast = ( sent + chunkSize >= total ) ? TRUE : FALSE;
			}

			MESSAGE_BEGIN( MSG_ONE, gmsgMapList, NULL, client );
				WRITE_BYTE( seq );
				WRITE_BYTE( isLast ? 1 : 0 );
				WRITE_BYTE( total );
				WRITE_BYTE( chunkSize );
				for ( int m = 0; m < chunkSize; m++ )
				{
					WRITE_BYTE( g_iServerMapSizes[sent + m] );
					WRITE_STRING( g_szServerMaps[sent + m] );
				}
			MESSAGE_END();

			if ( isLast )
			{
				m_iMapListStreamNext[idx] = -1;
				m_iMapListStreamSeq[idx] = 0;
			}
			else
			{
				m_iMapListStreamNext[idx] = sent + chunkSize;
				m_iMapListStreamSeq[idx] = seq + 1;
			}
		}
		else if ( m_iGameOptionsStreamNext[idx] >= 0 )
		{
			if ( !ensuredGameOpts ) { EnsureGameOptionsList(); ensuredGameOpts = TRUE; }

			int total = g_iGameOptionsCount;
			int sent = m_iGameOptionsStreamNext[idx];
			int seq = m_iGameOptionsStreamSeq[idx];

			int chunkSize = 0;
			BOOL isLast = FALSE;
			if ( total <= 0 )
			{
				chunkSize = 0;
				isLast = TRUE;
			}
			else
			{
				if ( sent > total ) sent = total;
				int bytesUsed = GAME_OPTIONS_CHUNK_HEADER_BYTES;
				while ( sent + chunkSize < total )
				{
					const game_option_t &it = g_GameOptions[sent + chunkSize];
					int itemBytes = GameOptionsWireSize( it );
					if ( bytesUsed + itemBytes > GAME_OPTIONS_CHUNK_BUDGET_BYTES )
						break;
					bytesUsed += itemBytes;
					chunkSize++;
				}
				if ( chunkSize == 0 && sent < total )
					chunkSize = 1; // oversized items are filtered during parse; this is a safety fallback
				isLast = ( sent + chunkSize >= total ) ? TRUE : FALSE;
			}

			MESSAGE_BEGIN( MSG_ONE, gmsgGameOpts, NULL, client );
				WRITE_BYTE( g_iGameOptionsRevision & 0xFF );
				WRITE_BYTE( seq );
				WRITE_BYTE( isLast ? 1 : 0 );
				WRITE_BYTE( total );
				WRITE_BYTE( chunkSize );
				for ( int g = 0; g < chunkSize; g++ )
				{
					const game_option_t &it = g_GameOptions[sent + g];
					WRITE_STRING( it.game );
					WRITE_STRING( it.cvar );
					WRITE_STRING( it.title );
					WRITE_BYTE( it.restart ? 1 : 0 );
					WRITE_BYTE( it.numOptions );
					for ( int o = 0; o < it.numOptions; o++ )
					{
						WRITE_STRING( it.labels[o] );
						WRITE_STRING( it.values[o] );
					}
				}
			MESSAGE_END();

			if ( isLast )
			{
				m_iGameOptionsStreamNext[idx] = -1;
				m_iGameOptionsStreamSeq[idx] = 0;
				m_fGameOptionsLastSent[idx] = gpGlobals->time;
				m_iGameOptionsRevisionSent[idx] = g_iGameOptionsRevision;
			}
			else
			{
				m_iGameOptionsStreamNext[idx] = sent + chunkSize;
				m_iGameOptionsStreamSeq[idx] = seq + 1;
			}
		}
		else if ( m_iServerOptionsStreamNext[idx] >= 0 )
		{
			if ( !ensuredServerOpts ) { EnsureServerOptionsList(); ensuredServerOpts = TRUE; }

			int total = g_iServerOptionsCount;
			int sent = m_iServerOptionsStreamNext[idx];
			if ( sent > total ) sent = total;
			int seq = m_iServerOptionsStreamSeq[idx];

			BOOL isLast = FALSE;
			int chunkSize = WriteGlobalOptionsChunk( client, gmsgSrvOpts, g_iServerOptionsRevision,
				g_ServerOptions, total, sent, seq, &isLast );

			if ( isLast )
			{
				m_iServerOptionsStreamNext[idx] = -1;
				m_iServerOptionsStreamSeq[idx] = 0;
				m_fServerOptionsLastSent[idx] = gpGlobals->time;
				m_iServerOptionsRevisionSent[idx] = g_iServerOptionsRevision;
			}
			else
			{
				m_iServerOptionsStreamNext[idx] = sent + chunkSize;
				m_iServerOptionsStreamSeq[idx] = seq + 1;
			}
		}
		else // botReady
		{
			if ( !ensuredBotOpts ) { EnsureBotOptionsList(); ensuredBotOpts = TRUE; }

			int total = g_iBotOptionsCount;
			int sent = m_iBotOptionsStreamNext[idx];
			if ( sent > total ) sent = total;
			int seq = m_iBotOptionsStreamSeq[idx];

			BOOL isLast = FALSE;
			int chunkSize = WriteGlobalOptionsChunk( client, gmsgBotOpts, g_iBotOptionsRevision,
				g_BotOptions, total, sent, seq, &isLast );

			if ( isLast )
			{
				m_iBotOptionsStreamNext[idx] = -1;
				m_iBotOptionsStreamSeq[idx] = 0;
				m_fBotOptionsLastSent[idx] = gpGlobals->time;
				m_iBotOptionsRevisionSent[idx] = g_iBotOptionsRevision;
			}
			else
			{
				m_iBotOptionsStreamNext[idx] = sent + chunkSize;
				m_iBotOptionsStreamSeq[idx] = seq + 1;
			}
		}

		m_fManifestNextSend[idx] = gpGlobals->time + MANIFEST_STREAM_INTERVAL;
	}
}

/*
==============
BuildActiveGameOptions

Filters g_GameOptions[] against the current g_GameMode short-name (or "*").
Result lands in m_iActiveGameOptions[] / m_iActiveGameOptionsCount.
File order is preserved (no sort).
==============
*/
void CHalfLifeMultiplay::BuildActiveGameOptions( void )
{
	m_iActiveGameOptionsCount = 0;
	const char *modeName = NULL;
	// During the end-of-round flow CheckGameMode() is suppressed (intermission
	// gate at the top of Think()), so g_GameMode still reflects the previous
	// round even though the gameplay vote just elected a new mode. Prefer the
	// elected mode if one is pending; falls through to g_GameMode for RTV.
	int mode = ( m_iElectedGameMode >= 0 ) ? m_iElectedGameMode : g_GameMode;
	if ( mode >= 0 && mode <= TOTAL_GAME_MODES )
		modeName = szGameModeList[mode];

	for ( int i = 0; i < g_iGameOptionsCount && m_iActiveGameOptionsCount < MAX_GAME_OPTIONS; i++ )
	{
		const game_option_t &it = g_GameOptions[i];
		BOOL match = FALSE;
		if ( !strcmp( it.game, "*" ) )
			match = TRUE;
		else if ( modeName && !stricmp( it.game, modeName ) )
			match = TRUE;
		if ( match )
		{
			m_iActiveGameOptions[m_iActiveGameOptionsCount] = i;
			m_iActiveGameOptionsCount++;
		}
	}
}

/*
==============
BuildActiveServerOptions

Server-options are global rows with no game-mode filter, so the active set is
just the full loaded manifest (capped to MAX_SERVER_OPTIONS).
==============
*/
void CHalfLifeMultiplay::BuildActiveServerOptions( void )
{
	m_iActiveServerOptionsCount = 0;
	for ( int i = 0; i < g_iServerOptionsCount && m_iActiveServerOptionsCount < MAX_SERVER_OPTIONS; i++ )
	{
		m_iActiveServerOptions[m_iActiveServerOptionsCount] = i;
		m_iActiveServerOptionsCount++;
	}
}

// Bot-options rows are global too: the active set is the full loaded manifest.
void CHalfLifeMultiplay::BuildActiveBotOptions( void )
{
	m_iActiveBotOptionsCount = 0;
	for ( int i = 0; i < g_iBotOptionsCount && m_iActiveBotOptionsCount < MAX_BOT_OPTIONS; i++ )
	{
		m_iActiveBotOptions[m_iActiveBotOptionsCount] = i;
		m_iActiveBotOptionsCount++;
	}
}

/*
==============
TallyGameOptionsVote

For each active item, counts the per-option votes recorded in
m_iGameOptionsVotes[][]. Picks the option with the most votes; ties are
broken with a uniform random pick across all tied options. Zero-vote items
are skipped (cvar unchanged) and announced as such.

Apply path uses CVAR_SET_STRING (not SERVER_COMMAND) per G7 -- this bypasses
the command parser entirely and is immune to ; / quote injection. G7.1
re-validates the value against the same forbidden-character set as parse
time, and G7.2 re-resolves the cvar pointer in case a plugin unregistered it
between intermissions.

When fromRTV && anyWinnerHadRestart, issue a changelevel to the current map
so the new cvars take effect on a fresh round.
==============
*/
void CHalfLifeMultiplay::TallyGameOptionsVote( BOOL fromRTV )
{
	BOOL needsRestart = FALSE;

	for ( int k = 0; k < m_iActiveGameOptionsCount; k++ )
	{
		int realIdx = m_iActiveGameOptions[k];
		if ( realIdx < 0 || realIdx >= g_iGameOptionsCount )
			continue;
		const game_option_t &it = g_GameOptions[realIdx];
		int numOpts = it.numOptions;
		if ( numOpts < 2 )
			continue;

		int counts[MAX_GAME_OPTION_VALUES];
		memset( counts, 0, sizeof(counts) );

		for ( int p = 0; p < 32; p++ )
		{
			int v = m_iGameOptionsVotes[p][k];
			if ( v >= 0 && v < numOpts )
				counts[v]++;
		}

		int best = 0;
		for ( int o = 0; o < numOpts; o++ )
			if ( counts[o] > best ) best = counts[o];

		if ( best < 1 )
		{
			UTIL_ClientPrintAll( HUD_PRINTTALK,
				"#CI_Vote_NoVotesOnLeaving", it.title );
			continue;
		}

		// Gather tied option indices.
		int tied[MAX_GAME_OPTION_VALUES];
		int tiedCount = 0;
		for ( int o = 0; o < numOpts; o++ )
		{
			if ( counts[o] == best )
				tied[tiedCount++] = o;
		}

		int winner = ( tiedCount > 1 )
			? tied[RANDOM_LONG( 0, tiedCount - 1 )]
			: tied[0];

		const char *winnerValue = it.values[winner];
		const char *winnerLabel = it.labels[winner];

		// G7.1: defence-in-depth forbidden-character check.
		BOOL clean = TRUE;
		for ( const char *p = winnerValue; *p; p++ )
		{
			if ( *p == ';' || *p == '\n' || *p == '\r' ||
			     *p == '\"' || *p == '\\' || *p == '$' )
			{
				clean = FALSE;
				break;
			}
		}
		if ( !clean )
		{
			UTIL_ClientPrintAll( HUD_PRINTTALK,
				"#CI_Vote_InternalErrorApplyingValue", it.title );
			continue;
		}

		// G7.2: re-resolve cvar pointer.
		if ( !CVAR_GET_POINTER( it.cvar ) )
		{
			UTIL_ClientPrintAll( HUD_PRINTTALK,
				"#CI_Vote_CvarGoneSkipped", it.title );
			continue;
		}

		CVAR_SET_STRING( it.cvar, winnerValue );

		UTIL_ClientPrintAll( HUD_PRINTTALK,
			tiedCount > 1 ? "#CI_Vote_ResultTie" : "#CI_Vote_Result", it.title, winnerLabel );

		if ( it.restart )
			needsRestart = TRUE;
	}

	// G7 + plan.E: restart only meaningful during RTV. Map-end already chains
	// into ChangeLevel() so the cvars apply on the next map regardless.
	if ( fromRTV && needsRestart )
	{
		const char *mapName = STRING( gpGlobals->mapname );
		if ( mapName && mapName[0] && IS_MAP_VALID( (char *)mapName ) )
			SERVER_COMMAND( UTIL_VarArgs( "changelevel %s\n", mapName ) );
	}
}

/*
==============
TallyGlobalOptionRows

Shared server-options / bot-options tally. Each active row applies its
most-voted option via CVAR_SET_STRING (ties -> uniform random pick); rows
with no votes leave the cvar unchanged. `votes` is the [32][stride]
per-player vote matrix (option index, -1 unvoted). Same G7/G7.1/G7.2 guards
as TallyGameOptionsVote. Returns TRUE if an applied row has restart=1.
==============
*/
static BOOL TallyGlobalOptionRows( const server_option_t *items, int itemCount,
	const int *active, int activeCount, const int *votes, int stride )
{
	BOOL needsRestart = FALSE;

	for ( int k = 0; k < activeCount; k++ )
	{
		int realIdx = active[k];
		if ( realIdx < 0 || realIdx >= itemCount )
			continue;
		const server_option_t &it = items[realIdx];
		int numOpts = it.numOptions;
		if ( numOpts < 2 )
			continue;

		int counts[MAX_SERVER_OPTION_VALUES];
		memset( counts, 0, sizeof(counts) );

		for ( int p = 0; p < 32; p++ )
		{
			int v = votes[p * stride + k];
			if ( v >= 0 && v < numOpts )
				counts[v]++;
		}

		int best = 0;
		for ( int o = 0; o < numOpts; o++ )
			if ( counts[o] > best ) best = counts[o];

		if ( best < 1 )
		{
			UTIL_ClientPrintAll( HUD_PRINTTALK,
				"#CI_Vote_NoVotesOnLeaving", it.title );
			continue;
		}

		int tied[MAX_SERVER_OPTION_VALUES];
		int tiedCount = 0;
		for ( int o = 0; o < numOpts; o++ )
		{
			if ( counts[o] == best )
				tied[tiedCount++] = o;
		}

		int winner = ( tiedCount > 1 )
			? tied[RANDOM_LONG( 0, tiedCount - 1 )]
			: tied[0];

		const char *winnerValue = it.values[winner];
		const char *winnerLabel = it.labels[winner];

		BOOL clean = TRUE;
		for ( const char *p = winnerValue; *p; p++ )
		{
			if ( *p == ';' || *p == '\n' || *p == '\r' ||
			     *p == '"' || *p == '\\' || *p == '$' )
			{
				clean = FALSE;
				break;
			}
		}
		if ( !clean )
		{
			UTIL_ClientPrintAll( HUD_PRINTTALK,
				"#CI_Vote_InternalErrorApplyingValue", it.title );
			continue;
		}

		if ( !CVAR_GET_POINTER( it.cvar ) )
		{
			UTIL_ClientPrintAll( HUD_PRINTTALK,
				"#CI_Vote_CvarGoneSkipped", it.title );
			continue;
		}

		CVAR_SET_STRING( it.cvar, winnerValue );

		UTIL_ClientPrintAll( HUD_PRINTTALK,
			tiedCount > 1 ? "#CI_Vote_ResultTie" : "#CI_Vote_Result", it.title, winnerLabel );

		if ( it.restart )
			needsRestart = TRUE;
	}

	return needsRestart;
}

static void RestartCurrentMap( void )
{
	const char *mapName = STRING( gpGlobals->mapname );
	if ( mapName && mapName[0] && IS_MAP_VALID( (char *)mapName ) )
		SERVER_COMMAND( UTIL_VarArgs( "changelevel %s\n", mapName ) );
}

void CHalfLifeMultiplay::TallyServerOptionsVote( BOOL fromRTV )
{
	BOOL needsRestart = TallyGlobalOptionRows( g_ServerOptions, g_iServerOptionsCount,
		m_iActiveServerOptions, m_iActiveServerOptionsCount,
		&m_iServerOptionsVotes[0][0], (int)( sizeof(m_iServerOptionsVotes[0]) / sizeof(int) ) );

	if ( fromRTV && needsRestart )
		RestartCurrentMap();
}

// Bot options are RTV-only, so a restart row always restarts the map, except
// when the vote is force-closed by GoToIntermission (the map changes anyway).
void CHalfLifeMultiplay::TallyBotOptionsVote( BOOL allowRestart )
{
	BOOL needsRestart = TallyGlobalOptionRows( g_BotOptions, g_iBotOptionsCount,
		m_iActiveBotOptions, m_iActiveBotOptionsCount,
		&m_iBotOptionsVotes[0][0], (int)( sizeof(m_iBotOptionsVotes[0]) / sizeof(int) ) );

	if ( allowRestart && needsRestart )
		RestartCurrentMap();
}

/*
==============
VoteForGameOptions

RTV one-shot. Called from client.cpp::GameOptionsVote() after enough chat
votes accumulate. Filters items against CURRENT g_GameMode, opens the panel
for `voting.value` seconds, then tallies. If zero matches, applies G9 path
(direct chat to initiator, RTV state reset).
==============
*/
void CHalfLifeMultiplay::VoteForGameOptions( BOOL fromRTV )
{
	EnsureGameOptionsList();
	// RTV path: gameplay vote is not running, so use current g_GameMode.
	if ( fromRTV )
		m_iElectedGameMode = -1;
	int modeForVote = ( m_iElectedGameMode >= 0 ) ? m_iElectedGameMode : g_GameMode;
	if ( modeForVote < 0 ) modeForVote = GAME_FFA;
	if ( modeForVote > TOTAL_GAME_MODES ) modeForVote = TOTAL_GAME_MODES;
	BuildActiveGameOptions();

	if ( m_iActiveGameOptionsCount == 0 )
	{
		// G9: no-op feedback to the initiator (not just all-chat) so they
		// don't think the command silently failed.
		if ( fromRTV && m_pGameOptionsRTVInitiator )
		{
			ClientPrint( &m_pGameOptionsRTVInitiator->v, HUD_PRINTTALK,
				"#CI_Vote_NoGameOptionsAvailable" );
		}
		else
		{
			UTIL_ClientPrintAll( HUD_PRINTTALK,
				"#CI_Vote_NoGameOptionsAvailable" );
		}
		m_bGameOptionsRTVOnly = FALSE;
		m_pGameOptionsRTVInitiator = NULL;
		return;
	}

	m_bGameOptionsRTVOnly = fromRTV ? TRUE : FALSE;

	// G5: resend manifest to stale clients first.
	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if ( pPlayer && !FBitSet( pPlayer->pev->flags, FL_FAKECLIENT ) && !pPlayer->HasDisconnected
			&& m_iGameOptionsRevisionSent[i - 1] != g_iGameOptionsRevision )
		{
			m_iGameOptionsStreamNext[i - 1] = 0;
			m_iGameOptionsStreamSeq[i - 1] = 0;
		}
	}

	memset( m_iGameOptionsVotes, -1, sizeof(m_iGameOptionsVotes) );

	MESSAGE_BEGIN( MSG_ALL, gmsgVoteOpts );
		WRITE_BYTE( g_iGameOptionsRevision & 0xFF );
		WRITE_BYTE( (int)voting.value );
		WRITE_BYTE( m_iActiveGameOptionsCount );
		for ( int k = 0; k < m_iActiveGameOptionsCount; k++ )
			WRITE_BYTE( m_iActiveGameOptions[k] );
		WRITE_BYTE( modeForVote );
		WRITE_BYTE( fromRTV ? 1 : 0 ); // flags bit 0: auto-close after local player voted every row
	MESSAGE_END();
	MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
		WRITE_BYTE( CLIENT_SOUND_VOTEGAMEOPTIONS );
	MESSAGE_END();

	if ( fromRTV )
		m_fGameOptionsVoteTime = gpGlobals->time + voting.value;

	ScheduleBotVotes( BOT_VOTE_GAMEOPTIONS );
}

/*
==============
CheckGameOptionsRTV

Mid-game RTV-only tally trigger. Inside the normal intermission Think()
state machine, VOTE_GAMEOPTIONS_OPEN advances when the time-bucket math
expires. For an RTV-triggered vote there is no intermission scheduler, so
we run a tiny standalone timer here.
==============
*/
void CHalfLifeMultiplay::CheckGameOptionsRTV( BOOL forceClose )
{
	if ( m_fGameOptionsVoteTime <= 0 )
		return;
	if ( !forceClose && gpGlobals->time < m_fGameOptionsVoteTime )
		return;

	// Close panel for everyone.
	MESSAGE_BEGIN( MSG_ALL, gmsgVoteOpts );
		WRITE_BYTE( g_iGameOptionsRevision & 0xFF );
		WRITE_BYTE( 0 );  // timer = 0 -> close
		WRITE_BYTE( 0 );  // count
	MESSAGE_END();

	// forceClose comes from GoToIntermission: the map changes anyway, so no restart.
	TallyGameOptionsVote( !forceClose );

	MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
		WRITE_BYTE( CLIENT_SOUND_EBELL );
	MESSAGE_END();

	m_fGameOptionsVoteTime = 0;
	m_bGameOptionsRTVOnly = FALSE;
	m_pGameOptionsRTVInitiator = NULL;
}

void CHalfLifeMultiplay::VoteForServerOptions( BOOL fromRTV )
{
	if ( fromRTV )
		m_iElectedGameMode = -1;
	EnsureServerOptionsList();
	int modeForVote = ( m_iElectedGameMode >= 0 ) ? m_iElectedGameMode : g_GameMode;
	if ( modeForVote < 0 ) modeForVote = GAME_FFA;
	if ( modeForVote > TOTAL_GAME_MODES ) modeForVote = TOTAL_GAME_MODES;
	BuildActiveServerOptions();

	if ( m_iActiveServerOptionsCount == 0 )
	{
		if ( fromRTV && m_pServerOptionsRTVInitiator )
		{
			ClientPrint( &m_pServerOptionsRTVInitiator->v, HUD_PRINTTALK,
				"#CI_Vote_NoServerOptionsAvailable" );
		}
		else
		{
			UTIL_ClientPrintAll( HUD_PRINTTALK,
				"#CI_Vote_NoServerOptionsAvailable" );
		}
		m_bServerOptionsRTVOnly = FALSE;
		m_pServerOptionsRTVInitiator = NULL;
		return;
	}

	m_bServerOptionsRTVOnly = fromRTV ? TRUE : FALSE;

	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if ( pPlayer && !FBitSet( pPlayer->pev->flags, FL_FAKECLIENT ) && !pPlayer->HasDisconnected
			&& m_iServerOptionsRevisionSent[i - 1] != g_iServerOptionsRevision )
		{
			m_iServerOptionsStreamNext[i - 1] = 0;
			m_iServerOptionsStreamSeq[i - 1] = 0;
		}
	}

	memset( m_iServerOptionsVotes, -1, sizeof(m_iServerOptionsVotes) );

	MESSAGE_BEGIN( MSG_ALL, gmsgVoteSrvOp );
		WRITE_BYTE( g_iServerOptionsRevision & 0xFF );
		WRITE_BYTE( (int)voting.value );
		WRITE_BYTE( m_iActiveServerOptionsCount );
		for ( int k = 0; k < m_iActiveServerOptionsCount; k++ )
			WRITE_BYTE( m_iActiveServerOptions[k] );
		WRITE_BYTE( modeForVote );
		WRITE_BYTE( fromRTV ? 1 : 0 );
	MESSAGE_END();
	MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
		WRITE_BYTE( CLIENT_SOUND_VOTEGAMEOPTIONS );
	MESSAGE_END();

	if ( fromRTV )
		m_fServerOptionsVoteTime = gpGlobals->time + voting.value;

	ScheduleBotVotes( BOT_VOTE_SERVEROPTIONS );
}

void CHalfLifeMultiplay::CheckServerOptionsRTV( BOOL forceClose )
{
	if ( m_fServerOptionsVoteTime <= 0 )
		return;
	if ( !forceClose && gpGlobals->time < m_fServerOptionsVoteTime )
		return;

	MESSAGE_BEGIN( MSG_ALL, gmsgVoteSrvOp );
		WRITE_BYTE( g_iServerOptionsRevision & 0xFF );
		WRITE_BYTE( 0 );
		WRITE_BYTE( 0 );
	MESSAGE_END();

	// forceClose comes from GoToIntermission: the map changes anyway, so no restart.
	TallyServerOptionsVote( !forceClose );

	MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
		WRITE_BYTE( CLIENT_SOUND_EBELL );
	MESSAGE_END();

	m_fServerOptionsVoteTime = 0;
	m_bServerOptionsRTVOnly = FALSE;
	m_pServerOptionsRTVInitiator = NULL;
}

/*
==============
VoteForBotOptions

RTV one-shot, called from client.cpp::BotOptionsVote() once enough "botoptions"
chat votes accumulate. Opens the bot-options panel for `voting.value` seconds;
CheckBotOptionsRTV() tallies when it expires. Bot options never join the
end-of-game vote sequence. Zero rows -> direct reply to the initiator only.
==============
*/
void CHalfLifeMultiplay::VoteForBotOptions( void )
{
	EnsureBotOptionsList();
	BuildActiveBotOptions();

	if ( m_iActiveBotOptionsCount == 0 )
	{
		if ( m_pBotOptionsRTVInitiator )
		{
			ClientPrint( &m_pBotOptionsRTVInitiator->v, HUD_PRINTTALK,
				"#CI_Vote_NoBotOptionsAvailable" );
		}
		else
		{
			UTIL_ClientPrintAll( HUD_PRINTTALK,
				"#CI_Vote_NoBotOptionsAvailable" );
		}
		m_pBotOptionsRTVInitiator = NULL;
		return;
	}

	int modeForVote = g_GameMode;
	if ( modeForVote < 0 ) modeForVote = GAME_FFA;
	if ( modeForVote > TOTAL_GAME_MODES ) modeForVote = TOTAL_GAME_MODES;

	// G5: every human needs the current manifest now. A stream still held by
	// the connect delay is released; a stale or missing one restarts.
	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if ( !pPlayer || FBitSet( pPlayer->pev->flags, FL_FAKECLIENT ) || pPlayer->HasDisconnected )
			continue;

		int idx = i - 1;
		if ( m_iBotOptionsStreamNext[idx] >= 0 )
		{
			m_fBotOptionsStreamStart[idx] = 0;
		}
		else if ( m_iBotOptionsRevisionSent[idx] != g_iBotOptionsRevision )
		{
			m_iBotOptionsStreamNext[idx] = 0;
			m_iBotOptionsStreamSeq[idx] = 0;
			m_fBotOptionsStreamStart[idx] = 0;
		}
	}

	memset( m_iBotOptionsVotes, -1, sizeof(m_iBotOptionsVotes) );

	MESSAGE_BEGIN( MSG_ALL, gmsgVoteBotOp );
		WRITE_BYTE( g_iBotOptionsRevision & 0xFF );
		WRITE_BYTE( (int)voting.value );
		WRITE_BYTE( m_iActiveBotOptionsCount );
		for ( int k = 0; k < m_iActiveBotOptionsCount; k++ )
			WRITE_BYTE( m_iActiveBotOptions[k] );
		WRITE_BYTE( modeForVote );
		WRITE_BYTE( 1 ); // flags bit 0: auto-close after local player voted every row (RTV)
	MESSAGE_END();
	MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
		WRITE_BYTE( CLIENT_SOUND_VOTEGAMEOPTIONS );
	MESSAGE_END();

	m_fBotOptionsVoteTime = gpGlobals->time + voting.value;
	ScheduleBotVotes( BOT_VOTE_BOTOPTIONS );
}

/*
==============
CheckBotOptionsRTV

Closes the bot-options panel and tallies once the RTV window expires.
forceClose settles it immediately (GoToIntermission) and skips restart rows.
==============
*/
void CHalfLifeMultiplay::CheckBotOptionsRTV( BOOL forceClose )
{
	if ( m_fBotOptionsVoteTime <= 0 )
		return;
	if ( !forceClose && gpGlobals->time < m_fBotOptionsVoteTime )
		return;

	m_fBotOptionsVoteTime = 0;

	MESSAGE_BEGIN( MSG_ALL, gmsgVoteBotOp );
		WRITE_BYTE( g_iBotOptionsRevision & 0xFF );
		WRITE_BYTE( 0 );  // timer = 0 -> close
		WRITE_BYTE( 0 );  // count
	MESSAGE_END();

	TallyBotOptionsVote( !forceClose );

	MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
		WRITE_BYTE( CLIENT_SOUND_EBELL );
	MESSAGE_END();

	m_pBotOptionsRTVInitiator = NULL;
}

BOOL CHalfLifeMultiplay::MutatorAllowed(const char *mutator)
{
	if ((strstr(mutator, g_szMutators[MUTATOR_SLOWMO - 1]) || atoi(mutator) == MUTATOR_SLOWMO) ||
		(strstr(mutator, g_szMutators[MUTATOR_SPEEDUP - 1]) || atoi(mutator) == MUTATOR_SPEEDUP) ||
		(strstr(mutator, g_szMutators[MUTATOR_TOPSYTURVY - 1]) || atoi(mutator) == MUTATOR_TOPSYTURVY) ||
		(strstr(mutator, g_szMutators[MUTATOR_EXPLOSIVEAI - 1]) || atoi(mutator) == MUTATOR_EXPLOSIVEAI))
		return FALSE;

	// GoldenEye 007 monster cheats: only Horde has monsters to change (single player allows them in CHalfLifeRules)
	if ((strstr(mutator, g_szMutators[MUTATOR_CANTAIM - 1]) || atoi(mutator) == MUTATOR_CANTAIM) ||
		(strstr(mutator, g_szMutators[MUTATOR_FASTANIMATION - 1]) || atoi(mutator) == MUTATOR_FASTANIMATION) ||
		(strstr(mutator, g_szMutators[MUTATOR_ROCKETENEMIES - 1]) || atoi(mutator) == MUTATOR_ROCKETENEMIES) ||
		(strstr(mutator, g_szMutators[MUTATOR_WEAKENEMIES - 1]) || atoi(mutator) == MUTATOR_WEAKENEMIES))
		return g_GameMode == GAME_HORDE;

	// Snowball
	if (strstr(mutator, g_szMutators[MUTATOR_MAXPACK - 1]) || atoi(mutator) == MUTATOR_MAXPACK ||
		strstr(mutator, g_szMutators[MUTATOR_BERSERKER - 1]) || atoi(mutator) == MUTATOR_BERSERKER ||
		strstr(mutator, g_szMutators[MUTATOR_PLUMBER - 1]) || atoi(mutator) == MUTATOR_PLUMBER ||
		strstr(mutator, g_szMutators[MUTATOR_COWBOY - 1]) || atoi(mutator) == MUTATOR_COWBOY ||
		strstr(mutator, g_szMutators[MUTATOR_BUSTERS - 1]) || atoi(mutator) == MUTATOR_BUSTERS ||
		strstr(mutator, g_szMutators[MUTATOR_FIRESTARTER - 1]) || atoi(mutator) == MUTATOR_FIRESTARTER ||
		strstr(mutator, g_szMutators[MUTATOR_PORTAL - 1]) || atoi(mutator) == MUTATOR_PORTAL ||
		strstr(mutator, g_szMutators[MUTATOR_RANDOMWEAPON - 1]) || atoi(mutator) == MUTATOR_RANDOMWEAPON ||
		strstr(mutator, g_szMutators[MUTATOR_ROCKETCROWBAR - 1]) || atoi(mutator) == MUTATOR_ROCKETCROWBAR ||
		strstr(mutator, g_szMutators[MUTATOR_VESTED - 1]) || atoi(mutator) == MUTATOR_VESTED ||
		strstr(mutator, g_szMutators[MUTATOR_FIREBULLETS - 1]) || atoi(mutator) == MUTATOR_FIREBULLETS)
		return !(g_GameMode == GAME_SNOWBALL);
	
	return TRUE;
}

// For gameplay that changes player models, save their current model
void CHalfLifeMultiplay::SavePlayerModel(CBasePlayer *pPlayer)
{
	char *key = g_engfuncs.pfnGetInfoKeyBuffer(pPlayer->edict());
	char *om = g_engfuncs.pfnInfoKeyValue(key, "om");
	if (!om || !strlen(om))
	{
		char model[64];
		strcpy(model, g_engfuncs.pfnInfoKeyValue(key, "model"));
		if (model && strlen(model))
			g_engfuncs.pfnSetClientKeyValue(pPlayer->entindex(), key, "om", model);
	}
}

void CHalfLifeMultiplay::ResetPlayerSettings(CBasePlayer *pPlayer)
{
	// Reset Jope name.
	char *name = g_engfuncs.pfnInfoKeyValue(g_engfuncs.pfnGetInfoKeyBuffer( pPlayer->edict() ), "j");
	if (name && strlen(name))
	{
		g_engfuncs.pfnSetClientKeyValue(pPlayer->entindex(), g_engfuncs.pfnGetInfoKeyBuffer( pPlayer->edict() ), "name", name);
		g_engfuncs.pfnSetClientKeyValue(pPlayer->entindex(), g_engfuncs.pfnGetInfoKeyBuffer( pPlayer->edict() ), "j", "");
	}

	// Reset model if available.
	char *model = g_engfuncs.pfnInfoKeyValue(g_engfuncs.pfnGetInfoKeyBuffer( pPlayer->edict() ), "om");
	if (model && strlen(model))
	{
		g_engfuncs.pfnSetClientKeyValue(pPlayer->entindex(), g_engfuncs.pfnGetInfoKeyBuffer( pPlayer->edict() ), "model", model);
		g_engfuncs.pfnSetClientKeyValue(pPlayer->entindex(), g_engfuncs.pfnGetInfoKeyBuffer( pPlayer->edict() ), "om", "");
	}
}
