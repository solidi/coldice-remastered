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
/*

===== player.cpp ========================================================

  functions dealing with the player

*/

#include "extdll.h"
#include "util.h"

#include "cbase.h"
#include "player.h"
#include "trains.h"
#include "nodes.h"
#include "weapons.h"
#include "soundent.h"
#include "monsters.h"
#include "shake.h"
#include "decals.h"
#include "gamerules.h"
#include "prophunt_gamerules.h"
#include "game.h"
#include "pm_shared.h"
#include "hltv.h"
#include "items.h"
#include "awards.h"
#if defined( GRAPPLING_HOOK )
#include "grapplinghook.h"
#endif

// #define DUCKFIX

extern DLL_GLOBAL ULONG		g_ulModelIndexPlayer;
extern DLL_GLOBAL BOOL		g_fGameOver;
extern DLL_GLOBAL	BOOL	g_fDrawLines;
int gEvilImpulse101;
extern DLL_GLOBAL int		g_iSkillLevel, gDisplayTitle;

BOOL gInitHUD = TRUE;

extern void CopyToBodyQue(entvars_t* pev);
extern void respawn(entvars_t *pev, BOOL fCopyCorpse);
extern Vector VecBModelOrigin(entvars_t *pevBModel );
extern edict_t *EntSelectSpawnPoint( CBaseEntity *pPlayer );

// the world node graph
extern CGraph	WorldGraph;

#define TRAIN_ACTIVE	0x80 
#define TRAIN_NEW		0xc0
#define TRAIN_OFF		0x00
#define TRAIN_NEUTRAL	0x01
#define TRAIN_SLOW		0x02
#define TRAIN_MEDIUM	0x03
#define TRAIN_FAST		0x04 
#define TRAIN_BACK		0x05

#define	FLASH_DRAIN_TIME	 1.2 //100 units/3 minutes
#define	FLASH_CHARGE_TIME	 0.2 // 100 units/20 seconds  (seconds per unit)

#define FLOOR_IS_LAVA_INTERVAL_SECONDS 0.75f
#define FLOOR_IS_LAVA_BURN_SECONDS 0.2f
#define FLOOR_IS_LAVA_MIN_BURN_SECONDS 0.1f
#define SLEEPY_TIME 3.0f

static BOOL IsFloorIsLavaBrush( edict_t *pGround )
{
	if ( !pGround )
		return FALSE;

	if ( ENTINDEX( pGround ) == 0 )
		return TRUE;

	CBaseEntity *pGroundEntity = CBaseEntity::Instance( pGround );
	if ( !pGroundEntity || !pGroundEntity->pev )
		return FALSE;

	if ( pGroundEntity->IsPlayer() || pGroundEntity->MyMonsterPointer() )
		return FALSE;

	return ( pGroundEntity->pev->solid == SOLID_BSP || FBitSet( pGroundEntity->pev->flags, FL_WORLDBRUSH ) );
}

static BOOL IsTouchingFloorIsLavaSurface( CBasePlayer *pPlayer )
{
	if ( !pPlayer || !pPlayer->pev )
		return FALSE;

	if ( !FBitSet( pPlayer->pev->flags, FL_ONGROUND ) )
		return FALSE;

	if ( pPlayer->IsOnLadder() || pPlayer->pev->waterlevel >= 2 )
		return FALSE;

	if ( IsFloorIsLavaBrush( pPlayer->pev->groundentity ) )
		return TRUE;

	TraceResult tr;
	Vector vecStart = pPlayer->pev->origin + Vector( 0, 0, 8 );
	Vector vecEnd = vecStart - Vector( 0, 0, 48 );
	UTIL_TraceLine( vecStart, vecEnd, ignore_monsters, pPlayer->edict(), &tr );

	if ( tr.flFraction >= 1.0f )
		return FALSE;

	if ( tr.vecPlaneNormal.z < 0.35f )
		return FALSE;

	if ( !tr.pHit )
		return TRUE;

	return IsFloorIsLavaBrush( tr.pHit );
}

static CBasePlayer *GetLiveFragVictor( EHANDLE hVictor )
{
	CBaseEntity *pEntity = hVictor;
	if ( !pEntity || !pEntity->IsPlayer() )
		return NULL;

	CBasePlayer *pVictor = (CBasePlayer *)pEntity;
	if ( !pVictor->IsAlive() || pVictor->HasDisconnected || pVictor->pev->deadflag != DEAD_NO )
		return NULL;

	return pVictor;
}

static BOOL IsHeadshotPvpFinalBlow( CBasePlayer *pVictim, CBasePlayer *pAttacker )
{
	if ( !pVictim || !pAttacker || pVictim == pAttacker )
		return FALSE;

	if ( pVictim->m_hLastPvpHitAttacker != pAttacker )
		return FALSE;

	if ( pVictim->m_iLastPvpHitGroup != HITGROUP_HEAD )
		return FALSE;

	if ( pVictim->m_flLastPvpHitTime <= 0.0f )
		return FALSE;

	return ( gpGlobals->time - pVictim->m_flLastPvpHitTime ) <= 0.30f;
}

static BOOL ApplyRegenPulse( CBasePlayer *pPlayer, const Vector &fadeColor )
{
	if ( !pPlayer || !pPlayer->pev )
		return FALSE;

	if ( pPlayer->pev->health < pPlayer->pev->max_health )
	{
		pPlayer->pev->health += 1;
		UTIL_ScreenFade( pPlayer, fadeColor, .5, .5, 32, FFADE_IN );
		return TRUE;
	}

	if ( pPlayer->pev->armorvalue < pPlayer->pev->max_health )
	{
		pPlayer->pev->armorvalue += 1;
		UTIL_ScreenFade( pPlayer, fadeColor, .5, .5, 32, FFADE_IN );
		return TRUE;
	}

	return FALSE;
}

static BOOL ApplyAmmoRegenPulse( CBasePlayer *pPlayer )
{
	if ( !pPlayer || !pPlayer->pev || !pPlayer->m_pActiveItem )
		return FALSE;

	CBasePlayerWeapon *pWeapon = (CBasePlayerWeapon *)pPlayer->m_pActiveItem->GetWeaponPtr();
	if ( !pWeapon || pWeapon->m_iId == WEAPON_NUKE )
		return FALSE;

	if ( pWeapon->m_iPrimaryAmmoType >= 0 &&
		pPlayer->m_rgAmmo[pWeapon->m_iPrimaryAmmoType] < pWeapon->iMaxAmmo1() )
	{
		pPlayer->m_rgAmmo[pWeapon->m_iPrimaryAmmoType] += 1;
		UTIL_ScreenFade( pPlayer, Vector(200, 200, 0), .5, .5, 32, FFADE_IN );
		return TRUE;
	}

	if ( pWeapon->m_iSecondaryAmmoType >= 0 &&
		pPlayer->m_rgAmmo[pWeapon->m_iSecondaryAmmoType] < pWeapon->iMaxAmmo2() )
	{
		pPlayer->m_rgAmmo[pWeapon->m_iSecondaryAmmoType] += 1;
		UTIL_ScreenFade( pPlayer, Vector(200, 200, 0), .5, .5, 32, FFADE_IN );
		return TRUE;
	}

	return FALSE;
}

static void HandleSharedRuneAndRegenThink( CBasePlayer *pPlayer )
{
	if ( !pPlayer || !pPlayer->pev || !g_pGameRules )
		return;

	if ( pPlayer->HasDisconnected || !pPlayer->IsAlive() || pPlayer->IsSpectator() || pPlayer->pev->deadflag != DEAD_NO )
		return;

	const BOOL hasVampireEffect = ( pPlayer->m_fHasRune == RUNE_VAMPIRE ) ||
		g_pGameRules->MutatorEnabled( MUTATOR_VAMPIRE );

	if ( !hasVampireEffect )
	{
		pPlayer->m_fVampireHealth = 0;
	}
	else if ( pPlayer->m_fVampireHealth > 0 )
	{
		if ( pPlayer->pev->health < pPlayer->pev->max_health )
			pPlayer->pev->health += pPlayer->m_fVampireHealth;

		if ( pPlayer->pev->health > pPlayer->pev->max_health )
			pPlayer->pev->health = pPlayer->pev->max_health;

		UTIL_ScreenFade( pPlayer, Vector(200, 0, 0), .5, .5, 32, FFADE_IN );
		pPlayer->m_fVampireHealth = 0;
	}

	if ( pPlayer->m_fHasRune == RUNE_REGEN && pPlayer->m_flRuneHealTime < gpGlobals->time )
	{
		if ( ApplyRegenPulse( pPlayer, Vector(200, 0, 200) ) )
			pPlayer->m_flRuneHealTime = gpGlobals->time + 1.0;
	}
	else if ( pPlayer->m_fHasRune == RUNE_AMMO && pPlayer->m_flRuneHealTime < gpGlobals->time )
	{
		if ( ApplyAmmoRegenPulse( pPlayer ) )
			pPlayer->m_flRuneHealTime = gpGlobals->time + 1.0;
	}

	if ( !g_pGameRules->MutatorEnabled(MUTATOR_REGEN) )
	{
		pPlayer->m_flMutatorRegenTime = 0;
	}
	else if ( pPlayer->m_fHasRune != RUNE_REGEN &&
		pPlayer->m_flMutatorRegenTime < gpGlobals->time &&
		ApplyRegenPulse( pPlayer, Vector(200, 0, 200) ) )
	{
		pPlayer->m_flMutatorRegenTime = gpGlobals->time + 1.0;
	}

	if ( !g_pGameRules->MutatorEnabled(MUTATOR_AMMOREGEN) )
	{
		pPlayer->m_flMutatorAmmoRegenTime = 0;
	}
	else if ( pPlayer->m_fHasRune != RUNE_AMMO &&
		pPlayer->m_flMutatorAmmoRegenTime < gpGlobals->time &&
		ApplyAmmoRegenPulse( pPlayer ) )
	{
		pPlayer->m_flMutatorAmmoRegenTime = gpGlobals->time + 1.0;
	}
}

// Global Savedata for player
TYPEDESCRIPTION	CBasePlayer::m_playerSaveData[] = 
{
	DEFINE_FIELD( CBasePlayer, m_flFlashLightTime, FIELD_TIME ),
	DEFINE_FIELD( CBasePlayer, m_iFlashBattery, FIELD_INTEGER ),

	DEFINE_FIELD( CBasePlayer, m_afButtonLast, FIELD_INTEGER ),
	DEFINE_FIELD( CBasePlayer, m_afButtonPressed, FIELD_INTEGER ),
	DEFINE_FIELD( CBasePlayer, m_afButtonReleased, FIELD_INTEGER ),

	DEFINE_ARRAY( CBasePlayer, m_rgItems, FIELD_INTEGER, MAX_ITEMS ),
	DEFINE_FIELD( CBasePlayer, m_afPhysicsFlags, FIELD_INTEGER ),

	DEFINE_FIELD( CBasePlayer, m_flTimeStepSound, FIELD_TIME ),
	DEFINE_FIELD( CBasePlayer, m_flTimeWeaponIdle, FIELD_TIME ),
	DEFINE_FIELD( CBasePlayer, m_flSwimTime, FIELD_TIME ),
	DEFINE_FIELD( CBasePlayer, m_flDuckTime, FIELD_TIME ),
	DEFINE_FIELD( CBasePlayer, m_flWallJumpTime, FIELD_TIME ),

	DEFINE_FIELD( CBasePlayer, m_flSuitUpdate, FIELD_TIME ),
	DEFINE_ARRAY( CBasePlayer, m_rgSuitPlayList, FIELD_INTEGER, CSUITPLAYLIST ),
	DEFINE_FIELD( CBasePlayer, m_iSuitPlayNext, FIELD_INTEGER ),
	DEFINE_ARRAY( CBasePlayer, m_rgiSuitNoRepeat, FIELD_INTEGER, CSUITNOREPEAT ),
	DEFINE_ARRAY( CBasePlayer, m_rgflSuitNoRepeatTime, FIELD_TIME, CSUITNOREPEAT ),
	DEFINE_FIELD( CBasePlayer, m_lastDamageAmount, FIELD_INTEGER ),

	DEFINE_ARRAY( CBasePlayer, m_rgpPlayerItems, FIELD_CLASSPTR, MAX_ITEM_TYPES ),
	DEFINE_FIELD( CBasePlayer, m_pActiveItem, FIELD_CLASSPTR ),
	DEFINE_FIELD( CBasePlayer, m_pLastItem, FIELD_CLASSPTR ),
	DEFINE_FIELD( CBasePlayer, m_bHolstered, FIELD_BOOLEAN ),
	DEFINE_FIELD( CBasePlayer, m_iHolsteredId, FIELD_INTEGER ),
	DEFINE_FIELD( CBasePlayer, m_flHolsterProvokeTime, FIELD_TIME ),
	
	DEFINE_ARRAY( CBasePlayer, m_rgAmmo, FIELD_INTEGER, MAX_AMMO_SLOTS ),
	DEFINE_FIELD( CBasePlayer, m_idrowndmg, FIELD_INTEGER ),
	DEFINE_FIELD( CBasePlayer, m_idrownrestored, FIELD_INTEGER ),
	DEFINE_FIELD( CBasePlayer, m_tSneaking, FIELD_TIME ),

	DEFINE_FIELD( CBasePlayer, m_iTrain, FIELD_INTEGER ),
	DEFINE_FIELD( CBasePlayer, m_bitsHUDDamage, FIELD_INTEGER ),
	DEFINE_FIELD( CBasePlayer, m_flFallVelocity, FIELD_FLOAT ),
	DEFINE_FIELD( CBasePlayer, m_iTargetVolume, FIELD_INTEGER ),
	DEFINE_FIELD( CBasePlayer, m_iWeaponVolume, FIELD_INTEGER ),
	DEFINE_FIELD( CBasePlayer, m_iExtraSoundTypes, FIELD_INTEGER ),
	DEFINE_FIELD( CBasePlayer, m_iWeaponFlash, FIELD_INTEGER ),
	DEFINE_FIELD( CBasePlayer, m_fLongJump, FIELD_BOOLEAN ),
	DEFINE_FIELD( CBasePlayer, m_fInitHUD, FIELD_BOOLEAN ),
	DEFINE_FIELD( CBasePlayer, m_tbdPrev, FIELD_TIME ),

	DEFINE_FIELD( CBasePlayer, m_pTank, FIELD_EHANDLE ),
	DEFINE_FIELD( CBasePlayer, m_iHideHUD, FIELD_INTEGER ),
	DEFINE_FIELD( CBasePlayer, m_iFOV, FIELD_INTEGER ),

	DEFINE_FIELD( CBasePlayer, m_iWeapons2, FIELD_INTEGER ),
	
	//DEFINE_FIELD( CBasePlayer, m_fDeadTime, FIELD_FLOAT ), // only used in multiplayer games
	//DEFINE_FIELD( CBasePlayer, m_fGameHUDInitialized, FIELD_INTEGER ), // only used in multiplayer games
	//DEFINE_FIELD( CBasePlayer, m_flStopExtraSoundTime, FIELD_TIME ),
	//DEFINE_FIELD( CBasePlayer, m_fKnownItem, FIELD_INTEGER ), // reset to zero on load
	//DEFINE_FIELD( CBasePlayer, m_iPlayerSound, FIELD_INTEGER ),	// Don't restore, set in Precache()
	//DEFINE_FIELD( CBasePlayer, m_pentSndLast, FIELD_EDICT ),	// Don't restore, client needs reset
	//DEFINE_FIELD( CBasePlayer, m_flSndRoomtype, FIELD_FLOAT ),	// Don't restore, client needs reset
	//DEFINE_FIELD( CBasePlayer, m_flSndRange, FIELD_FLOAT ),	// Don't restore, client needs reset
	//DEFINE_FIELD( CBasePlayer, m_fNewAmmo, FIELD_INTEGER ), // Don't restore, client needs reset
	//DEFINE_FIELD( CBasePlayer, m_flgeigerRange, FIELD_FLOAT ),	// Don't restore, reset in Precache()
	//DEFINE_FIELD( CBasePlayer, m_flgeigerDelay, FIELD_FLOAT ),	// Don't restore, reset in Precache()
	//DEFINE_FIELD( CBasePlayer, m_igeigerRangePrev, FIELD_FLOAT ),	// Don't restore, reset in Precache()
	//DEFINE_FIELD( CBasePlayer, m_iStepLeft, FIELD_INTEGER ), // Don't need to restore
	//DEFINE_ARRAY( CBasePlayer, m_szTextureName, FIELD_CHARACTER, CBTEXTURENAMEMAX ), // Don't need to restore
	//DEFINE_FIELD( CBasePlayer, m_chTextureType, FIELD_CHARACTER ), // Don't need to restore
	//DEFINE_FIELD( CBasePlayer, m_fNoPlayerSound, FIELD_BOOLEAN ), // Don't need to restore, debug
	//DEFINE_FIELD( CBasePlayer, m_iUpdateTime, FIELD_INTEGER ), // Don't need to restore
	//DEFINE_FIELD( CBasePlayer, m_iClientHealth, FIELD_INTEGER ), // Don't restore, client needs reset
	//DEFINE_FIELD( CBasePlayer, m_iClientBattery, FIELD_INTEGER ), // Don't restore, client needs reset
	//DEFINE_FIELD( CBasePlayer, m_iClientHideHUD, FIELD_INTEGER ), // Don't restore, client needs reset
	//DEFINE_FIELD( CBasePlayer, m_fWeapon, FIELD_BOOLEAN ),  // Don't restore, client needs reset
	//DEFINE_FIELD( CBasePlayer, m_nCustomSprayFrames, FIELD_INTEGER ), // Don't restore, depends on server message after spawning and only matters in multiplayer
	//DEFINE_FIELD( CBasePlayer, m_vecAutoAim, FIELD_VECTOR ), // Don't save/restore - this is recomputed
	//DEFINE_ARRAY( CBasePlayer, m_rgAmmoLast, FIELD_INTEGER, MAX_AMMO_SLOTS ), // Don't need to restore
	//DEFINE_FIELD( CBasePlayer, m_fOnTarget, FIELD_BOOLEAN ), // Don't need to restore
	//DEFINE_FIELD( CBasePlayer, m_nCustomSprayFrames, FIELD_INTEGER ), // Don't need to restore
	
};	


int gmsgShake = 0;
int gmsgFade = 0;
int gmsgSelAmmo = 0;
int gmsgFlashlight = 0;
int gmsgFlashBattery = 0;
int gmsgResetHUD = 0;
int gmsgInitHUD = 0;
int gmsgShowGameTitle = 0;
int gmsgCurWeapon = 0;
int gmsgHealth = 0;
int gmsgDamage = 0;
int gmsgBattery = 0;
int gmsgTrain = 0;
int gmsgLogo = 0;
int gmsgWeaponList = 0;
int gmsgAmmoX = 0;
int gmsgHudText = 0;
int gmsgDeathMsg = 0;
int gmsgScoreInfo = 0;
int gmsgTeamInfo = 0;
int gmsgTeamScore = 0;
int gmsgGameMode = 0;
int gmsgMOTD = 0;
int gmsgServerName = 0;
int gmsgAmmoPickup = 0;
int gmsgWeapPickup = 0;
int gmsgItemPickup = 0;
int gmsgHideWeapon = 0;
int gmsgSetCurWeap = 0;
int gmsgSayText = 0;
int gmsgTextMsg = 0;
int gmsgSetFOV = 0;
int gmsgShowMenu = 0;
int gmsgGeigerRange = 0;
int gmsgTeamNames = 0;

int gmsgStatusText = 0;
int gmsgStatusValue = 0; 

// Cold Ice Remastered
int gmsgStatusIcon = 0;
int gmsgAcrobatics = 0;
int gmsgLifeBar = 0;
int gmsgMonsterLifeBar = 0;
int gmsgReceiveW = 0;
int gmsgPlayClientSound = 0;
int gmsgParticle = 0;
int gmsgDelPart = 0;
int gmsgFlameMsg = 0;
int gmsgFlameKill = 0;
int gmsgMultiParticle = 0;
int gmsgNukeCrosshair = 0;
int gmsgPortal = 0;
int gmsgObjective = 0;
int gmsgShowTimer = 0;
int gmsgRoundTime = 0;
int gmsgVoteFor = 0;
int gmsgVoteGameplay = 0;
int gmsgVoteMap = 0;
int gmsgVoteMutator = 0;
int gmsgMapList = 0;
int gmsgGameOpts = 0;
int gmsgVoteOpts = 0;
int gmsgVOptFor = 0;
int gmsgSrvOpts = 0;
int gmsgVoteSrvOp = 0;
int gmsgSOptFor = 0;
int gmsgBotOpts = 0;
int gmsgVoteBotOp = 0;
int gmsgBOptFor = 0;
int gmsgCtfInfo = 0;
int gmsgAddMutator = 0;
int gmsgFog = 0;
int gmsgChaos = 0;
int gmsgSafeSpot = 0;
int gmsgDEraser = 0;
int gmsgBanner = 0;
int gmsgSpecialEntity = 0;
int gmsgCookies = 0;
int gmsgBSOD = 0;
int gmsgAwards = 0;

void LinkUserMessages( void )
{
	// Already taken care of?
	if ( gmsgSelAmmo )
	{
		return;
	}

	gmsgSelAmmo = REG_USER_MSG("SelAmmo", sizeof(SelAmmo));
	gmsgCurWeapon = REG_USER_MSG("CurWeapon", 3);
	gmsgGeigerRange = REG_USER_MSG("Geiger", 1);
	gmsgFlashlight = REG_USER_MSG("Flashlight", 2);
	gmsgFlashBattery = REG_USER_MSG("FlashBat", 1);
	gmsgHealth = REG_USER_MSG( "Health", 3);
	gmsgDamage = REG_USER_MSG( "Damage", 12 );
	gmsgBattery = REG_USER_MSG( "Battery", 2);
	gmsgTrain = REG_USER_MSG( "Train", 1);
	//gmsgHudText = REG_USER_MSG( "HudTextPro", -1 );
	gmsgHudText = REG_USER_MSG( "HudText", -1 ); // we don't use the message but 3rd party addons may!
	gmsgSayText = REG_USER_MSG( "SayText", -1 );
	gmsgTextMsg = REG_USER_MSG( "TextMsg", -1 );
	gmsgWeaponList = REG_USER_MSG("WeaponList", -1);
	gmsgResetHUD = REG_USER_MSG("ResetHUD", 1);		// called every respawn
	gmsgInitHUD = REG_USER_MSG("InitHUD", 0 );		// called every time a new player joins the server
	gmsgShowGameTitle = REG_USER_MSG("GameTitle", 1);
	gmsgDeathMsg = REG_USER_MSG( "DeathMsg", -1 );
	gmsgScoreInfo = REG_USER_MSG( "ScoreInfo", 9 );
	gmsgTeamInfo = REG_USER_MSG( "TeamInfo", -1 );  // sets the name of a player's team
	gmsgTeamScore = REG_USER_MSG( "TeamScore", -1 );  // sets the score of a team on the scoreboard
	gmsgGameMode = REG_USER_MSG( "GameMode", 1 );
	gmsgMOTD = REG_USER_MSG( "MOTD", -1 );
	gmsgServerName = REG_USER_MSG( "ServerName", -1 );
	gmsgAmmoPickup = REG_USER_MSG( "AmmoPickup", 2 );
	gmsgWeapPickup = REG_USER_MSG( "WeapPickup", 1 );
	gmsgItemPickup = REG_USER_MSG( "ItemPickup", -1 );
	gmsgHideWeapon = REG_USER_MSG( "HideWeapon", 1 );
	gmsgSetFOV = REG_USER_MSG( "SetFOV", 1 );
	gmsgShowMenu = REG_USER_MSG( "ShowMenu", -1 );
	gmsgShake = REG_USER_MSG("ScreenShake", sizeof(ScreenShake));
	gmsgFade = REG_USER_MSG("ScreenFade", sizeof(ScreenFade));
	gmsgAmmoX = REG_USER_MSG("AmmoX", 2);
	gmsgTeamNames = REG_USER_MSG( "TeamNames", -1 );

	gmsgStatusText = REG_USER_MSG("StatusText", -1);
	gmsgStatusValue = REG_USER_MSG("StatusValue", 3);
	gmsgStatusIcon = REG_USER_MSG("StatusIcon", -1);
	gmsgAcrobatics = REG_USER_MSG("Acrobatics", 1);
	gmsgLifeBar = REG_USER_MSG("LifeBar", 3);
	gmsgMonsterLifeBar = REG_USER_MSG("MLifeBar", 8);
	gmsgReceiveW = REG_USER_MSG("ReceiveW", 1);
	gmsgPlayClientSound = REG_USER_MSG("PlayCSound", 1);
	gmsgParticle = REG_USER_MSG("Particle", -1);
	gmsgDelPart = REG_USER_MSG("DelPart", -1);
	gmsgFlameMsg = REG_USER_MSG("FlameMsg", -1);
	gmsgFlameKill = REG_USER_MSG("FlameKill", -1);
	gmsgMultiParticle = REG_USER_MSG("MParticle", -1);
	gmsgNukeCrosshair = REG_USER_MSG("NukeCross", 1);
	gmsgPortal = REG_USER_MSG("Portal", -1);
	gmsgObjective = REG_USER_MSG("Objective", -1);
	gmsgShowTimer = REG_USER_MSG("ShowTimer", -1);
	gmsgRoundTime = REG_USER_MSG("RoundTime", -1);
	gmsgVoteFor = REG_USER_MSG("VoteFor", 3);
	gmsgVoteGameplay = REG_USER_MSG("VoteGame", 1);
	gmsgVoteMap = REG_USER_MSG("VoteMap", -1);
	gmsgVoteMutator = REG_USER_MSG("VoteMutator", -1);
	gmsgMapList = REG_USER_MSG("MapList", -1);  // dynamic-length: chunked map manifest
	gmsgGameOpts = REG_USER_MSG("GameOpts", -1);  // dynamic-length: chunked game-options manifest
	gmsgVoteOpts = REG_USER_MSG("VoteOpts", -1);  // dynamic-length: open/close + active-item index list
	gmsgVOptFor  = REG_USER_MSG("VOptFor", 3);    // BYTE client, BYTE item, BYTE option
	gmsgSrvOpts = REG_USER_MSG("SrvOpts", -1);     // dynamic-length: chunked server-options manifest
	gmsgVoteSrvOp = REG_USER_MSG("VoteSrvOp", -1); // dynamic-length: open/close + active-item index list
	gmsgSOptFor = REG_USER_MSG("SOptFor", 3);      // BYTE client, BYTE item, BYTE option
	gmsgBotOpts = REG_USER_MSG("BotOpts", -1);     // dynamic-length: chunked bot-options manifest
	gmsgVoteBotOp = REG_USER_MSG("VoteBotOp", -1); // dynamic-length: open/close + active-item index list
	gmsgBOptFor = REG_USER_MSG("BOptFor", 3);      // BYTE client, BYTE item, BYTE option
	gmsgCtfInfo = REG_USER_MSG("CtfInfo", 4);
	gmsgAddMutator = REG_USER_MSG("AddMut", -1);
	gmsgFog = REG_USER_MSG("Fog", 9);
	gmsgChaos = REG_USER_MSG("Chaos", 1);
	gmsgSafeSpot = REG_USER_MSG("Spot", 1);
	gmsgDEraser = REG_USER_MSG("DEraser", 0);
	gmsgBanner = REG_USER_MSG("Banner", -1);
	gmsgSpecialEntity = REG_USER_MSG("SpecEnt", -1);
	gmsgCookies = REG_USER_MSG("Cookies", 1); // BYTE allowDisconnect
	gmsgBSOD = REG_USER_MSG("BSOD", 0);
	gmsgAwards = REG_USER_MSG("Awards", 2); // SHORT packed weapon of choice + two awards (awards_shared.h)
}

LINK_ENTITY_TO_CLASS( player, CBasePlayer );



void CBasePlayer :: Pain( void )
{
	float	flRndSound;//sound randomizer

	flRndSound = RANDOM_FLOAT ( 0 , 1 ); 
	
	if ( flRndSound <= 0.33 )
		EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_pain5.wav", 1, ATTN_NORM);
	else if ( flRndSound <= 0.66 )	
		EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_pain6.wav", 1, ATTN_NORM);
	else
		EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_pain7.wav", 1, ATTN_NORM);
}

/* 
 *
 */
Vector VecVelocityForDamage(float flDamage)
{
	Vector vec(RANDOM_FLOAT(-100,100), RANDOM_FLOAT(-100,100), RANDOM_FLOAT(200,300));

	if (flDamage > -50)
		vec = vec * 0.7;
	else if (flDamage > -200)
		vec = vec * 2;
	else
		vec = vec * 10;
	
	return vec;
}

#if 0 /*
static void ThrowGib(entvars_t *pev, char *szGibModel, float flDamage)
{
	edict_t *pentNew = CREATE_ENTITY();
	entvars_t *pevNew = VARS(pentNew);

	pevNew->origin = pev->origin;
	SET_MODEL(ENT(pevNew), szGibModel);
	UTIL_SetSize(pevNew, g_vecZero, g_vecZero);

	pevNew->velocity		= VecVelocityForDamage(flDamage);
	pevNew->movetype		= MOVETYPE_BOUNCE;
	pevNew->solid			= SOLID_NOT;
	pevNew->avelocity.x		= RANDOM_FLOAT(0,600);
	pevNew->avelocity.y		= RANDOM_FLOAT(0,600);
	pevNew->avelocity.z		= RANDOM_FLOAT(0,600);
	CHANGE_METHOD(ENT(pevNew), em_think, SUB_Remove);
	pevNew->ltime		= gpGlobals->time;
	pevNew->nextthink	= gpGlobals->time + RANDOM_FLOAT(10,20);
	pevNew->frame		= 0;
	pevNew->flags		= 0;
}
	
	
static void ThrowHead(entvars_t *pev, char *szGibModel, floatflDamage)
{
	SET_MODEL(ENT(pev), szGibModel);
	pev->frame			= 0;
	pev->nextthink		= -1;
	pev->movetype		= MOVETYPE_BOUNCE;
	pev->takedamage		= DAMAGE_NO;
	pev->solid			= SOLID_NOT;
	pev->view_ofs		= Vector(0,0,8);
	UTIL_SetSize(pev, Vector(-16,-16,0), Vector(16,16,56));
	pev->velocity		= VecVelocityForDamage(flDamage);
	pev->avelocity		= RANDOM_FLOAT(-1,1) * Vector(0,600,0);
	pev->origin.z -= 24;
	ClearBits(pev->flags, FL_ONGROUND);
}


*/ 
#endif

int TrainSpeed(int iSpeed, int iMax)
{
	float fSpeed, fMax;
	int iRet = 0;

	fMax = (float)iMax;
	fSpeed = iSpeed;

	fSpeed = fSpeed/fMax;

	if (iSpeed < 0)
		iRet = TRAIN_BACK;
	else if (iSpeed == 0)
		iRet = TRAIN_NEUTRAL;
	else if (fSpeed < 0.33)
		iRet = TRAIN_SLOW;
	else if (fSpeed < 0.66)
		iRet = TRAIN_MEDIUM;
	else
		iRet = TRAIN_FAST;

	return iRet;
}

void CBasePlayer :: DeathSound( void )
{
	// water death sounds
	/*
	if (pev->waterlevel == 3)
	{
		EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/h2odeath.wav", 1, ATTN_NONE);
		return;
	}
	*/

	// temporarily using pain sounds for death sounds
	switch (RANDOM_LONG(1,5)) 
	{
	case 1: 
		EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_pain5.wav", 1, ATTN_NORM);
		break;
	case 2: 
		EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_pain6.wav", 1, ATTN_NORM);
		break;
	case 3: 
		EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_pain7.wav", 1, ATTN_NORM);
		break;
	}

	// play one of the suit death alarms
	EMIT_GROUPNAME_SUIT(ENT(pev), "HEV_DEAD");
}

// override takehealth
// bitsDamageType indicates type of damage healed. 

int CBasePlayer :: TakeHealth( float flHealth, int bitsDamageType )
{
	return CBaseMonster :: TakeHealth (flHealth, bitsDamageType);

}

Vector CBasePlayer :: GetGunPosition( )
{
//	UTIL_MakeVectors(pev->v_angle);
//	m_HackedGunPos = pev->view_ofs;
	Vector origin;
	
	origin = pev->origin + pev->view_ofs;

	if (g_pGameRules->MutatorEnabled(MUTATOR_THIRDPERSON))
	{
		UTIL_MakeVectors(pev->v_angle);
		TraceResult tr;

		UTIL_TraceLine(origin, origin - (gpGlobals->v_right * 50.0f), ignore_monsters, ENT(pev), &tr);
		origin = origin - gpGlobals->v_right * -14.0f;
	}

	return origin;
}

//=========================================================
// TraceAttack
//=========================================================
void CBasePlayer :: TraceAttack( entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType)
{
	if ( pev->takedamage )
	{
		m_LastHitGroup = ptr->iHitgroup;

		switch ( ptr->iHitgroup )
		{
		case HITGROUP_GENERIC:
			break;
		case HITGROUP_HEAD:
			flDamage *= gSkillData.plrHead;
			break;
		case HITGROUP_CHEST:
			flDamage *= gSkillData.plrChest;
			break;
		case HITGROUP_STOMACH:
			flDamage *= gSkillData.plrStomach;
			break;
		case HITGROUP_LEFTARM:
		case HITGROUP_RIGHTARM:
			flDamage *= gSkillData.plrArm;
			break;
		case HITGROUP_LEFTLEG:
		case HITGROUP_RIGHTLEG:
			flDamage *= gSkillData.plrLeg;
			break;
		default:
			break;
		}

		CBasePlayer *pVictim = GetClassPtr((CBasePlayer *)pev);
		CBasePlayer *pAttacker = GetClassPtr((CBasePlayer *)pevAttacker);

		if (pAttacker && pAttacker->IsPlayer() && pAttacker != pVictim)
		{
			pVictim->m_hLastPvpHitAttacker = pAttacker;
			pVictim->m_flLastPvpHitTime = gpGlobals->time;
			pVictim->m_iLastPvpHitGroup = ptr->iHitgroup;
		}

		if (pAttacker && pAttacker->IsPlayer())
		{
			// Set the assist if the player is not the killing blow
			if (flDamage < pev->health)
				pLastAssist = pAttacker;
		}

		if ( pAttacker->IsPlayer() && pAttacker->m_fHasRune == RUNE_STRENGTH && (pVictim != pAttacker) )
		{
			flDamage *= 1.5; // 150%
			UTIL_ScreenFade(pAttacker, Vector(200, 200, 0), 1, 1, 32, FFADE_IN);
		}

		if ( m_fHasRune == RUNE_PROTECT )
		{
			flDamage *= .5;
			UTIL_ScreenFade(this, Vector(0, 200, 0), .5, .5, 32, FFADE_IN);
		}

		if (FBitSet(bitsDamageType, DMG_CONFUSE))
			Confuse(CBaseEntity::Instance(pevAttacker), this, DMG_CONFUSE);

		if (FBitSet(bitsDamageType, DMG_BURN) || g_pGameRules->MutatorEnabled(MUTATOR_FIRESTARTER))
		{
			m_fBurnTime = m_fBurnTime + RANDOM_FLOAT(1.0, 3.0);
			m_hFlameOwner = CBaseEntity::Instance(pevAttacker);
		}

		// Any hint of farts is deadly
		if (FBitSet(bitsDamageType, DMG_FART))
		{
			// In Shidden the fart-freeze mechanic lives in FPlayerCanTakeDamage.
			// TraceAttack bypasses that, so redirect through TakeDamage so the
			// gamerules override gets a chance to freeze instead of instakill.
			if (g_pGameRules->IsShidden())
			{
				IsFartedOn = TRUE;
				TakeDamage(pevAttacker, pevAttacker, flDamage, bitsDamageType);
				IsFartedOn = FALSE;
				return;
			}

			if (!FBitSet(pev->effects, EF_NODRAW) &&
				!FBitSet(pev->effects, FL_GODMODE))
			{
				MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, pev->origin );
					WRITE_BYTE( TE_SMOKE );
					WRITE_COORD( pev->origin.x );
					WRITE_COORD( pev->origin.y );
					WRITE_COORD( pev->origin.z );
					WRITE_SHORT( g_sModelIndexFartSmoke );
					WRITE_BYTE( 48 ); // scale * 10
					WRITE_BYTE( 4 ); // framerate
				MESSAGE_END();

				pev->health = 0;
				ClearMultiDamage();
				Killed( pevAttacker, GIB_NORMAL );
				pev->effects = EF_NODRAW;
			}

			return;
		}

		if (FBitSet(bitsDamageType, DMG_BLAST))
		{
			BOOL showHand = FALSE;
			if (m_pActiveItem)
			{
				if (m_pActiveItem->iFlags() & ITEM_FLAG_SINGLE_HAND)
					showHand = TRUE;
			}

			if (showHand && 
				m_fOffhandTime < gpGlobals->time && 
				m_fForceGrabTime < gpGlobals->time)
			{
				m_EFlags &= ~EFLAG_CANCEL;
				m_EFlags |= EFLAG_PROTECT;
				m_flProtectionHand = gpGlobals->time + 1.0;
			}
		}

		// Suppress blood and decals when the player cannot take damage.
		// This covers: godmode, gamerules that block all damage (e.g. KTS),
		// and any entity that has been set to DAMAGE_NO at runtime.
		bool canBleed = !FBitSet(pev->flags, FL_GODMODE)
			&& pev->takedamage != DAMAGE_NO
			&& g_pGameRules->FPlayerCanTakeDamage(
				GetClassPtr((CBasePlayer *)pev),
				CBaseEntity::Instance(pevAttacker));
		if (canBleed)
		{
			SpawnBlood(ptr->vecEndPos, BloodColor(), flDamage);// a little surface blood.
			TraceBleed( flDamage, vecDir, ptr, bitsDamageType );

			if ( ptr->iHitgroup == HITGROUP_HEAD )
				g_Awards.Headshot( this, pevAttacker );
		}
		AddMultiDamage( pevAttacker, this, flDamage, bitsDamageType );
	}
}

/*
	Take some damage.  
	NOTE: each call to TakeDamage with bitsDamageType set to a time-based damage
	type will cause the damage time countdown to be reset.  Thus the ongoing effects of poison, radiation
	etc are implemented with subsequent calls to TakeDamage using DMG_GENERIC.
*/

#define ARMOR_RATIO	 0.2	// Armor Takes 80% of the damage
#define ARMOR_BONUS  0.5	// Each Point of Armor is work 1/x points of health

int CBasePlayer :: TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType )
{
	// have suit diagnose the problem - ie: report damage type
	int bitsDamage = bitsDamageType;
	int ffound = TRUE;
	int fmajor;
	int fcritical;
	int fTookDamage;
	int ftrivial;
	float flRatio;
	float flBonus;
	float flHealthPrev = pev->health;

	flBonus = ARMOR_BONUS;
	flRatio = ARMOR_RATIO;

	if ( ( bitsDamageType & DMG_BLAST ) && g_pGameRules->IsMultiplayer() )
	{
		// blasts damage armor more.
		flBonus *= 2;
	}

	// Already dead
	if ( !IsAlive() )
		return 0;
	// go take the damage first

	
	CBaseEntity *pAttacker = CBaseEntity::Instance(pevAttacker);

	if ( !pAttacker || !g_pGameRules->FPlayerCanTakeDamage( this, pAttacker ) )
	{
		// Refuse the damage
		m_fBurnTime = 0;
		return 0;
	}

	// keep track of amount of damage last sustained
	m_lastDamageAmount = flDamage;

	// Armor. 
	if (pev->armorvalue && !(bitsDamageType & (DMG_FALL | DMG_DROWN)) )// armor doesn't protect against fall or drown damage!
	{
		float flNew = flDamage * flRatio;

		float flArmor;

		flArmor = (flDamage - flNew) * flBonus;

		// Does this use more armor than we have?
		if (flArmor > pev->armorvalue)
		{
			flArmor = pev->armorvalue;
			flArmor *= (1/flBonus);
			flNew = flDamage - flArmor;
			pev->armorvalue = 0;
		}
		else
			pev->armorvalue -= flArmor;
		
		flDamage = flNew;
	}

	const int iDamage = (int)flDamage;
	if (g_pGameRules->MutatorEnabled(MUTATOR_HEADSHOT) &&
		pAttacker && pAttacker->IsPlayer() && pAttacker != this &&
		iDamage > 0 && iDamage >= pev->health)
	{
		CBasePlayer *pAttackerPlayer = (CBasePlayer *)pAttacker;
		if (!IsHeadshotPvpFinalBlow(this, pAttackerPlayer))
		{
			const float flNonLethalCap = fmax(0.0f, pev->health - 1.0f);
			flDamage = fmin(flDamage, flNonLethalCap);
			if (flDamage <= 0.0f)
				return 0;
		}
	}

	const int iDamageFinal = (int)flDamage;
	if (g_pGameRules->MutatorEnabled(MUTATOR_REVIVE) &&
		!m_bMutatorReviveUsed && !m_bMutatorPendingRevive &&
		!IsSpectator() &&
		iDamageFinal > 0 && iDamageFinal >= pev->health)
	{
		if (pAttacker && pAttacker->IsPlayer() && pAttacker != this)
		{
			CBasePlayer *pAttackerPlayer = (CBasePlayer *)pAttacker;
			if (!pAttackerPlayer->HasDisconnected)
			{
				m_bMutatorPendingRevive = TRUE;
				m_vecMutatorReviveOrigin = pev->origin;
				m_vecMutatorReviveAngles = pev->angles;
			}
		}
	}

	if (!m_bMutatorPendingRevive && g_pGameRules->IsChilldemic() && IsInArena && !IsSpectator() &&
		pev->fuser4 != RADAR_VIRUS && iDamageFinal > 0 && iDamageFinal >= pev->health)
	{
		m_bChilldemicPendingConvert = TRUE;
		m_vecChilldemicRespawnOrigin = pev->origin;
		m_vecChilldemicRespawnAngles = pev->angles;
	}

	// this cast to INT is critical!!! If a player ends up with 0.5 health, the engine will get that
	// as an int (zero) and think the player is dead! (this will incite a clientside screentilt, etc)
	fTookDamage = CBaseMonster::TakeDamage(pevInflictor, pevAttacker, (int)flDamage, bitsDamageType);

	// A killing blow returns 0 here, so test the health drop as well.
	if ( fTookDamage || pev->health < flHealthPrev )
		g_Awards.PlayerDamaged( this, pevInflictor, pevAttacker );

	// The blow was predicted lethal but the player survived it (godmode, vest, headshot
	// cap, mode damage rules). Disarm the queued states so the next unrelated death
	// does not consume the revive or trigger a Chilldemic conversion.
	if (pev->health > 0 && IsAlive())
	{
		m_bMutatorPendingRevive = FALSE;
		m_bChilldemicPendingConvert = FALSE;
	}

	// reset damage time countdown for each type of time based damage player just sustained

	{
		for (int i = 0; i < CDMG_TIMEBASED; i++)
			if (bitsDamageType & (DMG_PARALYZE << i))
				m_rgbTimeBasedDamage[i] = 0;
	}

	// tell director about it
	MESSAGE_BEGIN( MSG_SPEC, SVC_DIRECTOR );
		WRITE_BYTE ( 9 );	// command length in bytes
		WRITE_BYTE ( DRC_CMD_EVENT );	// take damage event
		WRITE_SHORT( ENTINDEX(this->edict()) );	// index number of primary entity
		WRITE_SHORT( ENTINDEX(ENT(pevInflictor)) );	// index number of secondary entity
		WRITE_LONG( 5 );   // eventflags (priority and flags)
	MESSAGE_END();


	// how bad is it, doc?

	ftrivial = (pev->health > 75 || m_lastDamageAmount < 5);
	fmajor = (m_lastDamageAmount > 25);
	fcritical = (pev->health < 30);

	// handle all bits set in this damage message,
	// let the suit give player the diagnosis

	// UNDONE: add sounds for types of damage sustained (ie: burn, shock, slash )

	// UNDONE: still need to record damage and heal messages for the following types

		// DMG_BURN	
		// DMG_FREEZE
		// DMG_BLAST
		// DMG_SHOCK

	m_bitsDamageType |= bitsDamage; // Save this so we can report it to the client
	m_bitsHUDDamage = -1;  // make sure the damage bits get resent

	while (fTookDamage && (!ftrivial || (bitsDamage & DMG_TIMEBASED)) && ffound && bitsDamage)
	{
		ffound = FALSE;

		if (bitsDamage & DMG_CLUB)
		{
			if (fmajor)
				SetSuitUpdate("!HEV_DMG4", FALSE, SUIT_NEXT_IN_30SEC);	// minor fracture
			bitsDamage &= ~DMG_CLUB;
			ffound = TRUE;
		}
		if (bitsDamage & (DMG_FALL | DMG_CRUSH))
		{
			if (fmajor)
				SetSuitUpdate("!HEV_DMG5", FALSE, SUIT_NEXT_IN_30SEC);	// major fracture
			else
				SetSuitUpdate("!HEV_DMG4", FALSE, SUIT_NEXT_IN_30SEC);	// minor fracture
	
			bitsDamage &= ~(DMG_FALL | DMG_CRUSH);
			ffound = TRUE;
		}
		
		if (bitsDamage & DMG_BULLET)
		{
			if (m_lastDamageAmount > 5)
				SetSuitUpdate("!HEV_DMG6", FALSE, SUIT_NEXT_IN_30SEC);	// blood loss detected
			//else
			//	SetSuitUpdate("!HEV_DMG0", FALSE, SUIT_NEXT_IN_30SEC);	// minor laceration
			
			bitsDamage &= ~DMG_BULLET;
			ffound = TRUE;
		}

		if (bitsDamage & DMG_SLASH)
		{
			if (fmajor)
				SetSuitUpdate("!HEV_DMG1", FALSE, SUIT_NEXT_IN_30SEC);	// major laceration
			else
				SetSuitUpdate("!HEV_DMG0", FALSE, SUIT_NEXT_IN_30SEC);	// minor laceration

			bitsDamage &= ~DMG_SLASH;
			ffound = TRUE;
		}
		
		if (bitsDamage & DMG_SONIC)
		{
			if (fmajor)
				SetSuitUpdate("!HEV_DMG2", FALSE, SUIT_NEXT_IN_1MIN);	// internal bleeding
			bitsDamage &= ~DMG_SONIC;
			ffound = TRUE;
		}

		if (bitsDamage & (DMG_POISON | DMG_PARALYZE))
		{
			SetSuitUpdate("!HEV_DMG3", FALSE, SUIT_NEXT_IN_1MIN);	// blood toxins detected
			bitsDamage &= ~(DMG_POISON | DMG_PARALYZE);
			ffound = TRUE;
		}

		if (bitsDamage & DMG_ACID)
		{
			SetSuitUpdate("!HEV_DET1", FALSE, SUIT_NEXT_IN_1MIN);	// hazardous chemicals detected
			bitsDamage &= ~DMG_ACID;
			ffound = TRUE;
		}

		if (bitsDamage & DMG_NERVEGAS)
		{
			SetSuitUpdate("!HEV_DET0", FALSE, SUIT_NEXT_IN_1MIN);	// biohazard detected
			bitsDamage &= ~DMG_NERVEGAS;
			ffound = TRUE;
		}

		if (bitsDamage & DMG_RADIATION)
		{
			SetSuitUpdate("!HEV_DET2", FALSE, SUIT_NEXT_IN_1MIN);	// radiation detected
			bitsDamage &= ~DMG_RADIATION;
			ffound = TRUE;
		}
		if (bitsDamage & DMG_SHOCK)
		{
			bitsDamage &= ~DMG_SHOCK;
			ffound = TRUE;
		}
	}

	pev->punchangle.x = -2;

	if (fTookDamage && !ftrivial && fmajor && flHealthPrev >= 75) 
	{
		// first time we take major damage...
		// turn automedic on if not on
		SetSuitUpdate("!HEV_MED1", FALSE, SUIT_NEXT_IN_30MIN);	// automedic on

		// give morphine shot if not given recently
		SetSuitUpdate("!HEV_HEAL7", FALSE, SUIT_NEXT_IN_30MIN);	// morphine shot
	}
	
	if (fTookDamage && !ftrivial && fcritical && flHealthPrev < 75)
	{

		// already took major damage, now it's critical...
		if (pev->health < 6)
			SetSuitUpdate("!HEV_HLTH3", FALSE, SUIT_NEXT_IN_10MIN);	// near death
		else if (pev->health < 20)
			SetSuitUpdate("!HEV_HLTH2", FALSE, SUIT_NEXT_IN_10MIN);	// health critical
	
		// give critical health warnings
		if (!RANDOM_LONG(0,3) && flHealthPrev < 50)
			SetSuitUpdate("!HEV_DMG7", FALSE, SUIT_NEXT_IN_5MIN); //seek medical attention
	}

	// if we're taking time based damage, warn about its continuing effects
	if (fTookDamage && (bitsDamageType & DMG_TIMEBASED) && flHealthPrev < 75)
		{
			if (flHealthPrev < 50)
			{
				if (!RANDOM_LONG(0,3))
					SetSuitUpdate("!HEV_DMG7", FALSE, SUIT_NEXT_IN_5MIN); //seek medical attention
			}
			else
				SetSuitUpdate("!HEV_HLTH1", FALSE, SUIT_NEXT_IN_10MIN);	// health dropping
		}

	if (fTookDamage)
		g_pGameRules->FPlayerTookDamage(flDamage, this, pAttacker);

	return fTookDamage;
}

//=========================================================
// PackDeadPlayerItems - call this when a player dies to
// pack up the appropriate weapons and ammo items, and to
// destroy anything that shouldn't be packed.
//
// This is pretty brute force :(
//=========================================================
void CBasePlayer::PackDeadPlayerItems( CBasePlayer *pFragVictor )
{
	int iWeaponRules;
	int iAmmoRules;
	int i;
	CBasePlayerWeapon *rgpPackWeapons[ MAX_WEAPONS ];
	int iPackAmmo[ MAX_AMMO_SLOTS + 1];
	int iPW = 0;// index into packweapons array
	int iPA = 0;// index into packammo array

	memset(rgpPackWeapons, 0, sizeof(rgpPackWeapons) );
	memset(iPackAmmo, -1, sizeof(iPackAmmo) );

	// get the game rules 
	iWeaponRules = g_pGameRules->DeadPlayerWeapons( this );
 	iAmmoRules = g_pGameRules->DeadPlayerAmmo( this );

	if ( m_fHasRune )
	{
		// Avoid clustering of runes in battle
		CBaseEntity *pEntity = NULL;
		BOOL found = FALSE;

		while ((pEntity = UTIL_FindEntityInSphere(pEntity, pev->origin, 256)) != NULL)
		{
			if (strncmp(STRING(pEntity->pev->classname), "rune_", 5) == 0)
			{
				found = TRUE;
				break;
			}
		}

		// Jesus's cloak rune belongs to Jesus vs Santa; a dropped one would cloak a Santa.
		if (IsArmoredMan)
		{
			CWorldRunes::ClearRune(this);
		}
		else if (!found)
		{
			CWorldRunes::DropRune(this);
		}
		else
		{
			m_fHasRune = 0;
			m_flRuneHealTime = 0;
			if (!IsArmoredMan && !g_pGameRules->MutatorEnabled(MUTATOR_MEGASPEED))
				g_engfuncs.pfnSetPhysicsKeyValue( edict(), "haste", "0" );
			pev->rendermode = kRenderNormal;
			pev->renderfx = kRenderFxNone;
			pev->renderamt = 0;
		}
	}

	if ( iWeaponRules == GR_PLR_DROP_GUN_NO && iAmmoRules == GR_PLR_DROP_AMMO_NO )
	{
		// nothing to pack. Remove the weapons and return. Don't call create on the box!
		RemoveAllItems( TRUE );
		return;
	}

// go through all of the weapons and make a list of the ones to pack
	// A holstered weapon still counts as the active one for death drops.
	CBasePlayerItem *pDropItem = m_pActiveItem;
	if ( !pDropItem && m_bHolstered )
		pDropItem = FindHolsteredItem( FALSE );

	for ( i = 0 ; i < MAX_ITEM_TYPES ; i++ )
	{
		if ( m_rgpPlayerItems[ i ] && m_rgpPlayerItems[ i ]->m_pPlayer == this )
		{
			// there's a weapon here. Should I pack it?
			CBasePlayerItem *pPlayerItem = m_rgpPlayerItems[ i ];

			while ( pPlayerItem && pPlayerItem->m_pPlayer == this )
			{
				switch( iWeaponRules )
				{
				case GR_PLR_DROP_GUN_ACTIVE:
					if ( pDropItem && pPlayerItem == pDropItem )
					{
						// this is the active item. Pack it.
						rgpPackWeapons[ iPW++ ] = (CBasePlayerWeapon *)pPlayerItem;
					}
					break;

				case GR_PLR_DROP_GUN_ALL:
					rgpPackWeapons[ iPW++ ] = (CBasePlayerWeapon *)pPlayerItem;
					break;

				default:
					break;
				}

				pPlayerItem = pPlayerItem->m_pNext;
			}
		}
	}

// now go through ammo and make a list of which types to pack.
	if ( iAmmoRules != GR_PLR_DROP_AMMO_NO )
	{
		for ( i = 0 ; i < MAX_AMMO_SLOTS ; i++ )
		{
			if ( m_rgAmmo[ i ] > 0 )
			{
				// player has some ammo of this type.
				switch ( iAmmoRules )
				{
				case GR_PLR_DROP_AMMO_ALL:
					if ( iPA < MAX_AMMO_SLOTS )
						iPackAmmo[ iPA++ ] = i;
					break;

				case GR_PLR_DROP_AMMO_ACTIVE:
					if ( pDropItem && i == pDropItem->PrimaryAmmoIndex() ) 
					{
						// this is the primary ammo type for the active weapon
						if ( iPA < MAX_AMMO_SLOTS )
							iPackAmmo[ iPA++ ] = i;
					}
					else if ( pDropItem && i == pDropItem->SecondaryAmmoIndex() ) 
					{
						// this is the secondary ammo type for the active weapon
						if ( iPA < MAX_AMMO_SLOTS )
							iPackAmmo[ iPA++ ] = i;
					}
					break;

				default:
					break;
				}
			}
		}
	}

	if (pFlag)
	{
		g_pGameRules->DropCharm(this, pev->origin);
	}

	if (iPW == 0)
	{
		// TODO: bot may have not of had an active item?
	}
	else if (iPW == 1 && 
			(FStrEq("weapon_fists", STRING(rgpPackWeapons[0]->pev->classname)) ||
			FStrEq("weapon_vice", STRING(rgpPackWeapons[0]->pev->classname)) ||
			FStrEq("weapon_nuke", STRING(rgpPackWeapons[0]->pev->classname))) )
	{
		// TODO: do something special if only packed nuke
	}
	else
	{
	// create a box to pack the stuff into.
		CWeaponBox *pWeaponBox = (CWeaponBox *)CBaseEntity::Create( "weaponbox", pev->origin, pev->angles, edict() );

		if (pWeaponBox != NULL)
		{
			BOOL bCanUseVictorMagnet = TRUE;

			pWeaponBox->pev->angles.x = 0;// don't let weaponbox tilt.
			pWeaponBox->pev->angles.z = 0;

			pWeaponBox->SetThink( &CWeaponBox::Kill );
			pWeaponBox->pev->nextthink = gpGlobals->time + 30;

		// back these two lists up to their first elements
			iPA = 0;
			iPW = 0;

			if ( g_pGameRules->IsBusters() )
			{
				if ( HasNamedPlayerItem( "weapon_egon" ) )
				{
					for ( i = 0; i < MAX_ITEM_TYPES; i++ )
					{
						CBasePlayerItem *pItem = m_rgpPlayerItems[i];

						if ( pItem && pItem->m_pPlayer == this )
						{
							if ( !strcmp( "weapon_egon", STRING( pItem->pev->classname ) ) )
							{
								pWeaponBox->PackWeapon( pItem );

								pWeaponBox->pev->body = WEAPON_EGON - 1;
								pWeaponBox->pev->velocity = vec3_t( 0, 0, 0 );
								pWeaponBox->pev->renderfx = kRenderFxGlowShell;
								pWeaponBox->pev->renderamt = 25;
								pWeaponBox->pev->rendercolor = Vector( 0, 75, 250 );

								break;
							}
						}
					}
				}
				else
				{
					UTIL_Remove(pWeaponBox);
					bCanUseVictorMagnet = FALSE;
				}
			}
			else
			{
			// pack the ammo
				while ( iPA < MAX_AMMO_SLOTS && iPackAmmo[ iPA ] != -1 )
				{
					const char* psz = CBasePlayerItem::AmmoInfoArray[iPackAmmo[iPA]].pszName;
					if (psz && psz[0])
						pWeaponBox->PackAmmo( MAKE_STRING( CBasePlayerItem::AmmoInfoArray[ iPackAmmo[ iPA ] ].pszName ), m_rgAmmo[ iPackAmmo[ iPA ] ] );
					iPA++;
				}

			// now pack all of the items in the lists
				while ( rgpPackWeapons[ iPW ] )
				{
					// ALERT(at_console, "[rgpPackWeapons[ iPW ]=%s]\n", STRING(rgpPackWeapons[ iPW ]->pev->classname));
					// weapon unhooked from the player. Pack it into der box.
					pWeaponBox->PackWeapon( rgpPackWeapons[ iPW ] );

					iPW++;
				}

				pWeaponBox->pev->velocity = pev->velocity * 1.2;// weaponbox has player's velocity, then some.
			}

			if ( bCanUseVictorMagnet &&
				 g_pGameRules->MutatorEnabled( MUTATOR_VICTOR ) &&
				 pFragVictor && pFragVictor != this )
			{
				pWeaponBox->SetVictorMagnetTarget( pFragVictor );
			}
		}
	}

	RemoveAllItems( TRUE );// now strip off everything that wasn't handled by the code above.
}

void CBasePlayer::RemoveAllItems( BOOL removeSuit )
{
	if (!m_fKnownItem)
	{
		return;
	}

	if (m_pActiveItem)
	{
		ResetAutoaim( );
		if (m_pActiveItem->m_pPlayer)
			m_pActiveItem->Holster( );
		m_pActiveItem = NULL;
	}

	m_pLastItem = NULL;
	m_pLastRef  = NULL;  // prevent stale pointer surviving across death/respawn
	ClearHolster();
	// Every item below is Drop()'d; end any punch still running on one.
	ClearPunchAction( m_hPunchItem );

	if ( m_pTank != NULL )
	{
		m_pTank->Use( this, this, USE_OFF, 0 );
		m_pTank = NULL;
	}

	int i;
	CBasePlayerItem *pCurrent, *pPendingItem;
	for (i = 0; i < MAX_ITEM_TYPES; i++)
	{
		// Null the slot FIRST so that any re-entrant code (e.g. triggered via
		// Holster callbacks) that reads m_rgpPlayerItems sees a clean state and
		// cannot reach the weapon we are about to Drop().
		pCurrent = m_rgpPlayerItems[i];
		m_rgpPlayerItems[i] = NULL;
		while (pCurrent && pCurrent->m_pPlayer == this)
		{
			pPendingItem = pCurrent->m_pNext;
			pCurrent->Drop( );
			pCurrent = pPendingItem;
		}
	}
	m_pActiveItem = NULL;

	pev->viewmodel		= 0;
	pev->weaponmodel	= 0;
	
	if ( removeSuit )
		pev->weapons = 0;
	else
		pev->weapons &= ~WEAPON_ALLWEAPONS;

	m_iWeapons2 = 0;

	for ( i = 0; i < MAX_AMMO_SLOTS;i++)
		m_rgAmmo[i] = 0;

	UpdateClientData();
	// send Selected Weapon Message to our client
	MESSAGE_BEGIN( MSG_ONE, gmsgCurWeapon, NULL, pev );
		WRITE_BYTE(0);
		WRITE_BYTE(0);
		WRITE_BYTE(0);
	MESSAGE_END();
}

//=========================================================
// CGoldenPlayer - golden statue death for MUTATOR_GOLDENGUNS.
// Spawned at the player's exact death position.  Tips over
// like a heavy metal statue falling away from the attacker,
// then lies flat and is removed after 30 seconds.
//=========================================================
class CGoldenPlayer : public CBaseEntity
{
public:
	void EXPORT GoldenPlayerThink( void );
	virtual int ObjectCaps( void ) { return FCAP_DONT_SAVE; }

	Vector  m_vecInitialOrigin;  // world-space foot position at spawn
	Vector  m_vecTipDir;         // horizontal unit vector; statue falls toward this
	Vector  m_vecDeathVelocity;  // player's XY velocity at moment of death
	float   m_fBaseYaw;          // entity yaw at death, kept constant throughout
	float   m_fTipStartTime;     // time tipping began
	float   m_fTipDuration;      // total tip time (0.75 - 1.25 seconds; randomized in Killed)
	float   m_fCleanupTime;      // time entity is removed after landing
	bool    m_bLanded;           // true once the statue has hit the ground
};

LINK_ENTITY_TO_CLASS( monster_goldenplayer, CGoldenPlayer );

void CGoldenPlayer::GoldenPlayerThink( void )
{
	if ( !m_bLanded )
	{
		float elapsed = gpGlobals->time - m_fTipStartTime;
		float t = elapsed / m_fTipDuration;
		if ( t > 1.0f ) t = 1.0f;

		// Quadratic ease-in: slow start, gravity-like acceleration
		float tipAngle = 90.0f * t * t;

		// Decompose tip direction into forward/right components of the entity's
		// base yaw.  GoldSrc: fwd=(cos y, sin y, 0), right=(sin y, -cos y, 0)
		float yawRad = m_fBaseYaw * ( (float)M_PI / 180.0f );
		float fwdX = cos( yawRad ), fwdY = sin( yawRad );
		float rtX  = sin( yawRad ), rtY  = -cos( yawRad );

		float fwdDot   = m_vecTipDir.x * fwdX + m_vecTipDir.y * fwdY;
		float rightDot = m_vecTipDir.x * rtX  + m_vecTipDir.y * rtY;

		// Pitch: positive = top falls forward.  Roll: positive = right side down.
		pev->angles.x = tipAngle * fwdDot;
		pev->angles.z = tipAngle * rightDot;
		pev->angles.y = m_fBaseYaw;

		// Translate so the feet stay planted at death position.
		// halfH = stand half-height (36 units), halfW = hull half-width/radius (8 units).
		// The +halfW*sin(tipRad) term lifts the model as it falls so the model's
		// back edge rests on the floor instead of sinking through it.
		const float halfH = 36.0f;
		const float halfW = 8.0f;
		float tipRad = tipAngle * ( (float)M_PI / 180.0f );

		// Additive death velocity: statue slides with the player's momentum at
		// the moment of death, decelerating smoothly to rest by the time it lands.
		// Scaled to 20% of player velocity so the slide is subtle, not a full skid.
		// Integral of v*(1 - s/D) ds from 0 to elapsed = v*(elapsed - elapsed²/(2D))
		const float SLIDE_SCALE = 0.2f;
		float slideDecay = SLIDE_SCALE * ( elapsed - ( elapsed * elapsed ) / ( 2.0f * m_fTipDuration ) );

		Vector desiredOrigin;
		desiredOrigin.x = m_vecInitialOrigin.x + m_vecTipDir.x * halfH * sin( tipRad ) + m_vecDeathVelocity.x * slideDecay;
		desiredOrigin.y = m_vecInitialOrigin.y + m_vecTipDir.y * halfH * sin( tipRad ) + m_vecDeathVelocity.y * slideDecay;
		desiredOrigin.z = m_vecInitialOrigin.z + halfH * ( cos( tipRad ) - 1.0f ) + halfW * sin( tipRad );

		// Clamp XY slide against world geometry — prevents the statue from
		// passing through nearby walls.  Trace at the new Z so only walls are
		// detected, not the floor or ceiling.
		if ( m_vecDeathVelocity.x != 0.0f || m_vecDeathVelocity.y != 0.0f )
		{
			TraceResult tr;
			Vector traceFrom( pev->origin.x, pev->origin.y, desiredOrigin.z );
			Vector traceTo( desiredOrigin.x, desiredOrigin.y, desiredOrigin.z );
			UTIL_TraceLine( traceFrom, traceTo, ignore_monsters, edict(), &tr );
			if ( tr.flFraction < 1.0f )
			{
				// Wall hit — kill slide so it doesn't resume on future ticks
				m_vecDeathVelocity = g_vecZero;
				desiredOrigin.x = tr.vecEndPos.x;
				desiredOrigin.y = tr.vecEndPos.y;
			}
		}

		UTIL_SetOrigin( pev, desiredOrigin );
		pev->effects |= EF_NOINTERP;

		if ( t >= 1.0f )
		{
			m_bLanded = true;
			m_fCleanupTime = gpGlobals->time + 30.0f;

			if ( RANDOM_LONG( 0, 1 ) )
				EMIT_SOUND( edict(), CHAN_BODY, "debris/bustmetal1.wav", 1.0f, ATTN_NORM );
			else
				EMIT_SOUND( edict(), CHAN_BODY, "debris/bustmetal2.wav", 1.0f, ATTN_NORM );

			pev->nextthink = gpGlobals->time + 1.0f;
			return;
		}

		pev->nextthink = gpGlobals->time + 0.05f;
	}
	else
	{
		// Lying flat; wait out the display timer then remove
		if ( gpGlobals->time >= m_fCleanupTime )
		{
			UTIL_Remove( this );
			return;
		}
		pev->nextthink = gpGlobals->time + 1.0f;
	}
}

//=========================================================

/*
 * GLOBALS ASSUMED SET:  g_ulModelIndexPlayer
 *
 * ENTITY_METHOD(PlayerDie)
 */
entvars_t *g_pevLastInflictor;  // Set in combat.cpp.  Used to pass the damage inflictor for death messages.
								// Better solution:  Add as parameter to all Killed() functions.

void CBasePlayer::Killed( entvars_t *pevAttacker, int iGib )
{
	CSound *pSound;
	if (g_pGameRules && g_pGameRules->MutatorEnabled(MUTATOR_HEADSHOT) && pevAttacker && pevAttacker != pev)
	{
		CBaseEntity *pKillerEntity = CBaseEntity::Instance( pevAttacker );
		if (pKillerEntity && pKillerEntity->IsPlayer())
		{
			CBasePlayer *pKillerPlayer = (CBasePlayer *)pKillerEntity;
			if (!IsHeadshotPvpFinalBlow(this, pKillerPlayer))
			{
				if (!FBitSet(pevAttacker->flags, FL_FAKECLIENT))
					ClientPrint(pevAttacker, HUD_PRINTCENTER, "#CI_Headshot");

				if (pev->health <= 0)
					pev->health = 1;
				pev->deadflag = DEAD_NO;
				// The player is staying alive, so nothing queued for their death may fire later.
				m_bMutatorPendingRevive = FALSE;
				m_bChilldemicPendingConvert = FALSE;
				return;
			}
		}
	}

	m_hLastFragVictor = NULL;

	if ( pevAttacker && pevAttacker != pev )
	{
		CBaseEntity *pKillerEntity = CBaseEntity::Instance( pevAttacker );
		if ( pKillerEntity && pKillerEntity->IsPlayer() )
		{
			CBasePlayer *pKillerPlayer = (CBasePlayer *)pKillerEntity;
			if ( pKillerPlayer->IsAlive() && !pKillerPlayer->HasDisconnected )
				m_hLastFragVictor = pKillerPlayer;
		}
	}

	// Thaw before PlayerKilled so mode cleanup (flag/carrier glow) sees the pre-freeze render state.
	// A shattering freeze hit leaves only ice shards.
	if ( IceShatterPending() )
	{
		IceShatterEffect();
		pev->effects |= EF_NODRAW;
		pev->solid = SOLID_NOT;
		iGib = GIB_NEVER;
	}
	Thaw();
	if ( FBitSet( pev->flags, FL_FROZEN ) )
	{
		ClearBits( pev->flags, FL_FROZEN );
		m_bControlFrozen = FALSE;
	}

	// Holster weapon immediately, to allow it to cleanup
	if ( m_pActiveItem && m_pActiveItem->m_pPlayer )
		m_pActiveItem->Holster( );

	g_pGameRules->PlayerKilled( this, pevAttacker, g_pevLastInflictor );
	g_Awards.PlayerKilled( this, pevAttacker );

	STOP_SOUND( edict(), CHAN_VOICE, "scientist/scream1.wav" );

	if ( m_pTank != NULL )
	{
		m_pTank->Use( this, this, USE_OFF, 0 );
		m_pTank = NULL;
	}

	ReleaseHeldItem(100);

	// this client isn't going to be thinking for a while, so reset the sound until they respawn
	pSound = CSoundEnt::SoundPointerForIndex( CSoundEnt::ClientSoundIndex( edict() ) );
	{
		if ( pSound )
		{
			pSound->Reset();
		}
	}

	SetAnimation( PLAYER_DIE );
	
	m_iRespawnFrames = gpGlobals->time + 3.0;

	pev->modelindex = g_ulModelIndexPlayer;    // don't use eyes

	pev->deadflag		= DEAD_DYING;
	pev->movetype		= MOVETYPE_TOSS;
	int oldFlags 		= pev->flags;
	ClearBits( pev->flags, FL_ONGROUND );
	if (pev->velocity.z < 10)
		pev->velocity.z += RANDOM_FLOAT(0,300);

	// clear out the suit message cache so we don't keep chattering
	SetSuitUpdate(NULL, FALSE, 0);

	// send "health" update message to zero
	m_iClientHealth = 0;
	if (!FBitSet(pev->flags, FL_FAKECLIENT))
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgHealth, NULL, pev );
			WRITE_SHORT( m_iClientHealth );
			if (!g_pGameRules->FPlayerCanRespawn(this) || !g_pGameRules->IsMultiplayer())
				WRITE_BYTE( 0 );
			else
				WRITE_BYTE( 35 );
		MESSAGE_END();
	}

	// Tell Ammo Hud that the player is dead
	if (!FBitSet(pev->flags, FL_FAKECLIENT))
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgCurWeapon, NULL, pev );
			WRITE_BYTE(0);
			WRITE_BYTE(0XFF);
			WRITE_BYTE(0xFF);
		MESSAGE_END();
	}

	// reset FOV
	pev->fov = m_iFOV = m_iClientFOV = 0;

	if (!FBitSet(pev->flags, FL_FAKECLIENT))
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgSetFOV, NULL, pev );
			WRITE_BYTE(0);
		MESSAGE_END();
	}


	// UNDONE: Put this in, but add FFADE_PERMANENT and make fade time 8.8 instead of 4.12
	// UTIL_ScreenFade( edict(), Vector(128,0,0), 6, 15, 255, FFADE_OUT | FFADE_MODULATE );

	if (g_pGameRules->MutatorEnabled(MUTATOR_CRATE))
	{
		pev->solid = SOLID_NOT;

		switch (RANDOM_LONG(0,1))
		{
		case 0:	EMIT_SOUND(ENT(pev), CHAN_VOICE, "debris/bustcrate1.wav", 1, ATTN_NORM);
			break;
		case 1:	EMIT_SOUND(ENT(pev), CHAN_VOICE, "debris/bustcrate2.wav", 1, ATTN_NORM);
			break;
		}

		MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, pev->origin );
			WRITE_BYTE(TE_BREAKMODEL);

			// position
			WRITE_COORD( pev->origin.x );
			WRITE_COORD( pev->origin.y );
			WRITE_COORD( pev->origin.z );

			// size
			WRITE_COORD( 64 );
			WRITE_COORD( 64 );
			WRITE_COORD( 32 );

			// velocity
			WRITE_COORD( pev->velocity.x );
			WRITE_COORD( pev->velocity.y );
			WRITE_COORD( pev->velocity.z );

			// randomization
			WRITE_BYTE( 10 );

			// Model
			WRITE_SHORT( g_sModelWoodGibs );	//model id#

			// # of shards
			WRITE_BYTE( RANDOM_LONG(5,10) );

			// duration
			WRITE_BYTE( RANDOM_LONG(5,20) );

			// flags
			WRITE_BYTE( BREAK_WOOD );
		MESSAGE_END();

		pev->effects |= EF_NODRAW;

		return;
	}

	if ( g_pGameRules->MutatorEnabled( MUTATOR_GOLDENGUNS ))
	{
		pev->skin = 1;
		if (FBitSet(oldFlags, FL_ONGROUND))
		{
			// NOTE: Golden player weapon/item cleanup is intentionally not performed here.

			// Tip direction: away from attacker (statue falls opposite to shot direction).
			// Falls back along (victim - attacker), horizontal plane only.
			Vector vecTipDir;
			if ( pevAttacker && pevAttacker != pev )
			{
				Vector vecDiff( pev->origin.x - pevAttacker->origin.x,
								pev->origin.y - pevAttacker->origin.y, 0.0f );
				float len = vecDiff.Length();
				if ( len > 4.0f )
				{
					vecTipDir = vecDiff * ( 1.0f / len );
				}
				else
				{
					// Attacker at same position; fall in player's own backward direction
					float yr = pev->angles.y * ( (float)M_PI / 180.0f );
					vecTipDir = Vector( -cos( yr ), -sin( yr ), 0.0f );
				}
			}
			else
			{
				float yr = pev->angles.y * ( (float)M_PI / 180.0f );
				vecTipDir = Vector( -cos( yr ), -sin( yr ), 0.0f );
			}

			// Spawn the golden statue at the exact death position
			CBaseEntity *pBaseEnt = CBaseEntity::Create( "monster_goldenplayer", pev->origin, pev->angles, NULL );
			CGoldenPlayer *pGolden = pBaseEnt ? static_cast<CGoldenPlayer *>( pBaseEnt ) : NULL;
			if ( pGolden )
			{
				SET_MODEL( pGolden->edict(), "models/goldenplayer.mdl" );
				UTIL_SetOrigin( pGolden->pev, pev->origin );
				UTIL_SetSize( pGolden->pev, pev->mins, pev->maxs );

				pGolden->pev->angles.x  = 0.0f;
				pGolden->pev->angles.y  = pev->angles.y;
				pGolden->pev->angles.z  = 0.0f;
				pGolden->pev->skin      = 0;
				pGolden->pev->body      = 0;
				pGolden->pev->sequence  = 0;
				pGolden->pev->frame     = 0;
				pGolden->pev->animtime  = pev->animtime;
				pGolden->pev->colormap  = pev->colormap;
				pGolden->pev->framerate = 0.0f;         // freeze animation
				pGolden->pev->effects   = EF_NOINTERP;
				pGolden->pev->movetype  = MOVETYPE_NONE;   // don't let it move until we start the think function
				pGolden->pev->solid     = SOLID_NOT;
				pGolden->pev->takedamage = DAMAGE_NO;

				pGolden->m_vecInitialOrigin  = pev->origin;
				pGolden->m_vecTipDir         = vecTipDir;
				pGolden->m_vecDeathVelocity  = Vector( pev->velocity.x, pev->velocity.y, 0.0f );
				pGolden->m_fBaseYaw          = pev->angles.y;
				pGolden->m_fTipStartTime    = gpGlobals->time;
				pGolden->m_fTipDuration     = RANDOM_FLOAT( 0.75f, 1.25f );
				pGolden->m_fCleanupTime     = 0.0f;
				pGolden->m_bLanded          = false;

				pGolden->SetThink( &CGoldenPlayer::GoldenPlayerThink );
				pGolden->pev->nextthink = gpGlobals->time + 0.05f;
			}

			// Hide the real player immediately; statue takes its place.
			// PlayerDeathThink still runs so respawn timers work normally.
			pev->effects |= EF_NODRAW;
			pev->solid    = SOLID_NOT;

			pev->angles.x = 0;
			pev->angles.z = 0;
			SetThink( &CBasePlayer::PlayerDeathThink );
			pev->nextthink = gpGlobals->time + 0.1;
			return;
		}
	}

	// No gib during sanic
	if (!g_pGameRules->MutatorEnabled(MUTATOR_SANIC))
	{
		if ( ( pev->health < -40 && iGib != GIB_NEVER ) || iGib == GIB_ALWAYS || iGib == GIB_CLEAR )
		{
			pev->solid			= SOLID_NOT;
			GibMonster();	// This clears pev->model
			pev->effects |= EF_NODRAW;
			return;
		}
	}

	DeathSound();
	
	pev->angles.x = 0;
	pev->angles.z = 0;

	SetThink(&CBasePlayer::PlayerDeathThink);
	pev->nextthink = gpGlobals->time + 0.1;
}

void CBasePlayer::Killed( entvars_t *pevAttacker, entvars_t *lastInflictor, int iGib )
{
	g_pevLastInflictor = lastInflictor;
	Killed( pevAttacker, iGib );
}


// Set the activity based on an event or current state
void CBasePlayer::SetAnimation( PLAYER_ANIM playerAnim )
{
	int animDesired;
	float speed;
	char szAnim[64];

	// Every weapon plays the attack animation when it fires.
	if (playerAnim == PLAYER_ATTACK1)
		g_Awards.ShotFired(this);

	if (g_pGameRules->IsPropHunt() && pev->fuser4 >= TEAM_PROPS)
	{
		int maxWeaponModels = 52; //dual handg
		int ideal = pev->fuser4 >= maxWeaponModels ? ((pev->fuser4 - maxWeaponModels) * 2) + floatingweapons.value : (pev->fuser4 * 2) + floatingweapons.value;
		if (pev->sequence == ideal)
		{
			return;
		}

		pev->sequence = ideal;
		pev->frame = 0;
		ResetSequenceInfo( );
		return;
	}

	speed = pev->velocity.Length2D();

	if (pev->flags & FL_FROZEN)
	{
		speed = 0;
		playerAnim = PLAYER_FROZEN;
	}

	if (pev->deadflag == DEAD_FAKING)
	{
		speed = 0;
		playerAnim = PLAYER_DIE;
	}

	switch (playerAnim) 
	{
	case PLAYER_KICK:
		m_IdealActivity = ACT_KICK;
		break;

	case PLAYER_FROZEN:
		m_IdealActivity = ACT_FROZEN;
		break;

	case PLAYER_PUNCH:
		m_IdealActivity = ACT_PUNCH;
		break;

	case PLAYER_SLIDE:
		m_IdealActivity = ACT_SLIDE;
		break;

	case PLAYER_RIGHT_FLIP:
		m_IdealActivity = ACT_RIGHT_FLIP;
		break;

	case PLAYER_LEFT_FLIP:
		m_IdealActivity = ACT_LEFT_FLIP;
		break;

	case PLAYER_BACK_FLIP:
		m_IdealActivity = ACT_BACK_FLIP;
		break;

	case PLAYER_FRONT_FLIP:
		m_IdealActivity = ACT_FRONT_FLIP;
		break;

	case PLAYER_HURRICANE_KICK:
		m_IdealActivity = ACT_HURRICANE_KICK;
		break;

	case PLAYER_CELEBRATE:
		m_IdealActivity = ACT_CELEBRATE;
		break;

	case PLAYER_JUMP:
		m_IdealActivity = ACT_HOP;
		break;
	
	case PLAYER_SUPERJUMP:
		m_IdealActivity = ACT_LEAP;
		break;
	
	case PLAYER_DIE:
		m_IdealActivity = ACT_DIESIMPLE;
		m_IdealActivity = GetDeathActivity( );
		break;

	case PLAYER_PULL_UP:
		m_IdealActivity = ACT_PULL_UP;
		break;

	case PLAYER_ATTACK1:	
		switch( m_Activity )
		{
		case ACT_HOVER:
		case ACT_SWIM:
		case ACT_HOP:
		case ACT_LEAP:
		case ACT_DIESIMPLE:
		case ACT_KICK:
		case ACT_PUNCH:
		case ACT_SLIDE:
		case ACT_RIGHT_FLIP:
		case ACT_LEFT_FLIP:
		case ACT_BACK_FLIP:
		case ACT_FRONT_FLIP:
		case ACT_PULL_UP:
			m_IdealActivity = m_Activity;
			break;
		default:
			m_IdealActivity = ACT_RANGE_ATTACK1;
			break;
		}
		break;
	case PLAYER_IDLE:
	case PLAYER_WALK:
		if ( !FBitSet( pev->flags, FL_ONGROUND ) && (m_Activity == ACT_HOP || m_Activity == ACT_LEAP || m_Activity == ACT_PULL_UP) )	// Still jumping
		{
			m_IdealActivity = m_Activity;
		}
		else if ( m_fOffhandTime > gpGlobals->time && (m_Activity == ACT_KICK || m_Activity == ACT_PUNCH || m_Activity == ACT_SLIDE) )
		{
			m_IdealActivity = m_Activity;
		}
		else if (pev->flags & FL_FROZEN && m_Activity == ACT_FROZEN)
		{
			m_IdealActivity = m_Activity;
		}
		else if ( m_fFlipTime > gpGlobals->time && m_Activity == ACT_RIGHT_FLIP )
		{
			m_IdealActivity = m_Activity;
		}
		else if ( m_fFlipTime > gpGlobals->time && m_Activity == ACT_LEFT_FLIP )
		{
			m_IdealActivity = m_Activity;
		}
		else if ( m_fFlipTime > gpGlobals->time && m_Activity == ACT_BACK_FLIP )
		{
			m_IdealActivity = m_Activity;
		}
		else if ( m_fFlipTime > gpGlobals->time && m_Activity == ACT_FRONT_FLIP )
		{
			m_IdealActivity = m_Activity;
		}
		else if ( m_fFlipTime > gpGlobals->time && m_Activity == ACT_HURRICANE_KICK )
		{
			m_IdealActivity = m_Activity;
		}
		else if ( m_fCelebrateTime > gpGlobals->time && m_Activity == ACT_CELEBRATE )
		{
			m_IdealActivity = m_Activity;
		}
		else if ( pev->waterlevel > 1 )
		{
			if ( speed == 0 )
				m_IdealActivity = ACT_HOVER;
			else
				m_IdealActivity = ACT_SWIM;
		}
		else
		{
			m_IdealActivity = ACT_WALK;
		}
		break;
	}

	switch (m_IdealActivity)
	{
	case ACT_HOVER:
	case ACT_LEAP:
	case ACT_SWIM:
	case ACT_HOP:
	case ACT_DIESIMPLE:
	case ACT_KICK:
	case ACT_FROZEN:
	case ACT_PUNCH:
	case ACT_SLIDE:
	case ACT_RIGHT_FLIP:
	case ACT_LEFT_FLIP:
	case ACT_BACK_FLIP:
	case ACT_FRONT_FLIP:
	case ACT_HURRICANE_KICK:
	case ACT_PULL_UP:
	case ACT_CELEBRATE:
	default:
		if ( m_Activity == m_IdealActivity)
			return;
		m_Activity = m_IdealActivity;

		animDesired = LookupActivity( m_Activity );
		// Already using the desired animation?
		if (pev->sequence == animDesired)
			return;

		pev->gaitsequence = 0;
		pev->sequence		= animDesired;
		pev->frame			= 0;
		ResetSequenceInfo( );
		return;

	case ACT_RANGE_ATTACK1:
		if ( FBitSet( pev->flags, FL_DUCKING ) )	// crouching
			strcpy( szAnim, "crouch_shoot_" );
		else
			strcpy( szAnim, "ref_shoot_" );
		strcat( szAnim, m_szAnimExtention );
		animDesired = LookupSequence( szAnim );
		if (animDesired == -1)
			animDesired = 0;

		if ( pev->sequence != animDesired || !m_fSequenceLoops )
		{
			pev->frame = 0;
		}

		if (!m_fSequenceLoops)
		{
			pev->effects |= EF_NOINTERP;
		}

		m_Activity = m_IdealActivity;

		pev->sequence		= animDesired;
		ResetSequenceInfo( );
		break;

	case ACT_WALK:
		if (m_Activity != ACT_RANGE_ATTACK1 || m_fSequenceFinished)
		{
			if ( FBitSet( pev->flags, FL_DUCKING ) )	// crouching
				strcpy( szAnim, "crouch_aim_" );
			else
				strcpy( szAnim, "ref_aim_" );
			strcat( szAnim, m_szAnimExtention );
			animDesired = LookupSequence( szAnim );
			if (animDesired == -1)
				animDesired = 0;
			m_Activity = ACT_WALK;
		}
		else
		{
			animDesired = pev->sequence;
		}
	}

	if ( FBitSet( pev->flags, FL_DUCKING ) )
	{
		if ( speed == 0)
		{
			pev->gaitsequence	= LookupActivity( ACT_CROUCHIDLE );
			// pev->gaitsequence	= LookupActivity( ACT_CROUCH );
		}
		else
		{
			pev->gaitsequence	= LookupActivity( ACT_CROUCH );
		}
	}
	else if ( speed > 220 )
	{
		pev->gaitsequence	= LookupActivity( ACT_RUN );
	}
	else if (speed > 0)
	{
		pev->gaitsequence	= LookupActivity( ACT_WALK );
	}
	else
	{
		// pev->gaitsequence	= LookupActivity( ACT_WALK );
		pev->gaitsequence	= LookupSequence( "deep_idle" );
	}


	// Already using the desired animation?
	if (pev->sequence == animDesired)
		return;

	//ALERT( at_console, "Set animation to %d\n", animDesired );
	// Reset to first frame of desired animation
	pev->sequence		= animDesired;
	pev->frame			= 0;
	ResetSequenceInfo( );
}

/*
===========
TabulateAmmo
This function is used to find and store 
all the ammo we have into the ammo vars.
============
*/
void CBasePlayer::TabulateAmmo()
{
	ammo_9mm = AmmoInventory( GetAmmoIndex( "9mm" ) );
	ammo_357 = AmmoInventory( GetAmmoIndex( "357" ) );
	ammo_argrens = AmmoInventory( GetAmmoIndex( "ARgrenades" ) );
	ammo_bolts = AmmoInventory( GetAmmoIndex( "bolts" ) );
	ammo_buckshot = AmmoInventory( GetAmmoIndex( "buckshot" ) );
	ammo_rockets = AmmoInventory( GetAmmoIndex( "rockets" ) );
	ammo_uranium = AmmoInventory( GetAmmoIndex( "uranium" ) );
	ammo_hornets = AmmoInventory( GetAmmoIndex( "Hornets" ) );
}


/*
===========
WaterMove
============
*/
#define AIRTIME	12		// lung full of air lasts this many seconds

void CBasePlayer::WaterMove()
{
	int air;

	if ( IsObserver() || IsSpectator() )
	{
		if ( FBitSet(pev->flags, FL_INWATER) )
		{
			ClearBits(pev->flags, FL_INWATER);
		}
		return;
	}

	if (pev->movetype == MOVETYPE_NOCLIP)
		return;

	if (pev->health < 0)
		return;

	// waterlevel 0 - not in water
	// waterlevel 1 - feet in water
	// waterlevel 2 - waist in water
	// waterlevel 3 - head in water

	if (pev->waterlevel != 3) 
	{
		// not underwater
		
		// play 'up for air' sound
		if (pev->air_finished < gpGlobals->time)
			EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_wade1.wav", 1, ATTN_NORM);
		else if (pev->air_finished < gpGlobals->time + 9)
			EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_wade2.wav", 1, ATTN_NORM);

		pev->air_finished = gpGlobals->time + AIRTIME;
		pev->dmg = 2;

		// if we took drowning damage, give it back slowly
		if (m_idrowndmg > m_idrownrestored)
		{
			// set drowning damage bit.  hack - dmg_drownrecover actually
			// makes the time based damage code 'give back' health over time.
			// make sure counter is cleared so we start count correctly.
			
			// NOTE: this actually causes the count to continue restarting
			// until all drowning damage is healed.

			m_bitsDamageType |= DMG_DROWNRECOVER;
			m_bitsDamageType &= ~DMG_DROWN;
			m_rgbTimeBasedDamage[itbd_DrownRecover] = 0;
		}

	}
	else
	{	// fully under water
		// stop restoring damage while underwater
		m_bitsDamageType &= ~DMG_DROWNRECOVER;
		m_rgbTimeBasedDamage[itbd_DrownRecover] = 0;

		if (pev->air_finished < gpGlobals->time)		// drown!
		{
			if (pev->pain_finished < gpGlobals->time)
			{
				// take drowning damage
				pev->dmg += 1;
				if (pev->dmg > 5)
					pev->dmg = 5;
				TakeDamage(VARS(eoNullEntity), VARS(eoNullEntity), pev->dmg, DMG_DROWN);
				pev->pain_finished = gpGlobals->time + 1;
				
				// track drowning damage, give it back when
				// player finally takes a breath

				m_idrowndmg += pev->dmg;
			} 
		}
		else
		{
			m_bitsDamageType &= ~DMG_DROWN;
		}
	}

	if (!pev->waterlevel)
	{
		if (FBitSet(pev->flags, FL_INWATER))
		{       
			ClearBits(pev->flags, FL_INWATER);
		}
		return;
	}
	
	// make bubbles

	air = (int)(pev->air_finished - gpGlobals->time);
	if (!RANDOM_LONG(0,0x1f) && RANDOM_LONG(0,AIRTIME-1) >= air)
	{
		switch (RANDOM_LONG(0,3))
			{
			case 0:	EMIT_SOUND(ENT(pev), CHAN_BODY, "player/pl_swim1.wav", 0.8, ATTN_NORM); break;
			case 1:	EMIT_SOUND(ENT(pev), CHAN_BODY, "player/pl_swim2.wav", 0.8, ATTN_NORM); break;
			case 2:	EMIT_SOUND(ENT(pev), CHAN_BODY, "player/pl_swim3.wav", 0.8, ATTN_NORM); break;
			case 3:	EMIT_SOUND(ENT(pev), CHAN_BODY, "player/pl_swim4.wav", 0.8, ATTN_NORM); break;
		}
	}

	if (pev->watertype == CONTENT_LAVA)		// do damage
	{
		if (pev->dmgtime < gpGlobals->time)
			TakeDamage(VARS(eoNullEntity), VARS(eoNullEntity), 10 * pev->waterlevel, DMG_BURN);
	}
	else if (pev->watertype == CONTENT_SLIME)		// do damage
	{
		pev->dmgtime = gpGlobals->time + 1;
		TakeDamage(VARS(eoNullEntity), VARS(eoNullEntity), 4 * pev->waterlevel, DMG_ACID);
	}
	
	if (!FBitSet(pev->flags, FL_INWATER))
	{
		SetBits(pev->flags, FL_INWATER);
		pev->dmgtime = 0;
	}
}


// TRUE if the player is attached to a ladder
BOOL CBasePlayer::IsOnLadder( void )
{ 
	return ( pev->movetype == MOVETYPE_FLY );
}

void CBasePlayer::PlayerDeathThink(void)
{
	// Every gamerules PlayerKilled hook gates on both flags, so honour a mid-round
	// mutator toggle here too and fall through to the normal death sequence.
	if (m_bMutatorPendingRevive && (!g_pGameRules || !g_pGameRules->MutatorEnabled(MUTATOR_REVIVE)))
		m_bMutatorPendingRevive = FALSE;

	if (m_bMutatorPendingRevive)
	{
		const Vector reviveOrigin = m_vecMutatorReviveOrigin;
		const Vector reviveAngles = m_vecMutatorReviveAngles;

		m_bMutatorPendingRevive = FALSE;
		m_bChilldemicPendingConvert = FALSE;

		if (HasWeapons())
			PackDeadPlayerItems( GetLiveFragVictor( m_hLastFragVictor ) );

		m_hLastFragVictor = NULL;

		MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
			WRITE_BYTE( TE_TELEPORT );
			WRITE_COORD( pev->origin.x );
			WRITE_COORD( pev->origin.y );
			WRITE_COORD( pev->origin.z );
		MESSAGE_END();

		// In-place revival: skip GetPlayerSpawnSpot so we don't fire spawn-point
		// targets or risk EntSelectSpawnPoint telefragging another player when no
		// free info_player_deathmatch is available. We teleport back to the death
		// origin ourselves below.
		m_bSkipSpawnPointSelect = TRUE;
		Spawn();
		m_bMutatorReviveUsed = TRUE;
		UTIL_SetOrigin(pev, reviveOrigin);
		pev->angles = pev->v_angle = reviveAngles;
		pev->velocity = g_vecZero;
		pev->basevelocity = g_vecZero;
		pev->avelocity = g_vecZero;
		pev->fixangle = TRUE;

		MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
			WRITE_BYTE( TE_TELEPORT );
			WRITE_COORD( pev->origin.x );
			WRITE_COORD( pev->origin.y );
			WRITE_COORD( pev->origin.z );
		MESSAGE_END();

		if (spawnprotectiontime.value > 0)
		{
			pev->flags |= FL_GODMODE;
			m_fLastSpawnTime = gpGlobals->time + spawnprotectiontime.value;
			m_fEffectTime = gpGlobals->time + 0.25f;
		}

		UTIL_ScreenFade(this, Vector(80, 180, 255), 0.20f, 0.35f, 140, FFADE_IN);

		// Prevent PlayerDeathThink from firing again. Spawn() does not reset
		// nextthink, so the old value from Killed() would re-trigger this think.
		pev->nextthink = -1;
		return;
	}

	if (m_bChilldemicPendingConvert)
	{
		m_bChilldemicPendingConvert = FALSE;

		if (HasWeapons())
			PackDeadPlayerItems( GetLiveFragVictor( m_hLastFragVictor ) );

		m_hLastFragVictor = NULL;

		// In-place revival: skip GetPlayerSpawnSpot so we don't fire spawn-point
		// targets or risk EntSelectSpawnPoint telefragging another player when no
		// free info_player_deathmatch is available. We teleport back to the death
		// origin ourselves below.
		m_bSkipSpawnPointSelect = TRUE;
		Spawn();
		UTIL_SetOrigin(pev, m_vecChilldemicRespawnOrigin);
		pev->angles = pev->v_angle = m_vecChilldemicRespawnAngles;
		pev->fixangle = TRUE;
		pev->flags |= FL_GODMODE;
		m_fLastSpawnTime = gpGlobals->time + spawnprotectiontime.value;
		m_fEffectTime = gpGlobals->time + 0.25f;
		UTIL_ScreenFade(this, Vector(200, 0, 0), 0.25f, 0.5f, 128, FFADE_IN);

		// Prevent PlayerDeathThink from firing again. Spawn() does not reset
		// nextthink, so the old value from Killed() would re-trigger this think
		// next frame. That second fire calls StartDeathCam() -> CopyToBodyQue()
		// on the now-live skeleton entity, stamping a skeleton aim1 corpse entry.
		pev->nextthink = -1;
		return;
	}

	float flForward;

	if (FBitSet(pev->flags, FL_ONGROUND))
	{
		flForward = pev->velocity.Length() - 20;
		if (flForward <= 0)
			pev->velocity = g_vecZero;
		else    
			pev->velocity = flForward * pev->velocity.Normalize();

		if (!FBitSet(pev->effects, EF_NODRAW))
		{
			m_EFlags &= ~EFLAG_CANCEL;
			m_EFlags |= EFLAG_DEADHANDS;
		}
	}

	if (FBitSet(m_EFlags, EFLAG_TAUNT))
	{
		m_EFlags &= ~EFLAG_TAUNT;
		m_EFlags |= EFLAG_CANCEL;
	}

	if ( HasWeapons() )
	{
		// If we got killed during these events, cancel them
		m_EFlags &= ~EFLAG_PLAYERKICK & ~EFLAG_SLIDE & ~EFLAG_HURRICANE & ~EFLAG_PUNCH;
		m_EFlags &= ~EFLAG_FORCEGRAB & ~EFLAG_PROTECT & ~EFLAG_THROW & ~EFLAG_GRENADE;

		// we drop the guns here because weapons that have an area effect and can kill their user
		// will sometimes crash coming back from CBasePlayer::Killed() if they kill their owner because the
		// player class sometimes is freed. It's safer to manipulate the weapons once we know
		// we aren't calling into any of their code anymore through the player pointer.
		PackDeadPlayerItems( GetLiveFragVictor( m_hLastFragVictor ) );
	}

	m_hLastFragVictor = NULL;


	if (pev->modelindex /*&& (!m_fSequenceFinished)*/ && (pev->deadflag == DEAD_DYING))
	{
		StudioFrameAdvance( );

		//if ( m_iRespawnFrames > 100 )
		//	SUB_FadeOutFast_NoRemove();

		//m_iRespawnFrames++;				// Note, these aren't necessarily real "frames", so behavior is dependent on # of client movement commands
		//if ( m_iRespawnFrames < 120 )   // Animations should be no longer than this
		if (m_iRespawnFrames > gpGlobals->time)
			return;
	}

	// once we're done animating our death and we're on the ground, we want to set movetype to None so our dead body won't do collisions and stuff anymore
	// this prevents a bug where the dead body would go to a player's head if he walked over it while the dead player was clicking their button to respawn
	if ( pev->movetype != MOVETYPE_NONE && FBitSet(pev->flags, FL_ONGROUND) )
		pev->movetype = MOVETYPE_NONE;

	if (pev->deadflag == DEAD_DYING)
		pev->deadflag = DEAD_DEAD;
	
	StopAnimation();

	pev->effects |= EF_NOINTERP;
	pev->framerate = 0.0;

	BOOL fAnyButtonDown = (pev->button & ~IN_SCORE );
	
	// wait for all buttons released
	if (pev->deadflag == DEAD_DEAD)
	{
		//if (fAnyButtonDown)
		//	return;

		if ( g_pGameRules->FPlayerCanRespawn( this ) )
		{
			m_fDeadTime = gpGlobals->time;
			pev->deadflag = DEAD_RESPAWNABLE;
		}
		
		return;
	}

// if the player has been dead for one second longer than allowed by forcerespawn, 
// forcerespawn isn't on. Send the player off to an intermission camera until they 
// choose to respawn.
	if ( g_pGameRules->IsMultiplayer() && ( gpGlobals->time > (m_fDeadTime + 6) ) && !(m_afPhysicsFlags & PFLAG_OBSERVER) )
	{
		m_EFlags &= ~EFLAG_DEADHANDS;
		// go to dead camera. 
		StartDeathCam();
	}

	if ( pev->iuser1 )	// player is in spectator mode
		return;	
	
// wait for any button down,  or mp_forcerespawn is set and the respawn time is up
	if (!fAnyButtonDown 
		&& !( g_pGameRules->IsMultiplayer() && forcerespawn.value > 0 && (gpGlobals->time > (m_fDeadTime + 5))) )
		return;

	pev->button = 0;
	m_iRespawnFrames = 0;

	//ALERT(at_console, "Respawn\n");

	respawn(pev, !(m_afPhysicsFlags & PFLAG_OBSERVER) );// don't copy a corpse if we're in deathcam.
	pev->nextthink = -1;
}

//=========================================================
// StartDeathCam - find an intermission spot and send the
// player off into observer mode
//=========================================================
void CBasePlayer::StartDeathCam( void )
{
	edict_t *pSpot, *pNewSpot;
	int iRand;

	if ( pev->view_ofs == g_vecZero )
	{
		// don't accept subsequent attempts to StartDeathCam()
		return;
	}

	pSpot = FIND_ENTITY_BY_CLASSNAME( NULL, "info_intermission");	

	if ( !FNullEnt( pSpot ) )
	{
		// at least one intermission spot in the world.
		iRand = RANDOM_LONG( 0, 3 );

		while ( iRand > 0 )
		{
			pNewSpot = FIND_ENTITY_BY_CLASSNAME( pSpot, "info_intermission");
			
			if ( pNewSpot )
			{
				pSpot = pNewSpot;
			}

			iRand--;
		}

		CopyToBodyQue( pev );

		UTIL_SetOrigin( pev, pSpot->v.origin );
		pev->angles = pev->v_angle = pSpot->v.v_angle;
	}
	else
	{
		// no intermission spot. Push them up in the air, looking down at their corpse
		TraceResult tr;
		CopyToBodyQue( pev );
		UTIL_TraceLine( pev->origin, pev->origin + Vector( 0, 0, 128 ), ignore_monsters, edict(), &tr );

		UTIL_SetOrigin( pev, tr.vecEndPos );
		pev->angles = pev->v_angle = UTIL_VecToAngles( tr.vecEndPos - pev->origin  );
	}

	// start death cam

	m_afPhysicsFlags |= PFLAG_OBSERVER;
	pev->view_ofs = g_vecZero;
	pev->fixangle = TRUE;
	pev->solid = SOLID_NOT;
	pev->takedamage = DAMAGE_NO;
	pev->movetype = MOVETYPE_NONE;
	pev->modelindex = 0;
}

void CBasePlayer::StartObserver( Vector vecPosition, Vector vecViewAngle )
{
	// clear any clientside entities attached to this player
	MESSAGE_BEGIN( MSG_PAS, SVC_TEMPENTITY, pev->origin );
		WRITE_BYTE( TE_KILLPLAYERATTACHMENTS );
		WRITE_BYTE( (BYTE)entindex() );
	MESSAGE_END();

	// Holster weapon immediately, to allow it to cleanup
	if (m_pActiveItem)
		m_pActiveItem->Holster( );

	// Remove all items left by the player
	DeactivateSatchels(this);
	if (g_pGameRules->FAllowMonsters())
		DeactivateItems(this, "monster_human_assassin");
	DeactivatePortals(this);
	DeactivateDecoys(this);

	ClearFlames();

	if ( m_pTank != NULL )
	{
		m_pTank->Use( this, this, USE_OFF, 0 );
		m_pTank = NULL;
	}

	// clear out the suit message cache so we don't keep chattering
	SetSuitUpdate(NULL, FALSE, 0);

	// Tell Ammo Hud that the player is dead
	if (!FBitSet(pev->flags, FL_FAKECLIENT))
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgCurWeapon, NULL, pev );
			WRITE_BYTE(0);
			WRITE_BYTE(0XFF);
			WRITE_BYTE(0xFF);
		MESSAGE_END();
	}

	// reset FOV
	m_iFOV = m_iClientFOV = 0;
	pev->fov = m_iFOV;
	if (!FBitSet(pev->flags, FL_FAKECLIENT))
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgSetFOV, NULL, pev );
			WRITE_BYTE(0);
		MESSAGE_END();
	}

	// Cold Ice
	ClearBits(m_EFlags, EFLAG_DEADHANDS);
	ClearBits(m_EFlags, EFLAG_PLAYERKICK);
	ClearBits(m_EFlags, EFLAG_SLIDE);
	ClearBits(m_EFlags, EFLAG_HURRICANE);
	ClearBits(m_EFlags, EFLAG_PUNCH);
	ClearBits(m_EFlags, EFLAG_FORCEGRAB);
	ClearBits(m_EFlags, EFLAG_PROTECT);
	ClearBits(m_EFlags, EFLAG_THROW);
	ClearBits(m_EFlags, EFLAG_GRENADE);
	CLIENT_COMMAND(edict(), "firstperson\n");
	EnableControl(TRUE);
	m_fHasRune = 0;
	m_iAssists = 0;
	IsInArena = FALSE;
	// NOTE: m_bWantsToPlay intentionally NOT reset here. StartObserver runs on round transitions
	// and on suck-to-spectator; we must preserve commitment across spawn cycles. Field is
	// initialized in ClientPutInServer (per-connect).

	// Setup flags
	m_iHideHUD = (HIDEHUD_HEALTH | HIDEHUD_WEAPONS);
	m_afPhysicsFlags |= PFLAG_OBSERVER;
	pev->effects = EF_NODRAW;
	pev->view_ofs = g_vecZero;
	pev->angles = pev->v_angle = vecViewAngle;
	pev->fixangle = TRUE;
	pev->solid = SOLID_NOT;
	pev->takedamage = DAMAGE_NO;
	pev->movetype = MOVETYPE_NONE;
	ClearBits( m_afPhysicsFlags, PFLAG_DUCKING );
	ClearBits( pev->flags, FL_DUCKING );
	pev->deadflag = DEAD_RESPAWNABLE;
	pev->health = 1;

	// Clear out the status bar
	m_fInitHUD = TRUE;

	pev->team =  0;
	MESSAGE_BEGIN( MSG_ALL, gmsgTeamInfo );
		WRITE_BYTE( ENTINDEX(edict()) );
		WRITE_STRING( "" );
	MESSAGE_END();

	// Remove all the player's stuff
	RemoveAllItems( FALSE );

	// Move them to the new position
	UTIL_SetOrigin( pev, vecPosition );

	// Find a player to watch
	m_flNextObserverInput = 0;
	Observer_SetMode( m_iObserverLastMode );
}

// 
// PlayerUse - handles USE keypress
//
#define	PLAYER_SEARCH_RADIUS	(float)64

void CBasePlayer::ClearFlames( void )
{
	// Clear out the player's burn
	pev->playerclass = 0;
	m_fBurnTime = 0.0;
	m_hFlameOwner = NULL;
	MESSAGE_BEGIN( MSG_ALL, gmsgFlameKill );
		WRITE_SHORT( entindex() );
	MESSAGE_END();
	MESSAGE_BEGIN( MSG_ALL, gmsgFlameMsg );
		WRITE_SHORT( entindex() );
		WRITE_BYTE( 0 );
	MESSAGE_END();
	m_bPlayerOnFire = 0;
	nextburntime = 0;
	//--
}

void CBasePlayer::PlayerUse ( void )
{
	if ( IsObserver() )
		return;

	// Was use pressed or released?
	if ( ! ((pev->button | m_afButtonPressed | m_afButtonReleased) & IN_USE) )
		return;

	// Hit Use on a train?
	if ( m_afButtonPressed & IN_USE )
	{
		if ( m_pTank != NULL )
		{
			// Stop controlling the tank
			// TODO: Send HUD Update
			m_pTank->Use( this, this, USE_OFF, 0 );
			m_pTank = NULL;
			return;
		}
		else
		{
			if ( m_afPhysicsFlags & PFLAG_ONTRAIN )
			{
				m_afPhysicsFlags &= ~PFLAG_ONTRAIN;
				m_iTrain = TRAIN_NEW|TRAIN_OFF;

				CBaseEntity *pTrain = Instance( pev->groundentity );
				if ( pTrain && pTrain->Classify() == CLASS_VEHICLE )
				{
					( (CFuncVehicle *)pTrain )->m_pDriver = NULL;
				}

				return;
			}
			else
			{	// Start controlling the train!
				CBaseEntity *pTrain = CBaseEntity::Instance( pev->groundentity );

				if ( pTrain && !(pev->button & IN_JUMP) && FBitSet(pev->flags, FL_ONGROUND) && (pTrain->ObjectCaps() & FCAP_DIRECTIONAL_USE) && pTrain->OnControls(pev) )
				{
					m_afPhysicsFlags |= PFLAG_ONTRAIN;
					m_iTrain = TrainSpeed(pTrain->pev->speed, pTrain->pev->impulse);
					m_iTrain |= TRAIN_NEW;
					pTrain->pev->dmg_inflictor = edict();

					if ( pTrain->Classify() == CLASS_VEHICLE )
					{
						EMIT_SOUND( ENT( pev ), CHAN_ITEM, "plats/vehicle_start1.wav", 0.8, ATTN_NORM );
						( (CFuncVehicle *)pTrain )->m_pDriver = this;
					}
					else
						EMIT_SOUND( ENT(pev), CHAN_ITEM, "plats/train_use1.wav", 0.8, ATTN_NORM);
					return;
				}
			}
		}
	}

	if (m_iHoldingItem && ReleaseHeldItem(RANDOM_LONG(100,200))) {
		pev->punchangle = Vector(-4, -2, -4);
		CBasePlayerWeapon *pHands = GetOffhandWeapon();
		if (pHands) {
			pHands->StartPunch(TRUE);
		}
		return;
	}

	CBaseEntity *pObject = NULL;
	CBaseEntity *pClosest = NULL;
	Vector		vecLOS;
	float flMaxDot = VIEW_FIELD_NARROW;
	float flDot;

	UTIL_MakeVectors ( pev->v_angle );// so we know which way we are facing

	// PropHunt +use morph: a live prop pressing +use within PROP_ANCHOR_USE_RADIUS
	// of a w_weapons.mdl / w_ammo.mdl entity hides that item and snaps the prop's
	// fuser4 body slot to match.  Done before the standard FCAP scan because those
	// world items are SOLID_TRIGGER with no FCAP_*_USE flags (they would never be
	// picked by the normal loop) and because we want to consume the IN_USE edge.
	if ( g_pGameRules && g_pGameRules->IsPropHunt() &&
	     pev->fuser4 >= TEAM_PROPS &&
	     (m_afButtonPressed & IN_USE) &&
	     IsAlive() && !IsSpectator() )
	{
		CBaseEntity *pScan = NULL;
		CBaseEntity *pBest = NULL;
		float flBestDist = PROP_ANCHOR_USE_RADIUS + 1.0f;
		while ( (pScan = UTIL_FindEntityInSphere(pScan, pev->origin, PROP_ANCHOR_USE_RADIUS)) != NULL )
		{
			if ( !pScan->pev->model ) continue;
			const char *m = STRING(pScan->pev->model);
			if ( !m || (!strstr(m, "w_weapons.mdl") && !strstr(m, "w_ammo.mdl")) )
				continue;
			// Skip items already anchored (hidden + non-solid).
			if ( pScan->pev->solid == SOLID_NOT && (pScan->pev->effects & EF_NODRAW) )
				continue;
			// Use nearest-in-radius rather than a narrow view cone.  Props
			// usually walk onto an item (it ends up at their feet), which
			// scores poorly on the standard dot-product cone test.  The 80u
			// sphere is already tight enough to act as the selector.
			float d = (pScan->pev->origin - pev->origin).Length();
			if ( d < flBestDist )
			{
				flBestDist = d;
				pBest      = pScan;
			}
		}
		if ( pBest )
		{
			if (((CHalfLifePropHunt *)g_pGameRules)->TryPropMorphToItem(this, pBest))
			{
				MESSAGE_BEGIN( MSG_ONE_UNRELIABLE, gmsgPlayClientSound, NULL, pev );
					WRITE_BYTE(CLIENT_SOUND_LEVEL_UP);
				MESSAGE_END();
				m_afButtonPressed &= ~IN_USE;   // consume the edge so the standard scan doesn't also fire
				return;
			}
			else
			{
				MESSAGE_BEGIN( MSG_ONE_UNRELIABLE, gmsgPlayClientSound, NULL, pev );
					WRITE_BYTE(CLIENT_SOUND_NOPE);
				MESSAGE_END();
				if ( !FBitSet( pev->flags, FL_FAKECLIENT ) )
					ClientPrint( pev, HUD_PRINTCENTER, "#CI_CantMorphExitArea" );
			}
		}
	}

	while ((pObject = UTIL_FindEntityInSphere( pObject, pev->origin, pev->flags & FL_FAKECLIENT ? 192 : PLAYER_SEARCH_RADIUS )) != NULL)
	{

		if (pObject->ObjectCaps() & (FCAP_IMPULSE_USE | FCAP_CONTINUOUS_USE | FCAP_ONOFF_USE) ||
			(strstr(interactiveitems.string, STRING(pObject->pev->classname))) )
		{
			// allow bots to easily pick up grenades
			if (pev->flags & FL_FAKECLIENT && 
				(FClassnameIs(pObject->pev, "grenade") || FClassnameIs(pObject->pev, "monster_satchel")))
			{
				pClosest = pObject;
			}

			// !!!PERFORMANCE- should this check be done on a per case basis AFTER we've determined that
			// this object is actually usable? This dot is being done for every object within PLAYER_SEARCH_RADIUS
			// when player hits the use key. How many objects can be in that area, anyway? (sjb)
			vecLOS = (VecBModelOrigin( pObject->pev ) - (pev->origin + pev->view_ofs));
			
			// This essentially moves the origin of the target to the corner nearest the player to test to see 
			// if it's "hull" is in the view cone
			vecLOS = UTIL_ClampVectorToBox( vecLOS, pObject->pev->size * 0.5 );
			
			flDot = DotProduct (vecLOS , gpGlobals->v_forward);
			if (flDot > flMaxDot )
			{// only if the item is in front of the user
				pClosest = pObject;
				flMaxDot = flDot;
//				ALERT( at_console, "%s : %f\n", STRING( pObject->pev->classname ), flDot );
			}
//			ALERT( at_console, "%s : %f\n", STRING( pObject->pev->classname ), flDot );
		}
	}
	pObject = pClosest;

	// Found an object
	if (pObject )
	{
		//!!!UNDONE: traceline here to prevent USEing buttons through walls			
		int caps = pObject->ObjectCaps();

		if ( m_afButtonPressed & IN_USE )
			EMIT_SOUND( ENT(pev), CHAN_ITEM, "wpn_select.wav", 0.4, ATTN_NORM);

		if (g_pGameRules->MutatorEnabled(MUTATOR_COOLFLESH))
		{
			if (strstr("gib", STRING(pObject->pev->classname)))
			{
				UTIL_ScreenFade(this, Vector(0, 113, 230), 1, 1, 128, FFADE_IN);
				TakeHealth(gSkillData.healthkitCapacity, DMG_GENERIC);
				EMIT_SOUND(ENT(pev), CHAN_VOICE, "delicious.wav", 1.0, ATTN_NORM);
				UTIL_Remove(pObject);
				return;
			}
		}

		if (strstr(interactiveitems.string, STRING(pObject->pev->classname))) {
			UTIL_MakeVectors( pev->v_angle );
			pHeldItem = pObject;
			pHeldItem->pev->velocity = pHeldItem->pev->avelocity = g_vecZero;
			pHeldItem->pev->framerate = 0;
			pHeldItem->pev->sequence = 0;
			pHeldItem->pev->movetype = MOVETYPE_FLY;
			UTIL_SetOrigin(pHeldItem->pev, GetGunPosition() + gpGlobals->v_forward * 48 + gpGlobals->v_up * -10);
			pev->punchangle = Vector(-4, -2, -4);

			if (m_pActiveItem && m_pActiveItem->m_pPlayer)
			{
				((CBasePlayerWeapon *)m_pActiveItem)->m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + UTIL_SharedRandomFloat(random_seed, 10, 15);
				m_pActiveItem->Holster();
			}

			m_iHoldingItem = TRUE;

			return;
		}

		if ( ( (pev->button & IN_USE) && (caps & FCAP_CONTINUOUS_USE) ) ||
			 ( (m_afButtonPressed & IN_USE) && (caps & (FCAP_IMPULSE_USE|FCAP_ONOFF_USE)) ) )
		{
			if ( caps & FCAP_CONTINUOUS_USE )
				m_afPhysicsFlags |= PFLAG_USING;

			pObject->Use( this, this, USE_SET, 1 );
		}
		// UNDONE: Send different USE codes for ON/OFF.  Cache last ONOFF_USE object to send 'off' if you turn away
		else if ( (m_afButtonReleased & IN_USE) && (pObject->ObjectCaps() & FCAP_ONOFF_USE) )	// BUGBUG This is an "off" use
		{
			pObject->Use( this, this, USE_SET, 0 );
		}
	}
	else
	{
		if ( m_afButtonPressed & IN_USE )
			EMIT_SOUND( ENT(pev), CHAN_ITEM, "common/wpn_denyselect.wav", 0.4, ATTN_NORM);

		// [Loot] +use weapon swap: at weapon limit and touching an uncarriable weapon,
		// drop active weapon and allow pickup on the next touch frame.
		if ( (m_afButtonPressed & IN_USE) && g_pGameRules && g_pGameRules->IsLoot() )
		{
			CBaseEntity *pSwap = NULL;
			while ( (pSwap = UTIL_FindEntityInSphere(pSwap, pev->origin, 32)) != NULL )
			{
				if ( pSwap->IsPlayer() ) continue;
				CBasePlayerItem *pWpn = dynamic_cast<CBasePlayerItem *>(pSwap);
				if ( pWpn && pWpn->m_pPlayer != this && !g_pGameRules->CanHavePlayerItem(this, pWpn) )
				{
					if ( m_pActiveItem &&
					     strcmp(STRING(m_pActiveItem->pev->classname), "weapon_fists") != 0 )
					{
						DropPlayerItem( (char *)STRING(m_pActiveItem->pev->classname) );
						ClientPrint(pev, HUD_PRINTCENTER, "#CI_Loot_SwappedWeapon");
					}
					break;
				}
			}
		}
	}
}

float VectorNormalize(float *v)
{
	float	length, ilength;

	length = v[0]*v[0] + v[1]*v[1] + v[2]*v[2];
	length = sqrt (length);		// FIXME

	if (length)
	{
		ilength = 1/length;
		v[0] *= ilength;
		v[1] *= ilength;
		v[2] *= ilength;
	}

	return length;

}

#define	YAW 1

void CBasePlayer::ClimbingPhysics()
{
	if (!acrobatics.value)
		return;

	// No observers
	if (pev->iuser1)
		return;

	// No bots
	if (FBitSet(pev->flags, FL_FAKECLIENT))
		return;

	if (g_pGameRules->MutatorEnabled(MUTATOR_NOCLIP))
		return;

	// fly rises with jump instead of climbing
	if (m_iMoveMutators & MV_FLY)
		return;

	// Climb traces assume the floor is below the player
	if (m_fGravityFlipAllowed)
		return;

	// Prevent running double jump flip with grapple attempt
	if (m_fFlipTime >= gpGlobals->time)
		return;

	if (m_flNextAttack > UTIL_WeaponTimeBase())
		return;

	UTIL_MakeVectors(pev->angles);

	int normal = 1;
	if (g_pGameRules->MutatorEnabled(MUTATOR_TOPSYTURVY)) {
		normal = -1;
	}

	// trace starts
	Vector headSrc = pev->origin + (gpGlobals->v_up * normal) * 30;
	Vector vecSrc2 = pev->origin + (gpGlobals->v_up * normal) * 60 + Vector(gpGlobals->v_forward.x * 40, gpGlobals->v_forward.y * 40, 0);

	// trace ends
	Vector headEnd = headSrc + Vector(gpGlobals->v_forward.x * 40, gpGlobals->v_forward.y * 40, 0);
	Vector vecEnd2 = vecSrc2 - (gpGlobals->v_up * normal) * 60;

	// detect if we can actually climb something
	if (!isClimbing && !IsOnLadder())
	{
		UTIL_TraceLine(headSrc, headEnd, ignore_monsters, ENT(pev), &headTr);
		UTIL_TraceLine(vecSrc2, vecEnd2, ignore_monsters, ENT(pev), &climbTr2);

		Vector vecSrc1 = Vector(pev->origin.x, pev->origin.y, climbTr2.vecEndPos.z);

		// angle filtering
		Vector realForward;
		VectorCopy(gpGlobals->v_forward, realForward);
		realForward.z = 0; // ignore this axis
		VectorNormalize(realForward);

		Vector vecEnd1 = vecSrc1 + realForward * 40;

		UTIL_TraceLine(vecSrc1, vecEnd1, ignore_monsters, ENT(pev), &climbTr1);
	}

	if ((headTr.flFraction != 1 && climbTr1.flFraction == 1 && climbTr2.flFraction != 1) ||
		// Waist height climb
		(headTr.flFraction == 1 && climbTr1.flFraction == 1 && climbTr2.flFraction < 0.7))
	{
		if (m_flNextWallClimb < gpGlobals->time) {
			MESSAGE_BEGIN( MSG_ONE, gmsgAcrobatics, NULL, pev);
				WRITE_BYTE(ACROBATICS_WALLCLIMB);
			MESSAGE_END();
			m_flNextWallClimb = gpGlobals->time + 1.5;
		}
		canClimb = true;
	}
	else
	{
		canClimb = false;
	}

	// detect jump button
	if (pev->button & IN_JUMP && canClimb && !isClimbing && !(pev->button & IN_BACK) && !this->IsOnLadder())
	{
		isClimbing = true;
		// Holstered players climb with empty hands; the proxy only plays the hands anim.
		CBasePlayerWeapon *pHands = GetOffhandWeapon();
		if (pHands)
		{
			pHands->SendWeaponAnim( 12 );
			pev->viewmodel = MAKE_STRING("models/v_fists.mdl");
			pev->weaponmodel = 0;
			m_flNextAttack = UTIL_WeaponTimeBase() + 0.5;

			SetAnimation( PLAYER_PULL_UP );
			if (g_pGameRules->PlayFootstepSounds(this, 1.0))
				EMIT_SOUND(ENT(pev), CHAN_BODY, "wallclimb.wav", 1, ATTN_NORM);
		}
	}

	// cancel climbing
	if ((pev->button & IN_BACK && isClimbing) || (pev->button & IN_MOVELEFT && isClimbing) || (pev->button & IN_MOVERIGHT && isClimbing))
	{
		// climbing is canceled
		pev->movetype = MOVETYPE_WALK;
		isClimbing = false;

		RestoreViewModel();
	}

	// climbing stage 1
	if (isClimbing)
	{
		pev->movetype = MOVETYPE_FLY;

		// starts climbing
		Vector endTarget;

		endTarget.x = climbTr1.vecEndPos.x;
		endTarget.y = climbTr1.vecEndPos.y;
		endTarget.z = climbTr2.vecEndPos.z + 20;

		// player location
		float distanceX = climbTr1.vecEndPos.x - pev->origin.x;
		float distanceY = climbTr1.vecEndPos.y - pev->origin.y;

		// normalize
		if (fabs(distanceX) > fabs(distanceY))
		{
			endTarget.y = pev->origin.y;
		}
		else
		{
			endTarget.x = pev->origin.x;
		}

		pev->velocity = pev->velocity + (endTarget - pev->origin) * (300 / (1 / gpGlobals->frametime)) / 7;
		// pev->punchangle.x = lerp(pev->punchangle.x, 15, gpGlobals->frametime * 17); // sway camera

		// cap player climbing speed
		if (pev->velocity.Length() > 300.0f)
		{
			pev->velocity = pev->velocity.Normalize() * 300.0f;
		}

		// trace until infront of player is clear, and under the player is filled
		TraceResult under, forward;
		UTIL_TraceLine(pev->origin, pev->origin + gpGlobals->v_forward * 40, ignore_monsters, ENT(pev), &forward);
		UTIL_TraceLine(pev->origin, pev->origin - (gpGlobals->v_up * normal) * 40, ignore_monsters, ENT(pev), &under);


		if (under.flFraction != 1 && forward.flFraction == 1)
		{
			// climbing is finished
			pev->movetype = MOVETYPE_WALK;
			isClimbing = false;
			RestoreViewModel();
		}

		// cancel climbing when player looks away >= 90 degree
		Vector angDiff;
		Vector vecDiff = endTarget - pev->origin;
		vecDiff.z = 0; // ignore this axis
		VectorNormalize(vecDiff);
		UTIL_VectorAngles(vecDiff, angDiff);

		float finalAngle;

		if (angDiff[YAW] > 180)
			finalAngle = angDiff[YAW] - 360.0f;
		else
			finalAngle = angDiff[YAW];

		if (pev->v_angle[YAW] < 0 && finalAngle == 180)
			finalAngle *= -1;

		if (fabs(finalAngle - pev->v_angle[YAW]) >= 90.0f)
		{
			// climbing is finished
			pev->movetype = MOVETYPE_WALK;
			isClimbing = false;
			RestoreViewModel();
		}
#ifdef DEBUG
		ALERT(at_console, "climbing diff finalAngle=%.4f pev->v_angle[YAW]=%.4f\n", finalAngle, pev->v_angle[YAW]);
#endif
	}
}

void CBasePlayer::PlayerBurn(void)
{
	if (pev->flags & FL_GODMODE || pev->takedamage == DAMAGE_NO)
	{
		m_fBurnTime = 0;
		return;
	}

	BOOL skeleton = g_pGameRules->IsChilldemic() && !strcmp(m_szTeamName, "skeletons");

	if (m_fBurnTime > 10 || skeleton)
		m_fBurnTime = 10;

	if (pev->waterlevel >= 2)
	{
		m_fBurnTime = 0;
		m_hFlameOwner = NULL;
	}

	if (m_fBurnTime > 0 && m_bPlayerOnFire == 0)
	{
		MESSAGE_BEGIN( MSG_ALL, gmsgFlameMsg );
			WRITE_SHORT( entindex() );
			WRITE_BYTE( skeleton ? 2 : 1 );
		MESSAGE_END();
		
		m_bPlayerOnFire = 1;
	}

	if (skeleton)
		return;

	// Burns never cause direct death
	if (pev->health > 5)
	{
		if (m_hFlameOwner != NULL)
			TakeDamage( pev, m_hFlameOwner->pev, 2, DMG_BURN | DMG_NEVERGIB );
		else
			TakeDamage( pev, pev, 2, DMG_BURN | DMG_NEVERGIB );
	}

	m_fBurnTime = m_fBurnTime - 0.1;
}

static BOOL IsRolledOver( float roll )
{
	roll = fmod( roll, 360.0f );
	if ( roll < 0 )
		roll += 360.0f;
	return roll > 90.0f && roll < 270.0f;
}

void CBasePlayer::SyncGravityFlipMutator( void )
{
	BOOL allowed = g_pGameRules && g_pGameRules->MutatorEnabled( MUTATOR_VVVVVV ) && !FBitSet( pev->flags, FL_FAKECLIENT );
	BOOL active = atoi( g_engfuncs.pfnInfoKeyValue( (char *)ENGINE_GETPHYSINFO( edict() ), "vvv" ) ) == 1;

	m_fGravityFlipAllowed = allowed;
	if ( allowed == active )
		return;

	g_engfuncs.pfnSetPhysicsKeyValue( edict(), "vvv", allowed ? "1" : "0" );
	ClearGravityFlip();
}

void CBasePlayer::ClearGravityFlip( void )
{
	if ( pev->fuser1 > 0 && pev->view_ofs.z < 0 && pev->deadflag == DEAD_NO )
		pev->view_ofs.z = -pev->view_ofs.z;

	if ( pev->fuser1 > 0 )
		m_fGravityFlipFallGrace = TRUE;
	pev->fuser1 = 0;

	if ( IsRolledOver( pev->angles.z ) )
		pev->angles.z = 0;
	if ( IsRolledOver( pev->v_angle.z ) )
		pev->v_angle.z = 0;
}

BOOL CBasePlayer::IsGravityFlipped( void )
{
	return m_fGravityFlipAllowed && pev->fuser1 > 0 && pev->deadflag == DEAD_NO && !pev->iuser1;
}

void CBasePlayer::SyncMoveMutators( void )
{
	int bits = 0;

	// Intermission: a forced duck would count as the button press that ends it
	if ( g_pGameRules && !g_fGameOver )
	{
		if ( g_pGameRules->MutatorEnabled( MUTATOR_NOJUMP ) )
			bits |= MV_NOJUMP;

		if ( g_pGameRules->MutatorEnabled( MUTATOR_NODUCK ) )
			bits |= MV_NODUCK;
		else if ( g_pGameRules->MutatorEnabled( MUTATOR_DUCKED ) )
			bits |= MV_DUCKED;

		if ( g_pGameRules->MutatorEnabled( MUTATOR_HEAVY ) )
			bits |= MV_HEAVY;
		if ( g_pGameRules->MutatorEnabled( MUTATOR_PLANTED ) )
			bits |= MV_PLANTED;
		if ( g_pGameRules->MutatorEnabled( MUTATOR_PINBALL ) )
			bits |= MV_PINBALL;
		if ( g_pGameRules->MutatorEnabled( MUTATOR_POGO ) )
			bits |= MV_POGO;

		// grave_bot walks its waypoints and stops for lifts and doors, so it keeps its own steering
		if ( !FBitSet( pev->flags, FL_FAKECLIENT ) )
		{
			if ( g_pGameRules->MutatorEnabled( MUTATOR_FLY ) )
				bits |= MV_FLY;
			if ( g_pGameRules->MutatorEnabled( MUTATOR_AUTORUN ) )
				bits |= MV_AUTORUN;
			if ( g_pGameRules->MutatorEnabled( MUTATOR_BACKWARDS ) )
				bits |= MV_BACKWARDS;
		}
	}

	if ( ( m_iMoveMutators & MV_FLY ) && !( bits & MV_FLY ) )
		m_fFlyFallGrace = TRUE;
	m_iMoveMutators = bits;

	if ( atoi( g_engfuncs.pfnInfoKeyValue( (char *)ENGINE_GETPHYSINFO( edict() ), "mv" ) ) != bits )
	{
		char szBits[8];
		sprintf( szBits, "%d", bits );
		g_engfuncs.pfnSetPhysicsKeyValue( edict(), "mv", szBits );
	}

	// hitstun: maxspeed is predicted clientdata, so the client stops moving in step with the server
	m_fHitStunned = IsHitStunned() && !pev->iuser1 && !g_fGameOver;
	if ( m_fHitStunned )
		pev->maxspeed = HITSTUN_MAXSPEED;
	else if ( pev->maxspeed == HITSTUN_MAXSPEED )
		pev->maxspeed = 0;
}

// pm_shared filters its own copy of the usercmd; this keeps pev->button (acrobatics, animations) in step
void CBasePlayer::ApplyMoveMutatorButtons( void )
{
	if ( ( !m_iMoveMutators && !m_fHitStunned ) || pev->deadflag != DEAD_NO || pev->iuser1 || pev->iuser3 > 0 )
		return;

	BOOL jumpBlocked = FALSE;
	const int moveButtons = IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT;

	if ( ( m_iMoveMutators & MV_NOJUMP ) && pev->waterlevel < 2 )
	{
		pev->button &= ~IN_JUMP;
		jumpBlocked = TRUE;
	}

	if ( m_iMoveMutators & MV_NODUCK )
		pev->button &= ~IN_DUCK;
	else if ( m_iMoveMutators & MV_DUCKED )
		pev->button |= IN_DUCK;
	else if ( ( m_iMoveMutators & MV_FLY ) && !FBitSet( pev->flags, FL_ONGROUND ) )
		pev->button &= ~IN_DUCK;

	if ( m_iMoveMutators & MV_AUTORUN )
	{
		pev->button |= IN_FORWARD;
		pev->button &= ~IN_BACK;
	}

	if ( m_iMoveMutators & MV_BACKWARDS )
	{
		const int buttons = pev->button;
		pev->button &= ~moveButtons;
		if ( buttons & IN_FORWARD )
			pev->button |= IN_BACK;
		if ( buttons & IN_BACK )
			pev->button |= IN_FORWARD;
		if ( buttons & IN_MOVELEFT )
			pev->button |= IN_MOVERIGHT;
		if ( buttons & IN_MOVERIGHT )
			pev->button |= IN_MOVELEFT;
	}

	if ( m_fHitStunned || ( ( m_iMoveMutators & MV_PLANTED ) && ( pev->button & ( IN_ATTACK | IN_ATTACK2 ) ) ) )
	{
		pev->button &= ~( moveButtons | IN_JUMP );
		jumpBlocked = TRUE;
	}

	if ( ( m_iMoveMutators & MV_POGO ) && !jumpBlocked && FBitSet( pev->flags, FL_ONGROUND ) && !FBitSet( pev->flags, FL_FROZEN ) )
		pev->button |= IN_JUMP;
}

void CBasePlayer::Jump()
{
	Vector		vecWallCheckDir;// direction we're tracing a line to find a wall when walljumping
	Vector		vecAdjustedVelocity;
	Vector		vecSpot;
	TraceResult	tr;
	
	if (FBitSet(pev->flags, FL_WATERJUMP))
		return;
	
	if (pev->waterlevel >= 2)
	{
		return;
	}

	// vvvvvv: jump flips gravity in pm_shared, so no air jumps or acrobatics
	if ( m_fGravityFlipAllowed )
	{
		if ( FBitSet( m_afButtonPressed, IN_JUMP ) && FBitSet( pev->flags, FL_ONGROUND ) )
			SetAnimation( PLAYER_JUMP );
		return;
	}

	// fly: jump rises in pm_shared, so no air jumps, flips or long jumps
	if ( m_iMoveMutators & MV_FLY )
		return;

	// jump velocity is sqrt( height * gravity * 2)

	// If this isn't the first frame pressing the jump button, break out.
	if ( !FBitSet( m_afButtonPressed, IN_JUMP ) )
		return;         // don't pogo stick

	if ( !(pev->flags & FL_ONGROUND) || !pev->groundentity )
	{
		m_iJumpCount++;

		// ->PM_Playsound does not play sound on client when in air
		if (m_iJumpCount == 2)
		{
			if (g_pGameRules->PlayFootstepSounds(this, 1.0))
				EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_step1.wav", 1, ATTN_NORM);
		}

		if (pev->velocity.Length2D() > 100 && m_iJumpCount == 3)
		{
			// Use yaw-only angles so v_forward/v_right are flat (no Z component),
			// preventing the pitch of the view from affecting the direction check.
			UTIL_MakeVectors( Vector( 0, pev->angles.y, 0 ) );

			// Flatten velocity to XY so vertical jump speed doesn't skew the dot products.
			Vector vel2D( pev->velocity.x, pev->velocity.y, 0 );

			float dotFwd   = DotProduct( vel2D, gpGlobals->v_forward );
			float dotRight = DotProduct( vel2D, gpGlobals->v_right );

			if ( fabs( dotFwd ) >= fabs( dotRight ) )
			{
				if ( dotFwd >= 0 )
					StartFrontFlip();
				else
					StartBackFlip();
			}
			else
			{
				if ( dotRight >= 0 )
					StartRightFlip();
				else
					StartLeftFlip();
			}
		}

		return;
	}

	m_iJumpCount = 1;

// many features in this function use v_forward, so makevectors now.
	UTIL_MakeVectors (pev->angles);

	// ClearBits(pev->flags, FL_ONGROUND);		// don't stairwalk
	
	SetAnimation( PLAYER_JUMP );

	if ( m_fLongJump &&
		(pev->button & IN_DUCK) &&
		( pev->flDuckTime > 0 ) &&
		pev->velocity.Length() > 50 )
	{
		SetAnimation( PLAYER_SUPERJUMP );
	}

	// If you're standing on a conveyor, add it's velocity to yours (for momentum)
	entvars_t *pevGround = VARS(pev->groundentity);
	if ( pevGround )
	{
		if ( pevGround->flags & FL_CONVEYOR )
		{
			pev->velocity = pev->velocity + pev->basevelocity;
		}

		if ( FClassnameIs( pevGround, "func_vehicle" ))
		{
			pev->velocity = pevGround->velocity + pev->velocity;
		}
	}
}



// This is a glorious hack to find free space when you've crouched into some solid space
// Our crouching collisions do not work correctly for some reason and this is easier
// than fixing the problem :(
void FixPlayerCrouchStuck( edict_t *pPlayer )
{
	TraceResult trace;

	// Move up as many as 18 pixels if the player is stuck.
	for ( int i = 0; i < 18; i++ )
	{
		UTIL_TraceHull( pPlayer->v.origin, pPlayer->v.origin, dont_ignore_monsters, head_hull, pPlayer, &trace );
		if ( trace.fStartSolid )
			pPlayer->v.origin.z ++;
		else
			break;
	}
}

void CBasePlayer::Duck( )
{
	if (pev->button & IN_DUCK) 
	{
		if ( m_IdealActivity != ACT_LEAP && m_IdealActivity != ACT_PULL_UP )
		{
			SetAnimation( PLAYER_WALK );
		}
	}
}

//
// ID's player as such.
//
int  CBasePlayer::Classify ( void )
{
	return CLASS_PLAYER;
}


void CBasePlayer::AddPoints( int score, BOOL bAllowNegativeScore )
{
	// Positive score always adds
	if ( score < 0 )
	{
		if ( !bAllowNegativeScore )
		{
			if ( pev->frags < 0 )		// Can't go more negative
				return;
			
			if ( -score > pev->frags )	// Will this go negative?
			{
				score = -pev->frags;		// Sum will be 0
			}
		}
	}

	pev->frags += score;

	MESSAGE_BEGIN( MSG_ALL, gmsgScoreInfo );
		WRITE_BYTE( ENTINDEX(edict()) );
		WRITE_SHORT( pev->frags );
		WRITE_SHORT( m_iDeaths );
		WRITE_SHORT( 0 );
		WRITE_SHORT( g_pGameRules->GetTeamIndex( m_szTeamName ) + 1 );
	MESSAGE_END();
}


void CBasePlayer::AddPointsToTeam( int score, BOOL bAllowNegativeScore )
{
	int index = entindex();

	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );

		if ( pPlayer && i != index )
		{
			if ( g_pGameRules->PlayerRelationship( this, pPlayer ) == GR_TEAMMATE )
			{
				pPlayer->AddPoints( score, bAllowNegativeScore );
			}
		}
	}
}

//Player ID
void CBasePlayer::InitStatusBar()
{
	m_flStatusBarDisappearDelay = 0;
	m_SbarString1[0] = m_SbarString0[0] = 0; 
}

void CBasePlayer::UpdateStatusBar()
{
	if (pev->flags & FL_FAKECLIENT) // No bots
		return;

	int newSBarState[ SBAR_END ];
	char sbuf0[ SBAR_STRING_SIZE ];
	char sbuf1[ SBAR_STRING_SIZE ];

	memset( newSBarState, 0, sizeof(newSBarState) );
	strcpy( sbuf0, m_SbarString0 );
	strcpy( sbuf1, m_SbarString1 );

	// Find an ID Target
	TraceResult tr;
	UTIL_MakeVectors( pev->v_angle + pev->punchangle );
	Vector vecSrc = EyePosition();
	Vector vecEnd = vecSrc + (gpGlobals->v_forward * MAX_ID_RANGE);
	UTIL_TraceLine( vecSrc, vecEnd, dont_ignore_monsters, edict(), &tr);

	if (tr.flFraction != 1.0)
	{
		if ( !FNullEnt( tr.pHit ) )
		{
			CBaseEntity *pEntity = CBaseEntity::Instance( tr.pHit );

			if (pEntity && pEntity->Classify() == CLASS_PLAYER)
			{
				newSBarState[ SBAR_ID_TARGETNAME ] = ENTINDEX( pEntity->edict() );
				strcpy( sbuf1, "1 %p1\n2 Health: %i2%%\n3 Armor: %i3%%" );

				// allies and medics get to see the targets health
				if ( g_pGameRules->PlayerRelationship( this, pEntity ) == GR_TEAMMATE )
				{
					newSBarState[ SBAR_ID_TARGETHEALTH ] = 100 * (pEntity->pev->health / pEntity->pev->max_health);
					newSBarState[ SBAR_ID_TARGETARMOR ] = pEntity->pev->armorvalue; //No need to get it % based since 100 it's the max.
				}

				m_flStatusBarDisappearDelay = gpGlobals->time + 1.0;
			}
			if (pEntity && pEntity->Classify() > CLASS_PLAYER)
			{
				newSBarState[ SBAR_ID_TARGETNAME ] = ENTINDEX( pEntity->edict() );
				char temp[128];
				//Health: %%i2%%%%
				sprintf(temp, "1 %s\n2                 \n3\n4 %%i4\n5 / %%i5", STRING(pEntity->pev->classname));
				strcpy( sbuf1, temp );
				if (pEntity->pev->deadflag == DEAD_NO && pEntity->pev->max_health != 5)
					newSBarState[ SBAR_ID_TARGETHEALTH ] = fmin(fmax(0, 100 * (pEntity->pev->health / pEntity->pev->max_health)), 100);
				else
					newSBarState[ SBAR_ID_TARGETHEALTH ] = 0;
				newSBarState[ SBAR_ID_TARGETH ] = pEntity->pev->health;
				newSBarState[ SBAR_ID_TARGETMAX ] = pEntity->pev->max_health;
				m_flStatusBarDisappearDelay = gpGlobals->time + 4.0;
			}
		}
		else if ( m_flStatusBarDisappearDelay > gpGlobals->time )
		{
			// hold the values for a short amount of time after viewing the object
			newSBarState[ SBAR_ID_TARGETNAME ] = m_izSBarState[ SBAR_ID_TARGETNAME ];
			newSBarState[ SBAR_ID_TARGETHEALTH ] = m_izSBarState[ SBAR_ID_TARGETHEALTH ];
			newSBarState[ SBAR_ID_TARGETARMOR ] = m_izSBarState[ SBAR_ID_TARGETARMOR ];
			newSBarState[ SBAR_ID_TARGETH ] = m_izSBarState[ SBAR_ID_TARGETH ];
			newSBarState[ SBAR_ID_TARGETMAX ] = m_izSBarState[ SBAR_ID_TARGETMAX ];
		}
	}

	BOOL bForceResend = FALSE;

	if ( strcmp( sbuf0, m_SbarString0 ) )
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgStatusText, NULL, pev );
			WRITE_BYTE( 0 );
			WRITE_STRING( sbuf0 );
		MESSAGE_END();

		strcpy( m_SbarString0, sbuf0 );

		// make sure everything's resent
		bForceResend = TRUE;
	}

	if ( strcmp( sbuf1, m_SbarString1 ) )
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgStatusText, NULL, pev );
			WRITE_BYTE( 1 );
			WRITE_STRING( sbuf1 );
		MESSAGE_END();

		strcpy( m_SbarString1, sbuf1 );

		// make sure everything's resent
		bForceResend = TRUE;
	}

	// Check values and send if they don't match
	for (int i = 1; i < SBAR_END; i++)
	{
		if ( newSBarState[i] != m_izSBarState[i] || bForceResend )
		{
			MESSAGE_BEGIN( MSG_ONE, gmsgStatusValue, NULL, pev );
				WRITE_BYTE( i );
				WRITE_SHORT( newSBarState[i] );
			MESSAGE_END();

			m_izSBarState[i] = newSBarState[i];
		}
	}
}








#define CLIMB_SHAKE_FREQUENCY	22	// how many frames in between screen shakes when climbing
#define	MAX_CLIMB_SPEED			200	// fastest vertical climbing speed possible
#define	CLIMB_SPEED_DEC			15	// climbing deceleration rate
#define	CLIMB_PUNCH_X			-7  // how far to 'punch' client X axis when climbing
#define CLIMB_PUNCH_Z			7	// how far to 'punch' client Z axis when climbing

void CBasePlayer::PreThink(void)
{
	SyncMoveMutators();
	ApplyMoveMutatorButtons();

	int buttonsChanged = (m_afButtonLast ^ pev->button);	// These buttons have changed this frame
	
	// Debounced button codes for pressed/released
	// UNDONE: Do we need auto-repeat?
	m_afButtonPressed =  buttonsChanged & pev->button;		// The changed ones still down are "pressed"
	m_afButtonReleased = buttonsChanged & (~pev->button);	// The ones not down are "released"

	g_pGameRules->PlayerThink( this );

	if ( g_fGameOver )
		return;         // intermission or finale

	SyncGravityFlipMutator();

	UTIL_MakeVectors(pev->v_angle);             // is this still used?
	
	ItemPreFrame( );
	WaterMove();

	if ( g_pGameRules && g_pGameRules->FAllowFlashlight() )
		m_iHideHUD &= ~HIDEHUD_FLASHLIGHT;
	else
		m_iHideHUD |= HIDEHUD_FLASHLIGHT;


	// JOHN: checks if new client data (for HUD and view control) needs to be sent to the client
	UpdateClientData();
	
	CheckTimeBasedDamage();

	CheckSuitUpdate();

	// Observer Button Handling
	if ( IsObserver() )
	{
		Observer_HandleButtons();
		Observer_CheckTarget();
		Observer_CheckProperties();
		pev->impulse = 0;
		return;
	}

	if (pev->deadflag == DEAD_FAKING)
		return;
		
	if (pev->deadflag >= DEAD_DYING)
	{
		PlayerDeathThink();
		return;
	}

	if (g_pGameRules && g_pGameRules->CheckNelliaChoiceDangerKey(this))
		return;

	if ( g_pGameRules->MutatorEnabled(MUTATOR_STOMPONHEAD) && pev->gravity >= 0.9f )
	{
		pev->gravity = 0.70f;
	}

	// So the correct flags get sent to client asap.
	//
	if ( m_afPhysicsFlags & PFLAG_ONTRAIN )
		pev->flags |= FL_ONTRAIN;
	else 
		pev->flags &= ~FL_ONTRAIN;

	// Train speed control
	if ( m_afPhysicsFlags & PFLAG_ONTRAIN )
	{
		CBaseEntity *pTrain = CBaseEntity::Instance( pev->groundentity );
		float vel;
		
		if ( !pTrain )
		{
			TraceResult trainTrace;
			// Maybe this is on the other side of a level transition
			UTIL_TraceLine( pev->origin, pev->origin + Vector(0,0,-38), ignore_monsters, ENT(pev), &trainTrace );

			// HACKHACK - Just look for the func_tracktrain classname
			if ( trainTrace.flFraction != 1.0 && trainTrace.pHit )
			pTrain = CBaseEntity::Instance( trainTrace.pHit );


			if ( !pTrain || !(pTrain->ObjectCaps() & FCAP_DIRECTIONAL_USE) || !pTrain->OnControls(pev) )
			{
				//ALERT( at_error, "In train mode with no train!\n" );
				m_afPhysicsFlags &= ~PFLAG_ONTRAIN;
				m_iTrain = TRAIN_NEW|TRAIN_OFF;
				return;
			}
		}
		else if ( !FBitSet( pev->flags, FL_ONGROUND ) || FBitSet( pTrain->pev->spawnflags, SF_TRACKTRAIN_NOCONTROL ) || (pev->button & (IN_MOVELEFT|IN_MOVERIGHT) && pTrain->Classify() != CLASS_VEHICLE ))
		{
			// Turn off the train if you jump, strafe, or the train controls go dead
			m_afPhysicsFlags &= ~PFLAG_ONTRAIN;
			m_iTrain = TRAIN_NEW|TRAIN_OFF;
			return;
		}

		pev->velocity = g_vecZero;
		vel = 0;

		if ( pTrain->Classify() == CLASS_VEHICLE )
		{
			if ( pev->button & IN_FORWARD )
			{
				vel = 1;
				pTrain->Use( this, this, USE_SET, vel );
			}

			if ( pev->button & IN_BACK )
			{
				vel = -1;
				pTrain->Use( this, this, USE_SET, vel );
			}

			if ( pev->button & IN_MOVELEFT )
			{
				vel = 20;
				pTrain->Use( this, this, USE_SET, vel );
			}

			if ( pev->button & IN_MOVERIGHT )
			{
				vel = 30;
				pTrain->Use( this, this, USE_SET, vel );
			}
		}
		else
		{
			if ( m_afButtonPressed & IN_FORWARD )
			{
				vel = 1;
				pTrain->Use( this, this, USE_SET, (float)vel );
			}
			else if ( m_afButtonPressed & IN_BACK )
			{
				vel = -1;
				pTrain->Use( this, this, USE_SET, (float)vel );
			}

			if (vel)
			{
				m_iTrain = TrainSpeed(pTrain->pev->speed, pTrain->pev->impulse);
				m_iTrain |= TRAIN_ACTIVE|TRAIN_NEW;
			}
		}

	} else if (m_iTrain & TRAIN_ACTIVE)
		m_iTrain = TRAIN_NEW; // turn off train

	if (pev->button & IN_JUMP)
	{
		// If on a ladder, jump off the ladder
		// else Jump
		Jump();
	}


	// If trying to duck, already ducked, or in the process of ducking
	if ((pev->button & IN_DUCK) || FBitSet(pev->flags,FL_DUCKING) || (m_afPhysicsFlags & PFLAG_DUCKING) )
		Duck();

	if ( m_iMoveMutators & MV_FLY )
		m_flFallVelocity = 0;
	else if ( !FBitSet ( pev->flags, FL_ONGROUND ) )
	{
		m_flFallVelocity = IsGravityFlipped() ? pev->velocity.z : -pev->velocity.z;
	}

	// StudioFrameAdvance( );//!!!HACKHACK!!! Can't be hit by traceline when not animating?

	// Clear out ladder pointer
	m_hEnemy = NULL;

	if ( m_afPhysicsFlags & PFLAG_ONBARNACLE )
	{
		pev->velocity = g_vecZero;
	}

	if (m_fEffectTime == 0 && pev->rendermode == kRenderTransAlpha) {
		float amount = 0;
		if (m_pActiveItem)
		{
			float attacktime = ((CBasePlayerWeapon *)m_pActiveItem)->m_flNextPrimaryAttack + ((CBasePlayerWeapon *)m_pActiveItem)->m_flNextSecondaryAttack;
			amount = 200 + (attacktime * 200);
		}

		pev->renderamt = amount + 50;
	}

	if (m_fJumpHeight != atof(CVAR_GET_STRING("sv_jumpheight"))) {
		g_engfuncs.pfnSetPhysicsKeyValue(edict(), "jumpheight", CVAR_GET_STRING("sv_jumpheight"));
		m_fJumpHeight = atof(CVAR_GET_STRING("sv_jumpheight"));
	}

	if (m_iHoldingItem) {
		// Update coords
		if (pHeldItem != NULL) {
			UTIL_MakeVectors( pev->v_angle );
			UTIL_SetOrigin(pHeldItem->pev, GetGunPosition() + gpGlobals->v_forward * 48 + gpGlobals->v_up * -10);
			pHeldItem->pev->angles = pev->angles;
			pHeldItem->pev->velocity = pev->velocity;
		}

		// Changed weapon (a holstered player carries items with empty hands)
		if (!m_bHolstered && m_pLastItem != m_pActiveItem) {
			ALERT(at_aiconsole, "releasing item due to weapon change\n");
			ReleaseHeldItem(100);
		}

		BOOL redeploy = FALSE;

		// Grenade exploded
		if (pHeldItem != NULL && (pHeldItem->pev->effects & EF_NODRAW)) {
			ALERT(at_aiconsole, "releasing item as entity was no_draw\n");
			ReleaseHeldItem(100);
			redeploy = TRUE;
		}

		// Item is sub_fading
		if (pHeldItem != NULL && (pHeldItem->pev->rendermode == kRenderTransTexture && pHeldItem->pev->renderamt < 10)) {
			ALERT(at_aiconsole, "releasing item as its faded\n");
			ReleaseHeldItem(100);
			redeploy = TRUE;
		}

		// Redeploy weapon if any of above happened
		if (redeploy && m_pActiveItem && m_pActiveItem->m_pPlayer)
		{
			m_pActiveItem->Deploy();
		}
	}

	BOOL forceSlideMutator = g_pGameRules && g_pGameRules->MutatorEnabled(MUTATOR_SLIDE);

	if (m_iKeyboardAcrobatics && !forceSlideMutator)
		CalculateToSelacoSlide();

	if (!m_fSelacoHit)
		TraceHitOfSelacoSlide();

	if (!forceSlideMutator && m_fSelacoForced)
		EndSelacoSlide(TRUE);
	else
		EndSelacoSlide();

	if (forceSlideMutator)
		StartSelacoSlide(TRUE);

	if (m_iKeyboardAcrobatics)
		CalculateToFlip();

	TraceHitOfFlip();

	if (m_iAutoMelee)
		AutoMelee();

	ClimbingPhysics();

	//WallrunThink();

	if ( m_vecHitVelocity != g_vecZero )
	{
		pev->velocity = m_vecHitVelocity;
		m_vecHitVelocity = g_vecZero;
	}

	if (m_flProtectionHand && m_flProtectionHand < gpGlobals->time)
	{
		m_flProtectionHand = 0;
		m_EFlags &= ~EFLAG_PROTECT;
	}

	if (m_fTauntFullTime && m_fTauntFullTime <= gpGlobals->time)
	{
		m_EFlags &= ~EFLAG_TAUNT;

		if (pev->weaponmodel == 0)
		{
			if (m_pActiveItem)
				m_pActiveItem->DeployLowKey();
		}

		m_fTauntFullTime = 0;
	}

	if (m_flNextSantaSound && m_flNextSantaSound < gpGlobals->time)
	{
		switch (RANDOM_LONG(0,3))
		{
			case 0:
				EMIT_SOUND(ENT(pev), CHAN_VOICE, "hohoho.wav", 1, ATTN_NORM);
				break;
			case 1:
				EMIT_SOUND(ENT(pev), CHAN_VOICE, "sleighbell.wav", 1, ATTN_NORM);
				break;
			default:
				EMIT_SOUND(ENT(pev), CHAN_VOICE, "merrychristmas.wav", 1, ATTN_NORM);
		}
		m_flNextSantaSound = gpGlobals->time + RANDOM_FLOAT(10,15);
	}

	if (m_fBurnTime <= 0 && m_hFlameOwner != NULL)
		m_hFlameOwner = NULL;

	if ((m_fBurnTime > 0 && nextburntime <= gpGlobals->time)
		|| (g_pGameRules->IsChilldemic() && !strcmp(m_szTeamName, "skeletons")) )
	{
		PlayerBurn();
		nextburntime = gpGlobals->time + 0.1;
	}

	if (m_fBurnTime <= 0 && m_bPlayerOnFire == 1)
	{
		m_bPlayerOnFire = 0;
		
		MESSAGE_BEGIN( MSG_ALL, gmsgFlameMsg );
			WRITE_SHORT( entindex() );
			WRITE_BYTE( 0 );
		MESSAGE_END();
	
		m_hFlameOwner = NULL;
	}

	if (m_fNextScreamSound < gpGlobals->time && pev->velocity.z < -800)
	{
		EMIT_SOUND(ENT(pev), CHAN_VOICE, "scientist/scream1.wav", 1, ATTN_NORM);
		m_fNextScreamSound = gpGlobals->time + 10.0;
	}

	if (m_fKickEndTime && m_fKickEndTime < gpGlobals->time)
	{
		// Holstered kicks run on a proxy weapon; always clear the kick so
		// EFLAG_PLAYERKICK cannot stick when no weapon is left to end it.
		CBasePlayerWeapon *pHands = GetOffhandWeapon();
		if (pHands)
			pHands->EndKick();
		else
			m_EFlags &= ~EFLAG_PLAYERKICK;
		m_fKickEndTime = 0;
	}

	// The punch ends here, not in a weapon think: reloads and weapon switches
	// reset weapon thinks, which left EFLAG_PUNCH stuck (client looped the punch).
	if (m_fPunchEndTime && m_fPunchEndTime < gpGlobals->time)
	{
		CBaseEntity *pPunch = m_hPunchItem;
		CBasePlayerWeapon *pWeapon = NULL;
		if (pPunch)
		{
			CBasePlayerItem *pItem = (CBasePlayerItem *)pPunch;
			if (pItem->m_pPlayer == this)
				pWeapon = (CBasePlayerWeapon *)pItem->GetWeaponPtr();
		}

		m_fPunchEndTime = 0;
		if (pWeapon)
			pWeapon->EndPunch();
		m_EFlags &= ~EFLAG_PUNCH;
		m_hPunchItem = NULL;
	}

	// Backstop: the weapon running a punch was freed before EndPunch could fire.
	if (FBitSet(m_EFlags, EFLAG_PUNCH) && m_hPunchItem == NULL)
		m_EFlags &= ~EFLAG_PUNCH;

	if (m_fOffhandTime && m_fOffhandTime < gpGlobals->time &&
		(FBitSet(m_EFlags, EFLAG_THROW) || FBitSet(m_EFlags, EFLAG_GRENADE)))
	{
		m_EFlags &= ~EFLAG_THROW & ~EFLAG_GRENADE;
		m_fOffhandTime = 0;
	}

	if (m_fTauntTime && m_fTauntTime < gpGlobals->time)
	{
		Taunt();
		m_fTauntTime = 0;
	}

	if (m_fCelebrateTime && IsAlive() && !IsSpectator() && 
		m_fCelebrateTime < gpGlobals->time)
	{
		m_fCelebrateTime = 0;

		if (!FBitSet(pev->flags, FL_FAKECLIENT))
		{
			// Trophy icon and camera work to show off the winner!
			MESSAGE_BEGIN(MSG_ONE, gmsgStatusIcon, NULL, edict());
				WRITE_BYTE(0);
				WRITE_STRING("cam_winner");
			MESSAGE_END();
		}
	}

	if (m_fCreditsTime && m_fCreditsTime < gpGlobals->time)
	{
		if (m_iCreditMode == 1)
		{
			MESSAGE_BEGIN( MSG_ONE, gmsgShowGameTitle, NULL, pev );
				WRITE_BYTE( 0 );
			MESSAGE_END();
			m_fCreditsTime = gpGlobals->time + 6;
			m_iCreditMode = 2;
		}
		else if (m_iCreditMode == 2)
		{
			UTIL_ShowMessage( "END1", this );
			m_fCreditsTime = gpGlobals->time + 6;
			m_iCreditMode = 3;
		}
		else if (m_iCreditMode == 3)
		{
			UTIL_ShowMessage( "END2", this );
			m_fCreditsTime = gpGlobals->time + 6;
			m_iCreditMode = 4;
		}
		else if (m_iCreditMode == 4)
		{
			UTIL_ShowMessage( "END3", this );
			m_fCreditsTime = gpGlobals->time + 6;
			m_iCreditMode = 5;
		}
		else if (m_iCreditMode == 5)
		{
			UTIL_ShowMessage( "END4", this );
			m_fCreditsTime = gpGlobals->time + 6;
			m_iCreditMode = 1;
		}
	}
}
/* Time based Damage works as follows: 
	1) There are several types of timebased damage:

		#define DMG_PARALYZE		(1 << 14)	// slows affected creature down
		#define DMG_NERVEGAS		(1 << 15)	// nerve toxins, very bad
		#define DMG_POISON			(1 << 16)	// blood poisioning
		#define DMG_RADIATION		(1 << 17)	// radiation exposure
		#define DMG_DROWNRECOVER	(1 << 18)	// drown recovery
		#define DMG_ACID			(1 << 19)	// toxic chemicals or acid burns
		#define DMG_SLOWBURN		(1 << 20)	// in an oven
		#define DMG_SLOWFREEZE		(1 << 21)	// in a subzero freezer

	2) A new hit inflicting tbd restarts the tbd counter - each monster has an 8bit counter,
		per damage type. The counter is decremented every second, so the maximum time 
		an effect will last is 255/60 = 4.25 minutes.  Of course, staying within the radius
		of a damaging effect like fire, nervegas, radiation will continually reset the counter to max.

	3) Every second that a tbd counter is running, the player takes damage.  The damage
		is determined by the type of tdb.  
			Paralyze		- 1/2 movement rate, 30 second duration.
			Nervegas		- 5 points per second, 16 second duration = 80 points max dose.
			Poison			- 2 points per second, 25 second duration = 50 points max dose.
			Radiation		- 1 point per second, 50 second duration = 50 points max dose.
			Drown			- 5 points per second, 2 second duration.
			Acid/Chemical	- 5 points per second, 10 second duration = 50 points max.
			Burn			- 10 points per second, 2 second duration.
			Freeze			- 3 points per second, 10 second duration = 30 points max.

	4) Certain actions or countermeasures counteract the damaging effects of tbds:

		Armor/Heater/Cooler - Chemical(acid),burn, freeze all do damage to armor power, then to body
							- recharged by suit recharger
		Air In Lungs		- drowning damage is done to air in lungs first, then to body
							- recharged by poking head out of water
							- 10 seconds if swiming fast
		Air In SCUBA		- drowning damage is done to air in tanks first, then to body
							- 2 minutes in tanks. Need new tank once empty.
		Radiation Syringe	- Each syringe full provides protection vs one radiation dosage
		Antitoxin Syringe	- Each syringe full provides protection vs one poisoning (nervegas or poison).
		Health kit			- Immediate stop to acid/chemical, fire or freeze damage.
		Radiation Shower	- Immediate stop to radiation damage, acid/chemical or fire damage.
		
	
*/

// If player is taking time based damage, continue doing damage to player -
// this simulates the effect of being poisoned, gassed, dosed with radiation etc -
// anything that continues to do damage even after the initial contact stops.
// Update all time based damage counters, and shut off any that are done.

// The m_bitsDamageType bit MUST be set if any damage is to be taken.
// This routine will detect the initial on value of the m_bitsDamageType
// and init the appropriate counter.  Only processes damage every second.

//#define PARALYZE_DURATION	30		// number of 2 second intervals to take damage
//#define PARALYZE_DAMAGE		0.0		// damage to take each 2 second interval

//#define NERVEGAS_DURATION	16
//#define NERVEGAS_DAMAGE		5.0

//#define POISON_DURATION		25
//#define POISON_DAMAGE		2.0

//#define RADIATION_DURATION	50
//#define RADIATION_DAMAGE	1.0

//#define ACID_DURATION		10
//#define ACID_DAMAGE			5.0

//#define SLOWBURN_DURATION	2
//#define SLOWBURN_DAMAGE		1.0

//#define SLOWFREEZE_DURATION	1.0
//#define SLOWFREEZE_DAMAGE	3.0

/* */


void CBasePlayer::CheckTimeBasedDamage() 
{
	int i;
	BYTE bDuration = 0;

	static float gtbdPrev = 0.0;

	if (!(m_bitsDamageType & DMG_TIMEBASED))
		return;

	// only check for time based damage approx. every 2 seconds
	if (fabs(gpGlobals->time - m_tbdPrev) < 2.0)
		return;
	
	m_tbdPrev = gpGlobals->time;

	for (i = 0; i < CDMG_TIMEBASED; i++)
	{
		// make sure bit is set for damage type
		if (m_bitsDamageType & (DMG_PARALYZE << i))
		{
			switch (i)
			{
			case itbd_Paralyze:
				// UNDONE - flag movement as half-speed
				bDuration = PARALYZE_DURATION;
				break;
			case itbd_NerveGas:
//				TakeDamage(pev, pev, NERVEGAS_DAMAGE, DMG_GENERIC);	
				bDuration = NERVEGAS_DURATION;
				break;
			case itbd_Poison:
				TakeDamage(pev, pev, POISON_DAMAGE, DMG_GENERIC);
				bDuration = POISON_DURATION;
				break;
			case itbd_Radiation:
//				TakeDamage(pev, pev, RADIATION_DAMAGE, DMG_GENERIC);
				bDuration = RADIATION_DURATION;
				break;
			case itbd_DrownRecover:
				// NOTE: this hack is actually used to RESTORE health
				// after the player has been drowning and finally takes a breath
				if (m_idrowndmg > m_idrownrestored)
				{
					int idif = fmin(m_idrowndmg - m_idrownrestored, 10);

					TakeHealth(idif, DMG_GENERIC);
					m_idrownrestored += idif;
				}
				bDuration = 4;	// get up to 5*10 = 50 points back
				break;
			case itbd_Acid:
//				TakeDamage(pev, pev, ACID_DAMAGE, DMG_GENERIC);
				bDuration = ACID_DURATION;
				break;
			case itbd_SlowBurn:
//				TakeDamage(pev, pev, SLOWBURN_DAMAGE, DMG_GENERIC);
				bDuration = SLOWBURN_DURATION;
				break;
			case itbd_SlowFreeze:
//				TakeDamage(pev, pev, SLOWFREEZE_DAMAGE, DMG_GENERIC);
				bDuration = SLOWFREEZE_DURATION;
				break;
			default:
				bDuration = 0;
			}

			if (m_rgbTimeBasedDamage[i])
			{
				// use up an antitoxin on poison or nervegas after a few seconds of damage					
				if (((i == itbd_NerveGas) && (m_rgbTimeBasedDamage[i] < NERVEGAS_DURATION)) ||
					((i == itbd_Poison)   && (m_rgbTimeBasedDamage[i] < POISON_DURATION)))
				{
					if (m_rgItems[ITEM_ANTIDOTE])
					{
						m_rgbTimeBasedDamage[i] = 0;
						m_rgItems[ITEM_ANTIDOTE]--;
						SetSuitUpdate("!HEV_HEAL4", FALSE, SUIT_REPEAT_OK);
					}
				}


				// decrement damage duration, detect when done.
				if (!m_rgbTimeBasedDamage[i] || --m_rgbTimeBasedDamage[i] == 0)
				{
					m_rgbTimeBasedDamage[i] = 0;
					// if we're done, clear damage bits
					m_bitsDamageType &= ~(DMG_PARALYZE << i);	
				}
			}
			else
				// first time taking this damage type - init damage duration
				m_rgbTimeBasedDamage[i] = bDuration;
		}
	}
}

/*
THE POWER SUIT

The Suit provides 3 main functions: Protection, Notification and Augmentation. 
Some functions are automatic, some require power. 
The player gets the suit shortly after getting off the train in C1A0 and it stays
with him for the entire game.

Protection

	Heat/Cold
		When the player enters a hot/cold area, the heating/cooling indicator on the suit 
		will come on and the battery will drain while the player stays in the area. 
		After the battery is dead, the player starts to take damage. 
		This feature is built into the suit and is automatically engaged.
	Radiation Syringe
		This will cause the player to be immune from the effects of radiation for N seconds. Single use item.
	Anti-Toxin Syringe
		This will cure the player from being poisoned. Single use item.
	Health
		Small (1st aid kits, food, etc.)
		Large (boxes on walls)
	Armor
		The armor works using energy to create a protective field that deflects a
		percentage of damage projectile and explosive attacks. After the armor has been deployed,
		it will attempt to recharge itself to full capacity with the energy reserves from the battery.
		It takes the armor N seconds to fully charge. 

Notification (via the HUD)

x	Health
x	Ammo  
x	Automatic Health Care
		Notifies the player when automatic healing has been engaged. 
x	Geiger counter
		Classic Geiger counter sound and status bar at top of HUD 
		alerts player to dangerous levels of radiation. This is not visible when radiation levels are normal.
x	Poison
	Armor
		Displays the current level of armor. 

Augmentation 

	Reanimation (w/adrenaline)
		Causes the player to come back to life after he has been dead for 3 seconds. 
		Will not work if player was gibbed. Single use.
	Long Jump
		Used by hitting the ??? key(s). Caused the player to further than normal.
	SCUBA	
		Used automatically after picked up and after player enters the water. 
		Works for N seconds. Single use.	
	
Things powered by the battery

	Armor		
		Uses N watts for every M units of damage.
	Heat/Cool	
		Uses N watts for every second in hot/cold area.
	Long Jump	
		Uses N watts for every jump.
	Alien Cloak	
		Uses N watts for each use. Each use lasts M seconds.
	Alien Shield	
		Augments armor. Reduces Armor drain by one half
 
*/

// if in range of radiation source, ping geiger counter

#define GEIGERDELAY 0.25

void CBasePlayer :: UpdateGeigerCounter( void )
{
	BYTE range;

	// delay per update ie: don't flood net with these msgs
	if (gpGlobals->time < m_flgeigerDelay)
		return;

	m_flgeigerDelay = gpGlobals->time + GEIGERDELAY;
		
	// send range to radition source to client

	range = (BYTE) (m_flgeigerRange / 4);

	if (range != m_igeigerRangePrev)
	{
		m_igeigerRangePrev = range;

		MESSAGE_BEGIN( MSG_ONE, gmsgGeigerRange, NULL, pev );
			WRITE_BYTE( range );
		MESSAGE_END();
	}

	// reset counter and semaphore
	if (!RANDOM_LONG(0,3))
		m_flgeigerRange = 1000;

}

/*
================
CheckSuitUpdate

Play suit update if it's time
================
*/

#define SUITUPDATETIME	3.5
#define SUITFIRSTUPDATETIME 0.1

void CBasePlayer::CheckSuitUpdate()
{
	int i;
	int isentence = 0;
	int isearch = m_iSuitPlayNext;
	
	// Ignore suit updates if no suit
	if ( !(pev->weapons & (1<<WEAPON_SUIT)) )
		return;

	// if in range of radiation source, ping geiger counter
	UpdateGeigerCounter();

	if ( g_pGameRules->IsMultiplayer() )
	{
		// don't bother updating HEV voice in multiplayer.
		return;
	}

	if ( gpGlobals->time >= m_flSuitUpdate && m_flSuitUpdate > 0)
	{
		// play a sentence off of the end of the queue
		for (i = 0; i < CSUITPLAYLIST; i++)
			{
			if (isentence = m_rgSuitPlayList[isearch])
				break;
			
			if (++isearch == CSUITPLAYLIST)
				isearch = 0;
			}

		if (isentence)
		{
			m_rgSuitPlayList[isearch] = 0;
			if (isentence > 0)
			{
				// play sentence number

				char sentence[CBSENTENCENAME_MAX+1];
				strcpy(sentence, "!");
				strcat(sentence, gszallsentencenames[isentence]);
				EMIT_SOUND_SUIT(ENT(pev), sentence);
			}
			else
			{
				// play sentence group
				EMIT_GROUPID_SUIT(ENT(pev), -isentence);
			}
		m_flSuitUpdate = gpGlobals->time + SUITUPDATETIME;
		}
		else
			// queue is empty, don't check 
			m_flSuitUpdate = 0;
	}
}
 
// add sentence to suit playlist queue. if fgroup is true, then
// name is a sentence group (HEV_AA), otherwise name is a specific
// sentence name ie: !HEV_AA0.  If iNoRepeat is specified in
// seconds, then we won't repeat playback of this word or sentence
// for at least that number of seconds.

void CBasePlayer::SetSuitUpdate(char *name, int fgroup, int iNoRepeatTime)
{
	int i;
	int isentence;
	int iempty = -1;
	
	
	// Ignore suit updates if no suit
	if ( !(pev->weapons & (1<<WEAPON_SUIT)) )
		return;

	if ( g_pGameRules->IsMultiplayer() )
	{
		// due to static channel design, etc. We don't play HEV sounds in multiplayer right now.
		return;
	}

	// if name == NULL, then clear out the queue

	if (!name)
	{
		for (i = 0; i < CSUITPLAYLIST; i++)
			m_rgSuitPlayList[i] = 0;
		return;
	}
	// get sentence or group number
	if (!fgroup)
	{
		isentence = SENTENCEG_Lookup(name, NULL);
		if (isentence < 0)
			return;
	}
	else
		// mark group number as negative
		isentence = -SENTENCEG_GetIndex(name);

	// check norepeat list - this list lets us cancel
	// the playback of words or sentences that have already
	// been played within a certain time.

	for (i = 0; i < CSUITNOREPEAT; i++)
	{
		if (isentence == m_rgiSuitNoRepeat[i])
			{
			// this sentence or group is already in 
			// the norepeat list

			if (m_rgflSuitNoRepeatTime[i] < gpGlobals->time)
				{
				// norepeat time has expired, clear it out
				m_rgiSuitNoRepeat[i] = 0;
				m_rgflSuitNoRepeatTime[i] = 0.0;
				iempty = i;
				break;
				}
			else
				{
				// don't play, still marked as norepeat
				return;
				}
			}
		// keep track of empty slot
		if (!m_rgiSuitNoRepeat[i])
			iempty = i;
	}

	// sentence is not in norepeat list, save if norepeat time was given

	if (iNoRepeatTime)
	{
		if (iempty < 0)
			iempty = RANDOM_LONG(0, CSUITNOREPEAT-1); // pick random slot to take over
		m_rgiSuitNoRepeat[iempty] = isentence;
		m_rgflSuitNoRepeatTime[iempty] = iNoRepeatTime + gpGlobals->time;
	}

	// find empty spot in queue, or overwrite last spot
	
	m_rgSuitPlayList[m_iSuitPlayNext++] = isentence;
	if (m_iSuitPlayNext == CSUITPLAYLIST)
		m_iSuitPlayNext = 0;

	if (m_flSuitUpdate <= gpGlobals->time)
	{
		if (m_flSuitUpdate == 0)
			// play queue is empty, don't delay too long before playback
			m_flSuitUpdate = gpGlobals->time + SUITFIRSTUPDATETIME;
		else 
			m_flSuitUpdate = gpGlobals->time + SUITUPDATETIME; 
	}

}

/*
================
CheckPowerups

Check for turning off powerups

GLOBALS ASSUMED SET:  g_ulModelIndexPlayer
================
*/
	static void
CheckPowerups(entvars_t *pev)
{
	if (pev->health <= 0)
		return;

	pev->modelindex = g_ulModelIndexPlayer;    // don't use eyes
}


//=========================================================
// UpdatePlayerSound - updates the position of the player's
// reserved sound slot in the sound list.
//=========================================================
void CBasePlayer :: UpdatePlayerSound ( void )
{
	int iBodyVolume;
	int iVolume;
	CSound *pSound;

	pSound = CSoundEnt::SoundPointerForIndex( CSoundEnt :: ClientSoundIndex( edict() ) );

	if ( !pSound )
	{
		ALERT ( at_console, "Client lost reserved sound!\n" );
		return;
	}

	pSound->m_iType = bits_SOUND_NONE;

	// now calculate the best target volume for the sound. If the player's weapon
	// is louder than his body/movement, use the weapon volume, else, use the body volume.
	
	if ( FBitSet ( pev->flags, FL_ONGROUND ) )
	{	
		iBodyVolume = pev->velocity.Length(); 

		// clamp the noise that can be made by the body, in case a push trigger,
		// weapon recoil, or anything shoves the player abnormally fast. 
		if ( iBodyVolume > 512 )
		{
			iBodyVolume = 512;
		}
	}
	else
	{
		iBodyVolume = 0;
	}

	if ( pev->button & IN_JUMP )
	{
		iBodyVolume += 100;
	}

// convert player move speed and actions into sound audible by monsters.
	if ( m_iWeaponVolume > iBodyVolume )
	{
		m_iTargetVolume = m_iWeaponVolume;

		// OR in the bits for COMBAT sound if the weapon is being louder than the player. 
		pSound->m_iType |= bits_SOUND_COMBAT;
	}
	else
	{
		m_iTargetVolume = iBodyVolume;
	}

	// decay weapon volume over time so bits_SOUND_COMBAT stays set for a while
	m_iWeaponVolume -= 250 * gpGlobals->frametime;
	if ( m_iWeaponVolume < 0 )
	{
		iVolume = 0;
	}


	// if target volume is greater than the player sound's current volume, we paste the new volume in 
	// immediately. If target is less than the current volume, current volume is not set immediately to the
	// lower volume, rather works itself towards target volume over time. This gives monsters a much better chance
	// to hear a sound, especially if they don't listen every frame.
	iVolume = pSound->m_iVolume;

	if ( m_iTargetVolume > iVolume )
	{
		iVolume = m_iTargetVolume;
	}
	else if ( iVolume > m_iTargetVolume )
	{
		iVolume -= 250 * gpGlobals->frametime;

		if ( iVolume < m_iTargetVolume )
		{
			iVolume = 0;
		}
	}

	if ( m_fNoPlayerSound )
	{
		// debugging flag, lets players move around and shoot without monsters hearing.
		iVolume = 0;
	}

	if ( gpGlobals->time > m_flStopExtraSoundTime )
	{
		// since the extra sound that a weapon emits only lasts for one client frame, we keep that sound around for a server frame or two 
		// after actual emission to make sure it gets heard.
		m_iExtraSoundTypes = 0;
	}

	if ( pSound )
	{
		pSound->m_vecOrigin = pev->origin;
		pSound->m_iType |= ( bits_SOUND_PLAYER | m_iExtraSoundTypes );
		pSound->m_iVolume = iVolume;
	}

	// keep track of virtual muzzle flash
	m_iWeaponFlash -= 256 * gpGlobals->frametime;
	if (m_iWeaponFlash < 0)
		m_iWeaponFlash = 0;

	//UTIL_MakeVectors ( pev->angles );
	//gpGlobals->v_forward.z = 0;

	// Below are a couple of useful little bits that make it easier to determine just how much noise the 
	// player is making. 
	// UTIL_ParticleEffect ( pev->origin + gpGlobals->v_forward * iVolume, g_vecZero, 255, 25 );
	//ALERT ( at_console, "%d/%d\n", iVolume, m_iTargetVolume );
}


// Head stomp mechanic:
// - In Shidden: preserve the original dealter -> smelter stomp behavior.
// - With stomponhead mutator: any active player can stomp any active player.
void CBasePlayer::CheckHeadStomp( void )
{
	const BOOL isShidden = g_pGameRules->IsShidden();
	const BOOL isStompOnHead = g_pGameRules->MutatorEnabled(MUTATOR_STOMPONHEAD);

	if ( !isShidden && !isStompOnHead )
		return;

	if ( isShidden && !isStompOnHead && pev->fuser4 <= 0 )
		return;

	if ( isStompOnHead && (IsSpectator() || !IsAlive()) )
		return;

	// Keep the Shidden threshold so stomp timing/feel is consistent.
	if ( m_flFallVelocity < 200.0f )
		return;

	CBaseEntity *pEntity = NULL;
	while ( ( pEntity = UTIL_FindEntityInSphere( pEntity, pev->origin, 48 ) ) != NULL )
	{
		if ( !pEntity->IsPlayer() )
			continue;

		CBasePlayer *pVictim = (CBasePlayer *)pEntity;

		if ( pVictim == this )
			continue;

		if ( !pVictim->IsAlive() || pVictim->IsSpectator() || pVictim->HasDisconnected )
			continue;

		// In vanilla Shidden, only smelters are valid stomp targets.
		if ( !isStompOnHead )
		{
			if ( !pVictim->IsInArena )
				continue;

			if ( pVictim->pev->fuser4 != 0 )
				continue;
		}

		// Player origins sit at the base of the hull; allow +36 units to hit head-level landings.
		if ( pVictim->pev->origin.z > pev->origin.z + 36 )
			continue;

		const float flVictimHealthBefore = pVictim->pev->health;

		pVictim->pev->health = 0;
		pVictim->Killed( pev, GIB_ALWAYS );

		// Another mutator (e.g. headshot) may veto the kill and keep the victim alive.
		if ( pVictim->IsAlive() )
		{
			pVictim->pev->health = flVictimHealthBefore;
			continue;
		}

		UTIL_ClientPrintAll( HUD_PRINTTALK,
			"#CI_Stomped", isStompOnHead ? "[StompOnHead]" : "[Shidden]", STRING( pev->netname ), STRING( pVictim->pev->netname ) );

		MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, pVictim->pev->origin );
			WRITE_BYTE( TE_SMOKE );
			WRITE_COORD( pVictim->pev->origin.x );
			WRITE_COORD( pVictim->pev->origin.y );
			WRITE_COORD( pVictim->pev->origin.z );
			WRITE_SHORT( g_sModelIndexFartSmoke );
			WRITE_BYTE( 48 ); // scale * 10
			WRITE_BYTE( 4 ); // framerate
		MESSAGE_END();

		// Small bounce so stomper does not clip into victim/floor stack.
		pev->velocity.z = 250;
	}
}

void CBasePlayer::PostThink()
{
	if ( g_fGameOver )
		goto pt_end;         // intermission or finale

	if (!IsAlive())
		goto pt_end;

	// vvvvvv: keep hitboxes upside down with the model while on the ceiling
	if ( IsGravityFlipped() )
		pev->angles.z = 180;
	else if ( m_fGravityFlipAllowed && IsRolledOver( pev->angles.z ) )
		pev->angles.z = 0;

	// Handle Tank controlling
	if ( m_pTank != NULL )
	{ // if they've moved too far from the gun,  or selected a weapon, unuse the gun
		if ( m_pTank->OnControls( pev ) && !pev->weaponmodel )
		{  
			m_pTank->Use( this, this, USE_SET, 2 );	// try fire the gun
		}
		else
		{  // they've moved off the platform
			m_pTank->Use( this, this, USE_OFF, 0 );
			m_pTank = NULL;
		}
	}

// do weapon stuff
	ItemPostFrame( );

// check to see if player landed hard enough to make a sound
// falling farther than half of the maximum safe distance, but not as far a max safe distance will
// play a bootscrape sound, and no damage will be inflicted. Fallling a distance shorter than half
// of maximum safe distance will make no sound. Falling farther than max safe distance will play a 
// fallpain sound, and damage will be inflicted based on how far the player fell

	if ( (FBitSet(pev->flags, FL_ONGROUND)) && (pev->health > 0) && m_flFallVelocity >= PLAYER_FALL_PUNCH_THRESHHOLD )
	{
		// ALERT ( at_console, "%f\n", m_flFallVelocity );

		if (pev->watertype == CONTENT_WATER)
		{
			// Did he hit the world or a non-moving entity?
			// BUG - this happens all the time in water, especially when 
			// BUG - water has current force
			// if ( !pev->groundentity || VARS(pev->groundentity)->velocity.z == 0 )
				// EMIT_SOUND(ENT(pev), CHAN_BODY, "player/pl_wade1.wav", 1, ATTN_NORM);
		}
		else if ( m_flFallVelocity > PLAYER_MAX_SAFE_FALL_SPEED && !m_fGravityFlipAllowed && !m_fGravityFlipFallGrace && !m_fFlyFallGrace )
		{// after this point, we start doing damage
			
			float flFallDamage = g_pGameRules->FlPlayerFallDamage( this );

			if ( flFallDamage > pev->health )
			{//splat
				// note: play on item channel because we play footstep landing on body channel
				EMIT_SOUND(ENT(pev), CHAN_ITEM, "common/bodysplat.wav", 1, ATTN_NORM);
			}

			if ( flFallDamage > 0 )
			{
				TakeDamage(VARS(eoNullEntity), VARS(eoNullEntity), flFallDamage, DMG_FALL ); 
				pev->punchangle.x = 0;
			}
		}

		if ( IsAlive() )
		{
			SetAnimation( PLAYER_WALK );
		}
    }

	if (FBitSet(pev->flags, FL_ONGROUND))
	{		
		if (m_flFallVelocity > 64 && !g_pGameRules->IsMultiplayer())
		{
			CSoundEnt::InsertSound ( bits_SOUND_PLAYER, pev->origin, m_flFallVelocity, 0.2 );
			// ALERT( at_console, "fall %f\n", m_flFallVelocity );
		}
		CheckHeadStomp();
		m_flFallVelocity = 0;
		m_fGravityFlipFallGrace = FALSE;
		m_fFlyFallGrace = FALSE;
	}

	// select the proper animation for the player character	
	if ( IsAlive() )
	{
		if (!pev->velocity.x && !pev->velocity.y)
			SetAnimation( PLAYER_IDLE );
		else if ((pev->velocity.x || pev->velocity.y) && (FBitSet(pev->flags, FL_ONGROUND)))
			SetAnimation( PLAYER_WALK );
		else if (pev->waterlevel > 1)
			SetAnimation( PLAYER_WALK );
	}

	StudioFrameAdvance( );
	CheckPowerups(pev);

	UpdatePlayerSound();
	HandleSharedRuneAndRegenThink( this );

	if (g_pGameRules && g_pGameRules->MutatorEnabled(MUTATOR_SLEEPY) &&
		!FBitSet(pev->flags, FL_FAKECLIENT) && !IsSpectator() &&
		pev->deadflag == DEAD_NO && m_flSleepyTime <= gpGlobals->time)
	{
		UTIL_ScreenFade(this, Vector(0, 0, 0), 1.75f, 0.1f, 255, FFADE_IN);
		m_flSleepyTime = gpGlobals->time + SLEEPY_TIME;
	}

	if (g_pGameRules && g_pGameRules->MutatorEnabled(MUTATOR_FLOORISLAVA) &&
		IsAlive() && !IsSpectator() && m_flFloorIsLavaTime <= gpGlobals->time &&
		IsTouchingFloorIsLavaSurface(this))
	{
		m_flFloorIsLavaTime = gpGlobals->time + FLOOR_IS_LAVA_INTERVAL_SECONDS;
		m_fBurnTime = fmin(10.0f, fmax(m_fBurnTime, FLOOR_IS_LAVA_MIN_BURN_SECONDS) + FLOOR_IS_LAVA_BURN_SECONDS);
		if (m_hFlameOwner == NULL)
			m_hFlameOwner = this;
	}

	if (g_pGameRules && g_pGameRules->MutatorEnabled(MUTATOR_WATERHURT) &&
		IsAlive() && !IsSpectator() && pev->waterlevel > 0 &&
		(pev->watertype == CONTENT_WATER || (pev->watertype <= -9 && pev->watertype >= -14)))
	{
		pev->health = 0;
		Killed(VARS(eoNullEntity), GIB_ALWAYS);
		return;
	}

	// Check for sky texture touch mutator (skyhook)
	if (g_pGameRules && g_pGameRules->MutatorEnabled(MUTATOR_SKYHOOK) && m_TextureTouchTime <= gpGlobals->time)
	{
		// Trace from player position in multiple directions
		TraceResult tr;
		Vector vecSrc = pev->origin + pev->view_ofs;
		edict_t *pWorld = g_engfuncs.pfnPEntityOfEntIndex(0);

		m_TextureTouchTime = gpGlobals->time + 1.0;
		
		// Check forward direction (where player is looking/moving)
		UTIL_MakeVectors(pev->v_angle);
		Vector vecEnd = vecSrc + (gpGlobals->v_forward * 96);
		
		UTIL_TraceLine(vecSrc, vecEnd, ignore_monsters, ENT(pev), &tr);
		
		// Check if we hit a solid surface and it's sky texture
		if (tr.flFraction < 1.0)
		{
			edict_t *pEntity = pWorld;
			if (tr.pHit)
				pEntity = tr.pHit;
			const char *pTextureName = TRACE_TEXTURE(pEntity, vecSrc, vecEnd);
			
			if (pTextureName && stricmp(pTextureName, "sky") == 0)
			{
				// Kill the player instantly
				pev->health = 0;
				Killed(VARS(eoNullEntity), GIB_ALWAYS);
				return;
			}
		}
		
		// Also check upward direction
		vecEnd = vecSrc + Vector(0, 0, 96);
		UTIL_TraceLine(vecSrc, vecEnd, ignore_monsters, ENT(pev), &tr);
		
		if (tr.flFraction < 1.0)
		{
			edict_t *pEntity = pWorld;
			if (tr.pHit)
				pEntity = tr.pHit;
			const char *pTextureName = TRACE_TEXTURE(pEntity, vecSrc, vecEnd);
			
			if (pTextureName && stricmp(pTextureName, "sky") == 0)
			{
				pev->health = 0;
				Killed(VARS(eoNullEntity), GIB_ALWAYS);
				return;
			}
		}
	}

	FreezeThink();

	// FL_FROZEN with neither an ice freeze nor EnableControl(FALSE) behind it is stale; drop it so the player isn't glued in place
	if ( !m_fFrozen && !m_bControlFrozen && FBitSet( pev->flags, FL_FROZEN ) )
		ClearBits( pev->flags, FL_FROZEN );

pt_end:
#if defined( CLIENT_WEAPONS )
		// Decay timers on weapons
	// go through all of the weapons and make a list of the ones to pack
	for ( int i = 0 ; i < MAX_ITEM_TYPES ; i++ )
	{
		if ( m_rgpPlayerItems[ i ] && m_rgpPlayerItems[ i ]->m_pPlayer == this )
		{
			CBasePlayerItem *pPlayerItem = m_rgpPlayerItems[ i ];

			while ( pPlayerItem && pPlayerItem->m_pPlayer == this )
			{
				CBasePlayerWeapon *gun;

				gun = (CBasePlayerWeapon *)pPlayerItem->GetWeaponPtr();
				
				if ( gun && gun->UseDecrement() )
				{
					gun->m_flNextPrimaryAttack		= fmax( gun->m_flNextPrimaryAttack - gpGlobals->frametime, -1.0 );
					gun->m_flNextSecondaryAttack	= fmax( gun->m_flNextSecondaryAttack - gpGlobals->frametime, -0.001 );

					if ( gun->m_flTimeWeaponIdle != 1000 )
					{
						gun->m_flTimeWeaponIdle		= fmax( gun->m_flTimeWeaponIdle - gpGlobals->frametime, -0.001 );
					}

					if ( gun->pev->fuser1 != 1000 )
					{
						gun->pev->fuser1	= fmax( gun->pev->fuser1 - gpGlobals->frametime, -0.001 );
					}

					// Only decrement if not flagged as NO_DECREMENT
//					if ( gun->m_flPumpTime != 1000 )
				//	{
				//		gun->m_flPumpTime	= fmax( gun->m_flPumpTime - gpGlobals->frametime, -0.001 );
				//	}
					
				}

				pPlayerItem = pPlayerItem->m_pNext;
			}
		}
	}

	m_flNextAttack -= gpGlobals->frametime;
	if ( m_flNextAttack < -0.001 )
		m_flNextAttack = -0.001;
	
	if ( m_flNextAmmoBurn != 1000 )
	{
		m_flNextAmmoBurn -= gpGlobals->frametime;
		
		if ( m_flNextAmmoBurn < -0.001 )
			m_flNextAmmoBurn = -0.001;
	}

	if ( m_flAmmoStartCharge != 1000 )
	{
		m_flAmmoStartCharge -= gpGlobals->frametime;
		
		if ( m_flAmmoStartCharge < -0.001 )
			m_flAmmoStartCharge = -0.001;
	}
#endif

	// Track button info so we can detect 'pressed' and 'released' buttons next frame
	m_afButtonLast = pev->button;
}


// checks if the spot is clear of players
BOOL IsSpawnPointValid( CBaseEntity *pPlayer, CBaseEntity *pSpot )
{
	CBaseEntity *ent = NULL;

	if ( !pSpot->IsTriggered( pPlayer ) )
	{
		return FALSE;
	}

	while ( (ent = UTIL_FindEntityInSphere( ent, pSpot->pev->origin, 128 )) != NULL )
	{
		// if ent is a client, don't spawn on 'em
		if ( ent->IsPlayer() && ent != pPlayer )
			return FALSE;
	}

	return TRUE;
}


DLL_GLOBAL CBaseEntity	*g_pLastSpawn;

/*
============
EntSelectSpawnPoint

Returns the entity to spawn at

USES AND SETS GLOBAL g_pLastSpawn
============
*/
edict_t *EntSelectSpawnPoint( CBaseEntity *pPlayer )
{
	CBaseEntity *pSpot;
	edict_t		*player;

	player = pPlayer->edict();

// choose a info_player_deathmatch point
	if (g_pGameRules->IsCoOp())
	{
		pSpot = UTIL_FindEntityByClassname( g_pLastSpawn, "info_player_coop");
		if ( !FNullEnt(pSpot) )
			goto ReturnSpot;
		pSpot = UTIL_FindEntityByClassname( g_pLastSpawn, "info_player_start");
		if ( !FNullEnt(pSpot) ) 
			goto ReturnSpot;
	}
	else if ( g_pGameRules->IsDeathmatch() )
	{
		pSpot = g_pLastSpawn;
		// Randomize the start spot
		for ( int i = RANDOM_LONG(1,5); i > 0; i-- )
			pSpot = UTIL_FindEntityByClassname( pSpot, "info_player_deathmatch" );
		if ( FNullEnt( pSpot ) )  // skip over the null point
			pSpot = UTIL_FindEntityByClassname( pSpot, "info_player_deathmatch" );

		CBaseEntity *pFirstSpot = pSpot;

		do 
		{
			if ( pSpot )
			{
				// check if pSpot is valid
				if ( IsSpawnPointValid( pPlayer, pSpot ) )
				{
					if ( pSpot->pev->origin == Vector( 0, 0, 0 ) )
					{
						pSpot = UTIL_FindEntityByClassname( pSpot, "info_player_deathmatch" );
						continue;
					}

					// if so, go to pSpot
					goto ReturnSpot;
				}
			}
			// increment pSpot
			pSpot = UTIL_FindEntityByClassname( pSpot, "info_player_deathmatch" );
		} while ( pSpot != pFirstSpot ); // loop if we're not back to the start

		// we haven't found a place to spawn yet,  so kill any guy at the first spawn point and spawn there
		if ( !FNullEnt( pSpot ) )
		{
			CBaseEntity *ent = NULL;
			while ( (ent = UTIL_FindEntityInSphere( ent, pSpot->pev->origin, 64 )) != NULL )
			{
				// if ent is a client, kill em (unless they are ourselves)
				if ( ent->IsPlayer() && !(ent->edict() == player) && ent->IsAlive() && !ent->pev->iuser1 )
				{
					ClearMultiDamage();
					ent->pev->health = 0; // without this, player can walk as a ghost.
					((CBasePlayer *)ent)->Killed(pPlayer->pev, VARS(INDEXENT(0)), GIB_ALWAYS);
				}
			}
			goto ReturnSpot;
		}
	}

	// If startspot is set, (re)spawn there.
	if ( FStringNull( gpGlobals->startspot ) || !strlen(STRING(gpGlobals->startspot)))
	{
		pSpot = UTIL_FindEntityByClassname(NULL, "info_player_start");
		if ( !FNullEnt(pSpot) )
			goto ReturnSpot;
	}
	else
	{
		pSpot = UTIL_FindEntityByTargetname( NULL, STRING(gpGlobals->startspot) );
		if ( !FNullEnt(pSpot) )
			goto ReturnSpot;
	}

ReturnSpot:
	if ( FNullEnt( pSpot ) )
	{
		ALERT(at_error, "PutClientInServer: no info_player_start on level");
		return INDEXENT(0);
	}

	g_pLastSpawn = pSpot;
	return pSpot->edict();
}

void CBasePlayer::Spawn( void )
{
	pev->classname		= MAKE_STRING("player");
	pev->health			= 100;
	pev->armorvalue		= 0;
	pev->takedamage		= DAMAGE_AIM;
	pev->solid			= SOLID_SLIDEBOX;
	pev->movetype		= MOVETYPE_WALK;
	pev->max_health		= pev->health;
	pev->flags		   &= FL_PROXY;	// keep proxy flag sey by engine
	pev->flags		   |= FL_CLIENT;
	pev->air_finished	= gpGlobals->time + 12;
	pev->dmg			= 2;				// initial water damage
	pev->effects		= 0;
	pev->deadflag		= DEAD_NO;
	pev->dmg_take		= 0;
	pev->dmg_save		= 0;
	pev->friction		= 1.0;
	pev->gravity		= 1.0;
	m_bitsHUDDamage		= -1;
	m_bitsDamageType	= 0;
	m_afPhysicsFlags	= 0;
	m_fLongJump			= FALSE;// no longjump module. 

	m_EFlags = 0;
	pev->weapons = 0;
	m_iWeapons2 = 0;
	ClearFreeze();
	m_flIceShatterTime = 0;
	m_bControlFrozen    = FALSE;
	m_bMutatorPendingRevive = FALSE;
	m_bMutatorReviveUsed = FALSE;
	m_vecMutatorReviveOrigin = g_vecZero;
	m_vecMutatorReviveAngles = g_vecZero;
	m_hLastPvpHitAttacker = NULL;
	m_flLastPvpHitTime = 0;
	m_iLastPvpHitGroup = HITGROUP_GENERIC;
	pHeldItem = NULL;
	m_iHoldingItem = FALSE;
	m_fSelacoSliding = m_fSelacoForced = m_fSelacoHit = FALSE;
	m_fOffhandTime = m_fSelacoIncrement = m_fSelacoButtonTime = 0;
	m_fSelacoZ = VEC_VIEW.z;
	m_fSelacoCount = 0;
	m_flNextWallClimb = 0;
	m_fOffhandTime = 0;
	m_fForceGrabTime = 0;
	m_flProtectionHand = 0;
	if (spawnprotectiontime.value > 0)
		m_fLastSpawnTime = gpGlobals->time + spawnprotectiontime.value;
	else
		m_fLastSpawnTime = 0;

	m_fFlipButtonTime = m_fFlipTime = 0;
	m_fTauntTime = 0;
	m_flEjectShotShell = 0;
	m_fCameraDelay = 0;
	m_fCelebrateTime = 0;
	m_flFloorIsLavaTime = 0;
	m_flSleepyTime = 0;
	m_flMutatorRegenTime = 0;
	m_flMutatorAmmoRegenTime = 0;
	m_flExploderTime = 0;
	// Credit now accumulates, so drop anything banked before the previous death.
	m_fVampireHealth = 0;

	g_engfuncs.pfnSetPhysicsKeyValue( edict(), "slj", "0" );
	g_engfuncs.pfnSetPhysicsKeyValue( edict(), "hl", "1" );
	g_engfuncs.pfnSetPhysicsKeyValue( edict(), "negpi", ( g_pGameRules && g_pGameRules->MutatorEnabled(MUTATOR_NEGATIVEPI) ) ? "1" : "0" );
	SyncGravityFlipMutator();
	if ( m_fGravityFlipAllowed )
		ClearGravityFlip();
	m_flHitStunEnd = 0;
	SyncMoveMutators();
	m_fFlyFallGrace = FALSE;
	g_engfuncs.pfnSetPhysicsKeyValue(edict(), "jumpheight", CVAR_GET_STRING("sv_jumpheight"));
	m_fJumpHeight = atof(CVAR_GET_STRING("sv_jumpheight"));

	pev->fov = m_iFOV				= 0;// init field of view.
	m_iClientFOV		= -1; // make sure fov reset is sent

	m_flNextDecalTime	= 0;// let this player decal as soon as he spawns.

	m_flgeigerDelay = gpGlobals->time + 2.0;	// wait a few seconds until user-defined message registrations
												// are recieved by all clients
	
	m_flTimeStepSound	= 0;
	m_iStepLeft = 0;
	m_flFieldOfView		= 0.5;// some monsters use this to determine whether or not the player is looking at them.

	m_bloodColor	= iceblood.value ? BLOOD_COLOR_BLUE : BLOOD_COLOR_RED;
	m_flNextAttack	= UTIL_WeaponTimeBase();
	StartSneaking();

	m_iFlashBattery = 99;
	m_flFlashLightTime = 1; // force first message

// dont let uninitialized value here hurt the player
	m_flFallVelocity = 0;

	if ( !m_bSkipSpawnPointSelect )
	{
		g_pGameRules->SetDefaultPlayerTeam( this );
		g_pGameRules->GetPlayerSpawnSpot( this );
	}
	m_bSkipSpawnPointSelect = FALSE;

    SET_MODEL(ENT(pev), "models/player/iceman/iceman.mdl");
    g_ulModelIndexPlayer = pev->modelindex;
	pev->sequence		= LookupActivity( ACT_IDLE );

	if ( FBitSet(pev->flags, FL_DUCKING) ) 
		UTIL_SetSize(pev, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX);
	else
		UTIL_SetSize(pev, VEC_HULL_MIN, VEC_HULL_MAX);

    pev->view_ofs = VEC_VIEW;
	Precache();
	m_HackedGunPos		= Vector( 0, 32, 0 );

	if ( m_iPlayerSound == SOUNDLIST_EMPTY )
	{
		ALERT ( at_console, "Couldn't alloc player sound slot!\n" );
	}

	m_fNoPlayerSound = FALSE;// normal sound behavior.

	m_pLastItem = NULL;
	m_pLastRef  = NULL;  // prevent stale pointer surviving into new life
	ClearHolster();
	m_flHolsterProvokeTime = 0;
	m_hPunchItem = NULL;
	m_fPunchEndTime = 0;
	m_fInitHUD = TRUE;
	m_iClientHideHUD = -1;  // force this to be recalculated
	m_fWeapon = FALSE;
	m_pClientActiveItem = NULL;
	m_iClientBattery = -1;

	// Defensive: GetClassPtr may hand us a recycled edict whose private data
	// still contains stale CBasePlayerItem* values in m_rgpPlayerItems. If any
	// inventory-walking call (HasNamedPlayerItem, etc.) runs before AddPlayerItem
	// repopulates the slots — which happens under high join churn while CtC
	// toad AI is scanning every client — it would dereference a garbage pointer
	// like 0x21 and crash. On respawn RemoveAllItems already NULLed the slots,
	// so doing it again is redundant but safe.
	for (int wi = 0; wi < MAX_ITEM_TYPES; wi++)
		m_rgpPlayerItems[wi] = NULL;
	m_pActiveItem = NULL;

	// reset all ammo values to 0
	for ( int i = 0; i < MAX_AMMO_SLOTS; i++ )
	{
		m_rgAmmo[i] = 0;
		m_rgAmmoLast[i] = 0;  // client ammo values also have to be reset  (the death hud clear messages does on the client side)
	}

	m_lastx = m_lasty = 0;
	
	m_flNextChatTime = gpGlobals->time;

	// Flames
	ClearFlames();

#if defined( GRAPPLING_HOOK )
	if (pGrapplingHook) {
		pGrapplingHook->KillHook();
		pGrapplingHook = NULL;
	}
#endif

	pev->skin = 0;
	pev->body = 0;
	g_pGameRules->PlayerSpawn( this );
	m_iExitObserver = FALSE;
}

void CBasePlayer::ExpireSpawnProtection( void )
{
	if (!m_fLastSpawnTime && !m_fEffectTime)
		return;

	// Cancel any delayed spawn-shield visual so it cannot re-apply after
	// protection has already been force-expired by an offensive action.
	m_fEffectTime = 0;

	if (!m_fLastSpawnTime)
		return;

	if (IsObserver())
		return;

	m_fLastSpawnTime = 0;

	if (!g_pGameRules->MutatorEnabled(MUTATOR_GODMODE))
		pev->flags &= ~FL_GODMODE;

	pev->rendermode = kRenderNormal;
	if (!m_fHasRune)
	{
		pev->renderfx = kRenderFxNone;
		pev->renderamt = 0;
	}

	// The spawn shield replaced the cloak rune's render state.
	if (m_fHasRune == RUNE_CLOAK)
		pev->renderfx = kRenderFxNone;

	if (m_fHasRune == RUNE_CLOAK || g_pGameRules->MutatorEnabled(MUTATOR_INVISIBLE))
		MakeInvisible();
}


void CBasePlayer :: Precache( void )
{
	// in the event that the player JUST spawned, and the level node graph
	// was loaded, fix all of the node graph pointers before the game starts.
	
	// !!!BUGBUG - now that we have multiplayer, this needs to be moved!
	if ( WorldGraph.m_fGraphPresent && !WorldGraph.m_fGraphPointersSet )
	{
		if ( !WorldGraph.FSetGraphPointers() )
		{
			ALERT ( at_console, "**Graph pointers were not set!\n");
		}
		else
		{
			ALERT ( at_console, "**Graph Pointers Set!\n" );
		} 
	}

	// SOUNDS / MODELS ARE PRECACHED in ClientPrecache() (game specific)
	// because they need to precache before any clients have connected

	// init geiger counter vars during spawn and each time
	// we cross a level transition

	m_flgeigerRange = 1000;
	m_igeigerRangePrev = 1000;

	m_bitsDamageType = 0;
	m_bitsHUDDamage = -1;

	m_iClientBattery = -1;

	m_iTrain = TRAIN_NEW;

	// Make sure any necessary user messages have been registered
	LinkUserMessages();

	m_iUpdateTime = 5;  // won't update for 1/2 a second

	if ( gInitHUD )
	{
		m_fInitHUD = TRUE;
		m_bSendMessages = TRUE;
	}
}


int CBasePlayer::Save( CSave &save )
{
	if ( !CBaseMonster::Save(save) )
		return 0;

	return save.WriteFields( "PLAYER", this, m_playerSaveData, ARRAYSIZE(m_playerSaveData) );
}


//
// Marks everything as new so the player will resend this to the hud.
//
void CBasePlayer::RenewItems(void)
{

}


int CBasePlayer::Restore( CRestore &restore )
{
	if ( !CBaseMonster::Restore(restore) )
		return 0;

	int status = restore.ReadFields( "PLAYER", this, m_playerSaveData, ARRAYSIZE(m_playerSaveData) );

	SAVERESTOREDATA *pSaveData = (SAVERESTOREDATA *)gpGlobals->pSaveData;
	// landmark isn't present.
	if ( !pSaveData->fUseLandmark )
	{
		ALERT( at_console, "No Landmark:%s\n", pSaveData->szLandmarkName );

		// default to normal spawn
		edict_t* pentSpawnSpot = EntSelectSpawnPoint( this );
		pev->origin = VARS(pentSpawnSpot)->origin + Vector(0,0,1);
		pev->angles = VARS(pentSpawnSpot)->angles;
	}
	pev->v_angle.z = 0;	// Clear out roll
	pev->angles = pev->v_angle;

	pev->fixangle = TRUE;           // turn this way immediately

// Copied from spawn() for now
	m_bloodColor	= BLOOD_COLOR_RED;

    g_ulModelIndexPlayer = pev->modelindex;

	if ( FBitSet(pev->flags, FL_DUCKING) ) 
	{
		// Use the crouch HACK
		//FixPlayerCrouchStuck( edict() );
		// Don't need to do this with new player prediction code.
		UTIL_SetSize(pev, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX);
	}
	else
	{
		UTIL_SetSize(pev, VEC_HULL_MIN, VEC_HULL_MAX);
	}

	g_engfuncs.pfnSetPhysicsKeyValue( edict(), "hl", "1" );
	g_engfuncs.pfnSetPhysicsKeyValue( edict(), "negpi", ( g_pGameRules && g_pGameRules->MutatorEnabled(MUTATOR_NEGATIVEPI) ) ? "1" : "0" );
	SyncGravityFlipMutator();
	SyncMoveMutators();

	if ( m_fLongJump )
	{
		g_engfuncs.pfnSetPhysicsKeyValue( edict(), "slj", "1" );
	}
	else
	{
		g_engfuncs.pfnSetPhysicsKeyValue( edict(), "slj", "0" );
	}

	RenewItems();

#if defined( CLIENT_WEAPONS )
	// HACK:	This variable is saved/restored in CBaseMonster as a time variable, but we're using it
	//			as just a counter.  Ideally, this needs its own variable that's saved as a plain float.
	//			Barring that, we clear it out here instead of using the incorrect restored time value.
	m_flNextAttack = UTIL_WeaponTimeBase();
#endif

	return status;
}



void CBasePlayer::SelectNextItem( int iItem )
{
	CBasePlayerItem *pItem;

	pItem = m_rgpPlayerItems[ iItem ];
	
	if (!pItem || pItem->m_pPlayer != this)
		return;

	if (pItem == m_pActiveItem)
	{
		// select the next one in the chain
		pItem = m_pActiveItem->m_pNext; 
		if (! pItem)
		{
			return;
		}

		CBasePlayerItem *pLast;
		pLast = pItem;
		while (pLast->m_pNext)
			pLast = pLast->m_pNext;

		// relink chain
		pLast->m_pNext = m_pActiveItem;
		m_pActiveItem->m_pNext = NULL;
		m_rgpPlayerItems[ iItem ] = pItem;
	}

	ResetAutoaim( );

	// FIX, this needs to queue them up and delay
	if (m_pActiveItem)
	{
		m_pActiveItem->Holster( );
	}
	
	m_bHolstered = FALSE;
	m_pActiveItem = pItem;

	if (m_pActiveItem)
	{
		m_pActiveItem->Deploy( );
		m_pActiveItem->UpdateItemInfo( );
	}
}

void CBasePlayer::ChangeGun()
{
    if (m_pActiveItem && m_pActiveItem->m_pPlayer) {
        m_pActiveItem->Deploy( );
        m_pActiveItem->UpdateItemInfo( );
    }
}

void CBasePlayer::SelectItem(const char *pstr)
{
	if (!pstr)
		return;

	// cl_aws controls auto-pickup switching only; manual selection must always work.

	CBasePlayerItem *pItem = NULL;

	for (int i = 0; i < MAX_ITEM_TYPES; i++)
	{
		if (m_rgpPlayerItems[i] && m_rgpPlayerItems[i]->m_pPlayer == this)
		{
			pItem = m_rgpPlayerItems[i];
	
			while (pItem && pItem->m_pPlayer == this)
			{
				if (FClassnameIs(pItem->pev, pstr))
					break;
				pItem = pItem->m_pNext;
			}
		}

		if (pItem)
			break;
	}

	if (!pItem)
		return;

	
	if (pItem == m_pActiveItem)
		return;

	if (m_pActiveItem && !m_pActiveItem->CanHolster())
		return;

	ResetAutoaim( );

	if (FBitSet(m_EFlags, EFLAG_TAUNT))
	{
		m_EFlags &= ~EFLAG_TAUNT;
		m_EFlags |= EFLAG_CANCEL;
		m_fTauntFullTime = m_fTauntCancelTime = 0;
	}

	// FIX, this needs to queue them up and delay
	if (m_pActiveItem && m_pActiveItem->m_pPlayer)
		m_pActiveItem->Holster( );

	// Picking a weapon from a slot always draws it, even while holstered.
	m_bHolstered = FALSE;
	
	if (g_pGameRules->IsAllowedToHolsterWeapon()) {
		m_pLastItem = pItem;

		if (!m_pActiveItem)
			m_pActiveItem = pItem;
		else {
			m_pLastRef = m_pActiveItem;
			m_pActiveItem = 0;
		}
	} else {
		m_pLastItem = m_pActiveItem;
		m_pActiveItem = pItem;
	}

	if (m_pActiveItem && m_pActiveItem->m_pPlayer)
	{
		m_pActiveItem->Deploy( );
		m_pActiveItem->UpdateItemInfo( );
	}
}


void CBasePlayer::SelectLastItem(void)
{
	if (g_pGameRules->IsAllowedToHolsterWeapon()) {
		m_pLastItem = m_pLastRef;
	}

	if (!m_pLastItem)
	{
		return;
	}

	if ( m_pActiveItem && !m_pActiveItem->CanHolster() )
	{
		return;
	}

	ResetAutoaim( );
	m_bHolstered = FALSE;

	// FIX, this needs to queue them up and delay
	if (m_pActiveItem)
		m_pActiveItem->Holster( );
	
	CBasePlayerItem *pTemp = m_pActiveItem;
	m_pActiveItem = m_pLastItem;
	m_pLastItem = pTemp;
	if (g_pGameRules->IsAllowedToHolsterWeapon()) {
		 m_pLastRef = m_pLastItem;
		 m_pLastItem = m_pActiveItem;
		 m_pActiveItem = 0;
	} else {
		m_pActiveItem->Deploy( );
		m_pActiveItem->UpdateItemInfo( );
	}
}

//==============================================
// HasWeapons - do I have any weapons at all?
//==============================================
BOOL CBasePlayer::HasWeapons( void )
{
	int i;

	for ( i = 0 ; i < MAX_ITEM_TYPES ; i++ )
	{
		if ( m_rgpPlayerItems[ i ] )
		{
			return TRUE;
		}
	}

	return FALSE;
}

void CBasePlayer::SelectPrevItem( int iItem )
{
}


const char *CBasePlayer::TeamID( void )
{
	if ( pev == NULL )		// Not fully connected yet
		return "";

	// return their team name
	return m_szTeamName;
}


//==============================================
// !!!UNDONE:ultra temporary SprayCan entity to apply
// decal frame at a time. For PreAlpha CD
//==============================================
class CSprayCan : public CBaseEntity
{
public:
	void	Spawn ( entvars_t *pevOwner );
	void	Think( void );

	virtual int	ObjectCaps( void ) { return FCAP_DONT_SAVE; }
};

void CSprayCan::Spawn ( entvars_t *pevOwner )
{
	pev->origin = pevOwner->origin + Vector ( 0 , 0 , 32 );
	pev->angles = pevOwner->v_angle;
	pev->owner = ENT(pevOwner);
	pev->frame = 0;

	pev->nextthink = gpGlobals->time + 0.1;
	EMIT_SOUND(ENT(pev), CHAN_VOICE, "sprayer.wav", 1, ATTN_NORM);
}

void CSprayCan::Think( void )
{
	TraceResult	tr;	
	int playernum;
	int nFrames;
	CBasePlayer *pPlayer;
	
	pPlayer = (CBasePlayer *)GET_PRIVATE(pev->owner);

	if (pPlayer)
		nFrames = pPlayer->GetCustomDecalFrames();
	else
		nFrames = -1;

	playernum = ENTINDEX(pev->owner);
	
	// ALERT(at_console, "Spray by player %i, %i of %i\n", playernum, (int)(pev->frame + 1), nFrames);

	UTIL_MakeVectors(pev->angles);
	UTIL_TraceLine ( pev->origin, pev->origin + gpGlobals->v_forward * 128, ignore_monsters, pev->owner, & tr);

	// No customization present.
	if (nFrames == -1)
	{
		UTIL_DecalTrace( &tr, DECAL_LAMBDA6 );
		UTIL_Remove( this );
	}
	else
	{
		UTIL_PlayerDecalTrace( &tr, playernum, pev->frame, TRUE );
		// Just painted last custom frame.
		if ( pev->frame++ >= (nFrames - 1))
			UTIL_Remove( this );
	}

	pev->nextthink = gpGlobals->time + 0.1;
}

class	CBloodSplat : public CBaseEntity
{
public:
	void	Spawn ( entvars_t *pevOwner );
	void	Spray ( void );
};

void CBloodSplat::Spawn ( entvars_t *pevOwner )
{
	pev->origin = pevOwner->origin + Vector ( 0 , 0 , 32 );
	pev->angles = pevOwner->v_angle;
	pev->owner = ENT(pevOwner);

	SetThink ( &CBloodSplat::Spray );
	pev->nextthink = gpGlobals->time + 0.1;
}

void CBloodSplat::Spray ( void )
{
	TraceResult	tr;	
	
	if ( g_Language != LANGUAGE_GERMAN )
	{
		UTIL_MakeVectors(pev->angles);
		UTIL_TraceLine ( pev->origin, pev->origin + gpGlobals->v_forward * 128, ignore_monsters, pev->owner, & tr);

		UTIL_BloodDecalTrace( &tr, BLOOD_COLOR_RED );
	}
	SetThink ( &CBloodSplat::SUB_Remove );
	pev->nextthink = gpGlobals->time + 0.1;
}

//==============================================

const char *pWeapons[] =
{
	"weapon_shotgun",
	"weapon_9mmAR",
	"weapon_handgrenade",
	"weapon_tripmine",
	"weapon_357",
	"weapon_crossbow",
	"weapon_egon",
	"weapon_gauss",
	"weapon_rpg",
	"weapon_satchel",
	"weapon_snark",
	"weapon_hornetgun",
	"weapon_vest",
	"weapon_chumtoad",
	"weapon_sniperrifle",
	"weapon_railgun",
	"weapon_cannon",
	"weapon_mag60",
	"weapon_chaingun",
	"weapon_glauncher",
	"weapon_smg",
	"weapon_usas",
	"weapon_snowball",
	"weapon_12gauge",
	"weapon_nuke",
	"weapon_deagle",
	"weapon_dual_deagle",
	"weapon_dual_mag60",
	"weapon_dual_smg",
	"weapon_dual_wrench",
	"weapon_dual_usas",
	"weapon_dual_chaingun",
	"weapon_dual_hornetgun",
	"weapon_dual_railgun",
	"weapon_dual_rpg",
	"weapon_freezegun",
	"weapon_flamethrower",
	"weapon_dual_flamethrower",
	"weapon_ashpod",
	"weapon_sawedoff",
	"weapon_dual_sawedoff",
	"weapon_zapgun",
	"weapon_dual_glock",
	"weapon_vice",
};

void CBasePlayer::GiveRandomWeapon(const char *szIgnoreList)
{
	int random = RANDOM_LONG(0, ARRAYSIZE(pWeapons) - 1);
	while (szIgnoreList != NULL && strstr(pWeapons[random], szIgnoreList))
	{
		random = RANDOM_LONG(0, ARRAYSIZE(pWeapons) - 1);
	}

	// Nothing for now, sorry.
	if (!g_pGameRules->CanRandomizeWeapon(pWeapons[random]))
		return;

	const char *weapon = STRING(ALLOC_STRING(pWeapons[random]));
	if (!HasNamedPlayerItem(weapon))
	{
		GiveNamedItem(weapon);
		SelectItem(weapon);
	}
}

void CBasePlayer::GiveMelees()
{
	if (!HasNamedPlayerItem("weapon_dual_wrench"))
		GiveNamedItem("weapon_knife");
	if (!g_pGameRules->MutatorEnabled(MUTATOR_PLUMBER) &&
		!HasNamedPlayerItem("weapon_dual_wrench"))
		GiveNamedItem("weapon_dual_wrench");
	if (!HasNamedPlayerItem("weapon_chainsaw"))
		GiveNamedItem("weapon_chainsaw");
	if (!g_pGameRules->MutatorEnabled(MUTATOR_ROCKETCROWBAR) &&
		!HasNamedPlayerItem("weapon_rocketcrowbar"))
		GiveNamedItem("weapon_rocketcrowbar");
}

void CBasePlayer::GiveExplosives()
{
	// No need to protect these, player will take extra
	GiveNamedItem("weapon_handgrenade");
	GiveNamedItem("weapon_handgrenade");
	GiveNamedItem("weapon_tripmine");
	GiveNamedItem("weapon_tripmine");
	GiveNamedItem("weapon_satchel");
	GiveNamedItem("weapon_satchel");
	GiveNamedItem("weapon_chumtoad");
	GiveNamedItem("weapon_snark");
	if (!HasNamedPlayerItem("weapon_freezegun"))
		GiveNamedItem("weapon_freezegun");
}

void CBasePlayer::RemoveNamedItem(const char *name)
{
	if (HasNamedPlayerItem(name))
	{
		CBasePlayerItem *pWeapon;
		const char *pszItemName = name;

		for (int i = 0; i < MAX_ITEM_TYPES; i++)
		{
			pWeapon = m_rgpPlayerItems[ i ];
			while ( pWeapon && pWeapon->m_pPlayer == this )
			{
				// try to match by name. 
				if ( !strcmp( pszItemName, STRING( pWeapon->pev->classname ) ) )
					break;

				pWeapon = pWeapon->m_pNext; 
			}

			if ( pWeapon )
			{
				if (RemovePlayerItem( pWeapon ))
				{
					// Always clear the HUD bit — do not let GetNextBestWeapon's
					// return value gate this; a failed switch leaves a ghost icon.
					if (pWeapon->m_iId < 32)
						pev->weapons &= ~(1<<pWeapon->m_iId);
					else
						m_iWeapons2 &= ~(1<<(pWeapon->m_iId - 32));

					g_pGameRules->GetNextBestWeapon( this, pWeapon, FALSE, FALSE );

					// RemovePlayerItem only unlinks the weapon from the inventory
					// list; it does not destroy the entity.  Without Kill() the
					// weapon persists as an invisible MOVETYPE_FOLLOW ghost
					// attached to the player and never gets freed.
					pWeapon->Kill();
				}
				break;
			}
		}
	}
}

void CBasePlayer::GiveNamedItem( const char *pszName )
{
	// Reported by Napoleon, Jan 2025.
	if (pszName == NULL || !strlen(pszName))
		return;

	if ( pev->iuser1 )	// player is in spectator mode
		return;

	if (g_pGameRules && !g_pGameRules->CanHaveNamedItem( this, pszName ))
		return;

	edict_t	*pent;

	int istr = MAKE_STRING(pszName);

	pent = CREATE_NAMED_ENTITY(istr);
	if ( FNullEnt( pent ) )
	{
		ALERT ( at_console, "NULL Ent in GiveNamedItem!\n" );
		return;
	}
	VARS( pent )->origin = pev->origin;
	pent->v.spawnflags |= SF_NORESPAWN;
	pent->v.spawnflags |= SF_GIVEITEM;

	DispatchSpawn( pent );
	DispatchTouch( pent, ENT( pev ) );

	// If the weapon entity was not attached to this player (pickup failed for
	// any reason) and hasn't already been scheduled for removal, clean it up.
	// Orphaned SOLID_BBOX entities with DefaultTouch active will re-fire every
	// frame and eventually exhaust the entity pool.
	if ( !FNullEnt( pent ) && pent->v.movetype != MOVETYPE_FOLLOW )
	{
		CBaseEntity *pGiven = CBaseEntity::Instance( pent );
		if ( pGiven )
			UTIL_Remove( pGiven );
	}
}



CBaseEntity *FindEntityForward( CBaseEntity *pMe )
{
	TraceResult tr;

	UTIL_MakeVectors(pMe->pev->v_angle);
	UTIL_TraceLine(pMe->pev->origin + pMe->pev->view_ofs,pMe->pev->origin + pMe->pev->view_ofs + gpGlobals->v_forward * 8192,dont_ignore_monsters, pMe->edict(), &tr );
	if ( tr.flFraction != 1.0 && !FNullEnt( tr.pHit) )
	{
		CBaseEntity *pHit = CBaseEntity::Instance( tr.pHit );
		return pHit;
	}
	return NULL;
}


BOOL CBasePlayer :: FlashlightIsOn( void )
{
	return FBitSet(pev->effects, EF_DIMLIGHT);
}


void CBasePlayer :: FlashlightTurnOn( void )
{
	if ( !g_pGameRules->FAllowFlashlight() )
	{
		return;
	}

	if ( (pev->weapons & (1<<WEAPON_SUIT)) )
	{
		EMIT_SOUND_DYN( ENT(pev), CHAN_WEAPON, SOUND_FLASHLIGHT_ON, 1.0, ATTN_NORM, 0, PITCH_NORM );
		SetBits(pev->effects, EF_DIMLIGHT);
		MESSAGE_BEGIN( MSG_ONE, gmsgFlashlight, NULL, pev );
		WRITE_BYTE(1);
		WRITE_BYTE(m_iFlashBattery);
		MESSAGE_END();

		m_flFlashLightTime = FLASH_DRAIN_TIME + gpGlobals->time;

	}
}


void CBasePlayer :: FlashlightTurnOff( void )
{
	EMIT_SOUND_DYN( ENT(pev), CHAN_WEAPON, SOUND_FLASHLIGHT_OFF, 1.0, ATTN_NORM, 0, PITCH_NORM );
    ClearBits(pev->effects, EF_DIMLIGHT);
	MESSAGE_BEGIN( MSG_ONE, gmsgFlashlight, NULL, pev );
	WRITE_BYTE(0);
	WRITE_BYTE(m_iFlashBattery);
	MESSAGE_END();

	m_flFlashLightTime = FLASH_CHARGE_TIME + gpGlobals->time;

}

/*
===============
ForceClientDllUpdate

When recording a demo, we need to have the server tell us the entire client state
so that the client side .dll can behave correctly.
Reset stuff so that the state is transmitted.
===============
*/
void CBasePlayer :: ForceClientDllUpdate( void )
{
	m_iClientHealth  = -1;
	m_iClientBattery = -1;
	m_iTrain |= TRAIN_NEW;  // Force new train message.
	m_fWeapon = FALSE;          // Force weapon send
	m_fKnownItem = FALSE;    // Force weaponinit messages.
	m_fInitHUD = TRUE;		// Force HUD gmsgResetHUD message

	// Now force all the necessary messages
	//  to be sent.
	UpdateClientData();
}

/*
============
ImpulseCommands
============
*/
void CBasePlayer::ImpulseCommands( )
{
	TraceResult	tr;// UNDONE: kill me! This is temporary for PreAlpha CDs

	// Handle use events
	PlayerUse();
		
	int iImpulse = (int)pev->impulse;

	// FL_FROZEN players (Shidden fart-freeze, prophunt round-freeze, any
	// other gameplay that pins the player) must not be able to fire
	// off-hand action impulses.  m_Activity is clamped to ACT_FROZEN at
	// the animation layer, so e.g. StartKick / StartPunch silently apply
	// their damage with no visible animation — letting a frozen smelter
	// kick the dealter that's mid-finish.  Flashlight / decal / cheat
	// impulses are still allowed; only the action set is gated.
	if ((pev->flags & FL_FROZEN) && ((iImpulse >= 205 && iImpulse <= 216) || iImpulse == 219))
	{
		pev->impulse = 0;
		return;
	}

	switch (iImpulse)
	{
	case 99:
		{

		int iOn;

		if (!gmsgLogo)
		{
			iOn = 1;
			gmsgLogo = REG_USER_MSG("Logo", 1);
		} 
		else 
		{
			iOn = 0;
		}
		
		ASSERT( gmsgLogo > 0 );
		// send "health" update message
		MESSAGE_BEGIN( MSG_ONE, gmsgLogo, NULL, pev );
			WRITE_BYTE(iOn);
		MESSAGE_END();

		if(!iOn)
			gmsgLogo = 0;
		break;
		}
	case 100:
        // temporary flashlight for level designers
        if ( FlashlightIsOn() )
		{
			FlashlightTurnOff();
		}
        else 
		{
			FlashlightTurnOn();
		}
		break;

	case	201:// paint decal
		
		if ( gpGlobals->time < m_flNextDecalTime )
		{
			// too early!
			break;
		}

		UTIL_MakeVectors(pev->v_angle);
		UTIL_TraceLine ( pev->origin + pev->view_ofs, pev->origin + pev->view_ofs + gpGlobals->v_forward * 128, ignore_monsters, ENT(pev), & tr);

		if ( tr.flFraction != 1.0 )
		{// line hit something, so paint a decal
			m_flNextDecalTime = gpGlobals->time + decalfrequency.value;
			CSprayCan *pCan = GetClassPtr((CSprayCan *)NULL);
			pCan->Spawn( pev );
		}

		break;
	case 205:
		if (m_pActiveItem) {
			((CBasePlayerWeapon *)m_pActiveItem)->SwapDualWeapon();
		}
		break;
	case 206:
		{
			// Kick, punch and grenade run with nothing in hand too (holstered).
			CBasePlayerWeapon *pHands = GetOffhandWeapon();
			if (pHands) {
				pHands->StartKick(m_iHoldingItem);
				ReleaseHeldItem(RANDOM_LONG(700,900));
			}
		}
		break;
	case 207:
		{
			CBasePlayerWeapon *pHands = GetOffhandWeapon();
			if (pHands) {
				pHands->StartPunch(m_iHoldingItem);
				ReleaseHeldItem(RANDOM_LONG(300,500));
			}
		}
		break;
	case 208:
		StartSelacoSlide();
		break;
	case 209:
		{
			CBasePlayerWeapon *pHands = GetOffhandWeapon();
			if (pHands) {
				pHands->ThrowGrenade(TRUE);
			}
		}
		break;
	case 210:
		StartRightFlip();
		break;
	case 211:
		StartLeftFlip();
		break;
	case 212:
		StartBackFlip();
		break;
	case 213:
		StartFrontFlip();
		break;
	case 214:
		StartHurricaneKick();
		break;
	case 215:
		StartForceGrab();
		break;
	case 216:
		if (m_pActiveItem) {
			((CBasePlayerWeapon *)m_pActiveItem)->ThrowWeapon(TRUE);
		}
		break;
#if defined( GRAPPLING_HOOK )
	case 217:
		if ( g_pGameRules->AllowGrapplingHook(this) ) {
			if (pGrapplingHook == NULL && m_flNextHook < gpGlobals->time) {
				pGrapplingHook = CHook::HookCreate(this);
				pGrapplingHook->FireHook();
				m_flNextHook = gpGlobals->time + grapplinghookdeploytime.value;
			}
		}
		break;
	case 218:
		if ( g_pGameRules->AllowGrapplingHook(this) ) {
			if (pGrapplingHook) {
				pGrapplingHook->KillHook();
				pGrapplingHook = NULL;
			}
		}
		break;
#endif
	case 219:
		ToggleHolster();
		break;
	default:
		// check all of the cheat impulse commands now
		CheatImpulseCommands( iImpulse, TRUE );
		break;
	}
	
	pev->impulse = 0;
}

void CBasePlayer::CalculateToSelacoSlide( void )
{
	if (m_fSelacoButtonTime < gpGlobals->time && (m_afButtonPressed & IN_FORWARD))
	{
		m_fSelacoButtonTime = gpGlobals->time + 0.65;
		m_fSelacoCount = 1;
	}

	if (m_fSelacoCount < 3 && m_fSelacoButtonTime > gpGlobals->time && (m_afButtonReleased & IN_FORWARD)) {
		m_fSelacoCount++;
		//ALERT(at_aiconsole, "[%d->m_fSelacoButtonTime=%.2f, pev->v_angle.x=%.2f]\n", m_fSelacoCount, m_fSelacoButtonTime - gpGlobals->time, pev->v_angle.x);
	}

	if (m_fSelacoCount == 3 && m_fSelacoButtonTime > gpGlobals->time && fabs(pev->v_angle.x) < 22 && (m_afButtonPressed & IN_FORWARD)) {
		//ALERT(at_aiconsole, "[4->m_fSelacoButtonTime=%.2f, pev->v_angle.x=%.2f]\n", m_fSelacoButtonTime - gpGlobals->time, pev->v_angle.x);
		m_fSelacoCount = 0;
		StartSelacoSlide();
		ReleaseHeldItem(RANDOM_LONG(300,500));
	}
}

enum SELACO_SLIDE {
	SLIDE_IDLE = 0,
	SLIDE_EXTEND,
	SLIDE_RETRACT
};

void CBasePlayer::StartSelacoSlide( BOOL forceSlide )
{
	if (!forceSlide && !acrobatics.value)
		return;

	if (!forceSlide && m_fForceGrabTime >= gpGlobals->time)
		return;

	if (!forceSlide && m_pActiveItem && !((CBasePlayerWeapon *)m_pActiveItem)->CanSlide())
		return;

	// Prop limitation only applies to manual slide activation.
	if (!forceSlide && g_pGameRules->IsPropHunt() && pev->fuser4 >= TEAM_PROPS)
		return;

	if (m_fSelacoSliding)
		return;

	if (!forceSlide && m_fOffhandTime >= gpGlobals->time)
		return;

	if (!FBitSet(pev->flags, FL_ONGROUND))
		return;

	if (!forceSlide && pev->velocity.Length() <= 50)
		return;

	m_EFlags &= ~EFLAG_CANCEL;
	m_EFlags |= EFLAG_SLIDE;

	Vector slideDirection;
	if (forceSlide)
	{
		UTIL_MakeVectors(Vector(0, pev->v_angle.y, 0));
		slideDirection = g_vecZero;

		if (pev->button & IN_FORWARD)
			slideDirection = slideDirection + gpGlobals->v_forward;
		if (pev->button & IN_BACK)
			slideDirection = slideDirection - gpGlobals->v_forward;
		if (pev->button & IN_MOVERIGHT)
			slideDirection = slideDirection + gpGlobals->v_right;
		if (pev->button & IN_MOVELEFT)
			slideDirection = slideDirection - gpGlobals->v_right;

		slideDirection.z = 0;
		if (slideDirection.Length2D() <= 0.1f)
			slideDirection = gpGlobals->v_forward;
		else
			slideDirection = slideDirection.Normalize();
	}
	else
	{
		UTIL_MakeVectors(pev->angles);
		slideDirection = gpGlobals->v_forward;
	}

	pev->friction = 0.05;
	pev->velocity = slideDirection * 900;
	m_fSelacoLastX = pev->velocity.x;
	m_fSelacoLastY = pev->velocity.y;
	m_fOffhandTime = gpGlobals->time + 1.25;
	m_fSelacoSliding = TRUE;
	// Lets the slide mutator being turned off mid-round force an immediate stop.
	m_fSelacoForced = forceSlide;
	pev->fov = m_iFOV = 105;

	SetAnimation( PLAYER_SLIDE );

	UTIL_ScreenShake( pev->origin, 15.0, 55.0, 1.25, 15.0 );

	EMIT_SOUND(ENT(pev), CHAN_BODY, "slide_on_gravel.wav", 1, ATTN_NORM);
	MESSAGE_BEGIN( MSG_ONE, gmsgAcrobatics, NULL, pev );
		WRITE_BYTE( ACROBATICS_SELACO_SLIDE );
	MESSAGE_END();

	if (!g_pGameRules->MutatorEnabled(MUTATOR_MINIME))
	{
		m_fSelacoZ = VEC_DUCK_HULL_MIN.z + 6;
		pev->view_ofs[2] = m_fSelacoZ;
	}

	pev->punchangle.z = 15;
}

void CBasePlayer::TraceHitOfSelacoSlide( void )
{
	if (m_fSelacoSliding) {
		if (!m_fSelacoHit)
			pev->friction = 0.05; // Singleplayer override

		if (m_fOffhandTime > gpGlobals->time && m_fSelacoIncrement < gpGlobals->time) {
			if (RANDOM_LONG(0,2) == 1 && pev->velocity.Length() > 100) {
				UTIL_MakeVectors( pev->v_angle );
				Vector smoke = pev->origin + (gpGlobals->v_forward * 100) + (gpGlobals->v_up * -30);
				CSprite *pSprite = CSprite::SpriteCreate( "sprites/gunsmoke.spr", smoke, TRUE );
				if (pSprite != NULL)
				{
					pSprite->AnimateAndDie( 12 );
					pSprite->SetTransparency( kRenderTransAdd, 255, 255, 255, 80, kRenderFxNoDissipation );
					pSprite->SetScale( RANDOM_FLOAT(0.7, 1.0) );
				}
			}

			TraceResult tr;

			if (!m_fSelacoHit)
			{
				UTIL_MakeVectors(Vector(0, pev->v_angle.y, 0));
				Vector vecSrc	= GetGunPosition( );
				Vector vecEnd	= vecSrc + gpGlobals->v_forward * 64;

				UTIL_TraceLine( vecSrc, vecEnd, dont_ignore_monsters, ENT( pev ), &tr );

			#ifndef CLIENT_DLL
				if ( tr.flFraction >= 1.0 )
				{
					// Important! Human hull for decreased chance of odd bouncing
					UTIL_TraceHull( vecSrc, vecEnd, dont_ignore_monsters, human_hull, ENT( pev ), &tr );
					if ( tr.flFraction < 1.0 )
					{
						// Calculate the point of intersection of the line (or hull) and the object we hit
						// This is and approximation of the "best" intersection
						CBaseEntity *pHit = CBaseEntity::Instance( tr.pHit );
						if ( !pHit || pHit->IsBSPModel() )
							UTIL_FindHullIntersection( vecSrc, tr, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX, edict() );
						vecEnd = tr.vecEndPos;	// This is the point on the actual surface (the hull could have hit space)
					}
				}
			#endif

				float flVol = 1.0;
				int fHitWorld = TRUE;

				if ( tr.flFraction < 1.0 )
				{
			#ifndef CLIENT_DLL

					CBaseEntity *pEntity = CBaseEntity::Instance(tr.pHit);
					ClearMultiDamage( );

					float flDamage = 0;

					// play thwack, smack, or dong sound
					if (pEntity)
					{
						flDamage = ::IceShatter(this, pEntity);
						pEntity->TraceAttack(pev, (gSkillData.plrDmgKick * 4) + flDamage, gpGlobals->v_forward, &tr, DMG_KICK | DMG_NEVERGIB );
	
						ApplyMultiDamage( pev, pev );
						if ( pEntity->Classify() != CLASS_NONE && pEntity->Classify() != CLASS_MACHINE )
						{
							// play thwack or smack sound
							EMIT_SOUND(ENT(pev), CHAN_BODY, "fists_hitbod.wav", 1, ATTN_NORM);
							m_iWeaponVolume = 128;
							flVol = 0.1;
							pEntity->pev->velocity = (pEntity->pev->velocity + (gpGlobals->v_forward * RANDOM_LONG(200,300)));
							pEntity->pev->velocity.z += RANDOM_LONG(200,300);

							fHitWorld = FALSE;

							m_fSelacoHit = TRUE;
							pev->velocity = pev->velocity / 2;
							pev->friction = 0.5;
						}
					}

					if (fHitWorld)
					{
						float fvolbar = TEXTURETYPE_PlaySound(&tr, vecSrc, vecSrc + (vecEnd-vecSrc)*2, BULLET_PLAYER_BOOT);

						if ( g_pGameRules->IsMultiplayer() )
						{
							// override the volume here, cause we don't play texture sounds in multiplayer, 
							// and fvolbar is going to be 0 from the above call.
							fvolbar = 1;
						}

						// Add smoke
						UTIL_MakeVectors( pev->v_angle );
						Vector smoke = tr.vecEndPos - gpGlobals->v_forward * 10;
						CSprite *pSprite = CSprite::SpriteCreate( "sprites/gunsmoke.spr", smoke, TRUE );
						if (pSprite != NULL)
						{
							pSprite->AnimateAndDie( 12 );
							pSprite->SetTransparency( kRenderTransAdd, 255, 255, 255, 80, kRenderFxNoDissipation );
							pSprite->SetScale( 0.4 );
						}

						EMIT_SOUND_DYN(ENT(pev), CHAN_BODY, "fists_hit.wav", fvolbar, ATTN_NORM, 0, 98 + RANDOM_LONG(0,3));

						m_fSelacoHit = TRUE;
						pev->velocity = pev->velocity / 2;
						pev->friction = 0.7;
					}

					m_iWeaponVolume = flVol * 512;
			#endif
				}

				if (tr.flFraction < 1.0) {
					DecalGunshot( &tr, BULLET_PLAYER_BOOT );
				}
			}

			//ALERT(at_aiconsole, "pev->velocity[x=%.2f,y=%.2f]\n", pev->velocity.x, pev->velocity.y);
			//ALERT(at_aiconsole, "fabs(m_fSelacoLastX - pev->velocity.x)[x=%.2f] fabs(m_fSelacoLastY - pev->velocity.y)[y=%.2f]\n", fabs(m_fSelacoLastX - pev->velocity.x), fabs(m_fSelacoLastY - pev->velocity.y));

			if (fabs(m_fSelacoLastX - pev->velocity.x) > 300 || fabs(m_fSelacoLastY - pev->velocity.y) > 300) {
				EMIT_SOUND_DYN(ENT(pev), CHAN_BODY, "fists_hit.wav", 1.0, ATTN_NORM, 0, 98 + RANDOM_LONG(0,3));
				m_fSelacoHit = TRUE;
				pev->velocity = pev->velocity / 2;
				pev->friction = 0.7;
			}

			// Apply radius for good measure
			if (m_fSelacoHit)
			{
				CBaseEntity *pObject = NULL;
				CBaseEntity *pClosest = NULL;
				while ((pObject = UTIL_FindEntityInSphere( pObject, pev->origin, PLAYER_SEARCH_RADIUS )) != NULL)
				{
					if (pObject->pev->takedamage != DAMAGE_NO) {
						if (pObject == this) {
							continue;
						}

						//if (pObject->Classify() != CLASS_NONE && pObject->Classify() != CLASS_MACHINE)
						{
							pClosest = pObject;
						}
					}
				}
				pObject = pClosest;

				float flVol = 1.0;

				if (pObject)
				{
					ClearMultiDamage();

					float flDamage = ::IceShatter(this, pObject);

					TraceResult tr;
					UTIL_TraceLine(pObject->pev->origin, pObject->pev->origin, dont_ignore_monsters, ENT( pev ), &tr);
					pObject->TraceAttack(pev, (gSkillData.plrDmgKick * 2) + flDamage, gpGlobals->v_forward, &tr, DMG_KICK | DMG_NEVERGIB);
					ApplyMultiDamage( pev, pev );

					EMIT_SOUND(ENT(pev), CHAN_BODY, "fists_hitbod.wav", 1, ATTN_NORM);
				}

				m_EFlags |= EFLAG_SLIDE_RETRACT & ~EFLAG_SLIDE;
			}

			m_fSelacoLastX = pev->velocity.x;
			m_fSelacoLastY = pev->velocity.y;

			m_fSelacoIncrement = gpGlobals->time + 0.03;
		}
	}
}

void CBasePlayer::EndSelacoSlide( BOOL forceEnd )
{
	if (!m_fSelacoSliding)
		return;

	if (!forceEnd && m_fOffhandTime >= gpGlobals->time)
		return;

	pev->fov = m_iFOV = 0;
	m_fSelacoSliding = m_fSelacoForced = m_fSelacoHit = FALSE;
	m_fOffhandTime = m_fSelacoIncrement = m_fSelacoButtonTime = 0;
	if (g_pGameRules->MutatorEnabled(MUTATOR_ICE))
		pev->friction = 0.3;
	else
		pev->friction = 1.0;
	m_fSelacoCount = 0;

	if (!g_pGameRules->MutatorEnabled(MUTATOR_MINIME))
	{
		m_fSelacoZ = VEC_VIEW.z;
		pev->view_ofs[2] = m_fSelacoZ;
	}

	m_fSelacoIncrement = gpGlobals->time + 0.2;

	m_EFlags &= ~EFLAG_SLIDE_RETRACT & ~EFLAG_SLIDE;
}

void CBasePlayer::CalculateToFlip( void )
{
	if (m_fFlipButtonTime < gpGlobals->time && (m_afButtonPressed & (IN_MOVERIGHT|IN_MOVELEFT|IN_BACK)))
	{
		m_fFlipButtonTime = gpGlobals->time + 0.55;
		m_fKickCount = 1;
		m_fFlipType = m_afButtonPressed;
	}

	if (m_fKickCount < 4 && m_fFlipButtonTime > gpGlobals->time &&
		m_fFlipType == m_afButtonPressed && (m_afButtonPressed & (IN_MOVERIGHT|IN_MOVELEFT|IN_BACK))) {
		m_fKickCount++;
	}

	if (m_fKickCount == 4 && m_fFlipButtonTime > gpGlobals->time &&
		m_fFlipType == m_afButtonPressed && fabs(pev->v_angle.x) < 22 &&
		(m_afButtonPressed & (IN_MOVERIGHT|IN_MOVELEFT|IN_BACK))) {
		m_fKickCount = 0;
		m_fFlipTime = m_fFlipButtonTime = 0;
		if (m_afButtonPressed & IN_MOVERIGHT)
			StartRightFlip();
		else if (m_afButtonPressed & IN_MOVELEFT)
			StartLeftFlip();
		else if (m_afButtonPressed & IN_BACK)
			StartBackFlip();
		ReleaseHeldItem(RANDOM_LONG(300,500));
	}
}

void CBasePlayer::StartRightFlip( void )
{
	if (!acrobatics.value)
		return;

	if (m_iMoveMutators & MV_NOJUMP)
		return;

	if (pev->waterlevel == 3)
		return;

	// Prop limitation
	if ( g_pGameRules->IsPropHunt() && pev->fuser4 >= TEAM_PROPS )
		return;

	if (m_fFlipTime < gpGlobals->time) {
		if (FBitSet(pev->flags, FL_ONGROUND) || m_iJumpCount == 3) {
			UTIL_MakeVectors(pev->angles);
			pev->velocity = (gpGlobals->v_right * 300) + (gpGlobals->v_up * 400);
			m_fFlipTime = gpGlobals->time + 0.75;
			SetAnimation( PLAYER_RIGHT_FLIP );
			//UTIL_ScreenShake( pev->origin, 15.0, 55.0, 1.25, 15.0 );
			MESSAGE_BEGIN( MSG_ONE, gmsgAcrobatics, NULL, pev );
				WRITE_BYTE( ACROBATICS_ROLL_RIGHT );
			MESSAGE_END();
		}
	}
}

void CBasePlayer::StartLeftFlip( void )
{
	if (!acrobatics.value)
		return;

	if (m_iMoveMutators & MV_NOJUMP)
		return;

	if (pev->waterlevel == 3)
		return;

	// Prop limitation
	if ( g_pGameRules->IsPropHunt() && pev->fuser4 >= TEAM_PROPS )
		return;

	if (m_fFlipTime < gpGlobals->time) {
		if (FBitSet(pev->flags, FL_ONGROUND) || m_iJumpCount == 3) {
			UTIL_MakeVectors(pev->angles);
			pev->velocity = (gpGlobals->v_right * -300) + (gpGlobals->v_up * 400);
			m_fFlipTime = gpGlobals->time + 0.75;
			SetAnimation( PLAYER_LEFT_FLIP );
			MESSAGE_BEGIN( MSG_ONE, gmsgAcrobatics, NULL, pev );
				WRITE_BYTE( ACROBATICS_ROLL_LEFT );
			MESSAGE_END();
		}
	}
}

void CBasePlayer::StartBackFlip( void )
{
	if (!acrobatics.value)
		return;

	if (m_iMoveMutators & MV_NOJUMP)
		return;

	if (pev->waterlevel == 3)
		return;

	// Prop limitation
	if ( g_pGameRules->IsPropHunt() && pev->fuser4 >= TEAM_PROPS )
		return;

	if (m_fFlipTime < gpGlobals->time) {
		if (FBitSet(pev->flags, FL_ONGROUND) || m_iJumpCount == 3) {
			UTIL_MakeVectors(pev->angles);
			pev->velocity = (gpGlobals->v_forward * -300) + (gpGlobals->v_up * 400);
			m_fFlipTime = gpGlobals->time + 0.75;
			SetAnimation( PLAYER_BACK_FLIP );
			MESSAGE_BEGIN( MSG_ONE, gmsgAcrobatics, NULL, pev );
				WRITE_BYTE( ACROBATICS_FLIP_BACK );
			MESSAGE_END();
		}
	}
}

void CBasePlayer::StartFrontFlip( void )
{
	if (!acrobatics.value)
		return;

	if (m_iMoveMutators & MV_NOJUMP)
		return;

	if (pev->waterlevel == 3)
		return;

	// Prop limitation
	if ( g_pGameRules->IsPropHunt() && pev->fuser4 >= TEAM_PROPS )
		return;

	if (m_fFlipTime < gpGlobals->time) {
		// direct tap or if completing a triple jump
		if (FBitSet(pev->flags, FL_ONGROUND) || m_iJumpCount == 3)
		{
			UTIL_MakeVectors(pev->angles);
			pev->velocity = (gpGlobals->v_forward * 300) + (gpGlobals->v_up * 400);
			SetAnimation( PLAYER_FRONT_FLIP );
			MESSAGE_BEGIN( MSG_ONE, gmsgAcrobatics, NULL, pev );
				WRITE_BYTE( ACROBATICS_FLIP_FRONT );
			MESSAGE_END();
		}
		m_fFlipTime = gpGlobals->time + 0.75;
	}
}

void CBasePlayer::StartHurricaneKick( void )
{
	if (!acrobatics.value)
		return;

	// the kick launches 300 up, which is a jump
	if (m_iMoveMutators & MV_NOJUMP)
		return;

	if (pev->waterlevel == 3)
		return;

	if (m_fFlipTime < gpGlobals->time) {
		UTIL_MakeVectors(pev->angles);
		pev->velocity = (pev->velocity + (gpGlobals->v_forward * pev->velocity.Length2D())) + (gpGlobals->v_up * 300);

		m_fFlipTime = gpGlobals->time + 1.375;
		SetAnimation( PLAYER_HURRICANE_KICK );
		MESSAGE_BEGIN( MSG_ONE, gmsgAcrobatics, NULL, pev );
			WRITE_BYTE( ACROBATICS_HURRICANE_KICK );
		MESSAGE_END();

		EMIT_SOUND(ENT(pev), CHAN_VOICE, "fists_hurricane.wav", 1, ATTN_NORM);

		m_EFlags &= ~EFLAG_CANCEL;
		m_EFlags |= EFLAG_HURRICANE;
		ExpireSpawnProtection();

		SetThink( &CBasePlayer::EndHurricaneKick );
		pev->nextthink = gpGlobals->time + 1.4;
	}
}

void CBasePlayer::EndHurricaneKick( void )
{
	m_EFlags &= ~EFLAG_HURRICANE;
}

void CBasePlayer::TraceHitOfFlip( void )
{
	if (m_fFlipTime > gpGlobals->time && m_fSelacoIncrement < gpGlobals->time) {
		CBaseEntity *pObject = NULL;
		CBaseEntity *pClosest = NULL;

		UTIL_MakeVectors ( pev->v_angle );// so we know which way we are facing

		while ((pObject = UTIL_FindEntityInSphere( pObject, pev->origin, pev->flags & FL_FAKECLIENT ? 192 : PLAYER_SEARCH_RADIUS )) != NULL)
		{
			if (pObject->pev->takedamage != DAMAGE_NO) {
				if (pObject == this) {
					continue;
				}

				if (pObject->Classify() != CLASS_NONE && pObject->Classify() != CLASS_MACHINE)
				{
					pClosest = pObject;
				}
			}
		}
		pObject = pClosest;

		float flVol = 1.0;

		if (pObject)
		{
			ClearMultiDamage( );

			float flDamage = ::IceShatter(this, pObject);

			TraceResult tr;
			UTIL_TraceLine(pObject->pev->origin, pObject->pev->origin, dont_ignore_monsters, ENT( pev ), &tr);
			pObject->TraceAttack(pev, (gSkillData.plrDmgKick * 2) + flDamage, gpGlobals->v_forward, &tr, DMG_KICK | DMG_NEVERGIB);
			ApplyMultiDamage( pev, pev );

			EMIT_SOUND(ENT(pev), CHAN_BODY, "fists_hitbod.wav", 1, ATTN_NORM);

			if (g_pGameRules->AllowMeleeDrop() && pObject->IsPlayer())
			{
				CBasePlayer *pl = (CBasePlayer *)pObject;
				if (pl->m_pActiveItem)
				{
					CBasePlayerItem *item = pl->m_pActiveItem;
					const char *name = STRING(item->pev->classname);
					if (strcmp(name, "weapon_fists"))
						pl->DropPlayerItem((char *)name);
				}
			}

			m_iWeaponVolume = 128;
			flVol = 0.1;
			pObject->pev->velocity = (pObject->pev->velocity + (gpGlobals->v_forward * RANDOM_LONG(200,300)));
			pObject->pev->velocity.z += RANDOM_LONG(200,300);

			// Add smoke
			UTIL_MakeVectors( pev->v_angle );
			Vector smoke = pObject->pev->origin - gpGlobals->v_forward * 10;
			CSprite *pSprite = CSprite::SpriteCreate( "sprites/gunsmoke.spr", smoke, TRUE );
			if (pSprite != NULL)
			{
				pSprite->AnimateAndDie( 12 );
				pSprite->SetTransparency( kRenderTransAdd, 255, 255, 255, 80, kRenderFxNoDissipation );
				pSprite->SetScale( 0.4 );
			}
			m_iWeaponVolume = flVol * 512;
		}
		else
		{
			EMIT_SOUND(ENT(pev), CHAN_BODY, "wrench_miss1.wav", 1, ATTN_NORM);
		}

		m_fSelacoIncrement = gpGlobals->time + 0.35;
	}
}

BOOL CBasePlayer::ReleaseHeldItem(float speed) 
{
	if (m_iHoldingItem && pHeldItem != NULL) {
		UTIL_MakeVectors( pev->v_angle + pev->punchangle );
		Vector vecThrow = gpGlobals->v_forward * speed + pev->velocity;
		pHeldItem->pev->movetype = MOVETYPE_BOUNCE;
		pHeldItem->pev->velocity = vecThrow;
		m_iHoldingItem = FALSE;
		return TRUE;
	}

	return FALSE;
}

//=========================================================
// Holster (impulse 219)
//
// Puts the active weapon away so nothing is in hand. Off-hand moves
// (kick, punch, grenade, climb) keep working through GetOffhandWeapon,
// and monsters leave a gentle player alone (CBaseMonster::IsGentleTowards).
// Pressing it again draws the holstered weapon; selecting any weapon
// (slot, lastinv, weapon_*) also ends the holster.
//=========================================================
void CBasePlayer::ToggleHolster( void )
{
	if ( m_bHolstered )
		UnholsterWeapon();
	else
		HolsterWeapon();
}

BOOL CBasePlayer::CanToggleHolster( void )
{
	if ( !IsAlive() || IsObserver() )
		return FALSE;

	if ( m_pTank != NULL )
		return FALSE;

	// Let off-hand moves finish first; they restore the view model when done.
	if ( isClimbing || m_fSelacoSliding || m_fKickEndTime ||
		 m_fOffhandTime >= gpGlobals->time ||
		 FBitSet( m_EFlags, EFLAG_FORCEGRAB | EFLAG_TAUNT | EFLAG_PUNCH ) )
		return FALSE;

	return TRUE;
}

void CBasePlayer::HolsterWeapon( void )
{
	if ( m_bHolstered || !CanToggleHolster() )
		return;

	CBasePlayerItem *pItem = m_pActiveItem;
	if ( !pItem || pItem->m_pPlayer != this )
		return;

	if ( !pItem->CanHolster() )
		return;

	if ( g_pGameRules->IsCtC() && m_iHoldingChumtoad )
	{
		ClientPrint( pev, HUD_PRINTCENTER, "#CI_CantHolsterWhileCarrying" );
		return;
	}

	ReleaseHeldItem( 100 );
	ResetAutoaim();

	pItem->Holster();

	m_iHolsteredId = pItem->m_iId;
	// lastinv draws the holstered weapon again.
	if ( g_pGameRules->IsAllowedToHolsterWeapon() )
		m_pLastRef = pItem;
	else
		m_pLastItem = pItem;

	m_pActiveItem = NULL;
	m_bHolstered = TRUE;
	pev->viewmodel = 0;
	pev->weaponmodel = 0;
}

void CBasePlayer::UnholsterWeapon( void )
{
	if ( !m_bHolstered || !CanToggleHolster() )
		return;

	CBasePlayerItem *pItem = FindHolsteredItem( TRUE );
	if ( !pItem )
		return;

	// FindHolsteredItem already applied CanDrawItem, which (unlike
	// SwitchWeapon) keeps select-on-empty weapons such as an empty snowball.
	// DrawWeapon clears m_bHolstered; holster-mode rules draw the weapon on
	// the next ItemPreFrame instead of right away.
	DrawWeapon( pItem );
	m_iHolsteredId = 0;
	if ( m_pActiveItem )
		m_pActiveItem->UpdateItemInfo();
}

void CBasePlayer::ClearHolster( void )
{
	m_bHolstered = FALSE;
	m_iHolsteredId = 0;
}

// Ends the punch owned by pItem (see m_hPunchItem). Only compares pItem, never
// dereferences it, so it is safe for items already Kill()'d or Drop()'d.
void CBasePlayer::ClearPunchAction( CBaseEntity *pItem )
{
	if ( !pItem || (CBaseEntity *)m_hPunchItem != pItem )
		return;

	m_hPunchItem = NULL;
	m_fPunchEndTime = 0;
	m_EFlags &= ~EFLAG_PUNCH;
}

BOOL CBasePlayer::IsGentle( void )
{
	return m_bHolstered && m_pActiveItem == NULL && IsAlive() &&
		   gpGlobals->time >= m_flHolsterProvokeTime;
}

void CBasePlayer::ProvokeMonsters( void )
{
	m_flHolsterProvokeTime = gpGlobals->time + HOLSTER_PROVOKE_TIME;
}

// Prefers the holstered weapon; otherwise the first owned weapon. With
// fRequireDeploy only weapons that can be drawn right now qualify
// (CanDrawItem), and a fallback with ammo beats an empty select-on-empty one.
CBasePlayerItem *CBasePlayer::FindHolsteredItem( BOOL fRequireDeploy )
{
	CBasePlayerItem *pFallback = NULL;
	CBasePlayerItem *pEmptyFallback = NULL;

	for ( int i = 0; i < MAX_ITEM_TYPES; i++ )
	{
		CBasePlayerItem *pItem = m_rgpPlayerItems[i];

		while ( pItem && pItem->m_pPlayer == this )
		{
			if ( !fRequireDeploy || CanDrawItem( pItem ) )
			{
				if ( m_iHolsteredId > 0 && pItem->m_iId == m_iHolsteredId )
					return pItem;

				if ( !fRequireDeploy || pItem->CanDeploy() )
				{
					if ( !pFallback )
						pFallback = pItem;
				}
				else if ( !pEmptyFallback )
				{
					pEmptyFallback = pItem;
				}
			}

			pItem = pItem->m_pNext;
		}
	}

	return pFallback ? pFallback : pEmptyFallback;
}

// The weapon whose off-hand code (kick, punch, grenade, climb hands) runs for
// this player. Holstered players still count as armed if they carry anything.
CBasePlayerWeapon *CBasePlayer::GetOffhandWeapon( void )
{
	CBasePlayerItem *pItem = m_pActiveItem;

	if ( !pItem && m_bHolstered )
		pItem = FindHolsteredItem( FALSE );

	if ( !pItem || pItem->m_pPlayer != this )
		return NULL;

	return (CBasePlayerWeapon *)pItem->GetWeaponPtr();
}

// Puts the right view model back after an off-hand move borrowed it.
void CBasePlayer::RestoreViewModel( void )
{
	if ( m_pActiveItem && m_pActiveItem->m_pPlayer == this )
	{
		m_pActiveItem->DeployLowKey();
	}
	else if ( m_bHolstered )
	{
		pev->viewmodel = 0;
		pev->weaponmodel = 0;
	}
}

void CBasePlayer::AutoMelee()
{
	if (pev->flags & FL_FAKECLIENT) // No bots
		return;

	if (pev->flags & FL_FROZEN)
		return;

	// Runs on its own cooldown, so m_flNextAttack does not hold it
	if (IsHitStunned())
		return;

	if (g_pGameRules->IsPropHunt())
		return;

	if (g_pGameRules->IsKickTheSnowball())
		return;

	if (g_pGameRules->IsGunGame() && m_pActiveItem && m_pActiveItem->m_iId == WEAPON_KNIFE)
		return;

	if (g_pGameRules->IsShidden() && pev->fuser4 == 1 &&
		m_pActiveItem && m_pActiveItem->m_iId == WEAPON_KNIFE)
		return;

	if (m_flNextAutoMelee > gpGlobals->time)
		return;

	// Never interrupt a reload: a two-handed punch holsters the weapon, which
	// cancels the reload. Shotguns reload shell by shell (m_fInSpecialReload).
	if (m_pActiveItem)
	{
		CBasePlayerWeapon *pActive = (CBasePlayerWeapon *)m_pActiveItem->GetWeaponPtr();
		if (pActive && (pActive->m_fInReload || pActive->m_fInSpecialReload))
			return;
	}

	TraceResult tr;
	UTIL_MakeVectors(pev->v_angle);
	Vector vecSrc = GetGunPosition();
	Vector vecEnd = vecSrc + gpGlobals->v_forward * 48;

	UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, ENT(pev), &tr);

#ifndef CLIENT_DLL
	if (tr.flFraction >= 1.0)
	{
		UTIL_TraceHull(vecSrc, vecEnd, dont_ignore_monsters, head_hull, ENT( pev ), &tr);
		if ( tr.flFraction < 1.0 )
		{
			CBaseEntity *pHit = CBaseEntity::Instance( tr.pHit );
			if ( !pHit || pHit->IsBSPModel() )
				UTIL_FindHullIntersection(vecSrc, tr, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX, edict());
			vecEnd = tr.vecEndPos;
		}
	}

	if (tr.flFraction < 1.0)
	{
		CBaseEntity *pEntity = CBaseEntity::Instance(tr.pHit);
		if (pEntity && pEntity->IsAlive() && !FBitSet(pEntity->pev->flags, FL_GODMODE))
		{
			if (pEntity->Classify() != CLASS_NONE && pEntity->Classify() != CLASS_MACHINE)
			{
				CBasePlayerWeapon *pHands = GetOffhandWeapon();
				// While gentle, auto-melee leaves monsters alone; hitting them is a deliberate choice.
				if (pHands && g_pGameRules->PlayerRelationship( this, pEntity ) != GR_TEAMMATE &&
					!(IsGentle() && !pEntity->IsPlayer()))
				{
					if (RANDOM_LONG(0,1))
						pHands->StartKick(m_iHoldingItem);
					else
						pHands->StartPunch(m_iHoldingItem);
					ReleaseHeldItem(RANDOM_LONG(300,500));
				}
			}
		}

		m_flNextAutoMelee = gpGlobals->time + 0.75;
		return;
	}
	else
	{
		CBaseEntity *pObject = NULL;
		CBaseEntity *pClosest = NULL;
		Vector vecLOS;
		float flMaxDot = VIEW_FIELD_NARROW;
		float flDot;

		while ((pObject = UTIL_FindEntityInSphere( pObject, pev->origin, 96 )) != NULL)
		{
			if (strstr(interactiveitems.string, STRING(pObject->pev->classname)) != NULL &&
				pObject->pev->owner != edict())
			{
				vecLOS = (VecBModelOrigin( pObject->pev ) - (pev->origin + pev->view_ofs));
				vecLOS = UTIL_ClampVectorToBox( vecLOS, pObject->pev->size * 0.5 );
				flDot = DotProduct (vecLOS , gpGlobals->v_forward);
				if (flDot > flMaxDot)
				{
					pClosest = pObject;
					flMaxDot = flDot;
				}
			}
		}

		if ( pClosest ) {
			CBasePlayerWeapon *pHands = GetOffhandWeapon();
			if (pHands)
			{
				pHands->StartKick(m_iHoldingItem);
				m_flNextAutoMelee = gpGlobals->time + 0.75;
				return;
			}
		}
	}
#endif

	m_flNextAutoMelee = gpGlobals->time + 0.25;
}

void CBasePlayer::Celebrate( void )
{
	if (pev->waterlevel == 3)
		return;

	if (!IsAlive())
		return;

	if (m_fCelebrateTime < gpGlobals->time) {
		m_fCelebrateTime = gpGlobals->time + 6.5;
		SetAnimation( PLAYER_CELEBRATE );

		// Trophy icon and camera work to show off the winner!
		MESSAGE_BEGIN(MSG_ONE, gmsgStatusIcon, NULL, edict());
			WRITE_BYTE(1);
			WRITE_STRING("cam_winner");
		MESSAGE_END();
	}
}

static int ForceGrabClassToType( const char *cls )
{
	if (!cls || !cls[0])
		return 0;

	if (strcmp(cls, "weaponbox") == 0)
		return 4;
	if (strncmp(cls, "weapon_", 7) == 0)
		return 1;
	if (strncmp(cls, "item_", 5) == 0)
		return 2;
	if (strncmp(cls, "rune_", 5) == 0)
		return 3;
	if (strncmp(cls, "ammo_", 5) == 0)
		return 5;

	return 0;
}

class CGrabWeapon : public CBaseEntity
{
public:
	void Precache ( void );
	void Spawn( void );
	void EXPORT GrabWeaponThink( void );
	void EXPORT GrabWeaponTouch( CBaseEntity *pOther );
	virtual int ObjectCaps( void ) { return (CBaseEntity::ObjectCaps() & ~FCAP_ACROSS_TRANSITION) | FCAP_PORTAL; }

private:
	EHANDLE m_hOwner;
	enum {
		ATTRACT = 0,
		REPEL
	};
	float m_fExpireTime = 0;
};

LINK_ENTITY_TO_CLASS( monster_grabweapon, CGrabWeapon );

void CGrabWeapon::Precache( void )
{
	PRECACHE_MODEL("models/w_weapons.mdl");
}

void CGrabWeapon::Spawn( void )
{
	Precache();
	pev->movetype = MOVETYPE_BOUNCEMISSILE;
	pev->gravity = 0.0;
	pev->solid = SOLID_TRIGGER;
	pev->health = 1;
	pev->takedamage = DAMAGE_NO;
	pev->classname = MAKE_STRING("monster_grabweapon");

	SET_MODEL( edict(), "models/w_weapons.mdl");

	UTIL_SetSize(pev, Vector( -4,-4,-4 ), Vector(4, 4, 4));

	if ( pev->owner )
		m_hOwner = Instance(pev->owner);
	pev->owner = NULL;

	SetThink(&CGrabWeapon::GrabWeaponThink);
	SetTouch(&CGrabWeapon::GrabWeaponTouch);

	MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
		WRITE_BYTE( TE_BEAMENTS );
		WRITE_SHORT(entindex());	// entity
		WRITE_SHORT(m_hOwner->entindex());
		WRITE_SHORT(g_sModelIndexSmoke2);	// model
		WRITE_BYTE( 0 );
		WRITE_BYTE( 1 );
		WRITE_BYTE( 100 ); // life
		WRITE_BYTE( 10 );  // width
		WRITE_BYTE( 0 );  // amp
		WRITE_BYTE( 200 );   // r, g, b
		WRITE_BYTE( 160 );   // r, g, b
		WRITE_BYTE( 255 );   // r, g, b
		WRITE_BYTE( 100 );	// brightness
		WRITE_BYTE( 1 ); // scroll
	MESSAGE_END();  // move PHS/PVS data sending into here (SEND_ALL, SEND_PVS, SEND_PHS)

	m_fExpireTime = gpGlobals->time + 5.0;
	pev->nextthink = gpGlobals->time + 0.1;
}

void CGrabWeapon::GrabWeaponThink( void )
{
	Vector vecDir;
	
	if (pev->iuser1 == ATTRACT)
		vecDir = ( m_hOwner->pev->origin - pev->origin );
	else if (pev->vuser2.Length() > 0.1f)
		vecDir = pev->vuser2; // direction locked in by player when REPEL was triggered
	else
		vecDir = ( pev->enemy->v.origin - pev->origin );

	vecDir = vecDir.Normalize();

	if (pev->iuser1 == ATTRACT)
		pev->velocity = vecDir * 400;
	else
		pev->velocity = vecDir * 1900;

	if ((m_hOwner && !m_hOwner->IsAlive()))
	{
		STOP_SOUND(m_hOwner->edict(), CHAN_VOICE, "odetojoy.wav");
		SetThink(NULL);
		pev->nextthink = -1;
		UTIL_Remove(this);
	}

	// Expire after 5 seconds if it hasn't hit anything.
	if (gpGlobals->time > m_fExpireTime)
	{
		if (m_hOwner)
		{
			if (m_hOwner->IsPlayer() && m_hOwner->IsAlive())
				((CBasePlayer*)(CBaseEntity*)m_hOwner)->EndForceGrab();

			STOP_SOUND(m_hOwner->edict(), CHAN_VOICE, "odetojoy.wav");
		}

		SetThink(NULL);
		pev->nextthink = -1;
		UTIL_Remove(this);
		return;
	}

	pev->nextthink = gpGlobals->time + 0.1;
}

void CGrabWeapon::GrabWeaponTouch( CBaseEntity *pOther )
{
	if (!pOther)
		return;

	// REPEL mode: the banana has been bounced back at an enemy. It must
	// damage the first player it strikes (any enemy in its path, not
	// only the original target) and disappear on any non-player contact
	// (world brush, breakable, etc.) so it never bounces indefinitely.
	if (pev->iuser1 == REPEL && pOther != (CBaseEntity*)m_hOwner)
	{
		if (pOther->IsPlayer())
		{
			ClearMultiDamage();
			pOther->TakeDamage(pev, m_hOwner ? m_hOwner->pev : pev, 100, DMG_CLUB);
		}
		UTIL_Remove(this);
		return;
	}

	if (pOther->IsPlayer())
	{
		if (((CBaseEntity*)m_hOwner) == pOther)
		{
			CBasePlayer *plr = (CBasePlayer *)pOther;
			plr->m_EFlags &= ~EFLAG_FORCEGRAB;
			plr->m_fForceGrabTime = 0;

			if (plr->m_pActiveItem)
			{
				((CBasePlayerWeapon *)plr->m_pActiveItem)->m_flNextPrimaryAttack = 
				((CBasePlayerWeapon *)plr->m_pActiveItem)->m_flNextSecondaryAttack = 
				((CBasePlayerWeapon *)plr->m_pActiveItem)->GetNextAttackDelay(0);
			}

			int iType = pev->iuser2;
			if (iType == 4)
			{
				// Weaponbox: teleport the original onto the grabber and
				// invoke its existing Touch handler to unpack it.
				CBaseEntity *pBox = NULL;
				if (!FNullEnt(pev->enemy))
					pBox = CBaseEntity::Instance(pev->enemy);
				if (pBox)
				{
					pBox->pev->effects &= ~EF_NODRAW;
					pBox->pev->solid = SOLID_TRIGGER;
					pBox->pev->flags |= FL_ONGROUND;
					UTIL_SetOrigin(pBox->pev, plr->pev->origin);
					DispatchTouch(pBox->edict(), plr->edict());
				}
			}
			else if ((iType >= 1 && iType <= 3) || iType == 5)
			{
				// World pickup: resurrect the hidden original onto the
				// grabber and dispatch its own touch handler. This avoids
				// quirks in GiveNamedItem (FL_ONGROUND requirement for
				// CRune::RuneTouch, DROP_TO_FLOOR failure for CItem::Spawn,
				// etc.) and grants whatever the original class would grant.
				CBaseEntity *pOrig = NULL;
				if (!FNullEnt(pev->enemy))
					pOrig = CBaseEntity::Instance(pev->enemy);
				if (pOrig && !(pOrig->pev->flags & FL_KILLME))
				{
					const char *szExpectedClass = STRING(pev->message);
					const char *szActualClass = STRING(pOrig->pev->classname);
					int iResolvedType = ForceGrabClassToType(szActualClass);

					// A cached edict can be recycled while the projectile is in-flight.
					// Refuse to dispatch with a mismatched class/type.
					if (!iResolvedType || strcmp(szExpectedClass, szActualClass) != 0)
					{
						ALERT(at_aiconsole, "ForceGrab: stale world item reference (expected %s, got %s)\n", szExpectedClass, szActualClass);
						STOP_SOUND(pOther->edict(), CHAN_VOICE, "odetojoy.wav");
						UTIL_Remove(this);
						return;
					}

					iType = iResolvedType;
					pev->iuser2 = iType;

					// Cancel any pending respawn think so it doesn't fire
					// while we briefly resurrect the entity.
					pOrig->SetThink( NULL );
					pOrig->pev->nextthink = -1;

					// Restore the per-class touch handler we cleared in
					// AcquireForceGrabWorldItem.
					if (iType == 1)
						pOrig->SetTouch( &CBasePlayerItem::DefaultTouch );
					else if (iType == 2)
						pOrig->SetTouch( &CItem::ItemTouch );
					else if (iType == 3)
						pOrig->SetTouch( &CRune::RuneTouch );
					else /* iType == 5 */
						pOrig->SetTouch( &CBasePlayerAmmo::DefaultTouch );

					pOrig->pev->effects &= ~EF_NODRAW;
					pOrig->pev->solid    = SOLID_TRIGGER;
					pOrig->pev->flags   |= FL_ONGROUND; // CRune::RuneTouch requires this
					// NOTE: Do NOT move the entity onto the grabber here.
					// DispatchTouch fires the touch handler directly without
					// a position/trace check, and the engine's respawn pipeline
					// (VecWeaponRespawnSpot, CItem::Materialize, ammo Materialize)
					// uses pev->origin to pick the respawn location. Keeping
					// the entity at its original spot guarantees it respawns
					// where it started.

					DispatchTouch(pOrig->edict(), plr->edict());

					// Pickup-failure cleanup: if the touch handler did not
					// consume the entity (player already had the rune,
					// CanHaveItem returned FALSE, etc.) it is sitting visible
					// at the grabber's feet. Re-hide and queue a respawn so it
					// returns to its original spot.
					if (!FNullEnt(pOrig->edict()) &&
						!(pOrig->pev->flags & FL_KILLME) &&
						pOrig->pev->movetype != MOVETYPE_FOLLOW &&
						!(pOrig->pev->effects & EF_NODRAW))
					{
						// Restore the original spawn location stashed in vuser1 by
						// AcquireForceGrabWorldItem so the item respawns where it
						// started, not at the grabber's feet.
						UTIL_SetOrigin(pOrig->pev, pOrig->pev->vuser1);

						pOrig->pev->effects |= EF_NODRAW;
						pOrig->pev->solid    = SOLID_NOT;
						pOrig->SetTouch( NULL );

						if (iType == 1)
						{
							pOrig->SetThink( &CBasePlayerItem::AttemptToMaterialize );
							pOrig->pev->nextthink = g_pGameRules->FlWeaponRespawnTime( (CBasePlayerItem*)pOrig );
						}
						else if (iType == 2)
						{
							pOrig->SetThink( &CItem::Materialize );
							pOrig->pev->nextthink = g_pGameRules->FlItemRespawnTime( (CItem*)pOrig );
						}
						else if (iType == 5)
						{
							pOrig->SetThink( &CBasePlayerAmmo::Materialize );
							pOrig->pev->nextthink = g_pGameRules->FlAmmoRespawnTime( (CBasePlayerAmmo*)pOrig );
						}
						else /* rune */
						{
							pOrig->SetThink( &CBaseEntity::SUB_Remove );
							pOrig->pev->nextthink = gpGlobals->time + 0.1f;
						}
					}
				}
			}
			else
			{
				// Existing player-steal path. A holstered grabber also takes the
				// weapon; SelectItem draws it and ends the holster.
				if (plr->m_pActiveItem || plr->m_bHolstered)
				{
					if (!plr->HasNamedPlayerItem(STRING(pev->message)))
						plr->GiveNamedItem(STRING(pev->message));
					plr->SelectItem(STRING(pev->message));
				}
			}

			// Restore the holstered view model for world-item paths. The
			// player-steal path's SelectItem above already deployed the new
			// active weapon, so skip there.
			if (iType != 0 && plr->m_pActiveItem &&
				!FBitSet(plr->m_pActiveItem->iFlags(), ITEM_FLAG_SINGLE_HAND))
			{
				plr->m_pActiveItem->DeployLowKey();
			}

			STOP_SOUND(pOther->edict(), CHAN_VOICE, "odetojoy.wav");
			// Play catch sound
			EMIT_SOUND_DYN(pOther->edict(), CHAN_WEAPON, "items/gunpickup2.wav", 1.0, ATTN_NORM, 0, 98 + RANDOM_LONG(0,3)); 
			UTIL_Remove(this);
		}
	}
}

//=========================================================
// FindForceGrabWorldItem
//
// Sweeps a bounded sphere along the aim ray looking for a world
// pickup entity (weapon_*, item_*, rune_*, weaponbox) that
// UTIL_TraceLine would miss because those entities are SOLID_TRIGGER.
//
// Walks 0..1024 units in 64-unit steps with a 32-unit search radius;
// returns the first matching entity or NULL.
//=========================================================
CBaseEntity *CBasePlayer::FindForceGrabWorldItem( const Vector &vecSrc, const Vector &vecDir )
{
	if (!g_pGameRules->IsMultiplayer())
		return NULL;

	for (int i = 0; i <= 16; i++)
	{
		Vector pt = vecSrc + vecDir * ((float)i * 64.0f);
		CBaseEntity *pEnt = NULL;
		while ((pEnt = UTIL_FindEntityInSphere(pEnt, pt, 32.0f)) != NULL)
		{
			if (pEnt == this)
				continue;
			if (pEnt->pev->effects & EF_NODRAW)
				continue;

			// Skip items currently attached to a player's inventory
			// (AttachToPlayer sets MOVETYPE_FOLLOW). Do NOT skip on
			// pev->owner alone — weaponboxes dropped on death/drop keep
			// pev->owner pointing at the dropper, and we want those to
			// be force-grabbable.
			if (pEnt->pev->movetype == MOVETYPE_FOLLOW)
				continue;

			const char *cls = STRING(pEnt->pev->classname);
			if (!cls || !cls[0])
				continue;

			if (strncmp(cls, "weapon_", 7) == 0 ||
				strncmp(cls, "item_", 5) == 0 ||
				strncmp(cls, "rune_", 5) == 0 ||
				strncmp(cls, "ammo_", 5) == 0 ||
				strcmp(cls, "weaponbox") == 0)
			{
				return pEnt;
			}
		}
	}
	return NULL;
}

//=========================================================
// AcquireForceGrabWorldItem
//
// Spawns the monster_grabweapon proxy for a world pickup and
// hides the original immediately, queueing the engine's standard
// respawn pipeline.
//=========================================================
static void AcquireForceGrabWorldItem( CBasePlayer *pPlayer, CBaseEntity *pWorld )
{
	if (!pPlayer || !pWorld)
		return;

	const char *cls = STRING(pWorld->pev->classname);
	int iType = ForceGrabClassToType(cls);
	if (!iType)
		return;

	// Spawn the proxy 64u above the world item so it floats at chest
	// height and is easier to control, instead of dragging along the
	// ground.
	Vector vecSpawn = pWorld->pev->origin;
	vecSpawn.z += 64.0f;

	CBaseEntity *pProj = CBaseEntity::Create(
		"monster_grabweapon",
		vecSpawn,
		Vector(-90, pPlayer->pev->angles.y + 90, -90),
		pPlayer->edict());
	if (!pProj)
		return;

	pProj->pev->message = pWorld->pev->classname;
	pProj->pev->enemy   = pWorld->edict();
	pProj->pev->iuser2  = iType;

	// Override the proxy's model with the source entity's model so the
	// player sees the actual item/rune/weapon/box flying toward them
	// (CGrabWeapon::Spawn defaults to w_weapons.mdl, which only suits
	// the player-steal path).
	if (!FStringNull(pWorld->pev->model))
		SET_MODEL(pProj->edict(), STRING(pWorld->pev->model));
	pProj->pev->body = pWorld->pev->body;
	pProj->pev->skin = pWorld->pev->skin;

	pPlayer->m_Banana = pProj;

	STOP_SOUND(pPlayer->edict(), CHAN_VOICE, "heaven.wav");
	EMIT_SOUND(pPlayer->edict(), CHAN_VOICE, "odetojoy.wav", 1, ATTN_NORM);

	// Remember the original spawn location so the item respawns there
	// (not at the grabber's location) if the pickup fails or is cancelled.
	pWorld->pev->vuser1 = pWorld->pev->origin;

	// Hide the original immediately and queue it on the engine's
	// existing respawn pipeline. On cancel/repel/death this remains
	// NODRAW until Materialize fires; acceptable because the 2.5 s
	// grab cooldown is well under the 20-30 s respawn time.
	pWorld->pev->effects |= EF_NODRAW;
	pWorld->SetTouch( NULL );

	if (iType == 1)            // weapon_
	{
		pWorld->pev->solid = SOLID_NOT;
		pWorld->SetThink( &CBasePlayerItem::AttemptToMaterialize );
		pWorld->pev->nextthink = g_pGameRules->FlWeaponRespawnTime( (CBasePlayerItem*)pWorld );
	}
	else if (iType == 2)       // item_
	{
		pWorld->pev->solid = SOLID_NOT;
		pWorld->SetThink( &CItem::Materialize );
		pWorld->pev->nextthink = g_pGameRules->FlItemRespawnTime( (CItem*)pWorld );
	}
	else if (iType == 3)       // rune_  -- consumed; let it linger NODRAW
	{                          // briefly so REPEL still has a valid enemy.
		pWorld->pev->solid = SOLID_NOT;
		pWorld->SetThink( &CBaseEntity::SUB_Remove );
		pWorld->pev->nextthink = gpGlobals->time + 3.0f;
	}
	else if (iType == 5)       // ammo_
	{
		pWorld->pev->solid = SOLID_NOT;
		pWorld->SetThink( &CBasePlayerAmmo::Materialize );
		pWorld->pev->nextthink = g_pGameRules->FlAmmoRespawnTime( (CBasePlayerAmmo*)pWorld );
	}
	else                       // weaponbox -- keep solid; we'll teleport
	{                          // it onto the grabber at ATTRACT touch.
		// hidden via EF_NODRAW + SetTouch(NULL); leave solid so engine
		// physics still keep it grounded.
	}
}

void CBasePlayer::StartForceGrab( void )
{
	if (pev->waterlevel == 3)
		return;

	if (m_fOffhandTime >= gpGlobals->time)
		return;

	if (g_pGameRules->MutatorEnabled(MUTATOR_RICOCHET))
		return;

	if (!g_pGameRules->IsAllowedToDropWeapon(this))
	{
		ClientPrint(pev, HUD_PRINTCENTER, "#CI_ForcegrabDisabledInThis");
		m_fOffhandTime = gpGlobals->time + 0.5;
		return;
	}

	// Already got a hook, fly it back in the direction the player is
	// currently aiming (locked in at the moment of trigger).
	if (m_Banana)
	{
		UTIL_MakeVectors( pev->v_angle );
		m_Banana->pev->vuser2 = gpGlobals->v_forward;
		m_Banana->pev->iuser1 = 1;
		STOP_SOUND(edict(), CHAN_VOICE, "odetojoy.wav");
		EMIT_SOUND(edict(), CHAN_VOICE, "weapons/glauncher.wav", 1, ATTN_NORM);
		EndForceGrab();
		return;
	}

	if (m_fForceGrabTime >= gpGlobals->time)
		return;

	TraceResult tr;
	UTIL_MakeVectors( pev->v_angle );
	Vector vecSrc = GetGunPosition( );
	Vector vecDir = gpGlobals->v_forward;

	UTIL_TraceLine(vecSrc, vecSrc + vecDir * 8192, dont_ignore_monsters, edict(), &tr);

	m_EFlags &= ~EFLAG_CANCEL;
	m_EFlags |= EFLAG_FORCEGRAB;
	// SetAnimation( PLAYER_FORCEGRAB );

	EMIT_SOUND(ENT(pev), CHAN_VOICE, "heaven.wav", 1, ATTN_NORM);

	// Put gun away
	if (m_pActiveItem && !FBitSet(m_pActiveItem->iFlags(), ITEM_FLAG_SINGLE_HAND))
	{
		((CBasePlayerWeapon *)m_pActiveItem)->m_flNextPrimaryAttack = 
		((CBasePlayerWeapon *)m_pActiveItem)->m_flNextSecondaryAttack = 
		((CBasePlayerWeapon *)m_pActiveItem)->GetNextAttackDelay(25.0);
		//arbitrary long time to prevent weapon use during grab

		m_pActiveItem->Holster();
	}

	m_Banana = NULL;

	// Hit!
	CBaseEntity *pHit = CBaseEntity::Instance( tr.pHit );

	// --- Snowball forcegrab ---
	// Grab a kts_snowball that is slow enough to control (<= 75 u/s).
	// Uses pev->owner to track the grabber and pev->iuser1 for mode (0=attract, 1=repel).
	// The tap-again path already sets m_Banana->pev->iuser1 = 1, which BallThink reads as repel.
	if (!m_Banana && pHit && FClassnameIs(pHit->pev, "kts_snowball") &&
		pHit->pev->velocity.Length() <= 75.0f &&
		FNullEnt(pHit->pev->owner))  // not already grabbed
	{
		pHit->pev->owner  = edict();  // store grabber (also disables self-collision)
		pHit->pev->iuser1 = 0;        // attract mode
		m_Banana = pHit;

		STOP_SOUND(edict(), CHAN_VOICE, "heaven.wav");
		EMIT_SOUND(edict(), CHAN_VOICE, "odetojoy.wav", 1, ATTN_NORM);
	}

	if (pHit && pHit->IsPlayer())
	{
		CBasePlayer *plr = (CBasePlayer *)pHit;
		if (plr->m_pActiveItem &&
			g_pGameRules->PlayerRelationship( this, pHit ) != GR_TEAMMATE &&
			stricmp(STRING(plr->m_pActiveItem->pev->classname), "weapon_fists") != 0)
		{
			m_Banana = CBaseEntity::Create("monster_grabweapon", tr.vecEndPos, Vector(-90, pev->angles.y + 90, -90), edict());
			if (m_Banana)
			{
				m_Banana->pev->body = plr->m_pActiveItem->m_iId - 1;
				m_Banana->pev->message = plr->m_pActiveItem->pev->classname;
				m_Banana->pev->enemy = pHit->edict();

				STOP_SOUND(edict(), CHAN_VOICE, "heaven.wav");
				EMIT_SOUND(edict(), CHAN_VOICE, "odetojoy.wav", 1, ATTN_NORM);

				ClientPrint(plr->pev, HUD_PRINTCENTER, "#CI_YourWeaponHasBeen");
				if (plr->m_pActiveItem->m_iId < 32)
					plr->pev->weapons &= ~(1<<plr->m_pActiveItem->m_iId);
				else
					plr->m_iWeapons2 &= ~(1<<(plr->m_pActiveItem->m_iId - 32));
				plr->m_pActiveItem->SetThink( &CBasePlayerItem::DestroyItem );
				plr->m_pActiveItem->pev->nextthink = gpGlobals->time + 0.1;
			}
		}
	}

	// World-item tractor: if nothing was grabbed via the trace path,
	// sweep along the aim ray for weapon_/item_/rune_/weaponbox.
	if (!m_Banana)
	{
		CBaseEntity *pWorld = FindForceGrabWorldItem(vecSrc, vecDir);
		if (pWorld)
			AcquireForceGrabWorldItem(this, pWorld);
	}

	m_fForceGrabTime = gpGlobals->time + 2.5;

	if (!m_Banana)
	{
		SetThink( &CBasePlayer::TryGrabAgain );
		pev->nextthink = gpGlobals->time + 0.25;
	}
}

void CBasePlayer::TryGrabAgain( void )
{
	if (pev->waterlevel == 3)
		return;

	// ALERT(at_aiconsole, "x=%.2f, y=%.2f, z=%.2f\n", pev->angles.x, pev->angles.y, pev->angles.z);

	if (m_fForceGrabTime > gpGlobals->time) {
		TraceResult tr;
		UTIL_MakeVectors( pev->v_angle );
		Vector vecSrc = GetGunPosition( );
		Vector vecDir = gpGlobals->v_forward;

		UTIL_TraceLine(vecSrc, vecSrc + vecDir * 8192, dont_ignore_monsters, edict(), &tr);

		m_Banana = NULL;

		// Hit!
		CBaseEntity *pHit = CBaseEntity::Instance( tr.pHit );

		// --- Snowball forcegrab (retry window) ---
		if (!m_Banana && pHit && FClassnameIs(pHit->pev, "kts_snowball") &&
			pHit->pev->velocity.Length() <= 75.0f &&
			FNullEnt(pHit->pev->owner))
		{
			pHit->pev->owner  = edict();
			pHit->pev->iuser1 = 0; // attract mode
			m_Banana = pHit;

			STOP_SOUND(edict(), CHAN_VOICE, "heaven.wav");
			EMIT_SOUND(edict(), CHAN_VOICE, "odetojoy.wav", 1, ATTN_NORM);

			pev->nextthink = -1;
		}

		if (pHit && pHit->IsPlayer())
		{
			CBasePlayer *plr = (CBasePlayer *)pHit;
			if (plr->m_pActiveItem &&
				g_pGameRules->PlayerRelationship( this, pHit ) != GR_TEAMMATE &&
				stricmp(STRING(plr->m_pActiveItem->pev->classname), "weapon_fists") != 0)
			{
				m_Banana = CBaseEntity::Create("monster_grabweapon", tr.vecEndPos, Vector(-90, pev->angles.y + 90, -90), edict());
				if (m_Banana)
				{
					m_Banana->pev->body = plr->m_pActiveItem->m_iId - 1;
					m_Banana->pev->message = plr->m_pActiveItem->pev->classname;
					m_Banana->pev->enemy = pHit->edict();

					STOP_SOUND(edict(), CHAN_VOICE, "heaven.wav");
					EMIT_SOUND(edict(), CHAN_VOICE, "odetojoy.wav", 1, ATTN_NORM);

					ClientPrint(plr->pev, HUD_PRINTCENTER, "#CI_YourWeaponHasBeen");
					if (plr->m_pActiveItem->m_iId < 32)
						plr->pev->weapons &= ~(1<<plr->m_pActiveItem->m_iId);
					else
						plr->m_iWeapons2 &= ~(1<<(plr->m_pActiveItem->m_iId - 32));
					plr->m_pActiveItem->SetThink( &CBasePlayerItem::DestroyItem );
					plr->m_pActiveItem->pev->nextthink = gpGlobals->time + 0.1;

					pev->nextthink = -1;
				}
			}
		}

		// World-item tractor retry: sweep for weapon_/item_/rune_/weaponbox.
		if (!m_Banana)
		{
			CBaseEntity *pWorld = FindForceGrabWorldItem(vecSrc, vecDir);
			if (pWorld)
			{
				AcquireForceGrabWorldItem(this, pWorld);
				if (m_Banana)
					pev->nextthink = -1;
			}
		}

		if (!m_Banana)
		{
			pev->nextthink = gpGlobals->time + 0.25;
		}
	}
	else
	{
		pev->nextthink = -1;
		EndForceGrab();
	}
}

void CBasePlayer::EndForceGrab( void )
{
	if (m_pActiveItem && !FBitSet(m_pActiveItem->iFlags(), ITEM_FLAG_SINGLE_HAND))
	{
		((CBasePlayerWeapon *)m_pActiveItem)->m_flNextPrimaryAttack = 
		((CBasePlayerWeapon *)m_pActiveItem)->m_flNextSecondaryAttack = 
		((CBasePlayerWeapon *)m_pActiveItem)->GetNextAttackDelay(0);
		m_fForceGrabTime = 0;
		m_pActiveItem->DeployLowKey();
	}

	m_fForceGrabTime = gpGlobals->time + 2.5; // prevent immediate regrab

	STOP_SOUND(edict(), CHAN_VOICE, "heaven.wav");
	STOP_SOUND(edict(), CHAN_VOICE, "odetojoy.wav");
	m_EFlags &= ~EFLAG_FORCEGRAB;
	m_Banana = NULL;
}

//=========================================================
//=========================================================
void CBasePlayer::CheatImpulseCommands( int iImpulse, BOOL m_iFromClient )
{
#if !defined( HLDEMO_BUILD )
	if ( m_iFromClient && g_psv_cheats->value == 0.0 )
	{
		if (!FBitSet(pev->flags, FL_GODMODE) && iImpulse)
		{
			CGrenade::Vest( pev, pev->origin, gSkillData.plrDmgVest );
			if (IsAlive())
			{
				ClearMultiDamage();
				pev->health = 0; // without this, player can walk as a ghost.
				Killed(pev, pev, GIB_ALWAYS);
			}
			ClientPrint(pev, HUD_PRINTCENTER, "#CI_NoCheatersWhenSv");
		}
		return;
	}

	CBaseEntity *pEntity;
	TraceResult tr;

	switch ( iImpulse )
	{
	case 76:
		{
			// W_Precache always precaches the grunt (insurrection instant mutator).
			UTIL_MakeVectors( Vector( 0, pev->v_angle.y, 0 ) );
			Create("monster_human_grunt", pev->origin + gpGlobals->v_forward * 128, pev->angles);
			break;
		}


	case 101:
		gEvilImpulse101 = TRUE;
		GiveNamedItem( "item_suit" );
		GiveNamedItem( "item_battery" );
		GiveNamedItem( "weapon_crowbar" );
		GiveNamedItem( "weapon_knife" );
		GiveNamedItem( "weapon_9mmhandgun" );
		GiveNamedItem( "ammo_9mmclip" );
		GiveNamedItem( "weapon_shotgun" );
		GiveNamedItem( "ammo_buckshot" );
		GiveNamedItem( "weapon_9mmAR" );
		GiveNamedItem( "ammo_9mmAR" );
		GiveNamedItem( "ammo_ARgrenades" );
		GiveNamedItem( "weapon_handgrenade" );
		GiveNamedItem( "weapon_tripmine" );
#ifndef OEM_BUILD
		GiveNamedItem( "weapon_357" );
		GiveNamedItem( "ammo_357" );
		GiveNamedItem( "weapon_crossbow" );
		GiveNamedItem( "ammo_crossbow" );
		GiveNamedItem( "weapon_egon" );
		GiveNamedItem( "weapon_gauss" );
		GiveNamedItem( "ammo_gaussclip" );
		GiveNamedItem( "weapon_rpg" );
		GiveNamedItem( "ammo_rpgclip" );
		GiveNamedItem( "weapon_satchel" );
		GiveNamedItem( "weapon_snark" );
		GiveNamedItem( "weapon_hornetgun" );
		GiveNamedItem( "weapon_vest" );
		GiveNamedItem( "weapon_chumtoad" );
		GiveNamedItem( "weapon_sniperrifle" );
		GiveNamedItem( "weapon_railgun" );
		GiveNamedItem( "weapon_cannon" );
		GiveNamedItem( "weapon_mag60" );
		GiveNamedItem( "weapon_chaingun" );
		GiveNamedItem( "weapon_glauncher" );
		GiveNamedItem( "weapon_smg" );
		GiveNamedItem( "weapon_usas" );
		GiveNamedItem( "weapon_fists" );
		GiveNamedItem( "weapon_wrench" );
		GiveNamedItem( "weapon_snowball" );
		GiveNamedItem( "weapon_chainsaw" );
		GiveNamedItem( "weapon_12gauge" );
		GiveNamedItem( "weapon_nuke" );
		GiveNamedItem( "weapon_deagle" );
		GiveNamedItem( "weapon_dual_deagle" );
		GiveNamedItem( "weapon_dual_rpg" );
		GiveNamedItem( "weapon_dual_mag60" );
		GiveNamedItem( "weapon_dual_smg" );
		GiveNamedItem( "weapon_dual_wrench" );
		GiveNamedItem( "weapon_dual_usas" );
		GiveNamedItem( "weapon_freezegun" );
		GiveNamedItem( "weapon_rocketcrowbar" );
		GiveNamedItem( "weapon_dual_railgun" );
		GiveNamedItem( "weapon_gravitygun" );
		GiveNamedItem( "weapon_flamethrower" );
		GiveNamedItem( "weapon_dual_flamethrower" );
		GiveNamedItem( "weapon_dual_chaingun" );
		GiveNamedItem( "weapon_ashpod" );
		GiveNamedItem( "weapon_sawedoff" );
		GiveNamedItem( "weapon_dual_sawedoff" );
		GiveNamedItem( "weapon_dual_hornetgun" );
		GiveNamedItem( "weapon_fingergun" );
		GiveNamedItem( "weapon_zapgun" );
		GiveNamedItem( "weapon_dual_glock" );
		GiveNamedItem( "weapon_vice" );
#endif
		gEvilImpulse101 = FALSE;
		break;

	case 102:
		// Gibbage!!!
		CGib::SpawnRandomGibs( pev, 1, 1 );

		UTIL_BloodDrips( pev->origin, g_vecAttackDir, iceblood.value ? BLOOD_COLOR_BLUE : BLOOD_COLOR_RED, 100 );

		break;

	case 103:
		// What the hell are you doing?
		pEntity = FindEntityForward( this );
		if ( pEntity )
		{
			CBaseMonster *pMonster = pEntity->MyMonsterPointer();
			if ( pMonster )
				pMonster->ReportAIState();
		}
		break;

	case 104:
		// Dump all of the global state varaibles (and global entity names)
		gGlobalState.DumpGlobals();
		break;

	case	105:// player makes no sound for monsters to hear.
		{
			if ( m_fNoPlayerSound )
			{
				ALERT ( at_console, "Player is audible\n" );
				m_fNoPlayerSound = FALSE;
			}
			else
			{
				ALERT ( at_console, "Player is silent\n" );
				m_fNoPlayerSound = TRUE;
			}
			break;
		}

	case 106:
		// Give me the classname and targetname of this entity.
		pEntity = FindEntityForward( this );
		if ( pEntity )
		{
			ALERT ( at_console, "Classname: %s", STRING( pEntity->pev->classname ) );
			
			if ( !FStringNull ( pEntity->pev->targetname ) )
			{
				ALERT ( at_console, " - Targetname: %s\n", STRING( pEntity->pev->targetname ) );
			}
			else
			{
				ALERT ( at_console, " - TargetName: No Targetname\n" );
			}

			ALERT ( at_console, "Model: %s\n", STRING( pEntity->pev->model ) );
			if ( pEntity->pev->globalname )
				ALERT ( at_console, "Globalname: %s\n", STRING( pEntity->pev->globalname ) );
		}
		break;

	case 107:
		{
			TraceResult tr;

			edict_t		*pWorld = g_engfuncs.pfnPEntityOfEntIndex( 0 );

			UTIL_MakeVectors(pev->v_angle);
			Vector start = pev->origin + pev->view_ofs;
			Vector end = start + gpGlobals->v_forward * 1024;
			UTIL_TraceLine( start, end, ignore_monsters, edict(), &tr );
			if ( tr.pHit )
				pWorld = tr.pHit;
			const char *pTextureName = TRACE_TEXTURE( pWorld, start, end );
			if ( pTextureName )
				ALERT( at_console, "Texture: %s\n", pTextureName );
		}
		break;
	case	195:// show shortest paths for entire level to nearest node
		{
			Create("node_viewer_fly", pev->origin, pev->angles);
		}
		break;
	case	196:// show shortest paths for entire level to nearest node
		{
			Create("node_viewer_large", pev->origin, pev->angles);
		}
		break;
	case	197:// show shortest paths for entire level to nearest node
		{
			Create("node_viewer_human", pev->origin, pev->angles);
		}
		break;
	case	199:// show nearest node and all connections
		{
			ALERT ( at_console, "%d\n", WorldGraph.FindNearestNode ( pev->origin, bits_NODE_GROUP_REALM ) );
			WorldGraph.ShowNodeConnections ( WorldGraph.FindNearestNode ( pev->origin, bits_NODE_GROUP_REALM ) );
		}
		break;
	case	202:// Random blood splatter
		UTIL_MakeVectors(pev->v_angle);
		UTIL_TraceLine ( pev->origin + pev->view_ofs, pev->origin + pev->view_ofs + gpGlobals->v_forward * 128, ignore_monsters, ENT(pev), & tr);

		if ( tr.flFraction != 1.0 )
		{// line hit something, so paint a decal
			CBloodSplat *pBlood = GetClassPtr((CBloodSplat *)NULL);
			pBlood->Spawn( pev );
		}
		break;
	case	203:// remove creature.
		pEntity = FindEntityForward( this );
		if ( pEntity )
		{
			if ( pEntity->pev->takedamage )
				pEntity->SetThink(&CBaseEntity::SUB_Remove);
		}
		break;
	}
#endif	// HLDEMO_BUILD
}

//
// Add a weapon to the player (Item == Weapon == Selectable Object)
//
int CBasePlayer::AddPlayerItem( CBasePlayerItem *pItem )
{
	CBasePlayerItem *pInsert;
	
	pInsert = m_rgpPlayerItems[pItem->iItemSlot()];

	while (pInsert)
	{
		// Bot patch: existing weapon in slot has NULL player (stale entity, was
		// Drop()'d/Kill()'d without RemovePlayerItem).  Clear the slot so that
		// once its edict is released by SUB_Remove we no longer hold a dangling
		// pointer.  Kill the incoming item and bail — it will be re-given on the
		// next clean spawn.
		if (pInsert->m_pPlayer == NULL) {
			m_rgpPlayerItems[pItem->iItemSlot()] = NULL;
			pItem->Kill();
			return FALSE;
		}

		if (FClassnameIs( pInsert->pev, STRING( pItem->pev->classname) ))
		{
			if (pItem->AddDuplicate( pInsert ))
			{
				g_pGameRules->PlayerGotWeapon ( this, pItem );
				pItem->CheckRespawn();

				// ugly hack to update clip w/o an update clip message
				pInsert->UpdateItemInfo( );
				if (m_pActiveItem)
					m_pActiveItem->UpdateItemInfo( );

				pItem->ProvideDualItem(this, STRING(pItem->pev->classname));

				pItem->Kill( );
			}
			else if (gEvilImpulse101)
			{
				// FIXME: remove anyway for deathmatch testing
				pItem->Kill( );
			}
			return FALSE;
		}
		pInsert = pInsert->m_pNext;
	}


	if (pItem->AddToPlayer( this ))
	{
		g_pGameRules->PlayerGotWeapon ( this, pItem );
		pItem->CheckRespawn();

		pItem->m_pNext = m_rgpPlayerItems[pItem->iItemSlot()];
		m_rgpPlayerItems[pItem->iItemSlot()] = pItem;

		// should we switch to this item? Not while holstered: a pickup must
		// not draw a weapon the player chose to put away.
		if ( !m_bHolstered && g_pGameRules->FShouldSwitchWeapon( this, pItem ) )
		{
			SwitchWeapon( pItem );
		}

		return TRUE;
	}
	else if (gEvilImpulse101)
	{
		// FIXME: remove anyway for deathmatch testing
		pItem->Kill( );
	}
	return FALSE;
}



int CBasePlayer::RemovePlayerItem( CBasePlayerItem *pItem )
{
	if (!pItem)
		return FALSE;

	// The punch may run on this item (an inactive holster proxy too), which is
	// about to be Kill()'d or Drop()'d, so finish the punch here.
	ClearPunchAction( pItem );
		
	if (m_pActiveItem == pItem)
	{
		ResetAutoaim( );
		pItem->Holster( );
		pItem->pev->nextthink = 0;// crowbar may be trying to swing again, etc.
		pItem->SetThink( NULL );
		// If weapon player animation was in progress when the weapon was removed
		// prevent the punch animation from getting stuck in a loop.
		m_EFlags &= ~EFLAG_PLAYERKICK & ~EFLAG_PUNCH & ~EFLAG_THROW & ~EFLAG_GRENADE;
		m_pActiveItem = NULL;
		pev->viewmodel = 0;
		pev->weaponmodel = 0;
	}

	if ( m_pLastItem == pItem )
		m_pLastItem = NULL;

	// Holster-mode SelectLastItem promotes m_pLastRef; callers often Kill() the item next.
	if ( m_pLastRef == pItem )
		m_pLastRef = NULL;

	CBasePlayerItem *pPrev = m_rgpPlayerItems[pItem->iItemSlot()];

	if (pPrev == pItem)
	{
		m_rgpPlayerItems[pItem->iItemSlot()] = pItem->m_pNext;
		pItem->m_pNext = NULL;  // prevent dangling chain if caller still holds pItem
		return TRUE;
	}
	else
	{
		while (pPrev && pPrev->m_pNext != pItem)
		{
			pPrev = pPrev->m_pNext;
		}
		if (pPrev)
		{
			pPrev->m_pNext = pItem->m_pNext;
			pItem->m_pNext = NULL;  // prevent dangling chain if caller still holds pItem
			return TRUE;
		}
	}
	return FALSE;
}


//
// Returns the unique ID for the ammo, or -1 if error
//
int CBasePlayer :: GiveAmmo( int iCount, char *szName, int iMax )
{
	if ( !szName )
	{
		// no ammo.
		return -1;
	}

	if ( !g_pGameRules->CanHaveAmmo( this, szName, iMax ) )
	{
		// game rules say I can't have any more of this ammo type.
		return -1;
	}

	int i = 0;

	i = GetAmmoIndex( szName );

	if ( i < 0 || i >= MAX_AMMO_SLOTS )
		return -1;

	int iAdd = fmin( iCount, iMax - m_rgAmmo[i] );
	if ( iAdd < 1 )
		return i;

	m_rgAmmo[ i ] += iAdd;


	if ( gmsgAmmoPickup )  // make sure the ammo messages have been linked first
	{
		// Send the message that ammo has been picked up
		MESSAGE_BEGIN( MSG_ONE, gmsgAmmoPickup, NULL, pev );
			WRITE_BYTE( GetAmmoIndex(szName) );		// ammo ID
			WRITE_BYTE( iAdd );		// amount
		MESSAGE_END();
	}

	TabulateAmmo();

	return i;
}


/*
============
ItemPreFrame

Called every frame by the player PreThink
============
*/
void CBasePlayer::ItemPreFrame()
{
	// Any path that draws a weapon ends the holster; with no weapons left
	// there is nothing to draw back, so drop the state too.
	if (m_bHolstered && (m_pActiveItem || !HasWeapons()))
		ClearHolster();

#if defined( CLIENT_WEAPONS )
    if ( m_flNextAttack > 0 )
#else
    if ( gpGlobals->time < m_flNextAttack )
#endif
	{
		return;
	}

	if (g_pGameRules->IsAllowedToHolsterWeapon() && !m_bHolstered && !m_pActiveItem && HasWeapons()) {
		// Guard: verify m_pLastItem is still live and owned by this player before
		// promoting it to active. A stale m_pLastRef surviving a death/respawn
		// cycle can produce a recycled-edict pointer here → corrupt vtable crash.
		if (m_pLastItem && m_pLastItem->m_pPlayer == this &&
			(m_pLastItem->CanDeploy() || (m_pLastItem->iFlags() & ITEM_FLAG_SELECTONEMPTY)))
		{
			m_pActiveItem = m_pLastItem;//We set the chosen weapon to lastitem in selectitem func. //Now we`ll set it to the active weapon and draws it with ChangeGun.
			ChangeGun();
		}
		else if (m_pLastItem && m_pLastItem->m_pPlayer != this)
		{
			// Stale pointer — clear it to prevent repeated bad promotions.
			m_pLastItem = NULL;
		}
	}

	if (!m_pActiveItem)
		return;

	// Guard: verify the active item is still owned by this player before use —
	// defend against a recycled edict whose m_pPlayer was overwritten by the
	// new entity that reused the slot.
	if (!m_pActiveItem->m_pPlayer || m_pActiveItem->m_pPlayer != this)
	{
		m_pActiveItem = NULL;
		return;
	}

	m_pActiveItem->ItemPreFrame( );
}


/*
============
ItemPostFrame

Called every frame by the player PostThink
============
*/
void CBasePlayer::ItemPostFrame()
{
	static int fInSelect = FALSE;

	// check if the player is using a tank
	if ( m_pTank != NULL )
		return;

#if defined( CLIENT_WEAPONS )
    if ( m_flNextAttack > 0 )
#else
    if ( gpGlobals->time < m_flNextAttack )
#endif
	{
		return;
	}

	ImpulseCommands();

	if (!m_pActiveItem)
		return;

	if (!m_pActiveItem->m_pPlayer)
		return;

	m_pActiveItem->ItemPostFrame( );
}

int CBasePlayer::AmmoInventory( int iAmmoIndex )
{
	if (iAmmoIndex == -1)
	{
		return -1;
	}

	return m_rgAmmo[ iAmmoIndex ];
}

int CBasePlayer::GetAmmoIndex(const char *psz)
{
	int i;

	if (!psz)
		return -1;

	for (i = 1; i < MAX_AMMO_SLOTS; i++)
	{
		if ( !CBasePlayerItem::AmmoInfoArray[i].pszName )
			continue;

		if (stricmp( psz, CBasePlayerItem::AmmoInfoArray[i].pszName ) == 0)
			return i;
	}

	return -1;
}

// Called from UpdateClientData
// makes sure the client has all the necessary ammo info,  if values have changed
void CBasePlayer::SendAmmoUpdate(void)
{
	for (int i=0; i < MAX_AMMO_SLOTS;i++)
	{
		if (m_rgAmmo[i] != m_rgAmmoLast[i])
		{
			m_rgAmmoLast[i] = m_rgAmmo[i];

			ASSERT( m_rgAmmo[i] >= 0 );
			ASSERT( m_rgAmmo[i] < 255 );

			// send "Ammo" update message
			MESSAGE_BEGIN( MSG_ONE, gmsgAmmoX, NULL, pev );
				WRITE_BYTE( i );
				WRITE_BYTE( fmax( fmin( m_rgAmmo[i], 254 ), 0 ) );  // clamp the value to one byte
			MESSAGE_END();
		}
	}
}

void CBasePlayer::SendWeatherInfo(void)
{
	// Server must have it enabled
	if (!weather.value) {
		MESSAGE_BEGIN(MSG_ONE, gmsgReceiveW, NULL, pev);
			WRITE_BYTE(0);
		MESSAGE_END();
		return;
	}

	if (pev->flags & FL_FAKECLIENT) // No bots
		return;

	if (UTIL_FindEntityByClassname(NULL, "env_rain") ||
		UTIL_FindEntityByClassname(NULL, "func_rain"))
	{
		MESSAGE_BEGIN(MSG_ONE, gmsgReceiveW, NULL, pev);
		WRITE_BYTE(1);
		MESSAGE_END();
	}
	else if (UTIL_FindEntityByClassname(NULL, "env_snow")||
			UTIL_FindEntityByClassname(NULL, "func_snow"))
	{
		MESSAGE_BEGIN(MSG_ONE, gmsgReceiveW, NULL, pev);
		WRITE_BYTE(2);
		MESSAGE_END();
	}
	else
	{
		MESSAGE_BEGIN(MSG_ONE, gmsgReceiveW, NULL, pev);
		WRITE_BYTE(0);
		MESSAGE_END();
	}
}

/*
=========================================================
	UpdateClientData

resends any changed player HUD info to the client.
Called every frame by PlayerPreThink
Also called at start of demo recording and playback by
ForceClientDllUpdate to ensure the demo gets messages
reflecting all of the HUD state info.
=========================================================
*/
void CBasePlayer :: UpdateClientData( void )
{
	if (FBitSet(pev->flags, FL_FAKECLIENT) && IsObserver())
		return;

	if (m_fInitHUD)
	{
		m_fInitHUD = FALSE;
		gInitHUD = FALSE;
		
		MESSAGE_BEGIN( MSG_ONE, gmsgResetHUD, NULL, pev );
			WRITE_BYTE( 0 );
		MESSAGE_END();

		SendWeatherInfo();

		if ( !m_fGameHUDInitialized )
		{
			MESSAGE_BEGIN( MSG_ONE, gmsgInitHUD, NULL, pev );
			MESSAGE_END();

			g_pGameRules->InitHUD( this );
			m_fGameHUDInitialized = TRUE;
			g_Awards.ClientHUDInitialized( this );
			
			m_iObserverLastMode = OBS_ROAMING;
			
			if ( g_pGameRules->IsMultiplayer() )
			{
				FireTargets( "game_playerjoin", this, this, USE_TOGGLE, 0 );
			}
		}

		FireTargets( "game_playerspawn", this, this, USE_TOGGLE, 0 );

		InitStatusBar();
	}

	if ( m_iHideHUD != m_iClientHideHUD )
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgHideWeapon, NULL, pev );
			WRITE_BYTE( m_iHideHUD );
		MESSAGE_END();

		m_iClientHideHUD = m_iHideHUD;
	}

	if ( m_iFOV != m_iClientFOV )
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgSetFOV, NULL, pev );
			WRITE_BYTE( m_iFOV );
		MESSAGE_END();

		// cache FOV change at end of function, so weapon updates can see that FOV has changed
	}

// Send portal entity over to client
	if ( !g_pGameRules->IsDeathmatch() )
	{
		if (m_pPortal[0] && m_pPortal[1])
		{
			MESSAGE_BEGIN(MSG_ONE, gmsgPortal, NULL, pev);
			//WRITE_BYTE(m_pPortal[0]->entindex()); // first portal;
			WRITE_COORD(m_pPortal[0]->pev->origin.x); // coord;
			WRITE_COORD(m_pPortal[0]->pev->origin.y); // coord;
			WRITE_COORD(m_pPortal[0]->pev->origin.z); // coord;
			WRITE_COORD(m_pPortal[0]->pev->angles.x); // angle;
			WRITE_COORD(m_pPortal[0]->pev->angles.y); // angle;
			WRITE_COORD(m_pPortal[0]->pev->angles.z); // angle;

			//WRITE_BYTE(m_pPortal[1]->entindex()); // second portal;
			WRITE_COORD(m_pPortal[1]->pev->origin.x); // coord;
			WRITE_COORD(m_pPortal[1]->pev->origin.y); // coord;
			WRITE_COORD(m_pPortal[1]->pev->origin.z); // coord;
			WRITE_COORD(m_pPortal[1]->pev->angles.x); // angle;
			WRITE_COORD(m_pPortal[1]->pev->angles.y); // angle;
			WRITE_COORD(m_pPortal[1]->pev->angles.z); // angle;
			MESSAGE_END();
		}
		else
		{
			// No portals active — send all-zero vectors so the client clears its portal state.
			// Must match the 12 READ_COORD() calls in __MsgFunc_Portal on the client.
			MESSAGE_BEGIN(MSG_ONE, gmsgPortal, NULL, pev);
			for (int i = 0; i < 12; i++)
				WRITE_COORD(0);
			MESSAGE_END();
		}
	}

	// HACKHACK -- send the message to display the game title
	if (gDisplayTitle)
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgShowGameTitle, NULL, pev );
		WRITE_BYTE( 0 );
		MESSAGE_END();
		gDisplayTitle = 0;
	}

	if (pev->health != m_iClientHealth)
	{
#define clamp( val, min, max ) ( ((val) > (max)) ? (max) : ( ((val) < (min)) ? (min) : (val) ) )
		int iHealth = clamp( pev->health, 0, 9999 );  // make sure that no negative health values are sent
		if ( pev->health > 0.0f && pev->health <= 1.0f )
			iHealth = 1;

		// send "health" update message
		MESSAGE_BEGIN( MSG_ONE, gmsgHealth, NULL, pev );
			WRITE_SHORT( iHealth );
			if (!g_pGameRules->FPlayerCanRespawn(this) || !g_pGameRules->IsMultiplayer())
				WRITE_BYTE( 0 );
			else
				WRITE_BYTE( 35 );
		MESSAGE_END();

		m_iClientHealth = pev->health;
	}


	if (pev->armorvalue != m_iClientBattery)
	{
		m_iClientBattery = pev->armorvalue;

		ASSERT( gmsgBattery > 0 );
		// send "health" update message
		MESSAGE_BEGIN( MSG_ONE, gmsgBattery, NULL, pev );
			WRITE_SHORT( (int)pev->armorvalue);
		MESSAGE_END();
	}

	if (pev->dmg_take || pev->dmg_save || m_bitsHUDDamage != m_bitsDamageType)
	{
		// Comes from inside me if not set
		Vector damageOrigin = pev->origin;
		// send "damage" message
		// causes screen to flash, and pain compass to show direction of damage
		edict_t *other = pev->dmg_inflictor;
		if ( other )
		{
			CBaseEntity *pEntity = CBaseEntity::Instance(other);
			if ( pEntity )
				damageOrigin = pEntity->Center();
		}

		// only send down damage type that have hud art
		int visibleDamageBits = m_bitsDamageType & DMG_SHOWNHUD;

		if (!FBitSet(pev->flags, FL_GODMODE))
		{
			MESSAGE_BEGIN( MSG_ONE, gmsgDamage, NULL, pev );
				WRITE_BYTE( pev->dmg_save );
				WRITE_BYTE( pev->dmg_take );
				WRITE_LONG( visibleDamageBits );
				WRITE_COORD( damageOrigin.x );
				WRITE_COORD( damageOrigin.y );
				WRITE_COORD( damageOrigin.z );
			MESSAGE_END();

			if (m_bitsHUDDamage > -1)
			{
				MESSAGE_BEGIN( MSG_PVS, gmsgLifeBar, pev->origin );
					WRITE_BYTE( pev->armorvalue );
					WRITE_BYTE( ENTINDEX(edict()) );
					WRITE_BYTE( ENTINDEX(other) > 32 && pev->enemy ? ENTINDEX(pev->enemy) : ENTINDEX(other));
				MESSAGE_END();
			}
		}
	
		pev->dmg_take = 0;
		pev->dmg_save = 0;
		m_bitsHUDDamage = m_bitsDamageType;
		
		// Clear off non-time-based damage indicators
		m_bitsDamageType &= DMG_TIMEBASED;
	}

	// Update Flashlight
	if ((m_flFlashLightTime) && (m_flFlashLightTime <= gpGlobals->time))
	{
		if (FlashlightIsOn())
		{
			if (m_iFlashBattery)
			{
				m_flFlashLightTime = FLASH_DRAIN_TIME + gpGlobals->time;
				m_iFlashBattery--;
				
				if (!m_iFlashBattery)
					FlashlightTurnOff();
			}
		}
		else
		{
			if (m_iFlashBattery < 100)
			{
				m_flFlashLightTime = FLASH_CHARGE_TIME + gpGlobals->time;
				m_iFlashBattery++;
			}
			else
				m_flFlashLightTime = 0;
		}

		MESSAGE_BEGIN( MSG_ONE, gmsgFlashBattery, NULL, pev );
		WRITE_BYTE(m_iFlashBattery);
		MESSAGE_END();
	}


	if (m_iTrain & TRAIN_NEW)
	{
		ASSERT( gmsgTrain > 0 );
		// send "health" update message
		MESSAGE_BEGIN( MSG_ONE, gmsgTrain, NULL, pev );
			WRITE_BYTE(m_iTrain & 0xF);
		MESSAGE_END();

		m_iTrain &= ~TRAIN_NEW;
	}

	//
	// New Weapon?
	//
	if (!m_fKnownItem)
	{
		m_fKnownItem = TRUE;

	// WeaponInit Message
	// byte  = # of weapons
	//
	// for each weapon:
	// byte		name str length (not including null)
	// bytes... name
	// byte		Ammo Type
	// byte		Ammo2 Type
	// byte		bucket
	// byte		bucket pos
	// byte		flags	
	// ????		Icons
		
		// Send ALL the weapon info now
		int i;

		for (i = 0; i < MAX_WEAPONS; i++)
		{
			ItemInfo& II = CBasePlayerItem::ItemInfoArray[i];

			if ( !II.iId )
				continue;

			const char *pszName;
			if (!II.pszName)
				pszName = "Empty";
			else
				pszName = II.pszName;

			MESSAGE_BEGIN( MSG_ONE, gmsgWeaponList, NULL, pev );  
				WRITE_STRING(pszName);			// string	weapon name
				WRITE_BYTE(GetAmmoIndex(II.pszAmmo1));	// byte		Ammo Type
				WRITE_BYTE(II.iMaxAmmo1);				// byte     Max Ammo 1
				WRITE_BYTE(GetAmmoIndex(II.pszAmmo2));	// byte		Ammo2 Type
				WRITE_BYTE(II.iMaxAmmo2);				// byte     Max Ammo 2
				WRITE_BYTE(II.iSlot);					// byte		bucket
				WRITE_BYTE(II.iPosition);				// byte		bucket pos
				WRITE_BYTE(II.iId);						// byte		id (bit index into pev->weapons)
				WRITE_BYTE(II.iFlags);					// byte		Flags
				WRITE_BYTE(II.iMaxClip);
			MESSAGE_END();
		}
	}


	SendAmmoUpdate();

	// Update all the items
	// Holstered: the old weapon's state-0 CurWeapon does not change the
	// client's selection, so tell it explicitly that nothing is in hand
	// (also on a full resend, when m_fWeapon was reset).
	BOOL bSendHolster = m_bHolstered && !m_pActiveItem &&
						( m_pClientActiveItem != NULL || !m_fWeapon );

	for ( int i = 0; i < MAX_ITEM_TYPES; i++ )
	{
		// Guard: m_pPlayer must be this player. A weapon pending removal has
		// m_pPlayer cleared by Drop()/Kill(), so the null check handles that.
		// The ownership check catches recycled edict slots where a new entity
		// reused the address and overwrote m_pPlayer with a different player.
		if ( m_rgpPlayerItems[i] && m_rgpPlayerItems[i]->m_pPlayer == this )
			m_rgpPlayerItems[i]->UpdateClientData( this );
	}

	if ( bSendHolster )
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgCurWeapon, NULL, pev );
			WRITE_BYTE( 0 );	// state
			WRITE_BYTE( 0 );	// id 0 = no active weapon
			WRITE_BYTE( 0 );	// clip
		MESSAGE_END();
	}

	// Cache and client weapon change
	m_pClientActiveItem = m_pActiveItem;
	m_iClientFOV = m_iFOV;

	// Update Status Bar
	if ( m_flNextSBarUpdateTime < gpGlobals->time )
	{
		UpdateStatusBar();
		m_flNextSBarUpdateTime = gpGlobals->time + 0.2;
	}

	if ( m_bSendMessages )
	{
		InitializeEntities();
		m_bSendMessages = FALSE;
	}
}


//=========================================================
// FBecomeProne - Overridden for the player to set the proper
// physics flags when a barnacle grabs player.
//=========================================================
BOOL CBasePlayer :: FBecomeProne ( void )
{
	m_afPhysicsFlags |= PFLAG_ONBARNACLE;
	return TRUE;
}

//=========================================================
// BarnacleVictimBitten - bad name for a function that is called
// by Barnacle victims when the barnacle pulls their head
// into its mouth. For the player, just die.
//=========================================================
void CBasePlayer :: BarnacleVictimBitten ( entvars_t *pevBarnacle )
{
	TakeDamage ( pevBarnacle, pevBarnacle, pev->health + pev->armorvalue, DMG_SLASH | DMG_ALWAYSGIB );
}

//=========================================================
// BarnacleVictimReleased - overridden for player who has
// physics flags concerns. 
//=========================================================
void CBasePlayer :: BarnacleVictimReleased ( void )
{
	m_afPhysicsFlags &= ~PFLAG_ONBARNACLE;
}


//=========================================================
// Illumination 
// return player light level plus virtual muzzle flash
//=========================================================
int CBasePlayer :: Illumination( void )
{
	int iIllum = CBaseEntity::Illumination( );

	iIllum += m_iWeaponFlash;
	if (iIllum > 255)
		return 255;
	return iIllum;
}


void CBasePlayer :: EnableControl(BOOL fControl)
{
	m_bControlFrozen = !fControl;

	if (!fControl)
		pev->flags |= FL_FROZEN;
	else
		pev->flags &= ~FL_FROZEN;

}


#define DOT_1DEGREE   0.9998476951564
#define DOT_2DEGREE   0.9993908270191
#define DOT_3DEGREE   0.9986295347546
#define DOT_4DEGREE   0.9975640502598
#define DOT_5DEGREE   0.9961946980917
#define DOT_6DEGREE   0.9945218953683
#define DOT_7DEGREE   0.9925461516413
#define DOT_8DEGREE   0.9902680687416
#define DOT_9DEGREE   0.9876883405951
#define DOT_10DEGREE  0.9848077530122
#define DOT_15DEGREE  0.9659258262891
#define DOT_20DEGREE  0.9396926207859
#define DOT_25DEGREE  0.9063077870367

//=========================================================
// Autoaim
// set crosshair position to point to enemey
//=========================================================
Vector CBasePlayer :: GetAutoaimVector( float flDelta )
{
	if (g_iSkillLevel == SKILL_HARD)
	{
		UTIL_MakeVectors( pev->v_angle + pev->punchangle );
		return gpGlobals->v_forward;
	}

	Vector vecSrc = GetGunPosition( );
	float flDist = 8192;

	// always use non-sticky autoaim
	// UNDONE: use sever variable to chose!
	if (1 || g_iSkillLevel == SKILL_MEDIUM)
	{
		m_vecAutoAim = Vector( 0, 0, 0 );
		// flDelta *= 0.5;
	}

	BOOL m_autoaim = g_pGameRules->MutatorEnabled(MUTATOR_AUTOAIM);
	if (m_autoaim)
		flDelta = 0.45;

	BOOL m_fOldTargeting = m_fOnTarget;
	Vector angles = AutoaimDeflection(vecSrc, flDist, flDelta );

	// update ontarget if changed
	if ( !g_pGameRules->AllowAutoTargetCrosshair() )
		m_fOnTarget = 0;
	else if (m_fOldTargeting != m_fOnTarget && m_pActiveItem)
	{
		m_pActiveItem->UpdateItemInfo( );
	}

	if (angles.x > 180)
		angles.x -= 360;
	if (angles.x < -180)
		angles.x += 360;
	if (angles.y > 180)
		angles.y -= 360;
	if (angles.y < -180)
		angles.y += 360;

	if (!m_autoaim)
	{
		if (angles.x > 25)
			angles.x = 25;
		if (angles.x < -25)
			angles.x = -25;
		if (angles.y > 12)
			angles.y = 12;
		if (angles.y < -12)
			angles.y = -12;
	}


	// always use non-sticky autoaim
	// UNDONE: use sever variable to chose!
	if (0 || g_iSkillLevel == SKILL_EASY)
	{
		m_vecAutoAim = m_vecAutoAim * 0.67 + angles * 0.33;
	}
	else
	{
		m_vecAutoAim = angles * 0.9;
	}

	if (m_autoaim)
		m_vecAutoAim = angles;

	// m_vecAutoAim = m_vecAutoAim * 0.99;

	// Don't send across network if sv_aim is 0
	if ( g_psv_aim->value != 0 || m_autoaim )
	{
		if ( m_vecAutoAim.x != m_lastx ||
			 m_vecAutoAim.y != m_lasty )
		{
			SET_CROSSHAIRANGLE( edict(), -m_vecAutoAim.x, m_vecAutoAim.y );
			
			m_lastx = m_vecAutoAim.x;
			m_lasty = m_vecAutoAim.y;
		}
	}

	// ALERT( at_console, "%f %f\n", angles.x, angles.y );

	UTIL_MakeVectors( pev->v_angle + pev->punchangle + m_vecAutoAim );
	return gpGlobals->v_forward;
}


Vector CBasePlayer :: AutoaimDeflection( Vector &vecSrc, float flDist, float flDelta  )
{
	edict_t		*pEdict = g_engfuncs.pfnPEntityOfEntIndex( 1 );
	CBaseEntity	*pEntity;
	float		bestdot;
	Vector		bestdir;
	edict_t		*bestent;
	TraceResult tr;

	BOOL m_autoaim = g_pGameRules->MutatorEnabled(MUTATOR_AUTOAIM);

	if (!m_autoaim)
	{
		if ( g_psv_aim->value == 0 )
		{
			m_fOnTarget = FALSE;
			return g_vecZero;
		}
	}

	UTIL_MakeVectors( pev->v_angle + pev->punchangle + m_vecAutoAim );

	// try all possible entities
	bestdir = gpGlobals->v_forward;
	bestdot = flDelta; // +- 10 degrees
	bestent = NULL;

	m_fOnTarget = FALSE;

	UTIL_TraceLine( vecSrc, vecSrc + bestdir * flDist, dont_ignore_monsters, edict(), &tr );


	if ( tr.pHit && tr.pHit->v.takedamage != DAMAGE_NO)
	{
		// don't look through water
		if (!((pev->waterlevel != 3 && tr.pHit->v.waterlevel == 3) 
			|| (pev->waterlevel == 3 && tr.pHit->v.waterlevel == 0)))
		{
			if (tr.pHit->v.takedamage == DAMAGE_AIM)
				m_fOnTarget = TRUE;

			return m_vecAutoAim;
		}
	}

	for ( int i = 1; i < gpGlobals->maxEntities; i++, pEdict++ )
	{
		Vector center;
		Vector dir;
		float dot;

		if ( pEdict->free )	// Not in use
			continue;
		
		if (pEdict->v.takedamage != DAMAGE_AIM)
			continue;
		if (pEdict == edict())
			continue;
//		if (pev->team > 0 && pEdict->v.team == pev->team)
//			continue;	// don't aim at teammate
		if ( !g_pGameRules->ShouldAutoAim( this, pEdict ) )
			continue;

		pEntity = Instance( pEdict );
		if (pEntity == NULL)
			continue;

		if (!pEntity->IsAlive())
			continue;

		// don't look through water
		if ((pev->waterlevel != 3 && pEntity->pev->waterlevel == 3) 
			|| (pev->waterlevel == 3 && pEntity->pev->waterlevel == 0))
			continue;

		center = pEntity->BodyTarget( vecSrc );

		dir = (center - vecSrc).Normalize( );

		// make sure it's in front of the player
		if (DotProduct (dir, gpGlobals->v_forward ) < 0)
			continue;

		dot = fabs( DotProduct (dir, gpGlobals->v_right ) ) 
			+ fabs( DotProduct (dir, gpGlobals->v_up ) ) * 0.5;

		// tweek for distance
		dot *= 1.0 + 0.2 * ((center - vecSrc).Length() / flDist);

		if (dot > bestdot)
			continue;	// to far to turn

		UTIL_TraceLine( vecSrc, center, dont_ignore_monsters, edict(), &tr );
		if (tr.flFraction != 1.0 && tr.pHit != pEdict)
		{
			// ALERT( at_console, "hit %s, can't see %s\n", STRING( tr.pHit->v.classname ), STRING( pEdict->v.classname ) );
			continue;
		}

		// don't shoot at friends
		if (IRelationship( pEntity ) < 0)
		{
			if ( !pEntity->IsPlayer() && !g_pGameRules->IsDeathmatch())
				// ALERT( at_console, "friend\n");
				continue;
		}

		// can shoot at this one
		bestdot = dot;
		bestent = pEdict;
		bestdir = dir;
	}

	if (bestent)
	{
		bestdir = UTIL_VecToAngles (bestdir);
		bestdir.x = -bestdir.x;
		bestdir = bestdir - pev->v_angle - pev->punchangle;

		if (bestent->v.takedamage == DAMAGE_AIM)
			m_fOnTarget = TRUE;

		return bestdir;
	}

	return Vector( 0, 0, 0 );
}


void CBasePlayer :: ResetAutoaim( )
{
	if (m_vecAutoAim.x != 0 || m_vecAutoAim.y != 0 ||
		m_lastx != 0 || m_lasty != 0)
	{
		m_lastx = m_lasty = 0;
		m_vecAutoAim = Vector( 0, 0, 0 );
		SET_CROSSHAIRANGLE( edict(), 0, 0 );
	}
	m_fOnTarget = FALSE;
}

/*
=============
SetCustomDecalFrames

  UNDONE:  Determine real frame limit, 8 is a placeholder.
  Note:  -1 means no custom frames present.
=============
*/
void CBasePlayer :: SetCustomDecalFrames( int nFrames )
{
	if (nFrames > 0 &&
		nFrames < 8)
		m_nCustomSprayFrames = nFrames;
	else
		m_nCustomSprayFrames = -1;
}

/*
=============
GetCustomDecalFrames

  Returns the # of custom frames this player's custom clan logo contains.
=============
*/
int CBasePlayer :: GetCustomDecalFrames( void )
{
	return m_nCustomSprayFrames;
}


//=========================================================
// DropPlayerItem - drop the named item, or if no name,
// the active item. 
//=========================================================
void CBasePlayer::DropPlayerItem ( char *pszItemName, BOOL weaponbox, BOOL explode )
{
	if ( !g_pGameRules->IsAllowedToDropWeapon(this) )
		return;

	if ( weaponstay.value > 0 )
		return;

	if ( !strlen( pszItemName ) )
	{
		// if this string has no length, the client didn't type a name!
		// assume player wants to drop the active item.
		// make the string null to make future operations in this function easier
		pszItemName = NULL;
	} 

	CBasePlayerItem *pWeapon;
	int i;

	for ( i = 0 ; i < MAX_ITEM_TYPES ; i++ )
	{
		pWeapon = m_rgpPlayerItems[ i ];

		while ( pWeapon && pWeapon->m_pPlayer == this )
		{
			if ( pszItemName )
			{
				// try to match by name. 
				if ( !strcmp( pszItemName, STRING( pWeapon->pev->classname ) ) )
				{
					// match! 
					break;
				}
			}
			else
			{
				// trying to drop active item
				if ( pWeapon == m_pActiveItem )
				{
					// active item!
					break;
				}
			}

			pWeapon = pWeapon->m_pNext; 
		}

		
		// if we land here with a valid pWeapon pointer, that's because we found the 
		// item we want to drop and hit a BREAK;  pWeapon is the item.
		if ( pWeapon )
		{
			if (FBitSet(pWeapon->iFlags(), ITEM_FLAG_NODROP)) {
				ALERT ( at_console, "Weapon cannot be dropped!\n" );
				return;
			}

			if ( !g_pGameRules->GetNextBestWeapon( this, pWeapon, weaponbox, explode ) )
				return; // can't drop the item they asked for, may be our last item or something we can't holster

			UTIL_MakeVectors ( pev->angles ); 

			if (pWeapon->m_iId < 32)
				pev->weapons &= ~(1<<pWeapon->m_iId);// take item off hud
			else
				m_iWeapons2 &= ~(1<<(pWeapon->m_iId - 32));// take item off hud

			CWeaponBox *pWeaponBox = NULL;
			if (weaponbox)
				pWeaponBox = (CWeaponBox *)CBaseEntity::Create( "weaponbox", pev->origin + gpGlobals->v_forward * 10, pev->angles, edict() );
			else if (RemovePlayerItem(pWeapon))
				pWeapon->Kill();

			if (pWeaponBox != NULL)
			{
				pWeaponBox->pev->angles.x = 0;
				pWeaponBox->pev->angles.z = 0;
				pWeaponBox->PackWeapon( pWeapon );
				pWeaponBox->pev->velocity = gpGlobals->v_forward * 300 + gpGlobals->v_forward * 100;

				// drop half of the ammo for this weapon.
				int	iAmmoIndex;

				iAmmoIndex = GetAmmoIndex ( pWeapon->pszAmmo1() ); // ???
				
				if ( iAmmoIndex != -1 )
				{
					// this weapon weapon uses ammo, so pack an appropriate amount.
					if ( pWeapon->iFlags() & ITEM_FLAG_EXHAUSTIBLE )
					{
						// pack up all the ammo, this weapon is its own ammo type
						pWeaponBox->PackAmmo( MAKE_STRING(pWeapon->pszAmmo1()), m_rgAmmo[ iAmmoIndex ] );
						m_rgAmmo[ iAmmoIndex ] = 0; 

					}
					else
					{
						// pack half of the ammo
						pWeaponBox->PackAmmo( MAKE_STRING(pWeapon->pszAmmo1()), m_rgAmmo[ iAmmoIndex ] / 2 );
						m_rgAmmo[ iAmmoIndex ] /= 2; 
					}

				}
			}

			return;// we're done, so stop searching with the FOR loop.
		}
	}
}

//=========================================================
// HasPlayerItem Does the player already have this item?
//=========================================================
BOOL CBasePlayer::HasPlayerItem( CBasePlayerItem *pCheckItem )
{
	CBasePlayerItem *pItem = m_rgpPlayerItems[pCheckItem->iItemSlot()];

	// Ownership guard: under join/respawn churn the slot may hold a stale or
	// recycled pointer whose m_pPlayer no longer points at this player.
	// Walking it would crash on a garbage m_pNext.
	while (pItem && pItem->m_pPlayer == this)
	{
		if (FClassnameIs( pItem->pev, STRING( pCheckItem->pev->classname) ))
		{
			return TRUE;
		}
		pItem = pItem->m_pNext;
	}

	return FALSE;
}

//=========================================================
// HasNamedPlayerItem Does the player already have this item?
//=========================================================
BOOL CBasePlayer::HasNamedPlayerItem( const char *pszItemName )
{
	if ( !pszItemName )
		return FALSE;

	// Inventory hasn't been initialized yet (connecting client, pre-Spawn). The
	// m_rgpPlayerItems array may still contain stale pointers from a recycled
	// edict. Bail out instead of dereferencing them.
	if ( !m_fKnownItem )
		return FALSE;

	CBasePlayerItem *pItem;
	int i;
 
	for ( i = 0 ; i < MAX_ITEM_TYPES ; i++ )
	{
		pItem = m_rgpPlayerItems[ i ];
		
		while (pItem && pItem->m_pPlayer == this)
		{
			// Guard against a corrupt classname (e.g. recycled edict where pev
			// is no longer a CBasePlayerItem). FStringNull/STRING handle null,
			// strcmp would fault on a wild pointer.
			if ( !FStringNull( pItem->pev->classname ) &&
				 !strcmp( pszItemName, STRING( pItem->pev->classname ) ) )
			{
				return TRUE;
			}
			pItem = pItem->m_pNext;
		}
	}

	return FALSE;
}

BOOL CBasePlayer::GetHeaviestWeapon( CBasePlayerItem *pCurrentWeapon )
{
	CBasePlayerItem *pCheck;
	CBasePlayerItem *pBest = NULL;// this will be used in the event that we don't find a weapon in the same category.
	int iBestWeight = -1;// no weapon lower than -1 can be autoswitched to

	for ( int i = 0 ; i < MAX_ITEM_TYPES ; i++ )
	{
		pCheck = m_rgpPlayerItems[ i ];
		ALERT(at_aiconsole, "i=%d\n", i);

		while ( pCheck && pCheck->m_pPlayer == this )
		{
			ALERT(at_aiconsole, "pCheck->iWeight()=%d\n", pCheck->iWeight());
			if ( pCheck->iWeight() > iBestWeight && pCheck != pCurrentWeapon )
			{
				ALERT ( at_console, "Considering %s\n", STRING( pCheck->pev->classname ) );
				// we keep updating the 'best' weapon just in case we can't find a weapon of the same weight
				// that the player was using. This will end up leaving the player with his heaviest-weighted
				// weapon.
				if ( pCheck->CanDeploy() )
				{
					ALERT(at_aiconsole, "iBestWeight=%d\n", iBestWeight);
					// if this weapon is useable, flag it as the best
					iBestWeight = pCheck->iWeight();
					pBest = pCheck;
					ALERT(at_aiconsole, "pBest=%s\n", STRING(pBest->pev->classname));
				}
			}

			ALERT(at_aiconsole, "pCheck->m_pNext!\n");
			pCheck = pCheck->m_pNext;
		}
	}

	if ( !pBest )
	{
		ALERT(at_aiconsole, "!pBest\n");
		return FALSE;
	}

	ALERT(at_aiconsole, "SwitchWeapon(%s)\n", STRING(pBest->pev->classname));
	SwitchWeapon( pBest );

	return TRUE;
}

//=========================================================
// 
//=========================================================
BOOL CBasePlayer :: SwitchWeapon( CBasePlayerItem *pWeapon ) 
{
	if ( !pWeapon || !pWeapon->CanDeploy() )
	{
		return FALSE;
	}

	DrawWeapon( pWeapon );
	return TRUE;
}

// The switch itself, without SwitchWeapon's CanDeploy() gate; callers must
// have checked that pWeapon may be drawn (see CanDrawItem).
void CBasePlayer :: DrawWeapon( CBasePlayerItem *pWeapon )
{
	ResetAutoaim( );
	m_bHolstered = FALSE;

	if (FBitSet(m_EFlags, EFLAG_TAUNT))
	{
		m_EFlags &= ~EFLAG_TAUNT;
		m_EFlags |= EFLAG_CANCEL;
		m_fTauntFullTime = m_fTauntCancelTime = 0;
	}
	
	if (m_pActiveItem && m_pActiveItem->m_pPlayer)
	{
		m_pActiveItem->Holster( );
	}

	if (g_pGameRules->IsAllowedToHolsterWeapon()) {
		m_pLastItem = pWeapon;
		m_pActiveItem = 0;
	} else {
		m_pActiveItem = pWeapon;
		pWeapon->Deploy( );
	}
}

// Like the engine's own rule in DefaultDeploy: a weapon may be drawn if it
// can deploy, or if it is select-on-empty (snowball, satchel) and only
// lacks ammo. The flag does not lift the player-wide deploy locks that
// CBasePlayerWeapon::CanDeploy also applies (fake death, taunt cancel,
// force grab).
BOOL CBasePlayer :: CanDrawItem( CBasePlayerItem *pItem )
{
	if ( !pItem || pItem->m_pPlayer != this )
		return FALSE;

	if ( pItem->CanDeploy() )
		return TRUE;

	if ( !FBitSet( pItem->iFlags(), ITEM_FLAG_SELECTONEMPTY ) )
		return FALSE;

	return pev->deadflag != DEAD_FAKING &&
		   m_fTauntCancelTime <= gpGlobals->time &&
		   m_fForceGrabTime <= gpGlobals->time;
}

BOOL CBasePlayer::ShouldWeaponSwitch()
{
	return 0 != m_iAutoWepSwitch;
}

BOOL CBasePlayer::ShouldWeaponThrow()
{
	return 0 != m_iAutoWepThrow;
}

void CBasePlayer::DisplayHudMessage(const char *message, int channel, float x, float y, int r, int g, int b, int effect, float fadein, float fadeout, float holdtime, float fxtime)
{
	if (m_iDisplayInfoMessage <= 0)
		return;

	hudtextparms_t hText;
	memset(&hText, 0, sizeof(hText));
	hText.channel = channel;
	hText.x = x;
	hText.y = y;

	hText.effect = effect;

	hText.r1 = r;
	hText.g1 = g;
	hText.b1 = b;

	hText.a1 = 200;
	hText.r2 = 0;
	hText.g2 = 113;
	hText.b2 = 230;
	hText.a2 = 255;
	hText.fadeinTime = fadein;
	hText.fadeoutTime = fadeout;
	hText.holdTime = holdtime;
	hText.fxTime  = fxtime;

	UTIL_HudMessage(this, hText, message);
}

void CBasePlayer::ExitObserver( void )
{
	pev->iuser1 = pev->iuser2 = pev->iuser3 = 0;
	m_iHideHUD = 0;
	m_iExitObserver = TRUE;
	Spawn();
}

void CBasePlayer::Taunt( void )
{
	if (IsAlive() && pev->deadflag == DEAD_NO && m_fSelacoSliding != TRUE &&
		m_fTauntCancelTime < gpGlobals->time)
	{
		BOOL checkWeapon = (m_pActiveItem &&
							!FBitSet(m_pActiveItem->iFlags(), ITEM_FLAG_SINGLE_HAND) &&
							!g_pGameRules->MutatorEnabled(MUTATOR_RICOCHET));
		if (m_fTauntFullTime < gpGlobals->time)
		{
			if (checkWeapon)
			{
				m_pActiveItem->Holster();
				m_flNextAttack = UTIL_WeaponTimeBase() + 3.25;
				pev->viewmodel = 0; 
				pev->weaponmodel = 0;
			}

			m_fOffhandTime = gpGlobals->time + 3.25;

			int tauntIndex = RANDOM_LONG(0,4);
			EMIT_SOUND(ENT(pev), CHAN_VOICE, m_fTaunts[tauntIndex].sound, 1, ATTN_NORM);
			SetAnimation( PLAYER_ATTACK1 );
			m_EFlags &= ~EFLAG_CANCEL;
			m_EFlags |= EFLAG_TAUNT;
			DisplayHudMessage(m_fTaunts[tauntIndex].text,
				TXT_CHANNEL_TAUNT, -1, 0.75, 200, 200, 200, 2, 0.05, 1.0, 1.5, 0.5);
			if (pev->health < 150)
				pev->health += 5;
			m_fTauntFullTime = gpGlobals->time + 3.25;
		}
		else
		{
			if (checkWeapon)
				m_pActiveItem->DeployLowKey();
			m_EFlags &= ~EFLAG_TAUNT;
			m_EFlags |= EFLAG_CANCEL;
		}

		m_fTauntCancelTime = gpGlobals->time + 2.0;
	}
}

void CBasePlayer::MakeInvisible( void )
{
	if (pev->renderfx == kRenderFxGlowShell)
		pev->renderfx = kRenderFxNone;
	if (pev->rendermode != kRenderTransAlpha)
		pev->rendermode = kRenderTransAlpha;
}

void CBasePlayer::MakeVisible( void )
{
	if (m_fHasRune == RUNE_CLOAK)
		return;

	if (pev->rendermode == kRenderTransAlpha)
		pev->rendermode = kRenderNormal;
}

//=========================================================
// InitializeEntities
//=========================================================
void CBasePlayer :: InitializeEntities ( void )
{
	/*
	edict_t* pEdict = g_engfuncs.pfnPEntityOfEntIndex( 1 );
	CBaseEntity* pEntity;

	for (int i = 0; i < gpGlobals->maxEntities; i++, pEdict++)
	{
		if (pEdict->free)
			continue;

		pEntity = CBaseEntity::Instance( pEdict );
		if (!pEntity)
			break;

		ALERT(at_aiconsole, ">>>> CBasePlayer::SendInitMessages (%s)\n", STRING(pEntity->pev->classname));
		pEntity->SendInitMessages(this);
	}
	*/

	CBaseEntity *pEntity = UTIL_FindEntityByClassname(NULL, "env_fog");
	if (pEntity)
	{
		// ALERT(at_aiconsole, ">>>> CBasePlayer::SendInitMessages (%s)\n", STRING(pEntity->pev->classname));
		pEntity->SendInitMessages(this);
	}
}

//=========================================================
// HasPlayerItemFromID
// Just compare IDs, rather than classnames
//=========================================================
BOOL CBasePlayer::HasPlayerItemFromID( int nID )
{
	CBasePlayerItem* pItem;
	int i;

	for ( i = 0; i < MAX_ITEM_TYPES; i++ )
	{
		pItem = m_rgpPlayerItems[i];

		while ( pItem )
		{
			if ( pItem->m_iId == nID )
			{
				return TRUE;
			}

			pItem = pItem->m_pNext;
		}
	}

	return FALSE;
}


//=========================================================
// Dead HEV suit prop
//=========================================================
class CDeadHEV : public CBaseMonster
{
public:
	void Spawn( void );
	int	Classify ( void ) { return	CLASS_HUMAN_MILITARY; }

	void KeyValue( KeyValueData *pkvd );

	int	m_iPose;// which sequence to display	-- temporary, don't need to save
	static char *m_szPoses[4];
};

char *CDeadHEV::m_szPoses[] = { "deadback", "deadsitting", "deadstomach", "deadtable" };

void CDeadHEV::KeyValue( KeyValueData *pkvd )
{
	if (FStrEq(pkvd->szKeyName, "pose"))
	{
		m_iPose = atoi(pkvd->szValue);
		pkvd->fHandled = TRUE;
	}
	else 
		CBaseMonster::KeyValue( pkvd );
}

LINK_ENTITY_TO_CLASS( monster_hevsuit_dead, CDeadHEV );

//=========================================================
// ********** DeadHEV SPAWN **********
//=========================================================
void CDeadHEV :: Spawn( void )
{
	PRECACHE_MODEL("models/player.mdl");
	SET_MODEL(ENT(pev), "models/player.mdl");

	pev->effects		= 0;
	pev->yaw_speed		= 8;
	pev->sequence		= 0;
	pev->body			= 1;
	m_bloodColor		= BLOOD_COLOR_RED;

	pev->sequence = LookupSequence( m_szPoses[m_iPose] );

	if (pev->sequence == -1)
	{
		ALERT ( at_console, "Dead hevsuit with bad pose\n" );
		pev->sequence = 0;
		pev->effects = EF_BRIGHTFIELD;
	}

	// Corpses have less health
	pev->health			= 8;

	MonsterInitDead();
}


class CStripWeapons : public CPointEntity
{
public:
	void	Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );

private:
};

LINK_ENTITY_TO_CLASS( player_weaponstrip, CStripWeapons );

void CStripWeapons :: Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	CBasePlayer *pPlayer = NULL;

	if ( pActivator && pActivator->IsPlayer() )
	{
		pPlayer = (CBasePlayer *)pActivator;
	}
	else if ( !g_pGameRules->IsDeathmatch() )
	{
		pPlayer = (CBasePlayer *)CBaseEntity::Instance( g_engfuncs.pfnPEntityOfEntIndex( 1 ) );
	}

	if ( pPlayer )
		pPlayer->RemoveAllItems( FALSE );
}


class CRevertSaved : public CPointEntity
{
public:
	void	Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );
	void	EXPORT MessageThink( void );
	void	EXPORT LoadThink( void );
	void	KeyValue( KeyValueData *pkvd );

	virtual int		Save( CSave &save );
	virtual int		Restore( CRestore &restore );
	static	TYPEDESCRIPTION m_SaveData[];

	inline	float	Duration( void ) { return pev->dmg_take; }
	inline	float	HoldTime( void ) { return pev->dmg_save; }
	inline	float	MessageTime( void ) { return m_messageTime; }
	inline	float	LoadTime( void ) { return m_loadTime; }

	inline	void	SetDuration( float duration ) { pev->dmg_take = duration; }
	inline	void	SetHoldTime( float hold ) { pev->dmg_save = hold; }
	inline	void	SetMessageTime( float time ) { m_messageTime = time; }
	inline	void	SetLoadTime( float time ) { m_loadTime = time; }

private:
	float	m_messageTime;
	float	m_loadTime;
};

LINK_ENTITY_TO_CLASS( player_loadsaved, CRevertSaved );

TYPEDESCRIPTION	CRevertSaved::m_SaveData[] = 
{
	DEFINE_FIELD( CRevertSaved, m_messageTime, FIELD_FLOAT ),	// These are not actual times, but durations, so save as floats
	DEFINE_FIELD( CRevertSaved, m_loadTime, FIELD_FLOAT ),
};

IMPLEMENT_SAVERESTORE( CRevertSaved, CPointEntity );

void CRevertSaved :: KeyValue( KeyValueData *pkvd )
{
	if (FStrEq(pkvd->szKeyName, "duration"))
	{
		SetDuration( atof(pkvd->szValue) );
		pkvd->fHandled = TRUE;
	}
	else if (FStrEq(pkvd->szKeyName, "holdtime"))
	{
		SetHoldTime( atof(pkvd->szValue) );
		pkvd->fHandled = TRUE;
	}
	else if (FStrEq(pkvd->szKeyName, "messagetime"))
	{
		SetMessageTime( atof(pkvd->szValue) );
		pkvd->fHandled = TRUE;
	}
	else if (FStrEq(pkvd->szKeyName, "loadtime"))
	{
		SetLoadTime( atof(pkvd->szValue) );
		pkvd->fHandled = TRUE;
	}
	else 
		CPointEntity::KeyValue( pkvd );
}

void CRevertSaved :: Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	UTIL_ScreenFadeAll( pev->rendercolor, Duration(), HoldTime(), pev->renderamt, FFADE_OUT );
	pev->nextthink = gpGlobals->time + MessageTime();
	SetThink( &CRevertSaved::MessageThink );
}


void CRevertSaved :: MessageThink( void )
{
	UTIL_ShowMessageAll( STRING(pev->message) );
	float nextThink = LoadTime() - MessageTime();
	if ( nextThink > 0 ) 
	{
		pev->nextthink = gpGlobals->time + nextThink;
		SetThink( &CRevertSaved::LoadThink );
	}
	else
		LoadThink();
}


void CRevertSaved :: LoadThink( void )
{
	if ( !gpGlobals->deathmatch )
	{
		SERVER_COMMAND("reload\n");
	}
}


//=========================================================
// Multiplayer intermission spots.
//=========================================================
class CInfoIntermission:public CPointEntity
{
	void Spawn( void );
	void Think( void );
};

void CInfoIntermission::Spawn( void )
{
	UTIL_SetOrigin( pev, pev->origin );
	pev->solid = SOLID_NOT;
	pev->effects = EF_NODRAW;
	pev->v_angle = g_vecZero;

	pev->nextthink = gpGlobals->time + 2;// let targets spawn!

}

void CInfoIntermission::Think ( void )
{
	edict_t *pTarget;

	// find my target
	pTarget = FIND_ENTITY_BY_TARGETNAME( NULL, STRING(pev->target) );

	if ( !FNullEnt(pTarget) )
	{
		pev->v_angle = UTIL_VecToAngles( (pTarget->v.origin - pev->origin).Normalize() );
		pev->v_angle.x = -pev->v_angle.x;
	}
}

LINK_ENTITY_TO_CLASS( info_intermission, CInfoIntermission );


// DMG_CONFUSE (zapgun, finger gun): a short daze through the shared freeze, with no ice shell.
void Confuse(CBaseEntity *pAttacker, CBaseEntity *pEntity, int bitsDamageType)
{
	if (!FBitSet(bitsDamageType, DMG_CONFUSE) || !pEntity->IsPlayer())
		return;

	CBasePlayer *pPlayer = (CBasePlayer *)pEntity;
	if (!pPlayer->CanIceFreeze(pAttacker))
		return;

	// Only re-daze once the current hold is nearly over
	if (pPlayer->FreezeTimeLeft() < 5 * FREEZE_TICK)
		pPlayer->Freeze(RANDOM_LONG(18, 25) * FREEZE_TICK, FALSE, g_vecZero, 0);

	UTIL_ScreenFade(pEntity, Vector(255, 255, 0), 1, 2, 128, FFADE_IN);
}
