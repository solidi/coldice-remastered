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
#include "coldskull_gamerules.h"
#include "game.h"
#include "items.h"
#include "voice_gamemgr.h"
#include "shake.h"

extern int gmsgObjective;
extern int gmsgScoreInfo;
extern int gmsgItemPickup;
extern int gmsgPlayClientSound;
extern int gmsgBanner;

// Cold Skulls enhancement constants
#define SKULL_MAGNET_THRESHOLD 2
#define SKULL_MAGNET_RADIUS 512.0f

class CSkullCharm : public CBaseEntity
{
public:
	void Precache( void );
	void Spawn( void );
	void EXPORT SkullTouch( CBaseEntity *pOther );
	void EXPORT ThinkSolid();
	void EXPORT SkullMagnetThink();
	BOOL ShouldCollide( CBaseEntity *pOther );
};

void CSkullCharm::Precache( void )
{
	PRECACHE_MODEL ("models/w_runes.mdl");
	PRECACHE_SOUND ("rune_pickup.wav");
}

void CSkullCharm::Spawn( void )
{
	Precache();
	SET_MODEL(ENT(pev), "models/w_runes.mdl");

	pev->body = 10;
	pev->fuser4 = RADAR_TEAM_RED;
	
	pev->renderfx = kRenderFxGlowShell;
	pev->renderamt = 5;

	pev->angles.x = 0;
	pev->angles.z = 0;
	pev->movetype = MOVETYPE_TOSS;
	pev->solid = SOLID_NOT;
	UTIL_SetSize( pev, g_vecZero, g_vecZero );
	UTIL_SetOrigin( pev, pev->origin );

	pev->dmgtime = gpGlobals->time + 25.0;

	SetTouch( &CSkullCharm::SkullTouch );
	SetThink( &CSkullCharm::ThinkSolid );
	pev->nextthink = gpGlobals->time + 0.5;

	//animate
	pev->sequence = 0;
	pev->animtime = gpGlobals->time + RANDOM_FLOAT(0.0, 0.75);
	pev->framerate = 1.0;
}

void CSkullCharm::ThinkSolid( void )
{
	pev->solid = SOLID_TRIGGER;
	UTIL_SetSize( pev, g_vecZero, g_vecZero );

	// place in player spot if it falls out.
	TraceResult trace;
	UTIL_TraceHull(pev->origin, pev->origin, dont_ignore_monsters, head_hull, edict(), &trace );
	if (trace.fStartSolid)
		UTIL_SetOrigin(pev, pev->vuser1);

	SetThink( &CSkullCharm::SkullMagnetThink );
	pev->nextthink = gpGlobals->time + RANDOM_FLOAT(0.15, 0.25);
}

void CSkullCharm::SkullMagnetThink( void )
{
	bool bHasTarget = false;

	// Priority 1: Magnetism to killer if assigned
	if (pev->euser1 != NULL)
	{
		CBasePlayer *pKiller = (CBasePlayer *)CBaseEntity::Instance(pev->euser1);
		if (pKiller && pKiller->IsPlayer() && pKiller->IsAlive())
		{
			// Switch to FLY so gravity doesn't pull the skull into the floor
			pev->movetype = MOVETYPE_FLY;
			Vector vecTarget = pKiller->pev->origin + Vector(0, 0, -28); // aim at lower body, not center
			Vector vecDelta = vecTarget - pev->origin;
			float flDist = vecDelta.Length();
			float flSpeed = flDist < 128.0f ? (flDist * 3.0f) : 500.0f; // ease in when close
			Vector vecDesired = vecDelta.Normalize() * flSpeed;
			// Lerp toward desired velocity for a smooth glide (no sharp snapping)
			pev->velocity = pev->velocity + (vecDesired - pev->velocity) * 0.4f;
			bHasTarget = true;
		}
		else
		{
			// Killer disconnected or died, clear reference
			pev->euser1 = NULL;
		}
	}

	if (!bHasTarget)
	{
		// Priority 2: Magnetism to nearby players with skulls
		CBaseEntity *pEntity = NULL;
		while ((pEntity = UTIL_FindEntityInSphere(pEntity, pev->origin, SKULL_MAGNET_RADIUS)) != NULL)
		{
			if (pEntity->IsPlayer() && pEntity->IsAlive())
			{
				CBasePlayer *pPlayer = (CBasePlayer *)pEntity;
				if (pPlayer->m_iRoundWins >= SKULL_MAGNET_THRESHOLD)
				{
					// Switch to FLY so gravity doesn't pull the skull into the floor
					pev->movetype = MOVETYPE_FLY;
					Vector vecTarget = pPlayer->pev->origin + Vector(0, 0, -28); // aim at lower body, not center
					Vector vecDelta = vecTarget - pev->origin;
					float flDist = vecDelta.Length();
					float flSpeed = flDist < 128.0f ? (flDist * 3.0f) : 500.0f; // ease in when close
					Vector vecDesired = vecDelta.Normalize() * flSpeed;
					// Lerp toward desired velocity for a smooth glide (no sharp snapping)
					pev->velocity = pev->velocity + (vecDesired - pev->velocity) * 0.4f;
					bHasTarget = true;
					break;
				}
			}
		}
	}

	if (!bHasTarget)
	{
		// No target - restore toss physics so the skull rests naturally on the ground
		pev->movetype = MOVETYPE_TOSS;
	}

	// Check if it's time to fade
	if (gpGlobals->time >= pev->dmgtime)
	{
		SetThink( &CBaseEntity::SUB_StartFadeOut );
		pev->nextthink = gpGlobals->time;
	}
	else
	{
		// Randomize next think to spread message load across frames
		pev->nextthink = gpGlobals->time + RANDOM_FLOAT(0.15, 0.25);
	}
}

BOOL CSkullCharm::ShouldCollide( CBaseEntity *pOther )
{
	if (pev->modelindex == pOther->pev->modelindex)
		return FALSE;

	return TRUE;
}

void CSkullCharm::SkullTouch( CBaseEntity *pOther )
{
	// if it's not a player, ignore
	if ( !pOther->IsPlayer() )
	{
		// Support if picked up and dropped
		pev->velocity = pev->velocity * 0.5;
		pev->avelocity = pev->avelocity * 0.5;
		return;
	}

	if ( pOther->pev->deadflag != DEAD_NO )
		return;

	CBasePlayer *pPlayer = (CBasePlayer *)pOther;
	if (!pPlayer->HasDisconnected)
	{
		// Use quieter sound to reduce message overhead with many players
		EMIT_SOUND_DYN( pPlayer->edict(), CHAN_ITEM, "rune_pickup.wav", 0.5, ATTN_NORM, 0, PITCH_NORM );

		UTIL_ScreenFade(pPlayer, pev->rendercolor, 0.25, 0.25, 64, FFADE_IN);

		pPlayer->m_iRoundWins += pev->fuser1;
		MESSAGE_BEGIN( MSG_ALL, gmsgScoreInfo );
			WRITE_BYTE( ENTINDEX(pPlayer->edict()) );
			WRITE_SHORT( pPlayer->pev->frags );
			WRITE_SHORT( pPlayer->m_iDeaths );
			WRITE_SHORT( pPlayer->m_iRoundWins );
			WRITE_SHORT( g_pGameRules->GetTeamIndex( pPlayer->m_szTeamName ) + 1 );
		MESSAGE_END();

		int frags = fraglimit.value <= 0 ? 100 : fraglimit.value;
		int myfrags = pPlayer->m_iRoundWins;
		int result = fmin(fmax(0, (myfrags * 100) / frags), 100);
		
		if (!FBitSet(pPlayer->pev->flags, FL_FAKECLIENT))
		{
			MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, gmsgObjective, NULL, pPlayer->edict());
				WRITE_STRING("#O_CollectTheSkulls");
				WRITE_STRING(UTIL_ObjStr("#O_YourProgressOf", UTIL_dtos1(myfrags), UTIL_dtos2(frags)));
				WRITE_BYTE(result);
				WRITE_STRING("");
			MESSAGE_END();

			MESSAGE_BEGIN( MSG_ONE_UNRELIABLE, gmsgPlayClientSound, NULL, pPlayer->edict() );
				WRITE_BYTE(CLIENT_SOUND_LEVEL_UP);
			MESSAGE_END();
		}

		SetTouch( NULL );
		UTIL_Remove( this );

		// End session if hit skull limit
		if ( myfrags >= frags )
		{
			g_pGameRules->EndMultiplayerGame();
		}
	}
}

LINK_ENTITY_TO_CLASS( skull, CSkullCharm );

CHalfLifeColdSkull::CHalfLifeColdSkull()
{
	UTIL_PrecacheOther("skull");
}

void CHalfLifeColdSkull::InitHUD( CBasePlayer *pPlayer )
{
	CHalfLifeMultiplay::InitHUD( pPlayer );

	if (!FBitSet(pPlayer->pev->flags, FL_FAKECLIENT))
	{
		int frags = fraglimit.value <= 0 ? 100 : fraglimit.value;
		MESSAGE_BEGIN(MSG_ONE, gmsgObjective, NULL, pPlayer->edict());
			WRITE_STRING("#O_CollectTheSkulls");
			WRITE_STRING(UTIL_ObjStr("#O_SkullLimitIs", UTIL_dtos1(frags)));
			WRITE_BYTE(0);
			WRITE_STRING("");
		MESSAGE_END();
	}
}

void CHalfLifeColdSkull::PlayerSpawn( CBasePlayer* pPlayer )
{
	CHalfLifeMultiplay::PlayerSpawn( pPlayer );

	// New player
	if (pPlayer->pev->iuser3 > 0)
	{
		// Already set to simple in client.cpp
		return;
	}
	else if (pPlayer->pev->iuser3 == 0) // Spectator now joining
	{
		pPlayer->pev->iuser3 = -1;
		pPlayer->m_iObserverWeapon = 0; // Used as the menu option
		pPlayer->m_iShowGameModeMessage = gpGlobals->time + 0.5;

		int frags = fraglimit.value <= 0 ? 100 : fraglimit.value;
		int progress = pPlayer->m_iRoundWins;
		int percent = fmin(fmax(0, (progress * 100) / frags), 100);
		MESSAGE_BEGIN(MSG_ONE, gmsgObjective, NULL, pPlayer->edict());
			WRITE_STRING("#O_CollectTheSkulls");
			WRITE_STRING(UTIL_ObjStr("#O_YourProgressOf", UTIL_dtos1(progress), UTIL_dtos2(frags)));
			WRITE_BYTE(percent);
			WRITE_STRING("");
		MESSAGE_END();
	}
}

void CreateSkull( CBasePlayer *pVictim, int amount, CBasePlayer *pKiller = NULL )
{
	int skullCount = 0;
	CBaseEntity *pSkull = NULL;
	while ((pSkull = UTIL_FindEntityByClassname(pSkull, "skull")) != NULL)
		skullCount++;
	if (skullCount > 100) // Limit for Mmore players
		return;

	pSkull = (CSkullCharm *)CBaseEntity::Create("skull", pVictim->GetGunPosition( ), pVictim->pev->angles, NULL);
	if (pSkull != NULL)
	{
		// Tighter clustering - reduced random spread for easier collection
		pSkull->pev->velocity.x = RANDOM_FLOAT( -150, 150 );
		pSkull->pev->velocity.y = RANDOM_FLOAT( -150, 150 );
		pSkull->pev->velocity.z = RANDOM_FLOAT( 0, 200 );
		pSkull->pev->fuser1 = amount;
		pSkull->pev->vuser1 = pVictim->pev->origin;
		pSkull->pev->vuser1.z -= 32;
		
		// Store killer reference for magnetism (a chance if killer exists)
		if (pKiller && RANDOM_LONG(0, 100) < 50)
		{
			pSkull->pev->euser1 = pKiller->edict();
		}
		else
		{
			pSkull->pev->euser1 = NULL;
		}

		/*
		1 - Bronze Skull
		5 - Silver Skull
		10 - Gold Skull
		20 - Purple Crystal Skull
		40 - Flaming Red Crystal Skull
		*/
		if (amount >= 40)
			pSkull->pev->rendercolor = Vector(255, 0, 0);
		else if (amount == 20)
			pSkull->pev->rendercolor = Vector(128, 0, 255);  // Purple Crystal
		else if (amount == 10)
			pSkull->pev->rendercolor = Vector(255, 215, 0);  // Gold
		else if (amount == 5)
			pSkull->pev->rendercolor = Vector(128, 128, 128);
		else if (amount == 1)
			pSkull->pev->rendercolor = Vector(255, 128, 128);
	}
}

void CHalfLifeColdSkull::PlayerThink( CBasePlayer *pPlayer )
{
	CHalfLifeMultiplay::PlayerThink(pPlayer);

	if (pPlayer->m_iShowGameModeMessage > -1 && 
		pPlayer->m_iShowGameModeMessage < gpGlobals->time && 
		!FBitSet(pPlayer->pev->flags, FL_FAKECLIENT))
	{
		MESSAGE_BEGIN(MSG_ONE, gmsgBanner, NULL, pPlayer->edict());
			WRITE_STRING("Collect The Skulls");
			WRITE_STRING("Frag your opponents and their heads will come to you.");
			WRITE_BYTE(80);
		MESSAGE_END();
		pPlayer->m_iShowGameModeMessage = -1;
	}
}

void CHalfLifeColdSkull::PlayerKilled( CBasePlayer *pVictim, entvars_t *pKiller, entvars_t *pInflictor )
{
	CHalfLifeMultiplay::PlayerKilled( pVictim, pKiller, pInflictor );

	if (MutatorEnabled(MUTATOR_REVIVE) && pVictim->m_bMutatorPendingRevive)
		return;

	CBasePlayer *peKiller = NULL;
	CBaseEntity *ktmp = CBaseEntity::Instance( pKiller );
	if ( ktmp && (ktmp->Classify() == CLASS_PLAYER))
		peKiller = (CBasePlayer*)ktmp;

	int remain = 0;
	if (pVictim != peKiller)
		remain = pVictim->m_iRoundWins = (pVictim->m_iRoundWins * 2) / 3;  // Lose 33%, keep 67%

	MESSAGE_BEGIN( MSG_ALL, gmsgScoreInfo );
		WRITE_BYTE( ENTINDEX(pVictim->edict()) );
		WRITE_SHORT( pVictim->pev->frags );
		WRITE_SHORT( pVictim->m_iDeaths );
		WRITE_SHORT( pVictim->m_iRoundWins );
		WRITE_SHORT( GetTeamIndex( pVictim->m_szTeamName ) + 1 );
	MESSAGE_END();

	int frags = fraglimit.value <= 0 ? 100 : fraglimit.value;
	int myfrags = pVictim->m_iRoundWins;
	int result = fmin(fmax(0, (myfrags * 100) / frags), 100);
	if (!FBitSet(pVictim->pev->flags, FL_FAKECLIENT))
	{
		MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, gmsgObjective, NULL, pVictim->edict());
			WRITE_STRING("#O_CollectTheSkulls");
			WRITE_STRING(UTIL_ObjStr("#O_YourProgressOf", UTIL_dtos1(myfrags), UTIL_dtos2(frags)));
			WRITE_BYTE(result);
			WRITE_STRING("");
		MESSAGE_END();
	}

	if (remain <= 1)
	{
		CreateSkull( pVictim, 1, peKiller );
	}
	else
	{
		while (remain > 0)
		{
			int giveout = 0;
			if (remain >= 40)
				giveout = remain;
			else if (remain >= 20 && remain < 40)
				giveout = 20;
			else if (remain >= 10 && remain < 20)
				giveout = 10;
			else if (remain >= 5 && remain < 10)
				giveout = 5;
			else if (remain >= 1 && remain < 5)
				giveout = 1;

			remain -= giveout;
			CreateSkull( pVictim, giveout, peKiller );
		}
	}
}
