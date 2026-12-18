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
#include "chilldemic_gamerules.h"
#include "game.h"
#include "items.h"
#include "voice_gamemgr.h"

extern int gmsgPlayClientSound;
extern int gmsgStatusIcon;
extern int gmsgTeamInfo;
extern int gmsgTeamNames;
extern int gmsgObjective;
extern int gmsgShowTime;
extern int gmsgShowTimer;
extern int gmsgScoreInfo;
extern int gmsgDEraser;
extern int gmsgBanner;

static int ObjectivePercent( int current, int total )
{
	if ( total <= 0 )
		return 0;

	int pct = (int)( ( (float)current * 100.0f / (float)total ) + 0.5f );
	if ( pct < 0 )
		pct = 0;
	if ( pct > 100 )
		pct = 100;
	return pct;
}

CHalfLifeChilldemic::CHalfLifeChilldemic()
{
	m_iSurvivorsRemain = 0;
	m_iSkeletonsRemain = 0;
	m_iRoundStartSurvivors = 0;
	m_iRoundStartSkeletons = 0;
	PauseMutators();
}

void CHalfLifeChilldemic::DetermineWinner( void )
{
	int highest = 1;
	BOOL IsEqual = FALSE;
	CBasePlayer *highballer = NULL;

	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *plr = (CBasePlayer *)UTIL_PlayerByIndex( i );

		if ( plr && plr->IsPlayer() && plr->IsInArena )
		{
			if ( highest <= plr->pev->frags )
			{
				if ( highballer && highest == plr->pev->frags )
				{
					IsEqual = TRUE;
					continue;
				}

				IsEqual = FALSE;
				highest = plr->pev->frags;
				highballer = plr;
			}
		}
	}

	if ( highballer )
	{
		if (!IsEqual)
		{
			UTIL_ClientPrintAll(HUD_PRINTCENTER,
				"#CI_DoledTheMostFrags", STRING(highballer->pev->netname));
			MESSAGE_BEGIN(MSG_BROADCAST, gmsgObjective);
				WRITE_STRING("#O_ChilldemicCompleted");
				WRITE_STRING((m_iSurvivorsRemain) ? "#O_SurvivorsWin" : "#O_SkeletonsWin");
				WRITE_BYTE(0);
				WRITE_STRING(UTIL_ObjStr("#O_DoledTheMostFrags", STRING(highballer->pev->netname)));
			MESSAGE_END();

			DisplayWinnersGoods( highballer );
		}
		else
		{
			for ( int i = 1; i <= gpGlobals->maxClients; i++ )
			{
				CBasePlayer *plr = (CBasePlayer *)UTIL_PlayerByIndex( i );

				if ( plr && plr->IsPlayer() && plr->IsInArena )
				{
					if ( plr->pev->frags == highest)
					{
						plr->m_iRoundWins++;
						plr->Celebrate();
					}
				}
			}

			UTIL_ClientPrintAll(HUD_PRINTCENTER, "#CI_Victors");
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_RoundWinners", "[Demic]");
			MESSAGE_BEGIN(MSG_BROADCAST, gmsgObjective);
				WRITE_STRING("#O_ChilldemicCompleted");
				WRITE_STRING((m_iSurvivorsRemain) ? "#O_SurvivorsWin" : "#O_SkeletonsWin");
				WRITE_BYTE(0);
				WRITE_STRING("#O_NumerousVictors");
			MESSAGE_END();
			MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
				WRITE_BYTE(CLIENT_SOUND_CLAPPING);
			MESSAGE_END();
		}
	}
	else
	{
		UTIL_ClientPrintAll(HUD_PRINTCENTER, "#CI_NoWinner");
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_RoundNoWinners", "[Demic]");
		MESSAGE_BEGIN(MSG_BROADCAST, gmsgObjective);
			WRITE_STRING("#O_ChilldemicCompleted");
			WRITE_STRING("");
			WRITE_BYTE(0);
			WRITE_STRING("#O_NoOneHasWon");
		MESSAGE_END();
	}
}

void CHalfLifeChilldemic::Think( void )
{
	CHalfLifeMultiplay::Think();

	if ( flUpdateTime > gpGlobals->time )
		return;

	CheckRounds();

	// No loop during intermission
	if ( m_flIntermissionEndTime )
		return;

	if ( m_flRoundTimeLimit )
	{
		if ( HasGameTimerExpired() )
			return;
	}

	if ( g_GameInProgress )
	{
		int survivors_left = 0;
		int skeletons_left = 0;

		// Player accountings
		for ( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *plr = (CBasePlayer *)UTIL_PlayerByIndex( i );

			if ( plr && plr->IsPlayer() && !plr->HasDisconnected )
			{
				// Force spectate on those that died.
				if ( plr->m_flForceToObserverTime && plr->m_flForceToObserverTime < gpGlobals->time )
				{
					SuckToSpectator( plr );
					plr->m_flForceToObserverTime = 0;
				}

				if ( plr->IsInArena && !plr->IsSpectator() )
				{
					if (plr->pev->fuser4 == TEAM_SKELETONS)
						skeletons_left++;
					else
						survivors_left++;
				}
				else
				{
					//for clients who connected while game in progress.
					if ( plr->IsSpectator() && !plr->HasDisconnected )
					{
						MESSAGE_BEGIN(MSG_ONE, gmsgObjective, NULL, plr->edict());
							if (m_iSurvivorsRemain >= 1 && m_iSkeletonsRemain <= 0)
							{
								WRITE_STRING("#O_SurvivorsHaveWon");
								WRITE_STRING("");
								WRITE_BYTE(0);
							}
							else if (m_iSkeletonsRemain >= 1 && m_iSurvivorsRemain <= 0)
							{
								WRITE_STRING("#O_SkeletonsHaveWon");
								WRITE_STRING("");
								WRITE_BYTE(0);
							}
							else
							{
								WRITE_STRING(UTIL_ObjStr("#O_SkeletonsLeft", UTIL_dtos1(m_iSkeletonsRemain)));
								WRITE_STRING(UTIL_ObjStr("#O_SurvivorsLeft", UTIL_dtos1(m_iSurvivorsRemain)));
								WRITE_BYTE(ObjectivePercent(m_iSurvivorsRemain, m_iRoundStartSurvivors));
							}
							if (roundlimit.value > 0)
								WRITE_STRING(UTIL_ObjStr("#O_RoundOf", UTIL_dtos1(m_iSuccessfulRounds+1), UTIL_dtos2((int)roundlimit.value)));
							else
								WRITE_STRING("");
						MESSAGE_END();
					} else {
						// Send them to observer
						plr->m_flForceToObserverTime = gpGlobals->time;
					}
				}
			}
		}

		m_iSurvivorsRemain = survivors_left;
		m_iSkeletonsRemain = skeletons_left;
		m_iPlayersInGame = survivors_left + skeletons_left;

		// Skeleton messages
		for ( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *plr = (CBasePlayer *)UTIL_PlayerByIndex( i );

			if ( plr && plr->IsPlayer() && !plr->HasDisconnected )
			{
				if ( plr->IsInArena && !plr->IsSpectator() /*&& plr->IsAlive()*/ )
				{
					if (!FBitSet(plr->pev->flags, FL_FAKECLIENT))
					{
						if (plr->pev->fuser4 == TEAM_SKELETONS)
						{
							if (survivors_left > 1)
							{
								MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, gmsgObjective, NULL, plr->edict());
									WRITE_STRING("#O_FreeTheirBones");
									WRITE_STRING(UTIL_ObjStr("#O_SurvivorsAlive", UTIL_dtos1(survivors_left)));
									WRITE_BYTE(ObjectivePercent(survivors_left, m_iRoundStartSurvivors));
									if (roundlimit.value > 0)
										WRITE_STRING(UTIL_ObjStr("#O_RoundOf", UTIL_dtos1(m_iSuccessfulRounds+1), UTIL_dtos2((int)roundlimit.value)));
									else
										WRITE_STRING("");
								MESSAGE_END();
							}
							else if (survivors_left == 1)
							{
								MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, gmsgObjective, NULL, plr->edict());
									WRITE_STRING("#O_FreeTheirBones");
									WRITE_STRING("#O_DispatchTheLastSoul");
									WRITE_BYTE(0);
									if (roundlimit.value > 0)
										WRITE_STRING(UTIL_ObjStr("#O_RoundOf", UTIL_dtos1(m_iSuccessfulRounds+1), UTIL_dtos2((int)roundlimit.value)));
									else
										WRITE_STRING("");
								MESSAGE_END();
							}
							else
							{
								MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, gmsgObjective, NULL, plr->edict());
									WRITE_STRING("#O_VirusCompleted");
									WRITE_STRING("");
									WRITE_BYTE(0);
									WRITE_STRING(UTIL_ObjStr("#O_SkeletonsWinRoundOf", UTIL_dtos1(m_iSuccessfulRounds+1), UTIL_dtos2((int)roundlimit.value)));
								MESSAGE_END();
							}
						}
						else
						{
							if (survivors_left > 1)
							{
								MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, gmsgObjective, NULL, plr->edict());
									WRITE_STRING("#O_Survive");
									WRITE_STRING(UTIL_ObjStr("#O_SurvivorsRemain", UTIL_dtos1(survivors_left)));
									WRITE_BYTE(ObjectivePercent(survivors_left, m_iRoundStartSurvivors));
									if (roundlimit.value > 0)
										WRITE_STRING(UTIL_ObjStr("#O_RoundOf", UTIL_dtos1(m_iSuccessfulRounds+1), UTIL_dtos2((int)roundlimit.value)));
									else
										WRITE_STRING("");
								MESSAGE_END();
							}
							else
							{
								if (skeletons_left > 0)
								{
									MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, gmsgObjective, NULL, plr->edict());
										WRITE_STRING("#O_YouRemainSURVIVE");
										WRITE_STRING(UTIL_ObjStr("#O_SkeletonsRemain", UTIL_dtos1(skeletons_left)));
										WRITE_BYTE(ObjectivePercent(skeletons_left, m_iRoundStartSkeletons));
										if (roundlimit.value > 0)
											WRITE_STRING(UTIL_ObjStr("#O_RoundOf", UTIL_dtos1(m_iSuccessfulRounds+1), UTIL_dtos2((int)roundlimit.value)));
										else
											WRITE_STRING("");
									MESSAGE_END();
								}
								else
								{
									MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, gmsgObjective, NULL, plr->edict());
										WRITE_STRING("#O_VirusEradicated");
										WRITE_STRING("");
										WRITE_BYTE(0);
										WRITE_STRING(UTIL_ObjStr("#O_SurvivorsWinRoundOf", UTIL_dtos1(m_iSuccessfulRounds+1), UTIL_dtos2((int)roundlimit.value)));
									MESSAGE_END();
								}
							}
						}
					}
				}
			}
		}

		// Skeleton icon
		if (m_fSendArmoredManMessage != -1 && m_fSendArmoredManMessage < gpGlobals->time)
		{
			for ( int i = 1; i <= gpGlobals->maxClients; i++ )
			{
				CBasePlayer *plr = (CBasePlayer *)UTIL_PlayerByIndex( i );

				if ( plr && plr->IsPlayer() && !plr->HasDisconnected && !FBitSet(plr->pev->flags, FL_FAKECLIENT) && !plr->IsSpectator() )
				{
					if (plr->pev->fuser4 == TEAM_SKELETONS)
					{
						MESSAGE_BEGIN( MSG_ONE, gmsgStatusIcon, NULL, plr->edict() );
							WRITE_BYTE(1);
							WRITE_STRING("skeleton");
						MESSAGE_END();

						MESSAGE_BEGIN(MSG_ONE, gmsgBanner, NULL, plr->edict());
							WRITE_STRING("You Are the Virus");
							WRITE_STRING("Infect others who are not skeletons, quickly!");
							WRITE_BYTE(80);
						MESSAGE_END();
					}
					else
					{
						MESSAGE_BEGIN(MSG_ONE, gmsgBanner, NULL, plr->edict());
							WRITE_STRING("You Are a Survivor");
							WRITE_STRING("Keep yourself alive and eliminate the infected (skeletons)!");
							WRITE_BYTE(80);
						MESSAGE_END();
					}
				}
			}
			m_fSendArmoredManMessage = -1;
		}

		// Survivors dead or skeletons defeated
		if ( survivors_left < 1 || skeletons_left < 1 )
		{
			//stop timer / end game.
			m_flRoundTimeLimit = 0;
			g_GameInProgress = FALSE;
			PauseMutators();
			MESSAGE_BEGIN(MSG_ALL, gmsgShowTimer);
				WRITE_BYTE(0);
			MESSAGE_END();

			for ( int i = 1; i <= gpGlobals->maxClients; i++ )
			{
				CBasePlayer *plr = (CBasePlayer *)UTIL_PlayerByIndex( i );

				if ( plr && plr->IsPlayer() && !plr->HasDisconnected && !FBitSet(plr->pev->flags, FL_FAKECLIENT) )
				{
					MESSAGE_BEGIN( MSG_ONE, gmsgStatusIcon, NULL, plr->edict() );
						WRITE_BYTE(0);
						WRITE_STRING("skeleton");
					MESSAGE_END();
				}
			}

			//everyone died.
			if ( survivors_left <= 0 && skeletons_left <= 0 )
			{
				UTIL_ClientPrintAll(HUD_PRINTCENTER, "#CI_EveryoneKilled");
				UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_NoWinnersRound", "[Demic]");
				MESSAGE_BEGIN(MSG_BROADCAST, gmsgObjective);
					WRITE_STRING("#O_EveryoneDied");
					WRITE_STRING("");
					WRITE_BYTE(0);
					WRITE_STRING("#O_NoWinnersInThisRound");
				MESSAGE_END();
				MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
					WRITE_BYTE(CLIENT_SOUND_HULIMATING_DEAFEAT);
				MESSAGE_END();
			}
			//survivors all dead
			else if ( survivors_left <= 0 )
			{
				DetermineWinner();
				MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
					WRITE_BYTE(CLIENT_SOUND_HULIMATING_DEAFEAT);
				MESSAGE_END();
			}
			//skeletons defeated.
			else if ( skeletons_left <= 0 )
			{
				DetermineWinner();
				MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
					WRITE_BYTE(CLIENT_SOUND_OUTSTANDING);
				MESSAGE_END();
			}

			m_iSuccessfulRounds++;
			flUpdateTime = gpGlobals->time + 3.0;
			return;
		}

		flUpdateTime = gpGlobals->time + 1.5;
		return;
	}

	int clients = CheckClients();

	if ( m_fWaitForPlayersTime == -1 )
	{
		m_fWaitForPlayersTime = gpGlobals->time + roundwaittime.value;
		RemoveAndFillItems();
		extern void ClearBodyQue();
		ClearBodyQue();
		MESSAGE_BEGIN( MSG_ALL, gmsgDEraser );
		MESSAGE_END();
	}

	if ( clients > 1 )
	{
		if ( m_fWaitForPlayersTime > gpGlobals->time )
		{
			SuckAllToSpectator();
			flUpdateTime = gpGlobals->time + 1.0;
			UTIL_ClientPrintAll(HUD_PRINTCENTER, "#CI_BattleBegins", UTIL_VarArgs("%.0f", (m_fWaitForPlayersTime + 5) - gpGlobals->time));
			return;
		}

		if ( m_iCountDown > 0 )
		{
			if (m_iCountDown == 2) {
				MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
					WRITE_BYTE(CLIENT_SOUND_PREPAREFORBATTLE);
				MESSAGE_END();
			} else if (m_iCountDown == 3) {
				MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
					WRITE_BYTE(CLIENT_SOUND_THREE);
				MESSAGE_END();
			} else if (m_iCountDown == 4) {
				MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
					WRITE_BYTE(CLIENT_SOUND_FOUR);
				MESSAGE_END();
			} else if (m_iCountDown == 5) {
				MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
					WRITE_BYTE(CLIENT_SOUND_FIVE);
				MESSAGE_END();
			}
			SuckAllToSpectator(); // in case players join during a countdown.
			UTIL_ClientPrintAll(HUD_PRINTCENTER,
				"#CI_PrepareForChilldemic", UTIL_dtos1(m_iCountDown));
			m_iCountDown--;
			m_iFirstBloodDecided = FALSE;
			flUpdateTime = gpGlobals->time + 1.0;
			return;
		}

		//frags + time.
		SetRoundLimits();

		CBasePlayer *plr = NULL;
		int skeleton = 0;
		for ( int attempt = 0; attempt < clients; attempt++ )
		{
			skeleton = m_iPlayersInArena[RANDOM_LONG(0, clients-1)];
			if ( skeleton <= 0 )
				continue;

			CBasePlayer *candidate = (CBasePlayer *)UTIL_PlayerByIndex( skeleton );
			if ( candidate && candidate->IsPlayer() && !candidate->HasDisconnected )
			{
				plr = candidate;
				break;
			}
		}

		if ( !plr )
		{
			int retryClients = CheckClients();
			if ( retryClients > 1 )
			{
#ifdef _DEBUG
				ALERT(at_console, "chilldemic: no valid patient zero this tick, retrying\n");
#endif
				flUpdateTime = gpGlobals->time + 0.2;
				return;
			}

			SuckAllToSpectator();
			m_flRoundTimeLimit = 0;
			MESSAGE_BEGIN(MSG_BROADCAST, gmsgObjective);
				WRITE_STRING("#O_Chilldemic");
				WRITE_STRING("#O_WaitingForOtherPlayers");
				WRITE_BYTE(0);
				if (roundlimit.value > 0)
					WRITE_STRING(UTIL_ObjStr("#O_Rounds", UTIL_dtos1((int)roundlimit.value)));
				else
					WRITE_STRING("");
			MESSAGE_END();
			m_fWaitForPlayersTime = gpGlobals->time + roundwaittime.value;
			flUpdateTime = gpGlobals->time + 1.0;
			return;
		}

		m_iRoundStartSurvivors = clients - 1;
		m_iRoundStartSkeletons = 1;
#ifdef _DEBUG
		ALERT(at_console, "clients set to %d, virus set to index=%d\n", clients, skeleton);
#endif
		plr->pev->fuser4 = TEAM_SKELETONS;
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Demic_IsPatientZero", STRING(plr->pev->netname));

		g_GameInProgress = TRUE;
		
		// Restore mutators when round begins
		RestoreMutators();

		InsertClientsIntoArena(0);

		m_fSendArmoredManMessage = gpGlobals->time + 1.0;

		m_iCountDown = 5;
		m_fWaitForPlayersTime = -1;

		// Resend team info
		MESSAGE_BEGIN( MSG_ALL, gmsgTeamNames );
			WRITE_BYTE( 2 );
			WRITE_STRING( "survivors" );
			WRITE_STRING( "skeletons" );
		MESSAGE_END();

		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_PlayersEntered", "[Demic]", UTIL_dtos1(clients));
	}
	else
	{
		SuckAllToSpectator();
		m_flRoundTimeLimit = 0;
		MESSAGE_BEGIN(MSG_BROADCAST, gmsgObjective);
			WRITE_STRING("#O_Chilldemic");
			WRITE_STRING("#O_WaitingForOtherPlayers");
			WRITE_BYTE(0);
			if (roundlimit.value > 0)
				WRITE_STRING(UTIL_ObjStr("#O_Rounds", UTIL_dtos1((int)roundlimit.value)));
			else
				WRITE_STRING("");
		MESSAGE_END();
		m_fWaitForPlayersTime = gpGlobals->time + roundwaittime.value;
	}

	flUpdateTime = gpGlobals->time + 1.0;
}

void CHalfLifeChilldemic::PlayerThink( CBasePlayer *pPlayer )
{
	CHalfLifeMultiplay::PlayerThink(pPlayer);

	if (m_flIntermissionEndTime)
		return;

	if (pPlayer->m_fCameraDelay && pPlayer->m_fCameraDelay < gpGlobals->time)
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgStatusIcon, NULL, pPlayer->edict() );
			WRITE_BYTE(1);
			WRITE_STRING("cam_virus");
		MESSAGE_END();
		pPlayer->m_fCameraDelay = 0;
	}
}

void CHalfLifeChilldemic::InitHUD( CBasePlayer *pPlayer )
{
	CHalfLifeMultiplay::InitHUD( pPlayer );

	if (!FBitSet(pPlayer->pev->flags, FL_FAKECLIENT))
	{
		MESSAGE_BEGIN(MSG_ONE, gmsgObjective, NULL, pPlayer->edict());
			WRITE_STRING("#O_Chilldemic");
			if (roundlimit.value > 0)
				WRITE_STRING(UTIL_ObjStr("#O_RoundOf", UTIL_dtos1(m_iSuccessfulRounds+1), UTIL_dtos2((int)roundlimit.value)));
			else
				WRITE_STRING("");
			WRITE_BYTE(0);
			WRITE_STRING("");
		MESSAGE_END();

		MESSAGE_BEGIN(MSG_ONE, gmsgTeamNames, NULL, pPlayer->edict());
			WRITE_BYTE( 2 );
			WRITE_STRING( "survivors" );
			WRITE_STRING( "skeletons" );
		MESSAGE_END();
	}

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

BOOL CHalfLifeChilldemic::HasGameTimerExpired( void )
{
	//time is up
	if ( CHalfLifeMultiplay::HasGameTimerExpired() )
	{
		DetermineWinner();
		MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
			WRITE_BYTE(CLIENT_SOUND_OUTSTANDING);
		MESSAGE_END();

		g_GameInProgress = FALSE;
		MESSAGE_BEGIN(MSG_ALL, gmsgShowTimer);
			WRITE_BYTE(0);
		MESSAGE_END();

		PauseMutators();

		m_iSuccessfulRounds++;
		flUpdateTime = gpGlobals->time + 3.0;
		m_flRoundTimeLimit = 0;
		return TRUE;
	}

	return FALSE;
}

BOOL CHalfLifeChilldemic::FPlayerCanTakeDamage( CBasePlayer *pPlayer, CBaseEntity *pAttacker )
{
	if ( pAttacker && pAttacker->IsPlayer() && pPlayer->pev->fuser4 == pAttacker->pev->fuser4 )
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

void CHalfLifeChilldemic::PlayerSpawn( CBasePlayer *pPlayer )
{
	CHalfLifeMultiplay::PlayerSpawn(pPlayer);

	CHalfLifeMultiplay::SavePlayerModel(pPlayer);

	// Place player in spectator mode if joining during a game
	// Or if the game begins that requires spectators
	if ((g_GameInProgress && !pPlayer->IsInArena) || (!g_GameInProgress && IsRoundBased()))
	{
		return;
	}

	// Default model selection
	char *key = g_engfuncs.pfnGetInfoKeyBuffer(pPlayer->edict());
	char *mdls = g_engfuncs.pfnInfoKeyValue(key, "model");
	if (strcmp(mdls, "skeleton"))
		g_engfuncs.pfnSetClientKeyValue(ENTINDEX(pPlayer->edict()), key, "pm", mdls);
	char *pmodel = g_engfuncs.pfnInfoKeyValue(key, "pm");

	if ( pPlayer->pev->fuser4 == TEAM_SKELETONS )
	{
		pPlayer->RemoveAllItems(FALSE);
		pPlayer->GiveNamedItem("weapon_fists");
		pPlayer->GiveNamedItem("weapon_vest");
		pPlayer->GiveNamedItem("weapon_chainsaw");
		pPlayer->pev->max_health = pPlayer->pev->health = 50;
		g_engfuncs.pfnSetPhysicsKeyValue(pPlayer->edict(), "haste", "1");

		pPlayer->m_fCameraDelay = gpGlobals->time + 0.5;

		strncpy( pPlayer->m_szTeamName, "skeletons", TEAM_NAME_LENGTH );
		g_engfuncs.pfnSetClientKeyValue(ENTINDEX(pPlayer->edict()), key, "model", "skeleton");
	}
	else
	{
		char *defaultPlayerModels[4] = { "iceman", "commando", "jesus", "hhev", };
		char modelName[32];
		if (pmodel && strlen(pmodel) > 0 && strlen(pmodel) < 31)
			strcpy(modelName, pmodel);
		else
			strcpy(modelName, defaultPlayerModels[RANDOM_LONG(0,3)]);
		pPlayer->GiveRandomWeapon("weapon_nuke");

		strncpy( pPlayer->m_szTeamName, "survivors", TEAM_NAME_LENGTH );
		g_engfuncs.pfnSetClientKeyValue(ENTINDEX(pPlayer->edict()), key, "model", modelName);
	}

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
}

BOOL CHalfLifeChilldemic::FPlayerCanRespawn( CBasePlayer *pPlayer )
{
	if ( !g_GameInProgress )
		return FALSE;

	// Skeletons can respawn only while at least one survivor is actively in arena.
	if ( pPlayer->pev->fuser4 == TEAM_SKELETONS && !pPlayer->m_flForceToObserverTime )
	{
		for ( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *plr = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if ( plr && plr->IsPlayer() && !plr->HasDisconnected && plr->IsInArena && !plr->IsSpectator() && plr->pev->fuser4 != TEAM_SKELETONS )
				return TRUE;
		}
	}

	if ( !pPlayer->IsAlive() && !pPlayer->m_flForceToObserverTime )
		pPlayer->m_flForceToObserverTime = gpGlobals->time + 3.0;

	return FALSE;
}

void CHalfLifeChilldemic::ClientUserInfoChanged( CBasePlayer *pPlayer, char *infobuffer )
{
	// prevent skin/color/model changes
	char *mdls = g_engfuncs.pfnInfoKeyValue( infobuffer, "model" );
	int clientIndex = pPlayer->entindex();
	if ( pPlayer->pev->fuser4 != RADAR_VIRUS && !stricmp( "skeleton", mdls ) )
	{
		ClientPrint( pPlayer->pev, HUD_PRINTCONSOLE, "[Chilldemic] Changing to 'skeleton' is not allowed\n");
		g_engfuncs.pfnSetClientKeyValue( clientIndex, g_engfuncs.pfnGetInfoKeyBuffer( pPlayer->edict() ), "model", "iceman" );
		return;
	}

	// Enforce skeleton on infected players
	if ( pPlayer->pev->fuser4 == RADAR_VIRUS && stricmp( "skeleton", mdls ) )
	{
		ClientPrint( pPlayer->pev, HUD_PRINTCONSOLE, "[Chilldemic] Changing back 'skeleton' due to infection\n");
		g_engfuncs.pfnSetClientKeyValue( clientIndex, g_engfuncs.pfnGetInfoKeyBuffer( pPlayer->edict() ), "model", "skeleton" );
		return;
	}
}

void CHalfLifeChilldemic::PlayerKilled( CBasePlayer *pVictim, entvars_t *pKiller, entvars_t *pInflictor )
{
	int deathsBefore = pVictim->m_iDeaths;
	CHalfLifeMultiplay::PlayerKilled(pVictim, pKiller, pInflictor);

	if (MutatorEnabled(MUTATOR_REVIVE) && pVictim->m_bMutatorPendingRevive)
		return;

	// Base mutator logic skips death increment only for pacifist PvP kills.
	BOOL pacifistPlayerKill = MutatorEnabled(MUTATOR_PACIFIST) &&
		(pVictim->m_iDeaths == deathsBefore);
	CBaseEntity *killerEnt = CBaseEntity::Instance(pKiller);
	BOOL fragSwapPlayerKill = MutatorEnabled(MUTATOR_FRAGSWAP) &&
		killerEnt && killerEnt->IsPlayer() && pVictim->pev != pKiller;

	int survivors_left = 0, skeletons_left = 0;
	for (int i = 1; i <= gpGlobals->maxClients; i++) {
		if (m_iPlayersInArena[i-1] > 0)
		{
			CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex(m_iPlayersInArena[i-1]);
			if (pPlayer && !pPlayer->IsSpectator() && pVictim != pPlayer && !pPlayer->HasDisconnected)
			{
				if (pPlayer->pev->fuser4 == 0)
					survivors_left++;
				else
					skeletons_left++;
			}
		}
	}

	m_iSurvivorsRemain = survivors_left;
	m_iSkeletonsRemain = skeletons_left;

	// Person was survivor
	if ( pVictim->pev->fuser4 == 0 )
	{
		if (!pacifistPlayerKill && !fragSwapPlayerKill)
			pVictim->pev->frags = 0; // clear immediately for winner determination
		if (survivors_left >= 1)
		{
			UTIL_ClientPrintAll(HUD_PRINTTALK,
			"#CI_Demic_HasBeenInfectedSurvivors", STRING(pVictim->pev->netname), UTIL_dtos1(survivors_left));

			MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
				WRITE_BYTE(CLIENT_SOUND_MASSACRE);
			MESSAGE_END();
		}
		else if (survivors_left == 0)
		{
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Demic_SurvivorsDefeated");
		}

		pVictim->pev->fuser4 = RADAR_VIRUS;

		g_engfuncs.pfnSetClientKeyValue( ENTINDEX( pVictim->edict() ),
			g_engfuncs.pfnGetInfoKeyBuffer( pVictim->edict() ), "model", "skeleton" );
		strncpy( pVictim->m_szTeamName, "skeletons", TEAM_NAME_LENGTH );
	}
	else
	{
		// Special case, last survivor, dispatched skeletons sent to observer.
		if (m_iSurvivorsRemain <= 1 && !pVictim->HasDisconnected)
		{
			if (!pacifistPlayerKill && !fragSwapPlayerKill)
				pVictim->pev->frags = 0; // clear immediately for winner determination
			pVictim->m_flForceToObserverTime = gpGlobals->time + 2.0;
			MESSAGE_BEGIN( MSG_ONE, gmsgStatusIcon, NULL, pVictim->edict() );
				WRITE_BYTE(0);
				WRITE_STRING("skeleton");
			MESSAGE_END();
		}
	}
}

BOOL CHalfLifeChilldemic::CanHavePlayerItem( CBasePlayer *pPlayer, CBasePlayerItem *pItem )
{
	if (!strcmp(STRING(pItem->pev->classname), "weapon_nuke"))
		return FALSE;

	if (pPlayer->pev->fuser4 == TEAM_SKELETONS &&
		strcmp(STRING(pItem->pev->classname), "weapon_fists") &&
		strcmp(STRING(pItem->pev->classname), "weapon_chainsaw") &&
		strcmp(STRING(pItem->pev->classname), "weapon_knife") &&
		strcmp(STRING(pItem->pev->classname), "weapon_crowbar") &&
		strcmp(STRING(pItem->pev->classname), "weapon_wrench") &&
		strcmp(STRING(pItem->pev->classname), "weapon_dual_wrench") &&
		strcmp(STRING(pItem->pev->classname), "weapon_vest"))
		return FALSE;

	return CHalfLifeMultiplay::CanHavePlayerItem( pPlayer, pItem );
}

int CHalfLifeChilldemic::GetTeamIndex( const char *pTeamName )
{
	if ( pTeamName && *pTeamName != 0 )
	{
		if (!strcmp(pTeamName, "skeletons"))
			return 1;
		else
			return 0; // survivors
	}
	
	return -1;	// No match
}

BOOL CHalfLifeChilldemic::CanRandomizeWeapon( const char *name )
{
	if (strcmp(name, "weapon_nuke") == 0)
		return FALSE;

	return TRUE;
}

int CHalfLifeChilldemic::PlayerRelationship( CBaseEntity *pPlayer, CBaseEntity *pTarget )
{
	if ( !pPlayer || !pTarget || !pTarget->IsPlayer() )
		return GR_NOTTEAMMATE;

	if ( (*GetTeamID(pPlayer) != '\0') && (*GetTeamID(pTarget) != '\0') && !stricmp( GetTeamID(pPlayer), GetTeamID(pTarget) ) )
	{
		return GR_TEAMMATE;
	}

	return GR_NOTTEAMMATE;
}

const char *CHalfLifeChilldemic::GetTeamID( CBaseEntity *pEntity )
{
	if ( pEntity == NULL || pEntity->pev == NULL )
		return "";

	// return their team name
	return pEntity->TeamID();
}

BOOL CHalfLifeChilldemic::ShouldAutoAim( CBasePlayer *pPlayer, edict_t *target )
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

BOOL CHalfLifeChilldemic::IsRoundBased( void )
{
	return TRUE;
}

BOOL CHalfLifeChilldemic::IsTeamplay( void )
{
	return TRUE;
}

BOOL CHalfLifeChilldemic::CanHaveNamedItem( CBasePlayer *pPlayer, const char *pszItemName )
{
	if (strcmp(pszItemName, "weapon_nuke") == 0) {
		return FALSE;
	}

	if (pPlayer->pev->fuser4 == TEAM_SKELETONS &&
		strcmp(pszItemName, "weapon_fists") &&
		strcmp(pszItemName, "weapon_chainsaw") &&
		strcmp(pszItemName, "weapon_knife") &&
		strcmp(pszItemName, "weapon_crowbar") &&
		strcmp(pszItemName, "weapon_wrench") &&
		strcmp(pszItemName, "weapon_dual_wrench") &&
		strcmp(pszItemName, "weapon_vest"))
		return FALSE;

	return CHalfLifeMultiplay::CanHaveNamedItem( pPlayer, pszItemName );
}

BOOL CHalfLifeChilldemic::CanHavePlayerAmmo( CBasePlayer *pPlayer, CBasePlayerAmmo *pAmmo )
{
	if (pPlayer->pev->fuser4 == RADAR_VIRUS)
		return FALSE;

	return CHalfLifeMultiplay::CanHavePlayerAmmo( pPlayer, pAmmo );
}

BOOL CHalfLifeChilldemic::MutatorAllowed(const char *mutator)
{
	// Skeletons (50 HP) would get 999 and keep it after expiry, since the clamp skips the virus team
	if (strstr(mutator, g_szMutators[MUTATOR_999 - 1]) || atoi(mutator) == MUTATOR_999)
		return FALSE;

	if (strstr(mutator, g_szMutators[MUTATOR_THIRDPERSON - 1]) || atoi(mutator) == MUTATOR_THIRDPERSON)
		return FALSE;

	return CHalfLifeMultiplay::MutatorAllowed(mutator);
}

