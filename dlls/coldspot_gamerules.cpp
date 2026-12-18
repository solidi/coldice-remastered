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

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "coldspot_gamerules.h"
#include "game.h"
#include "items.h"
#include "shake.h"
#include "pm_shared.h"

extern int gmsgScoreInfo;
extern int gmsgTeamNames;
extern int gmsgTeamInfo;
extern int gmsgObjective;
extern int gmsgPlayClientSound;
extern int gmsgSpecialEntity;
extern int gmsgBanner;
extern int gmsgStatusIcon;

extern DLL_GLOBAL BOOL g_fGameOver;

#define TEAM_BLUE 0
#define TEAM_RED 1

class CColdSpot : public CBaseEntity
{
public:
	static CColdSpot *CreateColdSpot( Vector vecOrigin, int body );
	void Precache( void );
	void Spawn( void );
	EXPORT void ColdSpotThink( void );

	// Scoring tick counters. Each tick (1s) while a team holds the spot
	// uncontested, its counter increments. At 10, a point is awarded and
	// the counter resets. Contested or empty = paused (counter retained).
	int m_iBlueCounter;
	int m_iRedCounter;

	// Current hold state, updated each tick by ColdSpotThink:
	//   TEAM_BLUE / TEAM_RED = that team is alone in the zone and scoring
	//   -1                   = empty or contested (counters paused)
	// This is what UpdateHud uses to decide which progress counter to show;
	// counters themselves are retained across pauses per the game rules.
	int m_iHoldingTeam;
};

CColdSpot *CColdSpot::CreateColdSpot( Vector vecOrigin, int body )
{
	CColdSpot *pSpot = GetClassPtr( (CColdSpot *)NULL );
	UTIL_SetOrigin( pSpot->pev, vecOrigin );
	pSpot->pev->angles = g_vecZero;
	pSpot->Spawn();
	pSpot->pev->body = body;

	// Broadcast special entities to all clients for radar tracking
	int slotIndex = 0;
	MESSAGE_BEGIN(MSG_ALL, gmsgSpecialEntity);
		WRITE_BYTE(slotIndex); // Index 0-7
		WRITE_BYTE(1); // Active
		WRITE_COORD(pSpot->pev->origin.x);
		WRITE_COORD(pSpot->pev->origin.y);
		WRITE_COORD(pSpot->pev->origin.z);
		WRITE_BYTE(RADAR_COLD_SPOT); // Special type
	MESSAGE_END();
	slotIndex++;

	// Clear remaining slots
	for ( ; slotIndex < 8; slotIndex++ )
	{
		MESSAGE_BEGIN(MSG_ALL, gmsgSpecialEntity);
			WRITE_BYTE(slotIndex);
			WRITE_BYTE(0); // Not active
		MESSAGE_END();
	}

	return pSpot;
}

void CColdSpot::Precache( void )
{
	PRECACHE_MODEL("models/coldspot.mdl");
}

void CColdSpot::Spawn( void )
{
	Precache();
	SET_MODEL(ENT(pev), "models/coldspot.mdl");
	pev->classname = MAKE_STRING("coldspot");
	pev->fuser4 = RADAR_COLD_SPOT;

	pev->angles.x = 0;
	pev->angles.z = 0;
	pev->movetype = MOVETYPE_NONE;
	pev->solid = SOLID_NOT;
	UTIL_SetSize(pev, g_vecZero, g_vecZero);
	UTIL_SetOrigin( pev, pev->origin );

	m_iBlueCounter = 0;
	m_iRedCounter = 0;
	m_iHoldingTeam = -1;

	SetThink( &CColdSpot::ColdSpotThink );
	pev->nextthink = gpGlobals->time + 2.0;
}

void CColdSpot::ColdSpotThink( void )
{
	if (g_fGameOver)
		return;

	// First pass: collect all eligible players (alive, not spectating, clear LoS)
	// and determine whether the spot is contested (both teams present).
	CBasePlayer *eligiblePlayers[32];
	int eligibleCount = 0;
	bool bBluePresent = false;
	bool bRedPresent = false;

	CBaseEntity *ent = NULL;
	while ( (ent = UTIL_FindEntityInSphere( ent, pev->origin, 256 )) != NULL )
	{
		if ( ent->IsPlayer() && ent->IsAlive() && !ent->pev->iuser1 )
		{
			CBasePlayer *pPlayer = (CBasePlayer *)ent;

			// Check line of sight before awarding points.
			// dont_ignore_monsters makes the player entity solid to the trace,
			// so tr.pHit == ent->edict() means clear LoS to the player.
			TraceResult tr;
			Vector vecEyePos = pPlayer->pev->origin + pPlayer->pev->view_ofs;
			UTIL_TraceLine( pev->origin, vecEyePos, dont_ignore_monsters, ignore_glass, ENT(pev), &tr );

			// Block scoring if something other than the player stopped the trace
			if ( tr.flFraction < 1.0f && tr.pHit != ent->edict() )
			{
				ClientPrint(pPlayer->pev, HUD_PRINTCENTER, "#CI_SpotCenter");
				continue; // Something is blocking the view, skip this player
			}

			if ( eligibleCount < 32 )
				eligiblePlayers[eligibleCount++] = pPlayer;

			if ( pPlayer->pev->fuser4 == TEAM_BLUE )
			{
				bBluePresent = true;
			}
			else if ( pPlayer->pev->fuser4 == TEAM_RED )
			{
				bRedPresent = true;
			}
		}
	}

	bool bContested = bBluePresent && bRedPresent;

	// Track current hold state for the HUD: which team (if any) is alone
	// on the spot and currently scoring.  Empty or contested = -1 (paused).
	if ( bContested || (!bBluePresent && !bRedPresent) )
		m_iHoldingTeam = -1;
	else if ( bBluePresent )
		m_iHoldingTeam = TEAM_BLUE;
	else
		m_iHoldingTeam = TEAM_RED;

	// Show cam_zone icon + contested warning to every in-zone player
	for ( int i = 0; i < eligibleCount; i++ )
	{
		CBasePlayer *pPlayer = eligiblePlayers[i];

		if (!pPlayer->m_fCameraDelay)
		{
			MESSAGE_BEGIN(MSG_ONE, gmsgStatusIcon, NULL, pPlayer->edict());
				WRITE_BYTE(1);
				WRITE_STRING("cam_zone");
			MESSAGE_END();
		}
		pPlayer->m_fCameraDelay = gpGlobals->time + 3.0;

		if ( bContested )
		{
			ClientPrint(pPlayer->pev, HUD_PRINTCENTER, "#CI_SpotContested");
		}
	}

	// Tick the holding team's counter. Contested or empty = paused (counter retained).
	int scoringTeam = -1;
	if ( !bContested )
	{
		if ( bBluePresent )
		{
			m_iBlueCounter++;
			if ( m_iBlueCounter >= 10 )
			{
				scoringTeam = TEAM_BLUE;
				m_iBlueCounter = 0;
			}
		}
		else if ( bRedPresent )
		{
			m_iRedCounter++;
			if ( m_iRedCounter >= 10 )
			{
				scoringTeam = TEAM_RED;
				m_iRedCounter = 0;
			}
		}
	}

	// Award points to every eligible teammate on the scoring team
	if ( scoringTeam != -1 )
	{
		int score = 0;
		for ( int i = 0; i < eligibleCount; i++ )
		{
			CBasePlayer *pPlayer = eligiblePlayers[i];
			if ( pPlayer->pev->fuser4 != scoringTeam )
				continue;

			MESSAGE_BEGIN( MSG_ALL, gmsgScoreInfo );
				WRITE_BYTE( ENTINDEX(pPlayer->edict()) );
				WRITE_SHORT( pPlayer->pev->frags );
				WRITE_SHORT( pPlayer->m_iDeaths );
				WRITE_SHORT( ++pPlayer->m_iRoundWins );
				WRITE_SHORT( g_pGameRules->GetTeamIndex( pPlayer->m_szTeamName ) + 1 );
			MESSAGE_END();
			score++;

			if (pPlayer->pev->health > 0 && pPlayer->pev->health < pPlayer->pev->max_health)
				pPlayer->pev->health += 2;

			UTIL_ScreenFade( pPlayer, Vector(0, 255, 0), 0.25, 2, 32, FFADE_IN);

			if (!FBitSet(pPlayer->pev->flags, FL_FAKECLIENT))
			{
				MESSAGE_BEGIN( MSG_ONE_UNRELIABLE, gmsgPlayClientSound, NULL, pPlayer->edict() );
					WRITE_BYTE(CLIENT_SOUND_LEVEL_UP);
				MESSAGE_END();
			}
		}

		// Broadcast scoring message to everyone
		UTIL_ClientPrintAll( HUD_PRINTCENTER, score == 1 ? "#CI_SpotScored1" : "#CI_SpotScored",
			(scoringTeam == TEAM_RED) ? "#CI_Team_Red" : "#CI_Team_Blue", UTIL_dtos1(score) );
	}

	((CHalfLifeColdSpot *)g_pGameRules)->UpdateHud();

	pev->nextthink = gpGlobals->time + 1.0;
}

LINK_ENTITY_TO_CLASS( coldspot, CColdSpot );

// --------

CHalfLifeColdSpot::CHalfLifeColdSpot()
{
	UTIL_PrecacheOther("coldspot");
	m_DisableDeathPenalty = FALSE;
	pColdSpot = NULL;
	pLastSpawnPoint = NULL;
	m_fSpawnColdSpot = gpGlobals->time + 2.0;
	m_fColdSpotTime = coldspottime.value;
	m_iBlueScore = m_iRedScore = 0;
	m_iLastHudHoldingTeam = -2; // force first UpdateHud to send
	m_iLastHudBlueCounter = 0;
	m_iLastHudRedCounter = 0;
	m_iLastHudBlueScore = 0;
	m_iLastHudRedScore = 0;
	m_bLastHudValid = false;
}

BOOL CHalfLifeColdSpot::IsSpawnPointValid( CBaseEntity *pSpot )
{
	CBaseEntity *ent = NULL;

	while ( (ent = UTIL_FindEntityInSphere( ent, pSpot->pev->origin, 2048 )) != NULL )
	{
		// Is another spot in area?
		if (FClassnameIs(ent->pev, "coldspot"))
			return FALSE;
	}

	return TRUE;
}

edict_t *CHalfLifeColdSpot::EntSelectSpawnPoint( const char *szSpawnPoint )
{
	CBaseEntity *pSpot;

	// choose a point
	pSpot = pLastSpawnPoint;
	// Randomize the start spot
	for ( int i = RANDOM_LONG(1,5); i > 0; i-- )
		pSpot = UTIL_FindEntityByClassname( pSpot, szSpawnPoint );
	if ( FNullEnt( pSpot ) )  // skip over the null point
		pSpot = UTIL_FindEntityByClassname( pSpot, szSpawnPoint );

	CBaseEntity *pFirstSpot = pSpot;

	do
	{
		if ( pSpot )
		{
			// check if pSpot is valid
			if ( IsSpawnPointValid( pSpot ) )
			{
				// if so, go to pSpot
				goto ReturnSpot;
			}
		}
		// increment pSpot
		pSpot = UTIL_FindEntityByClassname( pSpot, szSpawnPoint );
	} while ( pSpot != pFirstSpot ); // loop if we're not back to the start

	// we haven't found a place to spawn yet
	if ( !FNullEnt( pSpot ) )
	{
		goto ReturnSpot;
	}

ReturnSpot:
	if ( FNullEnt( pSpot ) )
	{
		ALERT(at_error, "no cold spot on level");
		return INDEXENT(0);
	}

	pLastSpawnPoint = pSpot;
	return pSpot->edict();
}

void CHalfLifeColdSpot::AutoJoin( CBasePlayer *pPlayer, int team )
{
	int blueteam = 0, redteam = 0;
	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *plr = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if ( plr && plr != pPlayer && plr->IsPlayer() && !plr->HasDisconnected )
		{
			if (plr->pev->fuser4 == TEAM_BLUE)
				blueteam++;
			else
				redteam++;
		}
	}

	if (team > TEAM_RED)
		pPlayer->pev->fuser4 = redteam >= blueteam ? TEAM_BLUE : TEAM_RED;
	else
		pPlayer->pev->fuser4 = team;

	if (pPlayer->pev->fuser4 == TEAM_BLUE)
	{
		strncpy( pPlayer->m_szTeamName, "blue", TEAM_NAME_LENGTH );
		g_engfuncs.pfnSetClientKeyValue(ENTINDEX(pPlayer->edict()),
			g_engfuncs.pfnGetInfoKeyBuffer(pPlayer->edict()), "model", "iceman");
	}
	else
	{
		strncpy( pPlayer->m_szTeamName, "red", TEAM_NAME_LENGTH );
		g_engfuncs.pfnSetClientKeyValue(ENTINDEX(pPlayer->edict()),
			g_engfuncs.pfnGetInfoKeyBuffer(pPlayer->edict()), "model", "santa");
	}

	char text[64];
	sprintf( text, "[ColdSpot] You're on team \'%s\'\n", pPlayer->m_szTeamName );
	UTIL_SayText( text, pPlayer );

	// notify everyone's HUD of the team change
	MESSAGE_BEGIN( MSG_ALL, gmsgTeamInfo );
		WRITE_BYTE( ENTINDEX(pPlayer->edict()) );
		WRITE_STRING( pPlayer->m_szTeamName );
	MESSAGE_END();

	MESSAGE_BEGIN( MSG_ALL, gmsgScoreInfo );
		WRITE_BYTE( ENTINDEX(pPlayer->edict()) );
		WRITE_SHORT( pPlayer->pev->frags );
		WRITE_SHORT( pPlayer->m_iDeaths );
		WRITE_SHORT( pPlayer->m_iRoundWins );
		WRITE_SHORT( g_pGameRules->GetTeamIndex( pPlayer->m_szTeamName ) + 1 );
	MESSAGE_END();

	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBaseEntity *plr = UTIL_PlayerByIndex( i );
		if ( plr && !FBitSet(pPlayer->pev->flags, FL_FAKECLIENT) )
		{
			MESSAGE_BEGIN( MSG_ONE, gmsgTeamInfo, NULL, pPlayer->edict() );
				WRITE_BYTE( plr->entindex() );
				WRITE_STRING( plr->TeamID() );
			MESSAGE_END();
		}
	}
}

void CHalfLifeColdSpot::InitHUD( CBasePlayer *pPlayer )
{
	CHalfLifeMultiplay::InitHUD( pPlayer );

	MESSAGE_BEGIN(MSG_ONE, gmsgTeamNames, NULL, pPlayer->edict());
		WRITE_BYTE( 2 );
		WRITE_STRING( "blue" );
		WRITE_STRING( "red" );
	MESSAGE_END();

	if (!FBitSet(pPlayer->pev->flags, FL_FAKECLIENT))
	{
		MESSAGE_BEGIN(MSG_ONE, gmsgObjective, NULL, pPlayer->edict());
			WRITE_STRING("#O_HoldTheColdSpot");
			WRITE_STRING("");
			WRITE_BYTE(0);
			WRITE_STRING(scorelimit.value > 0 ? UTIL_ObjStr("#O_FirstToWins", UTIL_dtos1((int)scorelimit.value)) : "#O_NoScoreLimit");
		MESSAGE_END();
	}

	if (pColdSpot)
	{
		MESSAGE_BEGIN(MSG_ONE, gmsgSpecialEntity, NULL, pPlayer->edict());
			WRITE_BYTE(0); // Index 0-7
			WRITE_BYTE(1); // Active
			WRITE_COORD(pColdSpot->pev->origin.x);
			WRITE_COORD(pColdSpot->pev->origin.y);
			WRITE_COORD(pColdSpot->pev->origin.z);
			WRITE_BYTE(RADAR_COLD_SPOT); // Special type
		MESSAGE_END();
	}
}

void CHalfLifeColdSpot::Think( void )
{
	CHalfLifeMultiplay::Think();

	if ( g_fGameOver )
		return;

	if (coldspottime.value != m_fColdSpotTime)
	{
		m_fColdSpotTime = coldspottime.value;
		m_fSpawnColdSpot = m_fColdSpotTime ? gpGlobals->time + m_fColdSpotTime : 0;
	}

	if (m_fSpawnColdSpot && m_fSpawnColdSpot < gpGlobals->time)
	{
		edict_t *pentSpawnSpot = EntSelectSpawnPoint(coldspotspawn.string);
		if (!pColdSpot)
			pColdSpot = CColdSpot::CreateColdSpot(pentSpawnSpot->v.origin, 0);
		else
		{
			UTIL_SetOrigin(pColdSpot->pev, pentSpawnSpot->v.origin);
			MESSAGE_BEGIN(MSG_ALL, gmsgSpecialEntity);
				WRITE_BYTE(0); // Index 0-7
				WRITE_BYTE(1); // Active
				WRITE_COORD(pColdSpot->pev->origin.x);
				WRITE_COORD(pColdSpot->pev->origin.y);
				WRITE_COORD(pColdSpot->pev->origin.z);
				WRITE_BYTE(RADAR_COLD_SPOT); // Special type
			MESSAGE_END();
		}

		// Reset the scoring counters and HUD when the spot relocates — any
		// in-progress team counter would otherwise stay stale on the objective.
		CColdSpot *pSpot = (CColdSpot *)((CBaseEntity *)pColdSpot);
		if ( pSpot )
		{
			pSpot->m_iBlueCounter = 0;
			pSpot->m_iRedCounter = 0;
		}
		UpdateHud();

		MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
			WRITE_BYTE(CLIENT_SOUND_EBELL);
		MESSAGE_END();
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_SpotMoved");

		if (!m_fColdSpotTime)
			m_fSpawnColdSpot = 0;
		else
			m_fSpawnColdSpot = gpGlobals->time + m_fColdSpotTime;
	}
}

void CHalfLifeColdSpot::PlayerThink( CBasePlayer *pPlayer )
{
	CHalfLifeMultiplay::PlayerThink(pPlayer);

	if (pPlayer->m_fCameraDelay && pPlayer->m_fCameraDelay <= gpGlobals->time)
	{
		MESSAGE_BEGIN(MSG_ONE, gmsgStatusIcon, NULL, pPlayer->edict());
			WRITE_BYTE(0);
			WRITE_STRING("cam_zone");
		MESSAGE_END();
		pPlayer->m_fCameraDelay = 0;
	}

	if (pPlayer->m_iShowGameModeMessage > -1 &&
		pPlayer->m_iShowGameModeMessage < gpGlobals->time &&
		!FBitSet(pPlayer->pev->flags, FL_FAKECLIENT))
	{
		MESSAGE_BEGIN(MSG_ONE, gmsgBanner, NULL, pPlayer->edict());
			if (pPlayer->pev->fuser4 == TEAM_RED)
				WRITE_STRING("You're on Team Red!");
			else
				WRITE_STRING("You're on Team Blue!");
			WRITE_STRING("Find the cold spot and hold it to score points!");
			WRITE_BYTE(80);
		MESSAGE_END();
		MESSAGE_BEGIN(MSG_ONE, gmsgObjective, NULL, pPlayer->edict());
			WRITE_STRING("#O_HoldTheColdSpot");
			WRITE_STRING((pPlayer->pev->fuser4 == TEAM_RED) ? "#O_YouReOnTeamRed" : "#O_YouReOnTeamBlue");
			WRITE_BYTE(0);
			WRITE_STRING(scorelimit.value > 0 ? UTIL_ObjStr("#O_ScorelimitIs", UTIL_dtos1((int)scorelimit.value)) : "#O_NoScoreLimit");
		MESSAGE_END();
		pPlayer->m_iShowGameModeMessage = -1;
	}
}

int CHalfLifeColdSpot::GetTeamIndex( const char *pTeamName )
{
	if ( pTeamName && *pTeamName != 0 )
	{
		if (!strcmp(pTeamName, "red"))
			return TEAM_RED;
		else
			return TEAM_BLUE;
	}
	
	return -1;	// No match
}

int CHalfLifeColdSpot::PlayerRelationship( CBaseEntity *pPlayer, CBaseEntity *pTarget )
{
	if ( !pPlayer || (pTarget && !pTarget->IsPlayer()) )
		return GR_NOTTEAMMATE;

	if ( (*GetTeamID(pPlayer) != '\0') && (*GetTeamID(pTarget) != '\0') && 
			!stricmp( GetTeamID(pPlayer), GetTeamID(pTarget) ) )
	{
		return GR_TEAMMATE;
	}

	return GR_NOTTEAMMATE;
}

const char *CHalfLifeColdSpot::GetTeamID( CBaseEntity *pEntity )
{
	if ( pEntity == NULL || pEntity->pev == NULL )
		return "";

	// return their team name
	return pEntity->TeamID();
}

void CHalfLifeColdSpot::PlayerSpawn( CBasePlayer *pPlayer )
{
	CHalfLifeMultiplay::PlayerSpawn( pPlayer );

	CHalfLifeMultiplay::SavePlayerModel(pPlayer);

	// New player
	if (pPlayer->pev->iuser3 > 0)
	{
		pPlayer->pev->iuser3 = OBS_UNDECIDED_BOTH;
		return;
	}
	else if (pPlayer->pev->iuser3 == 0) // Spectator now joining
	{
		AutoJoin(pPlayer, pPlayer->m_iObserverWeapon);
		pPlayer->pev->iuser3 = -1;
		pPlayer->m_iObserverWeapon = 0; // Used as the menu option
		pPlayer->m_iShowGameModeMessage = gpGlobals->time + 0.5;
	}
}

void CHalfLifeColdSpot::ClientUserInfoChanged( CBasePlayer *pPlayer, char *infobuffer )
{
	// prevent skin/color/model changes
	char text[1024];
	char *mdls = g_engfuncs.pfnInfoKeyValue( infobuffer, "model" );
	int clientIndex = pPlayer->entindex();

	if (pPlayer->IsSpectator())
		return;

	// prevent skin/color/model changes
	if ( !stricmp( "red", pPlayer->m_szTeamName ) && !stricmp( "santa", mdls ) )
	{
		ClientPrint( pPlayer->pev, HUD_PRINTCONSOLE, "[ColdSpot] You're on team '%s' To change, type 'join_blue'\n", pPlayer->m_szTeamName );
		CLIENT_COMMAND(pPlayer->edict(), "model santa\n");
		return;
	}
	if ( !stricmp( "blue", pPlayer->m_szTeamName ) && !stricmp( "iceman", mdls ) )
	{
		ClientPrint( pPlayer->pev, HUD_PRINTCONSOLE, "[ColdSpot] You're on team '%s' To change, type 'join_red'\n", pPlayer->m_szTeamName );
		CLIENT_COMMAND(pPlayer->edict(), "model iceman\n");
		return;
	}

	if ( stricmp( mdls, "iceman" ) && stricmp( mdls, "santa" ) )
	{
		g_engfuncs.pfnSetClientKeyValue( clientIndex, g_engfuncs.pfnGetInfoKeyBuffer( pPlayer->edict() ), "model", (char *)(pPlayer->pev->fuser4 == TEAM_RED ? "santa" : "iceman") );
		sprintf( text, "[ColdSpot] Can't change team to \'%s\'\n", mdls );
		UTIL_SayText( text, pPlayer );
		sprintf( text, "[ColdSpot] Server limits teams to \'%s\'\n", "iceman (blue), santa (red)" );
		UTIL_SayText( text, pPlayer );
		return;
	}

	//m_DisableDeathMessages = TRUE;
	m_DisableDeathPenalty = TRUE;

	entvars_t *pevWorld = VARS( INDEXENT(0) );
	pPlayer->TakeDamage( pevWorld, pevWorld, 900, DMG_ALWAYSGIB );

	//m_DisableDeathMessages = FALSE;
	m_DisableDeathPenalty = FALSE;

	int id = TEAM_BLUE;
	if ( !stricmp( mdls, "santa" ) )
		id = TEAM_RED;
	pPlayer->pev->fuser4 = id;

	if (pPlayer->pev->fuser4 == TEAM_RED)
	{
		strncpy( pPlayer->m_szTeamName, "red", TEAM_NAME_LENGTH );
		g_engfuncs.pfnSetClientKeyValue( clientIndex, g_engfuncs.pfnGetInfoKeyBuffer( pPlayer->edict() ), "model", "santa" );
	}
	else
	{
		strncpy( pPlayer->m_szTeamName, "blue", TEAM_NAME_LENGTH );
		g_engfuncs.pfnSetClientKeyValue( clientIndex, g_engfuncs.pfnGetInfoKeyBuffer( pPlayer->edict() ), "model", "iceman" );
	}

	// notify everyone of the team change
	sprintf( text, "[ColdSpot] %s has changed to team \'%s\'\n", STRING(pPlayer->pev->netname), pPlayer->m_szTeamName );
	UTIL_SayTextAll( text, pPlayer );

	// notify everyone's HUD of the team change
	MESSAGE_BEGIN( MSG_ALL, gmsgTeamInfo );
		WRITE_BYTE( ENTINDEX(pPlayer->edict()) );
		WRITE_STRING( pPlayer->m_szTeamName );
	MESSAGE_END();

	MESSAGE_BEGIN( MSG_ALL, gmsgScoreInfo );
		WRITE_BYTE( ENTINDEX(pPlayer->edict()) );
		WRITE_SHORT( pPlayer->pev->frags );
		WRITE_SHORT( pPlayer->m_iDeaths );
		WRITE_SHORT( pPlayer->m_iRoundWins );
		WRITE_SHORT( g_pGameRules->GetTeamIndex( pPlayer->m_szTeamName ) + 1 );
	MESSAGE_END();

	MESSAGE_BEGIN(MSG_ONE, gmsgObjective, NULL, pPlayer->edict());
		WRITE_STRING("#O_HoldTheColdSpot");
		WRITE_STRING((pPlayer->pev->fuser4 == TEAM_RED) ? "#O_YouReOnRedTeam" : "#O_YouReOnBlueTeam");
		WRITE_BYTE(0);
		WRITE_STRING("");
	MESSAGE_END();
}

void CHalfLifeColdSpot::PlayerKilled( CBasePlayer *pVictim, entvars_t *pKiller, entvars_t *pInflictor )
{
	if ( m_DisableDeathPenalty )
		return;

	CHalfLifeMultiplay::PlayerKilled( pVictim, pKiller, pInflictor );
}

BOOL CHalfLifeColdSpot::ShouldAutoAim( CBasePlayer *pPlayer, edict_t *target )
{
	// always autoaim, unless target is a teammate
	CBaseEntity *pTgt = CBaseEntity::Instance( target );
	if ( pTgt && pTgt->IsPlayer() )
	{
		if ( PlayerRelationship( pPlayer, pTgt ) == GR_TEAMMATE )
			return FALSE; // don't autoaim at teammates
	}

	return CHalfLifeMultiplay::ShouldAutoAim( pPlayer, target );
}

BOOL CHalfLifeColdSpot::FPlayerCanTakeDamage( CBasePlayer *pPlayer, CBaseEntity *pAttacker )
{
	if ( pAttacker && PlayerRelationship( pPlayer, pAttacker ) == GR_TEAMMATE )
	{
		// my teammate hit me.
		if ( (friendlyfire.value == 0) && (pAttacker != pPlayer) )
		{
			// friendly fire is off, and this hit came from someone other than myself,  then don't get hurt
			return FALSE;
		}
	}

	return CHalfLifeMultiplay::FPlayerCanTakeDamage( pPlayer, pAttacker );
}

void CHalfLifeColdSpot::UpdateHud( void )
{
	int bluescore = 0;
	int redscore = 0;

	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *plr = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if ( plr && plr->IsPlayer() && !plr->HasDisconnected )
		{
			if (plr->pev->fuser4 == TEAM_RED)
				redscore += plr->m_iRoundWins;
			else
				bluescore += plr->m_iRoundWins;
		}
	}

	m_iBlueScore = bluescore;
	m_iRedScore = redscore;

	// Build the primary objective line based on the current hold state
	// (not just "which counter is non-zero"): after the spot swaps hands,
	// both counters can legitimately be > 0 but only the holding team's
	// progress should be shown; empty / contested shows the default.
	const char *pszObjective;
	CColdSpot *pSpot = (CColdSpot *)((CBaseEntity *)pColdSpot);
	int holdingTeam = pSpot ? pSpot->m_iHoldingTeam : -1;
	int blueCounter = pSpot ? pSpot->m_iBlueCounter : 0;
	int redCounter = pSpot ? pSpot->m_iRedCounter : 0;
	if ( holdingTeam == TEAM_BLUE )
		pszObjective = UTIL_ObjStr( "#O_BlueScoringOf10", UTIL_dtos1( blueCounter ) );
	else if ( holdingTeam == TEAM_RED )
		pszObjective = UTIL_ObjStr( "#O_RedScoringOf10", UTIL_dtos1( redCounter ) );
	else
		pszObjective = "#O_HoldTheColdSpot";

	// Copied: the per-player loop below calls UTIL_ObjStr, which reuses its buffers.
	char szObjective[192];
	strncpy( szObjective, pszObjective, sizeof( szObjective ) - 1 );
	szObjective[sizeof( szObjective ) - 1] = '\0';

	// Suppress redundant broadcasts: if nothing the HUD shows has changed
	// since the last send, skip the per-client gmsgObjective loop.  Still
	// check scorelimit below so intermission isn't delayed.
	bool bHudChanged = !m_bLastHudValid ||
		holdingTeam != m_iLastHudHoldingTeam ||
		blueCounter != m_iLastHudBlueCounter ||
		redCounter  != m_iLastHudRedCounter  ||
		bluescore   != m_iLastHudBlueScore   ||
		redscore    != m_iLastHudRedScore;

	if ( bHudChanged )
	{
		for (int i = 1; i <= gpGlobals->maxClients; i++)
		{
			CBasePlayer *plr = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if ( plr && plr->IsPlayer() && !plr->HasDisconnected )
			{
				if (!FBitSet(plr->pev->flags, FL_FAKECLIENT))
				{
					MESSAGE_BEGIN(MSG_ONE, gmsgObjective, NULL, plr->edict());
						WRITE_STRING(szObjective);
						if (plr->pev->fuser4 == TEAM_RED)
						{
							WRITE_STRING(UTIL_ObjStr("#O_RedTeam", UTIL_dtos1(m_iRedScore)));
							WRITE_BYTE(0);
							WRITE_STRING(UTIL_ObjStr("#O_BlueTeam", UTIL_dtos1(m_iBlueScore)));
						}
						else
						{
							WRITE_STRING(UTIL_ObjStr("#O_BlueTeam", UTIL_dtos1(m_iBlueScore)));
							WRITE_BYTE(0);
							WRITE_STRING(UTIL_ObjStr("#O_RedTeam", UTIL_dtos1(m_iRedScore)));
						}
					MESSAGE_END();
				}
			}
		}

		m_iLastHudHoldingTeam = holdingTeam;
		m_iLastHudBlueCounter = blueCounter;
		m_iLastHudRedCounter  = redCounter;
		m_iLastHudBlueScore   = bluescore;
		m_iLastHudRedScore    = redscore;
		m_bLastHudValid       = true;
	}

	// End session if hit score limit
	if ( scorelimit.value > 0 && (redscore >= scorelimit.value || bluescore >= scorelimit.value) )
	{
		GoToIntermission();
	}
}
