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
//=========================================================
// GameRules.cpp
//=========================================================

#include	"extdll.h"
#include	"util.h"
#include	"cbase.h"
#include	"player.h"
#include	"weapons.h"
#include	"gamerules.h"
#include	"teamplay_gamerules.h"
#include	"monsters.h"	// includes skill.h, which has no include guard
#include	"game.h"
#include	"items.h"
#include	"gungame_gamerules.h"
#include	"ctc_gamerules.h"
#include	"jvs_gamerules.h"
#include	"loot_gamerules.h"
#include	"chilldemic_gamerules.h"
#include	"lms_gamerules.h"
#include	"coldskull_gamerules.h"
#include	"arena_gamerules.h"
#include	"ctf_gamerules.h"
#include	"kts_gamerules.h"
#include	"shidden_gamerules.h"
#include	"horde_gamerules.h"
#include	"instagib_gamerules.h"
#include	"prophunt_gamerules.h"
#include	"busters_gamerules.h"
#include	"coldspot_gamerules.h"
#include	"shake.h"
#include	"in_buttons.h"
#include	"func_break.h"
#include	"awards.h"

extern edict_t *EntSelectSpawnPoint( CBaseEntity *pPlayer );

DLL_GLOBAL CGameRules*	g_pGameRules = NULL;
extern DLL_GLOBAL BOOL	g_fGameOver;
extern int gmsgDeathMsg;	// client dll messages
extern int gmsgMOTD;
extern int gmsgShowGameTitle;
extern int gmsgAddMutator;
extern int gmsgFog;
extern int gmsgChaos;
extern int gmsgHideWeapon;

int g_teamplay = 0;
int g_ExplosiveAI = 0;
int g_ItemsExplode = 0;

extern DLL_GLOBAL int g_GameMode;

DLL_GLOBAL const char *g_szMutators[] = {
	"chaos",
	"999",
	"amidead",
	"ammoregen",
	"astronaut",
	"autoaim",
	"autorun",
	"backwards",
	"barrels",
	"berserker",
	"bigfoot",
	"bighead",
	"blur",
	"busters",
	"cantaim",
	"chumxplode",
	"closeup",
	"coolflesh",
	"cowboy",
	"crate",
	"credits",
	"dealter",
	"discomode",
	"dontshoot",
	"drunk",
	"ducked",
	"expcrowbar",
	"exploder",
	"explosiveai",
	"fadetoblack",
	"fastanimation",
	"fastweapons",
	"firebullets",
	"firestarter",
	"floorislava",
	"fly",
	"fog",
	"fragswap",
	"godmode",
	"goldeneye",
	"goldenguns",
	"grenades",
	"halflife",
	"headshot",
	"heavy",
	"hitstun",
	"ice",
	"infiniteammo",
	"instagib",
	"inverse",
	"invisible",
	"itemsexplode",
	"jack",
	"jeepathon",
	"jope",
	"lightsout",
	"linemode",
	"loopback",
	"marshmellow",
	"maxpack",
	"mcclane",
	"megarun",
	"minime",
	"mirror",
	"myfavtexture",
	"napkinstory",
	"negativepi",
	"nelliaschoice",
	"nobackgrounds",
	"noclip",
	"noduck",
	"nohud",
	"nojump",
	"nomouse",
	"noradar",
	"noreload",
	"notify",
	"notthebees",
	"oldtime",
	"pacifist",
	"paintball",
	"paper",
	"pinball",
	"piratehat",
	"planted",
	"plumber",
	"pogo",
	"portal",
	"predator",
	"pumpkin",
	"pushy",
	"railguns",
	"randomweapon",
	"rats",
	"regen",
	"revive",
	"ricochet",
	"rocketbees",
	"rocketcrowbar",
	"rocketenemies",
	"rocketjump",
	"rockets",
	"sanic",
	"santahat",
	"sildenafil",
	"skyhook",
	"sleepy",
	"slide",
	"slowbullets",
	"slowmo",
	"slowweapons",
	"snarkbar",
	"snowballs",
	"speedup",
	"stahp",
	"stomponhead",
	"superjump",
	"thirdperson",
	"three",
	"tinnitus",
	"toilet",
	"topsyturvy",
	"triplebang",
	"turrets",
	"upsidedown",
	"vampire",
	"vested",
	"victor",
	"virtualboy",
	"volatile",
	"vvvvvv",
	"waterhurt",
	"weakenemies",
	"xray",
};

typedef struct nellia_choice_button_s
{
	int buttonMask;
	const char *name;
} nellia_choice_button_t;

// Movement keys are deliberately excluded so the mutator cannot make a player undroppable.
static const nellia_choice_button_t g_NelliaChoiceButtons[] = {
	{ IN_USE, "USE" },
	{ IN_ATTACK2, "SECONDARY ATTACK" },
	{ IN_RELOAD, "RELOAD" },
	{ IN_ALT1, "ALT1" },
	{ IN_IRONSIGHT, "IRONSIGHT" },
	{ IN_SCORE, "SCORE" },
};

static void FreeMutatorChain(mutators_t *head)
{
	while (head != NULL)
	{
		mutators_t *next = head->next;
		delete head;
		head = next;
	}
}

CGameRules::~CGameRules()
{
	FreeMutatorChain(m_Mutators);
	m_Mutators = NULL;

	FreeMutatorChain(m_SavedMutators);
	m_SavedMutators = NULL;
}

//=========================================================
//=========================================================
BOOL CGameRules::CanHaveAmmo( CBasePlayer *pPlayer, const char *pszAmmoName, int iMaxCarry )
{
	int iAmmoIndex;

	if ( pszAmmoName )
	{
		iAmmoIndex = pPlayer->GetAmmoIndex( pszAmmoName );

		if ( iAmmoIndex > -1 )
		{
			if ( pPlayer->AmmoInventory( iAmmoIndex ) < iMaxCarry )
			{
				// player has room for more of this type of ammo
				return TRUE;
			}
		}
	}

	return FALSE;
}

//=========================================================
//=========================================================
edict_t *CGameRules :: GetPlayerSpawnSpot( CBasePlayer *pPlayer )
{
	edict_t *pentSpawnSpot = EntSelectSpawnPoint( pPlayer );

	pPlayer->pev->origin = VARS(pentSpawnSpot)->origin + Vector(0,0,1);
	pPlayer->pev->v_angle  = g_vecZero;
	pPlayer->pev->velocity = g_vecZero;
	pPlayer->pev->angles = VARS(pentSpawnSpot)->angles;
	pPlayer->pev->punchangle = g_vecZero;
	pPlayer->pev->fixangle = TRUE;
	
	return pentSpawnSpot;
}

//=========================================================
//=========================================================
BOOL CGameRules::CanHavePlayerItem( CBasePlayer *pPlayer, CBasePlayerItem *pWeapon )
{
	// only living players can have items
	if ( pPlayer->pev->deadflag != DEAD_NO )
		return FALSE;

	if ( pWeapon->pszAmmo1() )
	{
		if ( !CanHaveAmmo( pPlayer, pWeapon->pszAmmo1(), pWeapon->iMaxAmmo1() ) )
		{
			// we can't carry anymore ammo for this gun. We can only 
			// have the gun if we aren't already carrying one of this type
			if ( pPlayer->HasPlayerItem( pWeapon ) )
			{
				return FALSE;
			}
		}
	}
	else
	{
		// weapon doesn't use ammo, don't take another if you already have it.
		if ( pPlayer->HasPlayerItem( pWeapon ) )
		{
			return FALSE;
		}
	}

	// note: will fall through to here if GetItemInfo doesn't fill the struct!
	return TRUE;
}

BOOL CGameRules::CanHavePlayerAmmo( CBasePlayer *pPlayer, CBasePlayerAmmo *pAmmo )
{
	return TRUE;
}

//=========================================================
// load the SkillData struct with the proper values based on the skill level.
//=========================================================
void CGameRules::RefreshSkillData ( void )
{
	int	iSkill;

	iSkill = (int)CVAR_GET_FLOAT("skill");
	g_iSkillLevel = iSkill;

	if ( iSkill < 1 )
	{
		iSkill = 1;
	}
	else if ( iSkill > 3 )
	{
		iSkill = 3; 
	}

	gSkillData.iSkillLevel = iSkill;

	ALERT ( at_console, "\nGAME SKILL LEVEL:%d\n",iSkill );

	//Agrunt		
	gSkillData.agruntHealth = GetSkillCvar( "sk_agrunt_health" );
	gSkillData.agruntDmgPunch = GetSkillCvar( "sk_agrunt_dmg_punch");

	// Apache 
	gSkillData.apacheHealth = GetSkillCvar( "sk_apache_health");

	// Barney
	gSkillData.barneyHealth = GetSkillCvar( "sk_barney_health");

	// Big Momma
	gSkillData.bigmommaHealthFactor = GetSkillCvar( "sk_bigmomma_health_factor" );
	gSkillData.bigmommaDmgSlash = GetSkillCvar( "sk_bigmomma_dmg_slash" );
	gSkillData.bigmommaDmgBlast = GetSkillCvar( "sk_bigmomma_dmg_blast" );
	gSkillData.bigmommaRadiusBlast = GetSkillCvar( "sk_bigmomma_radius_blast" );

	// Bullsquid
	gSkillData.bullsquidHealth = GetSkillCvar( "sk_bullsquid_health");
	gSkillData.bullsquidDmgBite = GetSkillCvar( "sk_bullsquid_dmg_bite");
	gSkillData.bullsquidDmgWhip = GetSkillCvar( "sk_bullsquid_dmg_whip");
	gSkillData.bullsquidDmgSpit = GetSkillCvar( "sk_bullsquid_dmg_spit");

	// Gargantua
	gSkillData.gargantuaHealth = GetSkillCvar( "sk_gargantua_health");
	gSkillData.gargantuaDmgSlash = GetSkillCvar( "sk_gargantua_dmg_slash");
	gSkillData.gargantuaDmgFire = GetSkillCvar( "sk_gargantua_dmg_fire");
	gSkillData.gargantuaDmgStomp = GetSkillCvar( "sk_gargantua_dmg_stomp");

	// Hassassin
	gSkillData.hassassinHealth = GetSkillCvar( "sk_hassassin_health");

	// Headcrab
	gSkillData.headcrabHealth = GetSkillCvar( "sk_headcrab_health");
	gSkillData.headcrabDmgBite = GetSkillCvar( "sk_headcrab_dmg_bite");

	// Hgrunt 
	gSkillData.hgruntHealth = GetSkillCvar( "sk_hgrunt_health");
	gSkillData.hgruntDmgKick = GetSkillCvar( "sk_hgrunt_kick");
	gSkillData.hgruntShotgunPellets = GetSkillCvar( "sk_hgrunt_pellets");
	gSkillData.hgruntGrenadeSpeed = GetSkillCvar( "sk_hgrunt_gspeed");

	// Houndeye
	gSkillData.houndeyeHealth = GetSkillCvar( "sk_houndeye_health");
	gSkillData.houndeyeDmgBlast = GetSkillCvar( "sk_houndeye_dmg_blast");

	// ISlave
	gSkillData.slaveHealth = GetSkillCvar( "sk_islave_health");
	gSkillData.slaveDmgClaw = GetSkillCvar( "sk_islave_dmg_claw");
	gSkillData.slaveDmgClawrake = GetSkillCvar( "sk_islave_dmg_clawrake");
	gSkillData.slaveDmgZap = GetSkillCvar( "sk_islave_dmg_zap");

	// Icthyosaur
	gSkillData.ichthyosaurHealth = GetSkillCvar( "sk_ichthyosaur_health");
	gSkillData.ichthyosaurDmgShake = GetSkillCvar( "sk_ichthyosaur_shake");

	// Leech
	gSkillData.leechHealth = GetSkillCvar( "sk_leech_health");

	gSkillData.leechDmgBite = GetSkillCvar( "sk_leech_dmg_bite");

	// Controller
	gSkillData.controllerHealth = GetSkillCvar( "sk_controller_health");
	gSkillData.controllerDmgZap = GetSkillCvar( "sk_controller_dmgzap");
	gSkillData.controllerSpeedBall = GetSkillCvar( "sk_controller_speedball");
	gSkillData.controllerDmgBall = GetSkillCvar( "sk_controller_dmgball");

	// Nihilanth
	gSkillData.nihilanthHealth = GetSkillCvar( "sk_nihilanth_health");
	gSkillData.nihilanthZap = GetSkillCvar( "sk_nihilanth_zap");

	// Scientist
	gSkillData.scientistHealth = GetSkillCvar( "sk_scientist_health");

	// Snark
	gSkillData.snarkHealth = GetSkillCvar( "sk_snark_health");
	gSkillData.snarkDmgBite = GetSkillCvar( "sk_snark_dmg_bite");
	gSkillData.snarkDmgPop = GetSkillCvar( "sk_snark_dmg_pop");

	// Zombie
	gSkillData.zombieHealth = GetSkillCvar( "sk_zombie_health");
	gSkillData.zombieDmgOneSlash = GetSkillCvar( "sk_zombie_dmg_one_slash");
	gSkillData.zombieDmgBothSlash = GetSkillCvar( "sk_zombie_dmg_both_slash");

	//Turret
	gSkillData.turretHealth = GetSkillCvar( "sk_turret_health");

	// MiniTurret
	gSkillData.miniturretHealth = GetSkillCvar( "sk_miniturret_health");
	
	// Sentry Turret
	gSkillData.sentryHealth = GetSkillCvar( "sk_sentry_health");

// PLAYER WEAPONS

	// Crowbar whack
	gSkillData.plrDmgCrowbar = GetSkillCvar( "sk_plr_crowbar");

	// Glock Round
	gSkillData.plrDmg9MM = GetSkillCvar( "sk_plr_9mm_bullet");

	// 357 Round
	gSkillData.plrDmg357 = GetSkillCvar( "sk_plr_357_bullet");

	// Rifle Round
	gSkillData.plrDmgSniperRifle = GetSkillCvar( "sk_plr_sniper_rifle_bullet");

	// MP5 Round
	gSkillData.plrDmgMP5 = GetSkillCvar( "sk_plr_9mmAR_bullet");

	// M203 grenade
	gSkillData.plrDmgM203Grenade = GetSkillCvar( "sk_plr_9mmAR_grenade");

	// Shotgun buckshot
	gSkillData.plrDmgBuckshot = GetSkillCvar( "sk_plr_buckshot");

	gSkillData.plrDmgExpBuckshot = GetSkillCvar( "sk_plr_expbuckshot");

	// Crossbow
	gSkillData.plrDmgCrossbowClient = GetSkillCvar( "sk_plr_xbow_bolt_client");
	gSkillData.plrDmgCrossbowMonster = GetSkillCvar( "sk_plr_xbow_bolt_monster");

	// RPG
	gSkillData.plrDmgRPG = GetSkillCvar( "sk_plr_rpg");

	// Gauss gun
	gSkillData.plrDmgGauss = GetSkillCvar( "sk_plr_gauss");

	// Egon Gun
	gSkillData.plrDmgEgonNarrow = GetSkillCvar( "sk_plr_egon_narrow");
	gSkillData.plrDmgEgonWide = GetSkillCvar( "sk_plr_egon_wide");

	// Hand Grendade
	gSkillData.plrDmgHandGrenade = GetSkillCvar( "sk_plr_hand_grenade");

	// Satchel Charge
	gSkillData.plrDmgSatchel = GetSkillCvar( "sk_plr_satchel");

	// Tripmine
	gSkillData.plrDmgTripmine = GetSkillCvar( "sk_plr_tripmine");

	// Vest
	gSkillData.plrDmgVest = GetSkillCvar( "sk_plr_vest");

	// Cluster Grenades
	gSkillData.plrDmgClusterGrenade = GetSkillCvar( "sk_plr_cgrenade");

	// Knife
	gSkillData.plrDmgKnife = GetSkillCvar( "sk_plr_knife");

	// Flying Knife
	gSkillData.plrDmgFlyingKnife = GetSkillCvar( "sk_plr_flyingknife");

	// Flying Crowbar
	gSkillData.plrDmgFlyingCrowbar = GetSkillCvar( "sk_plr_flyingcrowbar");

	// Chumtoad
	gSkillData.chumtoadHealth = GetSkillCvar( "sk_chumtoad_health");
	gSkillData.chumtoadDmgBite = GetSkillCvar( "sk_chumtoad_dmg_bite");
	gSkillData.chumtoadDmgPop = GetSkillCvar( "sk_chumtoad_dmg_pop");

	// Railgun
	gSkillData.plrDmgRailgun = GetSkillCvar( "sk_plr_railgun");

	// Flak
	gSkillData.plrDmgFlak = GetSkillCvar( "sk_plr_flak");
	gSkillData.plrDmgFlakBomb = GetSkillCvar( "sk_plr_flakbomb");

	// Fists
	gSkillData.plrDmgFists = GetSkillCvar( "sk_plr_fists");
	gSkillData.plrDmgShoryuken = GetSkillCvar( "sk_plr_shoryuken");

	// Wrench
	gSkillData.plrDmgWrench = GetSkillCvar( "sk_plr_wrench");

	// Flying Wrench
	gSkillData.plrDmgFlyingWrench = GetSkillCvar( "sk_plr_flyingwrench");

	// Snowball
	gSkillData.plrDmgSnowball = GetSkillCvar( "sk_plr_snowball");

	// Chainsaw
	gSkillData.plrDmgChainsaw = GetSkillCvar( "sk_plr_chainsaw");

	// Nuke
	gSkillData.plrDmgNuke = GetSkillCvar( "sk_plr_nuke");

	// Kick
	gSkillData.plrDmgKick = GetSkillCvar( "sk_plr_kick" );

	// Plasma
	gSkillData.plrDmgPlasma = GetSkillCvar( "sk_plr_plasma" );

	// Gravity Gun
	gSkillData.plrDmgGravityGun = GetSkillCvar( "sk_plr_gravitygun" );

	// Flame Thrower
	gSkillData.plrDmgFlameThrower = GetSkillCvar( "sk_plr_flamethrower" );

	// Knife Snipe
	gSkillData.plrDmgKnifeSnipe = GetSkillCvar( "sk_plr_knifesnipe" );

	// Panther
	gSkillData.pantherHealth = GetSkillCvar( "sk_panther_health");
	gSkillData.pantherSlash = GetSkillCvar( "sk_panther_slash");

	// Grapple Hook
	gSkillData.plrDmgHook = GetSkillCvar( "sk_plr_hook" );
	gSkillData.plrSpeedHook = GetSkillCvar( "sk_plr_hookspeed" );

	// MONSTER WEAPONS
	gSkillData.monDmg12MM = GetSkillCvar( "sk_12mm_bullet");
	gSkillData.monDmgMP5 = GetSkillCvar ("sk_9mmAR_bullet" );
	gSkillData.monDmg9MM = GetSkillCvar( "sk_9mm_bullet");

	// MONSTER HORNET
	gSkillData.monDmgHornet = GetSkillCvar( "sk_hornet_dmg");

	// PLAYER HORNET
// Up to this point, player hornet damage and monster hornet damage were both using
// monDmgHornet to determine how much damage to do. In tuning the hivehand, we now need
// to separate player damage and monster hivehand damage. Since it's so late in the project, we've
// added plrDmgHornet to the SKILLDATA struct, but not to the engine CVar list, so it's inaccesible
// via SKILLS.CFG. Any player hivehand tuning must take place in the code. (sjb)
	gSkillData.plrDmgHornet = GetSkillCvar( "sk_hornet_dmg");


	// HEALTH/CHARGE
	gSkillData.suitchargerCapacity = GetSkillCvar( "sk_suitcharger" );
	gSkillData.batteryCapacity = GetSkillCvar( "sk_battery" );
	gSkillData.healthchargerCapacity = GetSkillCvar ( "sk_healthcharger" );
	gSkillData.healthkitCapacity = GetSkillCvar ( "sk_healthkit" );
	gSkillData.scientistHeal = GetSkillCvar ( "sk_scientist_heal" );

	// monster damage adj
	gSkillData.monHead = GetSkillCvar( "sk_monster_head" );
	gSkillData.monChest = GetSkillCvar( "sk_monster_chest" );
	gSkillData.monStomach = GetSkillCvar( "sk_monster_stomach" );
	gSkillData.monLeg = GetSkillCvar( "sk_monster_leg" );
	gSkillData.monArm = GetSkillCvar( "sk_monster_arm" );

	// player damage adj
	gSkillData.plrHead = GetSkillCvar( "sk_player_head" );
	gSkillData.plrChest = GetSkillCvar( "sk_player_chest" );
	gSkillData.plrStomach = GetSkillCvar( "sk_player_stomach" );
	gSkillData.plrLeg = GetSkillCvar( "sk_player_leg" );
	gSkillData.plrArm = GetSkillCvar( "sk_player_arm" );
}

//=========================================================
// instantiate the proper game rules object
//=========================================================

CGameRules *InstallGameRules( void )
{
	SERVER_COMMAND( "exec game.cfg\n" );
	SERVER_EXECUTE( );

	// New map: every award statistic starts from the baseline.
	g_Awards.Reset();

	if ( !gpGlobals->deathmatch )
	{
		// generic half-life
		g_teamplay = 0;
		return new CHalfLifeRules;
	}
	else
	{
		if ( teamplay.value > 0 )
		{
			// teamplay

			g_teamplay = 1;
			return new CHalfLifeTeamplay;
		}

		g_teamplay = 0;

		switch (g_GameMode)
		{
			case GAME_ARENA:
				return new CHalfLifeArena;
			case GAME_BUSTERS:
				return new CMultiplayBusters;
			case GAME_LMS:
				return new CHalfLifeLastManStanding;
			case GAME_CHILLDEMIC:
				return new CHalfLifeChilldemic;
			case GAME_COLDSKULL:
				return new CHalfLifeColdSkull;
			case GAME_COLDSPOT:
				return new CHalfLifeColdSpot;
			case GAME_CTC:
				return new CHalfLifeCaptureTheChumtoad;
			case GAME_CTF:
				return new CHalfLifeCaptureTheFlag;
			case GAME_GUNGAME:
				return new CHalfLifeGunGame;
			case GAME_HORDE:
				return new CHalfLifeHorde;
			case GAME_INSTAGIB:
				return new CHalfLifeInstagib;
			case GAME_ICEMAN:
				return new CHalfLifeJesusVsSanta;
			case GAME_KTS:
				return new CHalfLifeKickTheSnowball;
			case GAME_LOOT:
				return new CHalfLifeLoot;
			case GAME_PROPHUNT:
				return new CHalfLifePropHunt;
			case GAME_SHIDDEN:
				return new CHalfLifeShidden;
		}

		if ((int)gpGlobals->deathmatch == 1)
		{
			// vanilla deathmatch
			return new CHalfLifeMultiplay;
		}
		else
		{
			// vanilla deathmatch??
			return new CHalfLifeMultiplay;
		}
	}
}

void CGameRules::EnvMutators( void )
{
	// Cleanup rats when mutator ends
	if (!MutatorEnabled(MUTATOR_RATS))
	{
		CBaseEntity *pRat = NULL;
		while ((pRat = UTIL_FindEntityByClassname(pRat, "monster_rat")) != NULL)
		{
			if (pRat->pev->iuser1 == MUTATOR_RATS)
			{
				UTIL_Remove(pRat);
			}
		}
	}

	if (MutatorEnabled(MUTATOR_SLOWMO) && CVAR_GET_FLOAT("sys_timescale") != 0.49f)
		CVAR_SET_FLOAT("sys_timescale", 0.49);
	else
	{
		if (!MutatorEnabled(MUTATOR_SLOWMO) &&
			CVAR_GET_FLOAT("sys_timescale") > 0.48f && CVAR_GET_FLOAT("sys_timescale") < 0.50f)
			CVAR_SET_FLOAT("sys_timescale", 1.0);
	}

	// Lights out
	int toggleFlashlight = 0;
	if (MutatorEnabled(MUTATOR_LIGHTSOUT))
	{
		LIGHT_STYLE(0, "b");
		if (flashlight.value != 1)
		{
			CVAR_SET_STRING("mp_flashlight", "2");
			toggleFlashlight = 2;
		}
		CVAR_SET_STRING("sv_skycolor_r", "1");
		CVAR_SET_STRING("sv_skycolor_g", "1");
		CVAR_SET_STRING("sv_skycolor_b", "1");
	}
	else
	{
		LIGHT_STYLE(0, "m");
		if (flashlight.value == 2)
		{
			CVAR_SET_STRING("mp_flashlight", "0");
			toggleFlashlight = 1;
		}
		CVAR_SET_STRING("sv_skycolor_r", szSkyColorRed);
		CVAR_SET_STRING("sv_skycolor_g", szSkyColorGreen);
		CVAR_SET_STRING("sv_skycolor_b", szSkyColorBlue);
	}

	// Jump height
	if (MutatorEnabled(MUTATOR_SUPERJUMP) && CVAR_GET_FLOAT("sv_jumpheight") != 299)
		CVAR_SET_FLOAT("sv_jumpheight", 299);
	else
	{
		if (!MutatorEnabled(MUTATOR_SUPERJUMP) && CVAR_GET_FLOAT("sv_jumpheight") == 299)
			CVAR_SET_FLOAT("sv_jumpheight", 45);
	}

	// Gravity
	if (MutatorEnabled(MUTATOR_ASTRONAUT) && CVAR_GET_FLOAT("sv_gravity") != 199)
		CVAR_SET_FLOAT("sv_gravity", 199);
	else
	{
		if (!MutatorEnabled(MUTATOR_ASTRONAUT) && CVAR_GET_FLOAT("sv_gravity") == 199)
			CVAR_SET_FLOAT("sv_gravity", 800);
	}

	if (MutatorEnabled(MUTATOR_BIGFOOT) && CVAR_GET_FLOAT("sv_stepsize") != 192)
		CVAR_SET_FLOAT("sv_stepsize", 192);
	else
	{
		if (!MutatorEnabled(MUTATOR_BIGFOOT) && CVAR_GET_FLOAT("sv_stepsize") == 192)
			CVAR_SET_FLOAT("sv_stepsize", 18);
	}

	// Player loop
	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
		CBasePlayer *pl = (CBasePlayer *)pPlayer;

		if (pPlayer && pPlayer->IsPlayer() && !pl->HasDisconnected)
		{
			if (MutatorEnabled(MUTATOR_STOMPONHEAD))
			{
				if (!pl->IsSpectator() && pl->IsAlive() && pl->pev->gravity >= 0.9f)
					pl->pev->gravity = 0.70f;
			}
			else if (pl->pev->gravity > 0.69f && pl->pev->gravity < 0.71f)
			{
				// Preserve native Shidden dealter gravity when stomp mutator is not active.
				if (!IsShidden() || pl->pev->fuser4 <= 0)
					pl->pev->gravity = 1.0f;
			}

			if (MutatorEnabled(MUTATOR_TINNITUS))
			{
				if (strcmp(g_engfuncs.pfnGetPhysicsKeyValue(pPlayer->edict(), "prop"), "2") != 0)
					g_engfuncs.pfnSetPhysicsKeyValue(pPlayer->edict(), "prop", "2");
			}
			else
			{
				if (strcmp(g_engfuncs.pfnGetPhysicsKeyValue(pPlayer->edict(), "prop"), "0") != 0)
					g_engfuncs.pfnSetPhysicsKeyValue(pPlayer->edict(), "prop", "0");
			}

			if (MutatorEnabled(MUTATOR_FOG))
			{
				MESSAGE_BEGIN(MSG_ONE, gmsgFog, NULL, pPlayer->edict());
					WRITE_COORD(50);
					WRITE_COORD(200);
					WRITE_BYTE(125);
					WRITE_BYTE(125);
					WRITE_BYTE(125);
					WRITE_COORD(0);
				MESSAGE_END();
			}
			else
			{
				CBaseEntity *pEntity = UTIL_FindEntityByClassname(NULL, "env_fog");
				if (pEntity)
					pEntity->Use( pPlayer, pPlayer, USE_SET, 0 );
				else
				{
					MESSAGE_BEGIN(MSG_ONE, gmsgFog, NULL, pPlayer->edict());
						WRITE_COORD(0);
						WRITE_COORD(0);
						WRITE_BYTE(0);
						WRITE_BYTE(0);
						WRITE_BYTE(0);
						WRITE_COORD(0);
					MESSAGE_END();
				}
			}

			// Non observer
			if (!pl->IsObserver())
			{
				if (toggleFlashlight)
				{
					if ( toggleFlashlight == 2 && !pl->FlashlightIsOn() )
						pl->FlashlightTurnOn();
					else if (toggleFlashlight == 1 && pl->FlashlightIsOn())
						pl->FlashlightTurnOff();
				}
			}
		}
	}
}

BOOL CGameRules::WeaponMutators( CBasePlayerWeapon *pWeapon )
{
	if (pWeapon && pWeapon->m_pPlayer && pWeapon->m_pPlayer->pev->solid != SOLID_NOT)
	{
		if (m_iDontShoot)
		{
			if (pWeapon->pszAmmo1() != NULL || pWeapon->m_iId == WEAPON_ZAPGUN || pWeapon->m_iId == WEAPON_ROCKETCROWBAR)
			{
				if (!FBitSet(pWeapon->m_pPlayer->pev->flags, FL_GODMODE))
				{
					float damageGiven = pWeapon->pev->dmg;

					if (!damageGiven)
						damageGiven = RANDOM_FLOAT(20, 60);
					UTIL_ScreenFade(pWeapon->m_pPlayer, Vector(200, 0, 0), 0.5, 0.5, 32, FFADE_IN);
					pWeapon->m_pPlayer->TakeDamage( pWeapon->m_pPlayer->pev, pWeapon->m_pPlayer->pev, damageGiven, DMG_BLAST);

					ClientPrint(pWeapon->m_pPlayer->pev, HUD_PRINTCENTER, "#CI_DontShootFistsKicks");
					pWeapon->m_flNextPrimaryAttack = pWeapon->m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + 0.5;
					// return FALSE; // nothing else.
				}
			}
		}

		if (pWeapon->m_flStartThrow == 0 && pWeapon->m_fireState == 0)
		{
			if (MutatorEnabled(MUTATOR_ROCKETS))
			{
				if (pWeapon->m_pPlayer->pev->fov == 0 && !pWeapon->m_bFired && RANDOM_LONG(0,10) == 2) {
					pWeapon->ThrowRocket(FALSE);
				}
			}
			
			if (MutatorEnabled(MUTATOR_GRENADES))
			{
				if (pWeapon->m_pPlayer->pev->fov == 0 && !pWeapon->m_bFired && RANDOM_LONG(0,10) == 2) {
					pWeapon->ThrowGrenade(FALSE);
				}
			}
			
			if (MutatorEnabled(MUTATOR_SNOWBALL))
			{
				if (pWeapon->m_pPlayer->pev->fov == 0 && !pWeapon->m_bFired && RANDOM_LONG(0,10) == 2) {
					pWeapon->ThrowSnowball(FALSE);
				}
			}

			if (MutatorEnabled(MUTATOR_PUSHY))
			{
				pWeapon->m_pPlayer->pev->flags &= ~FL_ONGROUND;
				UTIL_MakeVectors( pWeapon->m_pPlayer->pev->v_angle );
				pWeapon->m_pPlayer->pev->velocity = pWeapon->m_pPlayer->pev->velocity - gpGlobals->v_forward * RANDOM_FLOAT(50,100) * 3;
			}
		}
	}

	return TRUE;
}

void CGameRules::SpawnMutators(CBasePlayer *pPlayer)
{
	if (MutatorEnabled(MUTATOR_TOPSYTURVY))
		g_engfuncs.pfnSetPhysicsKeyValue(pPlayer->edict(), "topsy", "1");
	else
		g_engfuncs.pfnSetPhysicsKeyValue(pPlayer->edict(), "topsy", "0");

	if (MutatorEnabled(MUTATOR_NEGATIVEPI))
		g_engfuncs.pfnSetPhysicsKeyValue(pPlayer->edict(), "negpi", "1");
	else
		g_engfuncs.pfnSetPhysicsKeyValue(pPlayer->edict(), "negpi", "0");

	if (MutatorEnabled(MUTATOR_MEGASPEED))
		g_engfuncs.pfnSetPhysicsKeyValue(pPlayer->edict(), "haste", "1");

	if (MutatorEnabled(MUTATOR_ICE))
		pPlayer->pev->friction = 0.3;

	if (MutatorEnabled(MUTATOR_LIGHTSOUT))
		pPlayer->FlashlightTurnOn();

	if (MutatorEnabled(MUTATOR_STOMPONHEAD) && !pPlayer->IsSpectator() && pPlayer->pev->gravity >= 0.9f)
		pPlayer->pev->gravity = 0.70f;

	if (MutatorEnabled(MUTATOR_SANTAHAT))
		pPlayer->m_flNextSantaSound = gpGlobals->time + RANDOM_FLOAT(10,15);
	else
		pPlayer->m_flNextSantaSound = 0;

	if (randomweapon.value && g_pGameRules->MutatorAllowed("randomweapon"))
		pPlayer->GiveRandomWeapon(NULL);

	GiveMutators(pPlayer);

	if (MutatorEnabled(MUTATOR_INVISIBLE)) {
		pPlayer->MakeInvisible();
	}
	else
	{
		pPlayer->MakeVisible();
	}

	if (MutatorEnabled(MUTATOR_999)) {
		pPlayer->pev->max_health = 999;
		pPlayer->pev->health = 999;
		pPlayer->pev->armorvalue = 999;
	}

	if (MutatorEnabled(MUTATOR_JEEPATHON)) {
		if (!pPlayer->IsObserver())
		{
			pPlayer->pev->body = 0;
			pPlayer->SetBodygroup( 2, 1 );
		}
	}

	if (MutatorEnabled(MUTATOR_TOILET)) {
		if (!pPlayer->IsObserver())
		{
			pPlayer->pev->body = 0;
			if (RANDOM_LONG(0,1))
			{ // toilet
				pPlayer->SetBodygroup( 0, 2 );
				pPlayer->SetBodygroup( 1, 1 );
				pPlayer->SetBodygroup( 2, 2 );
			}
			else
			{ // camera
				pPlayer->SetBodygroup( 0, 1 );
				pPlayer->SetBodygroup( 1, 2 );
			}
		}
	}

	if (MutatorEnabled(MUTATOR_NOCLIP))
		pPlayer->pev->movetype = MOVETYPE_NOCLIP;

	if (MutatorEnabled(MUTATOR_GODMODE))
		pPlayer->pev->flags |= FL_GODMODE;
}

int CGameRules::GiveCurrentWeaponAmmoBonus(CBasePlayer *pPlayer)
{
	if (!pPlayer || !pPlayer->m_pActiveItem)
		return 0;

	CBasePlayerWeapon *pActiveWeapon = (CBasePlayerWeapon *)pPlayer->m_pActiveItem->GetWeaponPtr();
	if (!pActiveWeapon)
		return 0;

	const char *pszAmmoName = pActiveWeapon->pszAmmo1();
	const int iMaxAmmo = pActiveWeapon->iMaxAmmo1();
	const int iAmmoType = pActiveWeapon->PrimaryAmmoIndex();

	if (!pszAmmoName || !*pszAmmoName || iMaxAmmo <= 0 || iAmmoType < 0)
		return 0;

	int iBonusAmmo = pActiveWeapon->iMaxClip();
	if (iBonusAmmo <= 0)
		iBonusAmmo = fmax(1, iMaxAmmo / 8);

	iBonusAmmo = fmin(iBonusAmmo, iMaxAmmo);
	if (iBonusAmmo <= 0)
		return 0;

	return pPlayer->GiveAmmo(iBonusAmmo, (char *)pszAmmoName, iMaxAmmo);
}

void CGameRules::GiveMutators(CBasePlayer *pPlayer)
{
	if (!pPlayer->IsAlive())
		return;

	if (MutatorEnabled(MUTATOR_ROCKETCROWBAR)) {
		if (!pPlayer->HasNamedPlayerItem("weapon_rocketcrowbar"))
		{
			pPlayer->GiveNamedItem("weapon_rocketcrowbar");
			pPlayer->SelectItem("weapon_rocketcrowbar");
		}
	}

	if (MutatorEnabled(MUTATOR_EXPCROWBAR) || MutatorEnabled(MUTATOR_SNARKBAR)) {
		if (!pPlayer->HasNamedPlayerItem("weapon_crowbar"))
			pPlayer->GiveNamedItem("weapon_crowbar");
	}

	if (MutatorEnabled(MUTATOR_INSTAGIB)) {
		if (!pPlayer->HasNamedPlayerItem("weapon_zapgun"))
		{
			pPlayer->GiveNamedItem("weapon_zapgun");
			pPlayer->SelectItem("weapon_zapgun");
		}
	}

	if (MutatorEnabled(MUTATOR_RAILGUNS)) {
		if (!pPlayer->HasNamedPlayerItem("weapon_dual_railgun"))
		{
			pPlayer->GiveNamedItem("weapon_dual_railgun");
			pPlayer->SelectItem("weapon_dual_railgun");
		}
		pPlayer->GiveAmmo(URANIUM_MAX_CARRY, "uranium", URANIUM_MAX_CARRY);
	}

	if (MutatorEnabled(MUTATOR_PLUMBER)) {
		if (!pPlayer->HasNamedPlayerItem("weapon_dual_wrench"))
		{
			pPlayer->GiveNamedItem("weapon_dual_wrench");
			pPlayer->SelectItem("weapon_dual_wrench");
		}
	}

	if (MutatorEnabled(MUTATOR_COWBOY)) {
		if (!pPlayer->HasNamedPlayerItem("weapon_dual_sawedoff"))
		{
			pPlayer->GiveNamedItem("weapon_dual_sawedoff");
			pPlayer->SelectItem("weapon_dual_sawedoff");
		}
	}

	if (MutatorEnabled(MUTATOR_BUSTERS)) {
		if (!pPlayer->HasNamedPlayerItem("weapon_egon"))
		{
			pPlayer->GiveNamedItem("weapon_egon");
			pPlayer->SelectItem("weapon_egon");
		}
	}

	if (MutatorEnabled(MUTATOR_BARRELS)) {
		if (!pPlayer->HasNamedPlayerItem("weapon_gravitygun"))
		{
			pPlayer->GiveNamedItem("weapon_gravitygun");
			pPlayer->SelectItem("weapon_gravitygun");
		}
	}

	if (MutatorEnabled(MUTATOR_PORTAL)) {
		if (!pPlayer->HasNamedPlayerItem("weapon_ashpod"))
		{
			pPlayer->GiveNamedItem("weapon_ashpod");
			pPlayer->SelectItem("weapon_ashpod");
		}
	}

	if (MutatorEnabled(MUTATOR_BERSERKER)) {
		if (!pPlayer->HasNamedPlayerItem("weapon_chainsaw"))
		{
			pPlayer->GiveNamedItem("weapon_chainsaw");
			pPlayer->SelectItem("weapon_chainsaw");
		}
	}

	if (MutatorEnabled(MUTATOR_VESTED)) {
		if (!pPlayer->HasNamedPlayerItem("weapon_vest"))
		{
			pPlayer->GiveNamedItem("weapon_vest");
			pPlayer->SelectItem("weapon_vest");
		}
	}

	if (MutatorEnabled(MUTATOR_FIRESTARTER)) {
		if (!pPlayer->HasNamedPlayerItem("weapon_flamethrower"))
		{
			pPlayer->GiveNamedItem("weapon_flamethrower");
			pPlayer->SelectItem("weapon_flamethrower");
		}
	}

	if (MutatorEnabled(MUTATOR_ROCKETBEES)) {
		if (!pPlayer->HasNamedPlayerItem("weapon_hornetgun"))
		{
			pPlayer->GiveNamedItem("weapon_hornetgun");
			pPlayer->SelectItem("weapon_hornetgun");
		}
	}

	if (MutatorEnabled(MUTATOR_GODMODE)) {
		if (!pPlayer->HasNamedPlayerItem("weapon_vice"))
		{
			pPlayer->GiveNamedItem("weapon_vice");
			pPlayer->SelectItem("weapon_vice");
		}
	}

	if (MutatorEnabled(MUTATOR_DONTSHOOT)) {
		if (!pPlayer->HasNamedPlayerItem("weapon_fingergun"))
		{
			pPlayer->GiveNamedItem("weapon_fingergun");
			pPlayer->SelectItem("weapon_fingergun");
		}
	}
}

const char *entityList[] =
{
	"weapon_crowbar",
	"weapon_knife"
	"weapon_wrench",
	"weapon_chainsaw",
	"weapon_rocketcrowbar",
	"weapon_gravitygun",
	"weapon_ashpod",
	"weapon_9mmhandgun",
	"weapon_357",
	"weapon_deagle",
	"weapon_mag60",
	"weapon_smg",
	"weapon_sawedoff",
	"weapon_dual_sawedoff",
	"weapon_shotgun",
	"weapon_9mmAR",
	"weapon_12gauage",
	"weapon_shotgun",
	"weapon_usas",
	"weapon_crossbow",
	"weapon_sniperrifle",
	"weapon_chaingun",
	"weapon_freezegun",
	"weapon_rpg",
	"weapon_gauss",
	"weapon_egon",
	"weapon_hornetgun",
	"weapon_railgun",
	"weapon_glauncher",
	"weapon_cannon",
	"weapon_nuke",
	"weapon_snowball",
	"weapon_grenade",
	"weapon_tripmine",
	"weapon_satchel",
	"weapon_snark",
	"weapon_chumtoad",
	"weapon_vest",
	"weapon_flamethrower",
	"weapon_dual_wrench",
	"weapon_dual_glock",
	"weapon_dual_deagle",
	"weapon_dual_mag60",
	"weapon_dual_smg",
	"weapon_dual_usas",
	"weapon_dual_chaingun",
	"weapon_dual_hornetgun",
	"weapon_dual_railgun",
	"weapon_dual_rpg",
	"weapon_dual_flamethrower",
	"ammo_rpgclip",
	"ammo_9mmAR",
	"ammo_ARgrenades",
	"ammo_357",
	"ammo_buckshot",
	"ammo_9mmclip",
	"ammo_gaussclip",
	"ammo_crossbow",
	"item_healthkit",
	"item_battery",
	"item_longjump",
	"weaponbox",
};

BOOL CGameRules::MutatorEnabled(int mutatorId)
{
	// check queue or something?
	mutators_t *t = m_Mutators;
	while (t != NULL) {
		if (t->mutatorId == mutatorId && (t->timeToLive > gpGlobals->time || t->timeToLive == -1))
		{
			// ALERT(at_aiconsole, ">>> YES mutatorId=%d , time=%.2f > global=%.2f \n", mutatorId, t->timeToLive, gpGlobals->time);
			return TRUE;
		}
		t = t->next;
	}

	return FALSE;
}

mutators_t *CGameRules::GetMutators()
{
	return m_Mutators;
}

void CGameRules::ClearNelliaChoiceDangerKey(void)
{
	m_iNelliaChoiceDangerButton = 0;
	m_szNelliaChoiceDangerKey[0] = '\0';
}

void CGameRules::RollNelliaChoiceDangerKey(void)
{
	const int keyCount = (int)ARRAYSIZE(g_NelliaChoiceButtons);
	if (keyCount <= 0)
	{
		ClearNelliaChoiceDangerKey();
		return;
	}

	const int keyIndex = RANDOM_LONG(0, keyCount - 1);
	m_iNelliaChoiceDangerButton = g_NelliaChoiceButtons[keyIndex].buttonMask;
	strncpy(m_szNelliaChoiceDangerKey, g_NelliaChoiceButtons[keyIndex].name, sizeof(m_szNelliaChoiceDangerKey) - 1);
	m_szNelliaChoiceDangerKey[sizeof(m_szNelliaChoiceDangerKey) - 1] = '\0';

	UTIL_ClientPrintAll(HUD_PRINTCENTER, "#CI_DangerKeyIs", m_szNelliaChoiceDangerKey);

	UTIL_LogPrintf("Mutator \"nelliaschoice\" selected danger key \"%s\" at %.2f\n", m_szNelliaChoiceDangerKey, gpGlobals->time);
}

BOOL CGameRules::CheckNelliaChoiceDangerKey(CBasePlayer *pPlayer)
{
	if (!pPlayer || !MutatorEnabled(MUTATOR_NELLIASCHOICE) || !m_iNelliaChoiceDangerButton)
		return FALSE;

	if (!pPlayer->IsAlive() || pPlayer->IsObserver() || pPlayer->HasDisconnected || pPlayer->pev->deadflag != DEAD_NO)
		return FALSE;

	if (!(pPlayer->m_afButtonPressed & m_iNelliaChoiceDangerButton))
		return FALSE;

	const char *dangerKey = m_szNelliaChoiceDangerKey[0] ? m_szNelliaChoiceDangerKey : "UNKNOWN";
	ClientPrint(pPlayer->pev, HUD_PRINTCENTER, "#CI_DangerKey", dangerKey);
	UTIL_ClientPrintAll(HUD_PRINTCENTER, "#CI_DangerKey", dangerKey);

	UTIL_LogPrintf("Mutator \"nelliaschoice\" detonated \"%s\" with key \"%s\" at %.2f\n",
		STRING(pPlayer->pev->netname),
		dangerKey,
		gpGlobals->time);

	CGrenade::Vest(pPlayer->pev, pPlayer->pev->origin, 140.0f);

	if (pPlayer->IsAlive())
	{
		pPlayer->pev->flags &= ~FL_GODMODE;
		pPlayer->pev->health = 0;
		pPlayer->Killed(pPlayer->pev, pPlayer->pev, GIB_ALWAYS);
	}

	return TRUE;
}

void CGameRules::AddRandomMutator(const char *cvarName, BOOL withBar, BOOL three)
{
	int mutatorTime = fmin(fmax(mutatortime.value, 10), 120);
	float choasIncrement = mutatorTime;

	if (m_iMutatorPoolSize <= 0 || (m_iMutatorPoolSize >= MAX_MUTATORS))
	{
		// Build the initial pool of all available mutators
		m_iMutatorPoolSize = 0;
		for (int i = 1; i < (int)ARRAYSIZE(g_szMutators); i++)
		{
			// Check if this mutator is allowed by gamerules and not filtered
			if (g_pGameRules->MutatorAllowed(g_szMutators[i]) &&
				(strlen(chaosfilter.string) < 2 || !strstr(chaosfilter.string, g_szMutators[i])))
			{
				m_iMutatorPool[m_iMutatorPoolSize] = i;
				m_iMutatorPoolSize++;
			}
		}
		
		// If pool is empty, nothing we can do
		if (m_iMutatorPoolSize == 0)
		{
			ALERT(at_console, "[Mutators] No mutators available in pool\n");
			return;
		}
#ifdef _DEBUG
		ALERT(at_console, "[Mutators] Initialized pool with %d available mutators\n", m_iMutatorPoolSize);
#endif
	}

	int attempts = 0;
	int maxAttempts = m_iMutatorPoolSize * 2; // Give reasonable attempts

	while (attempts < maxAttempts && m_iMutatorPoolSize > 0)
	{
		// Pick a random index from the current pool
		int poolIndex = RANDOM_LONG(0, m_iMutatorPoolSize - 1);
		int mutatorIndex = m_iMutatorPool[poolIndex];
		const char *tryIt = g_szMutators[mutatorIndex];

		// Check if already loaded
		if (strlen(addmutator.string) > 2 && strstr(addmutator.string, tryIt))
		{
			// Remove this mutator from the pool to avoid repeated re-selection
			m_iMutatorPool[poolIndex] = m_iMutatorPool[m_iMutatorPoolSize - 1];
			m_iMutatorPoolSize--;
			attempts++;
			continue;
		}

		// Found a valid mutator, add it
		cvar_t *cvarp = CVAR_GET_POINTER(cvarName);
		if (!cvarp || !cvarp->name || !cvarp->string)
		{
			ALERT(at_console, "[Mutators] Failed to resolve cvar \"%s\"\n", cvarName ? cvarName : "<null>");
			return;
		}

		char mutatorToAdd[512];
		int prefixWritten = 0;
		const char *separator = strlen(cvarp->string) ? ";" : "";
		if (withBar || three)
			prefixWritten = snprintf(mutatorToAdd, sizeof(mutatorToAdd), "%s%s", tryIt, separator);
		else
			prefixWritten = snprintf(mutatorToAdd, sizeof(mutatorToAdd), "%s 0%s", tryIt, separator);

		if (prefixWritten < 0 || prefixWritten >= (int)sizeof(mutatorToAdd))
		{
			ALERT(at_console, "[Mutators] Failed to enqueue mutator \"%s\" (buffer too small)\n", tryIt);
			return;
		}

		if (strlen(cvarp->string))
		{
			const int remaining = (int)sizeof(mutatorToAdd) - prefixWritten;
			const int appended = snprintf(mutatorToAdd + prefixWritten, remaining, "%s", cvarp->string);
			if (appended < 0 || appended >= remaining)
			{
				ALERT(at_console, "[Mutators] Skipping enqueue, cvar \"%s\" list too long\n", cvarp->name);
				return;
			}
		}
		CVAR_SET_STRING(cvarp->name, mutatorToAdd);

		if (withBar)
		{
			MESSAGE_BEGIN(MSG_ALL, gmsgChaos);
				WRITE_BYTE(choasIncrement);
			MESSAGE_END();
		}

#ifdef _DEBUG
		ALERT(at_console, "[Mutators] Selected '%s' from pool (remaining: %d)\n", tryIt, m_iMutatorPoolSize - 1);
#endif
		// **Remove this mutator from the pool by swapping with last element**
		m_iMutatorPool[poolIndex] = m_iMutatorPool[m_iMutatorPoolSize - 1];
		m_iMutatorPoolSize--;

#ifdef _DEBUG
		ALERT(at_console, ">> [Mutators] Pool size is %d\n", m_iMutatorPoolSize);
#endif
		// **If pool is exhausted, reset it**
		if (m_iMutatorPoolSize == 0)
		{
#ifdef _DEBUG
			ALERT(at_console, ">>| [Mutators] Pool exhausted, resetting for next cycle\n");
#endif
			m_iMutatorPoolSize = 0; // This will trigger rebuild on next call
		}

		return;
	}

	ALERT(at_console, "[Mutators] Failed to find valid mutator after %d attempts\n", attempts);
}

extern int gmsgPlayClientSound;
extern int gmsgCookies;
extern int gmsgBSOD;

// Every func_* class linked by the server DLL. loopSound is a hard-coded CHAN_STATIC loop the class plays while in use.
static const struct
{
	const char *classname;
	const char *loopSound;
} g_RemovableFuncClasses[] =
{
	{ "func_breakable", NULL },
	{ "func_button", NULL },
	{ "func_conveyor", NULL },
	{ "func_door", NULL },
	{ "func_door_rotating", NULL },
	{ "func_friction", NULL },
	{ "func_guntarget", NULL },
	{ "func_healthcharger", "items/medcharge4.wav" },
	{ "func_illusionary", NULL },
	{ "func_ladder", NULL },
	{ "func_monsterclip", NULL },
	{ "func_mortar_field", NULL },
	{ "func_pendulum", NULL },
	{ "func_plat", NULL },
	{ "func_platrot", NULL },
	{ "func_pushable", NULL },
	{ "func_recharge", "items/suitcharge1.wav" },
	{ "func_rot_button", NULL },
	{ "func_rotating", NULL },
	{ "func_tank", NULL },
	{ "func_tankcontrols", NULL },
	{ "func_tanklaser", NULL },
	{ "func_tankmortar", NULL },
	{ "func_tankrocket", NULL },
	{ "func_trackautochange", NULL },
	{ "func_trackchange", NULL },
	{ "func_tracktrain", NULL },
	{ "func_train", NULL },
	{ "func_traincontrols", NULL },
	{ "func_vehicle", NULL },
	{ "func_vehiclecontrols", NULL },
	{ "func_wall", NULL },
	{ "func_wall_toggle", NULL },
	{ "func_water", NULL },
};

// Removes every entity of one random func_* class present on the map. Nothing comes back until the next map.
static void RemoveRandomFuncClass(void)
{
	int present[ARRAYSIZE(g_RemovableFuncClasses)];
	int presentCount = 0;

	for (int i = 0; i < (int)ARRAYSIZE(g_RemovableFuncClasses); i++)
	{
		CBaseEntity *pEntity = NULL;
		while ((pEntity = UTIL_FindEntityByClassname(pEntity, g_RemovableFuncClasses[i].classname)) != NULL)
		{
			if (!FBitSet(pEntity->pev->flags, FL_KILLME))
			{
				present[presentCount++] = i;
				break;
			}
		}
	}

	if (presentCount == 0)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RemoveFuncNothingLeft");
		return;
	}

	const int key = present[RANDOM_LONG(0, presentCount - 1)];
	const char *classname = g_RemovableFuncClasses[key].classname;
	const char *loopSound = g_RemovableFuncClasses[key].loopSound;
	int removed = 0;

	CBaseEntity *pEntity = NULL;
	while ((pEntity = UTIL_FindEntityByClassname(pEntity, classname)) != NULL)
	{
		if (FBitSet(pEntity->pev->flags, FL_KILLME))
			continue;

		// Looping CHAN_STATIC sounds keep playing on clients after their entity is gone.
		if (loopSound)
			STOP_SOUND(pEntity->edict(), CHAN_STATIC, loopSound);

		const string_t noises[] = { pEntity->pev->noise, pEntity->pev->noise1, pEntity->pev->noise2, pEntity->pev->noise3 };
		for (int n = 0; n < (int)ARRAYSIZE(noises); n++)
		{
			if (FStringNull(noises[n]))
				continue;

			const char *sample = STRING(noises[n]);
			const size_t length = strlen(sample);
			if (length > 4 && !stricmp(sample + length - 4, ".wav"))
				STOP_SOUND(pEntity->edict(), CHAN_STATIC, sample);
		}

		UTIL_Remove(pEntity);
		removed++;
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RemoveFuncRemoved", classname);

	UTIL_LogPrintf("Instant mutator \"Remove func_*\" removed %d \"%s\" at %.2f\n", removed, classname, gpGlobals->time);
}

// GoldSrc caps maxplayers at 32.
static const int MAX_INSTANT_TARGETS = 32;

static BOOL IsInstantTarget(CBaseEntity *pEntity)
{
	if (!pEntity || !pEntity->IsPlayer())
		return FALSE;

	CBasePlayer *pl = (CBasePlayer *)pEntity;
	return !pl->IsSpectator() && !pl->IsObserver() && pl->IsAlive() && !pl->HasDisconnected;
}

// Fists are always owned, the nuke is too destructive, and vice/fingergun belong to the godmode/dontshoot mutators.
static BOOL IsWithheldWeapon(const char *name)
{
	return !stricmp(name, "weapon_fists") || !stricmp(name, "weapon_nuke")
		|| !stricmp(name, "weapon_vice") || !stricmp(name, "weapon_fingergun");
}

// Modes that refuse the randomweapon mutator (weapon progression, loadout or weapon-count rules) refuse weapon grants too.
static BOOL InstantWeaponsAllowed(void)
{
	return g_pGameRules->MutatorAllowed("randomweapon");
}

// pFor == NULL asks whether any target may have it.
static BOOL TargetCanHave(CBasePlayer *pFor, const char *name)
{
	if (pFor)
		return g_pGameRules->CanHaveNamedItem(pFor, name);

	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		if (IsInstantTarget(pl) && g_pGameRules->CanHaveNamedItem(pl, name))
			return TRUE;
	}

	return FALSE;
}

// Fills ids with ItemInfoArray indexes of every precached weapon that may be handed out; refused weapons are never rolled.
static int BuildWeaponCandidates(int *ids, CBasePlayer *pFor)
{
	int count = 0;
	for (int id = 0; id < MAX_WEAPONS; id++)
	{
		const char *name = CBasePlayerItem::ItemInfoArray[id].pszName;
		if (name && !IsWithheldWeapon(name) && g_pGameRules->CanRandomizeWeapon(name) && TargetCanHave(pFor, name))
			ids[count++] = id;
	}

	return count;
}

static void UnarmPlayer(CBasePlayer *pl)
{
	if (g_pGameRules->IsCtC() && pl->m_iHoldingChumtoad)
		return;

	pl->RemoveAllItems(FALSE);
	pl->GiveNamedItem("weapon_fists");
}

static const struct
{
	const char *classname;
	const char *name;
} g_InstantItems[] =
{
	{ "item_battery", "Battery" },
	{ "item_healthkit", "Health Kit" },
	{ "item_longjump", "Long Jump Module" },
};

static const struct
{
	const char *classname;
	const char *name;
	int id;
} g_InstantRunes[] =
{
	{ "rune_ammo", "Ammo Rune", RUNE_AMMO },
	{ "rune_cloak", "Cloak Rune", RUNE_CLOAK },
	{ "rune_frag", "Frag Rune", RUNE_FRAG },
	{ "rune_gravity", "Gravity Rune", RUNE_GRAVITY },
	{ "rune_haste", "Haste Rune", RUNE_HASTE },
	{ "rune_protect", "Protect Rune", RUNE_PROTECT },
	{ "rune_regen", "Regen Rune", RUNE_REGEN },
	{ "rune_strength", "Strength Rune", RUNE_STRENGTH },
	{ "rune_vampire", "Vampire Rune", RUNE_VAMPIRE },
};

static const struct
{
	const char *single;
	const char *dual;
} g_DualWieldPairs[] =
{
	{ "weapon_9mmhandgun", "weapon_dual_glock" },
	{ "weapon_chaingun", "weapon_dual_chaingun" },
	{ "weapon_deagle", "weapon_dual_deagle" },
	{ "weapon_flamethrower", "weapon_dual_flamethrower" },
	{ "weapon_glock", "weapon_dual_glock" },
	{ "weapon_hornetgun", "weapon_dual_hornetgun" },
	{ "weapon_mag60", "weapon_dual_mag60" },
	{ "weapon_railgun", "weapon_dual_railgun" },
	{ "weapon_rpg", "weapon_dual_rpg" },
	{ "weapon_sawedoff", "weapon_dual_sawedoff" },
	{ "weapon_smg", "weapon_dual_smg" },
	{ "weapon_usas", "weapon_dual_usas" },
	{ "weapon_wrench", "weapon_dual_wrench" },
};

static void InstantUnarm(void)
{
	if (!InstantWeaponsAllowed())
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_UnarmedNothingAllowedHere");
		return;
	}

	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		if (IsInstantTarget(pl))
			UnarmPlayer(pl);
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_Unarmed");
}

static void InstantRandomWeapon(void)
{
	int ids[MAX_WEAPONS];
	const int count = InstantWeaponsAllowed() ? BuildWeaponCandidates(ids, NULL) : 0;
	if (count == 0)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RandomWeaponNothingAllowed");
		return;
	}

	const ItemInfo &info = CBasePlayerItem::ItemInfoArray[ids[RANDOM_LONG(0, count - 1)]];
	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		if (!IsInstantTarget(pl))
			continue;

		pl->GiveNamedItem(info.pszName);
		pl->SelectItem(info.pszName);
	}

	const char *displayName = info.pszDisplayName;
	if (!displayName || !*displayName)
		displayName = strncmp(info.pszName, "weapon_", 7) ? info.pszName : info.pszName + 7;

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RandomWeapon", displayName);
}

static void InstantAllGuns(void)
{
	int ids[MAX_WEAPONS];
	const int count = InstantWeaponsAllowed() ? BuildWeaponCandidates(ids, NULL) : 0;
	if (count == 0)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_AllGunsNothingAllowed");
		return;
	}

	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		if (!IsInstantTarget(pl))
			continue;

		const char *active = pl->m_pActiveItem ? STRING(pl->m_pActiveItem->pev->classname) : NULL;
		for (int k = 0; k < count; k++)
		{
			const char *name = CBasePlayerItem::ItemInfoArray[ids[k]].pszName;
			if (!pl->HasNamedPlayerItem(name))
				pl->GiveNamedItem(name);
		}

		// Pickups auto-switch by weight; keep the player on what they were holding.
		if (active)
			pl->SelectItem(active);
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_AllGuns");
}

static void InstantRandomItem(void)
{
	int candidates[ARRAYSIZE(g_InstantItems)];
	int count = 0;
	for (int k = 0; k < (int)ARRAYSIZE(g_InstantItems); k++)
	{
		if (TargetCanHave(NULL, g_InstantItems[k].classname))
			candidates[count++] = k;
	}

	if (count == 0)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RandomItemNothingAllowed");
		return;
	}

	const int item = candidates[RANDOM_LONG(0, count - 1)];
	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		if (IsInstantTarget(pl))
			pl->GiveNamedItem(g_InstantItems[item].classname);
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RandomItem", g_InstantItems[item].name);
}

// Goes through item_longjump, so the pickup notice, HUD icon and "slj" physinfo match a map pickup; the module lasts until death.
static void InstantLongJump(void)
{
	BOOL allowed = FALSE;
	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		if (!IsInstantTarget(pl) || !(pl->pev->weapons & (1 << WEAPON_SUIT))
			|| !g_pGameRules->CanHaveNamedItem(pl, "item_longjump"))
			continue;

		allowed = TRUE;
		if (!pl->m_fLongJump)
			pl->GiveNamedItem("item_longjump");
	}

	if (!allowed)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_LongJumpNothingAllowed");
		return;
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_LongJump");
}

static void InstantRandomRune(void)
{
	int candidates[ARRAYSIZE(g_InstantRunes)];
	int count = 0;
	if (allowrunes.value > 0)
	{
		for (int k = 0; k < (int)ARRAYSIZE(g_InstantRunes); k++)
		{
			if (g_pGameRules->AllowRuneSpawn(g_InstantRunes[k].classname))
				candidates[count++] = k;
		}
	}

	if (count == 0)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RandomRuneNothingAllowed");
		return;
	}

	const int rune = candidates[RANDOM_LONG(0, count - 1)];
	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		// Jesus's cloak rune belongs to Jesus vs Santa.
		if (!IsInstantTarget(pl) || pl->IsArmoredMan || pl->m_fHasRune == g_InstantRunes[rune].id)
			continue;

		CWorldRunes::ClearRune(pl);
		CWorldRunes::GiveRune(pl, g_InstantRunes[rune].classname);
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RandomRune", g_InstantRunes[rune].name);
}

static void InstantButterfingers(void)
{
	BOOL allowed = FALSE;
	if (weaponstay.value <= 0)
	{
		for (int i = 1; i <= gpGlobals->maxClients && !allowed; i++)
		{
			CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
			allowed = IsInstantTarget(pl) && g_pGameRules->IsAllowedToDropWeapon(pl);
		}
	}

	if (!allowed)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_ButterfingersNothingAllowedHere");
		return;
	}

	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		if (IsInstantTarget(pl) && pl->m_pActiveItem && !FBitSet(pl->m_pActiveItem->iFlags(), ITEM_FLAG_NODROP))
			pl->DropPlayerItem("");
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_Butterfingers");
}

static void InstantDualWield(void)
{
	if (!InstantWeaponsAllowed())
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_DualWieldNothingAllowed");
		return;
	}

	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		if (!IsInstantTarget(pl) || !pl->m_pActiveItem)
			continue;

		const char *active = STRING(pl->m_pActiveItem->pev->classname);
		for (int k = 0; k < (int)ARRAYSIZE(g_DualWieldPairs); k++)
		{
			if (stricmp(active, g_DualWieldPairs[k].single))
				continue;

			const char *dual = g_DualWieldPairs[k].dual;
			if (g_pGameRules->CanRandomizeWeapon(dual))
			{
				if (!pl->HasNamedPlayerItem(dual))
					pl->GiveNamedItem(dual);
				pl->SelectItem(dual);
			}
			break;
		}
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_DualWield");
}

static void InstantRoulette(void)
{
	BOOL rolled = FALSE;
	if (InstantWeaponsAllowed())
	{
		for (int i = 1; i <= gpGlobals->maxClients; i++)
		{
			CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
			if (!IsInstantTarget(pl))
				continue;

			int ids[MAX_WEAPONS];
			const int count = BuildWeaponCandidates(ids, pl);
			if (count == 0)
				continue;

			// Move weapons the player does not own yet to the front and roll among those first.
			int unowned = 0;
			for (int k = 0; k < count; k++)
			{
				if (!pl->HasNamedPlayerItem(CBasePlayerItem::ItemInfoArray[ids[k]].pszName))
				{
					const int swap = ids[unowned];
					ids[unowned++] = ids[k];
					ids[k] = swap;
				}
			}

			const char *name = CBasePlayerItem::ItemInfoArray[ids[RANDOM_LONG(0, (unowned ? unowned : count) - 1)]].pszName;
			pl->GiveNamedItem(name);
			pl->SelectItem(name);
			rolled = TRUE;
		}
	}

	if (!rolled)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_WeaponRouletteNothingAllowed");
		return;
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_WeaponRoulette");
}

static void InstantRuneBurst(void)
{
	int dropped = 0;
	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		// Jesus's cloak rune belongs to Jesus vs Santa.
		if (IsInstantTarget(pl) && pl->m_fHasRune && !pl->IsArmoredMan)
		{
			CWorldRunes::DropRune(pl);
			dropped++;
		}
	}

	if (dropped == 0)
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RuneBurstNobodyHad");
	else
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RuneBurst");
}

static void InstantRobinHood(void)
{
	if (!InstantWeaponsAllowed())
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RobinHoodNothingAllowed");
		return;
	}

	CBasePlayer *pRich = NULL;
	CBasePlayer *pPoor = NULL;
	int richTies = 0;
	int poorTies = 0;
	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		// The chumtoad carrier keeps their weapons (UnarmPlayer) and refuses new ones.
		if (!IsInstantTarget(pl) || (g_pGameRules->IsCtC() && pl->m_iHoldingChumtoad))
			continue;

		// Ties are broken uniformly by reservoir sampling.
		if (!pRich || pl->pev->frags > pRich->pev->frags)
		{
			pRich = pl;
			richTies = 1;
		}
		else if (pl->pev->frags == pRich->pev->frags && RANDOM_LONG(1, ++richTies) == 1)
			pRich = pl;

		if (!pPoor || pl->pev->frags < pPoor->pev->frags)
		{
			pPoor = pl;
			poorTies = 1;
		}
		else if (pl->pev->frags == pPoor->pev->frags && RANDOM_LONG(1, ++poorTies) == 1)
			pPoor = pl;
	}

	if (!pRich || pRich->pev->frags <= pPoor->pev->frags)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RobinHoodNobodyTo");
		return;
	}

	const char *loot[MAX_WEAPONS];
	int lootCount = 0;
	for (int slot = 0; slot < MAX_ITEM_TYPES; slot++)
	{
		CBasePlayerItem *pItem = pRich->m_rgpPlayerItems[slot];
		while (pItem && pItem->m_pPlayer == pRich && lootCount < MAX_WEAPONS)
		{
			const char *name = STRING(pItem->pev->classname);
			if (!IsWithheldWeapon(name) && g_pGameRules->CanRandomizeWeapon(name))
				loot[lootCount++] = name;
			pItem = pItem->m_pNext;
		}
	}

	UnarmPlayer(pRich);
	for (int k = 0; k < lootCount; k++)
	{
		if (!pPoor->HasNamedPlayerItem(loot[k]))
			pPoor->GiveNamedItem(loot[k]);
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RobinHoodWasRobbed", STRING(pRich->pev->netname), STRING(pPoor->pev->netname));
}

// One precached pickup per ammo type. A full player's pickup fails and GiveNamedItem removes it, so nothing spills.
static const struct
{
	const char *classname;
	const char *name;
} g_InstantAmmo[] =
{
	{ "ammo_357", ".357 Rounds" },
	{ "ammo_9mmAR", "9mm Rounds" },
	{ "ammo_ARgrenades", "AR Grenades" },
	{ "ammo_buckshot", "Buckshot" },
	{ "ammo_crossbow", "Crossbow Bolts" },
	{ "ammo_gaussclip", "Uranium" },
	{ "ammo_rpgclip", "Rockets" },
};

static void InstantRandomAmmo(void)
{
	int candidates[ARRAYSIZE(g_InstantAmmo)];
	int count = 0;
	for (int k = 0; k < (int)ARRAYSIZE(g_InstantAmmo); k++)
	{
		if (TargetCanHave(NULL, g_InstantAmmo[k].classname))
			candidates[count++] = k;
	}

	if (count == 0)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RandomAmmoNothingAllowed");
		return;
	}

	const int ammo = candidates[RANDOM_LONG(0, count - 1)];
	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		if (IsInstantTarget(pl))
			pl->GiveNamedItem(g_InstantAmmo[ammo].classname);
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RandomAmmo", g_InstantAmmo[ammo].name);
}

static void InstantHotfingers(void)
{
	BOOL allowed = FALSE;
	if (weaponstay.value <= 0 && !g_pGameRules->MutatorEnabled(MUTATOR_RICOCHET))
	{
		for (int i = 1; i <= gpGlobals->maxClients && !allowed; i++)
		{
			CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
			allowed = IsInstantTarget(pl) && g_pGameRules->IsAllowedToDropWeapon(pl);
		}
	}

	if (!allowed)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_HotfingersNothingAllowedHere");
		return;
	}

	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		if (!IsInstantTarget(pl) || !pl->m_pActiveItem || !g_pGameRules->IsAllowedToDropWeapon(pl))
			continue;

		// ThrowWeapon launches the explosive before dropping, so a weapon that cannot be dropped would be duplicated.
		CBasePlayerWeapon *pWeapon = (CBasePlayerWeapon *)pl->m_pActiveItem->GetWeaponPtr();
		if (pWeapon && !FBitSet(pWeapon->iFlags(), ITEM_FLAG_NODROP) && pWeapon->CanHolster())
			pWeapon->ThrowWeapon(TRUE);
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_Hotfingers");
}

static void FillAmmo(CBasePlayer *pl, const char *ammoName, int maxCarry)
{
	if (!ammoName || !*ammoName || maxCarry <= 0)
		return;

	const int index = CBasePlayer::GetAmmoIndex(ammoName);
	if (index < 0)
		return;

	const int missing = maxCarry - pl->AmmoInventory(index);
	if (missing > 0)
		pl->GiveAmmo(missing, (char *)ammoName, maxCarry);
}

static void InstantMaxAmmo(void)
{
	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		if (!IsInstantTarget(pl) || !pl->m_pActiveItem)
			continue;

		CBasePlayerWeapon *pWeapon = (CBasePlayerWeapon *)pl->m_pActiveItem->GetWeaponPtr();
		// More nukes are too destructive, and extra chumtoads would add charms in Capture the Chumtoad.
		if (!pWeapon || pWeapon->m_iId == WEAPON_NUKE || (pWeapon->m_iId == WEAPON_CHUMTOAD && g_pGameRules->IsCtC()))
			continue;

		FillAmmo(pl, pWeapon->pszAmmo1(), pWeapon->iMaxAmmo1());
		FillAmmo(pl, pWeapon->pszAmmo2(), pWeapon->iMaxAmmo2());
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_MaxAmmo");
}

static void InstantDryFire(void)
{
	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		if (!IsInstantTarget(pl) || !pl->m_pActiveItem)
			continue;

		CBasePlayerWeapon *pWeapon = (CBasePlayerWeapon *)pl->m_pActiveItem->GetWeaponPtr();
		if (!pWeapon || pWeapon->m_iId == WEAPON_NUKE || pWeapon->iMaxClip() <= 0)
			continue;

		pWeapon->m_iClip = 0;
		// A queued triplebang shot restores the pre-burst clip, so cancel the rest of the burst.
		pWeapon->m_iTripleBangShotsPending = 0;
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_DryFire");
}

static void InstantNoArmor(void)
{
	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		// JvS Jesus's 750 armor belongs to the mode, like his cloak rune.
		if (IsInstantTarget(pl) && !FBitSet(pl->pev->flags, FL_GODMODE) && !pl->IsArmoredMan)
			pl->pev->armorvalue = 0;
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_NoArmor");
}

static void InstantPassItLeft(void)
{
	if (!InstantWeaponsAllowed())
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_PassItLeftNothing");
		return;
	}

	CBasePlayer *ring[MAX_INSTANT_TARGETS];
	const char *passed[MAX_INSTANT_TARGETS];
	int count = 0;
	for (int i = 1; i <= gpGlobals->maxClients && count < MAX_INSTANT_TARGETS; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		if (IsInstantTarget(pl))
			ring[count++] = pl;
	}

	if (count < 2)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_PassItLeftNobody");
		return;
	}

	// Decide every pass before touching inventories; a weapon the receiver may not hold stays with its owner.
	for (int k = 0; k < count; k++)
	{
		passed[k] = NULL;
		CBasePlayerItem *pActive = ring[k]->m_pActiveItem;
		if (!pActive || !pActive->CanHolster())
			continue;

		const char *name = STRING(pActive->pev->classname);
		if (!IsWithheldWeapon(name) && g_pGameRules->CanRandomizeWeapon(name)
			&& g_pGameRules->CanHaveNamedItem(ring[(k + 1) % count], name))
			passed[k] = name;
	}

	for (int k = 0; k < count; k++)
	{
		if (passed[k])
			ring[k]->RemoveNamedItem(passed[k]);
	}

	for (int k = 0; k < count; k++)
	{
		if (!passed[k])
			continue;

		CBasePlayer *pReceiver = ring[(k + 1) % count];
		pReceiver->GiveNamedItem(passed[k]);
		pReceiver->SelectItem(passed[k]);
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_PassItLeft");
}

static void InstantRuneShuffle(void)
{
	CBasePlayer *holders[MAX_INSTANT_TARGETS];
	int count = 0;
	for (int i = 1; i <= gpGlobals->maxClients && count < MAX_INSTANT_TARGETS; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		// Jesus's cloak rune belongs to Jesus vs Santa.
		if (IsInstantTarget(pl) && pl->m_fHasRune && !pl->IsArmoredMan)
			holders[count++] = pl;
	}

	if (count < 2)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RuneShuffleNobodyTo");
		return;
	}

	// Clear every holder first; GiveRune refuses players who still hold a rune.
	const char *runes[MAX_INSTANT_TARGETS];
	for (int k = 0; k < count; k++)
		runes[k] = CWorldRunes::ClearRune(holders[k]);

	for (int k = 0; k < count; k++)
	{
		if (runes[k])
			CWorldRunes::GiveRune(holders[(k + 1) % count], runes[k]);
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RuneShuffle");
}

#define VOLLEY_COUNT	5
#define VOLLEY_SPREAD	8.0f	// degrees of yaw between neighbouring throws
#define VOLLEY_SPACING	12.0f	// flying_* boxes are 8 units wide and collide with each other, so the fan starts spread out
#define VOLLEY_SPEED	1000.0f

static BOOL CanThrowVolley(CBasePlayer *pl, const char *weapon)
{
	return IsInstantTarget(pl) && !FBitSet(pl->pev->flags, FL_FROZEN) && g_pGameRules->CanHaveNamedItem(pl, weapon);
}

// Everyone who may hold the weapon throws a fan of its flying_* projectile, launched like the weapon's own throw.
static void InstantVolley(const char *projectile, const char *weapon, const char *throwSound, const char *name)
{
	BOOL allowed = FALSE;
	if (InstantWeaponsAllowed())
	{
		for (int i = 1; i <= gpGlobals->maxClients && !allowed; i++)
			allowed = CanThrowVolley((CBasePlayer *)UTIL_PlayerByIndex(i), weapon);
	}

	if (!allowed)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_NothingAllowedHere", name);
		return;
	}

	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		if (!CanThrowVolley(pl, weapon))
			continue;

		UTIL_MakeVectors(pl->pev->v_angle);
		const Vector vecRight = gpGlobals->v_right;
		const Vector vecSrc = pl->GetGunPosition();

		for (int k = 0; k < VOLLEY_COUNT; k++)
		{
			const float offset = k - (VOLLEY_COUNT - 1) * 0.5f;
			Vector vecAim = pl->pev->v_angle;
			// Positive yaw turns left; subtract so each throw flies away from the side it starts on instead of crossing.
			vecAim.y -= offset * VOLLEY_SPREAD;
			UTIL_MakeVectors(vecAim);
			const Vector vecDir = gpGlobals->v_forward;
			const Vector vecStart = vecSrc + vecDir * 16 + vecRight * (offset * VOLLEY_SPACING);

			TraceResult tr;
			UTIL_TraceLine(vecSrc, vecStart, ignore_monsters, pl->edict(), &tr);
			if (tr.fStartSolid || tr.flFraction < 1.0f)
				continue;

			Vector vecAngles = UTIL_VecToAngles(vecDir);
			vecAngles.z = vecDir.z - 90;
			CBaseEntity *pThrown = CBaseEntity::Create((char *)projectile, vecStart, vecAngles, pl->edict());
			if (!pThrown)
				continue;

			SetBits(pThrown->pev->spawnflags, SF_FLYING_VOLLEY);
			pThrown->pev->velocity = vecDir * VOLLEY_SPEED + pl->pev->velocity;
			pThrown->pev->avelocity.x = -1000;
			pThrown->pev->gravity = 0.25;
		}

		pl->SetAnimation(PLAYER_ATTACK1);
		EMIT_SOUND_DYN(pl->edict(), CHAN_WEAPON, throwSound, 1, ATTN_NORM, 0, 94 + RANDOM_LONG(0, 0xF));
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "[Mutators] %s!\n", name);
}

#define MINEPARTY_DROP_RANGE	256.0f

static BOOL CanJoinMineParty(CBasePlayer *pl, BOOL bNuclear)
{
	// Modes that refuse the nuke (Chilldemic, Horde, JvS, Shidden) refuse its global kill too.
	return IsInstantTarget(pl) && !FBitSet(pl->pev->flags, FL_FROZEN)
		&& g_pGameRules->CanHaveNamedItem(pl, "weapon_tripmine")
		&& (!bNuclear || g_pGameRules->CanHaveNamedItem(pl, "weapon_nuke"));
}

// Drops a party proxmine (armed after 2.5 s) on the floor under every eligible player, owned by that player.
static void InstantMineParty(BOOL bNuclear, BOOL bDrug, const char *name)
{
	BOOL allowed = FALSE;
	if (InstantWeaponsAllowed())
	{
		for (int i = 1; i <= gpGlobals->maxClients && !allowed; i++)
			allowed = CanJoinMineParty((CBasePlayer *)UTIL_PlayerByIndex(i), bNuclear);
	}

	if (!allowed)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_NothingAllowedHere", name);
		return;
	}

	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		if (!CanJoinMineParty(pl, bNuclear))
			continue;

		TraceResult tr;
		UTIL_TraceLine(pl->pev->origin, pl->pev->origin - Vector(0, 0, MINEPARTY_DROP_RANGE), ignore_monsters, pl->edict(), &tr);
		if (tr.fStartSolid || tr.flFraction >= 1.0f || tr.vecPlaneNormal.z < 0.7f)
			continue;

		// Same mount rules as a player-placed proxmine.
		CBaseEntity *pFloor = CBaseEntity::Instance(tr.pHit);
		if (!pFloor || FBitSet(pFloor->pev->flags, FL_CONVEYOR)
			|| (pFloor->pev->movetype != MOVETYPE_NONE && pFloor->pev->movetype != MOVETYPE_PUSH))
			continue;

		DeployProxMineAt(pl, tr.vecEndPos + tr.vecPlaneNormal * 8, tr.vecPlaneNormal, bNuclear, bDrug, TRUE);
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_Run", name);
}

#define KABOOM_MAGNITUDE	100		// hand-grenade sized; RadiusDamage reaches magnitude * 2.5

// Edict-free stand-in for env_explosion: one blast per breakable would otherwise spawn an explosion plus up to three spark showers each.
static void KaboomBlast(CBaseEntity *pBreakable, const Vector &vecCenter)
{
	MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, vecCenter);
		WRITE_BYTE(TE_EXPLOSION);
		WRITE_COORD(vecCenter.x);
		WRITE_COORD(vecCenter.y);
		WRITE_COORD(vecCenter.z);
		WRITE_SHORT(icesprites.value ? g_sModelIndexIceFireball : g_sModelIndexFireball);
		WRITE_BYTE(30);	// scale * 10, what env_explosion uses for this magnitude
		WRITE_BYTE(15);	// framerate
		WRITE_BYTE(TE_EXPLFLAG_NONE);
	MESSAGE_END();

	// The breakable is the inflictor so the trace skips it; like env_explosion, deaths count as world kills.
	::RadiusDamage(vecCenter, pBreakable->pev, pBreakable->pev, KABOOM_MAGNITUDE, KABOOM_MAGNITUDE * 2.5f, CLASS_NONE, DMG_BLAST);
}

static BOOL IsKaboomTarget(CBreakable *pBreakable)
{
	// Trigger-only breakables (map scripting) and ones already broken or waiting to respawn have takedamage off.
	return !FBitSet(pBreakable->pev->flags, FL_KILLME) && pBreakable->pev->takedamage != DAMAGE_NO
		&& pBreakable->pev->solid != SOLID_NOT && pBreakable->IsBreakable();
}

static void InstantKaboom(void)
{
	int count = 0;
	CBaseEntity *pEntity = NULL;
	while ((pEntity = UTIL_FindEntityByClassname(pEntity, "func_breakable")) != NULL)
	{
		if (IsKaboomTarget((CBreakable *)pEntity))
			count++;
	}

	if (count == 0)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_KaboomNothingLeftTo");
		return;
	}

	struct KaboomTarget
	{
		EHANDLE hBreakable;
		Vector vecCenter;
		BOOL nativeBlast;
	};
	KaboomTarget *targets = new KaboomTarget[count];

	int listed = 0;
	pEntity = NULL;
	while (listed < count && (pEntity = UTIL_FindEntityByClassname(pEntity, "func_breakable")) != NULL)
	{
		CBreakable *pBreakable = (CBreakable *)pEntity;
		if (!IsKaboomTarget(pBreakable))
			continue;

		targets[listed].hBreakable = pBreakable;
		targets[listed].vecCenter = pBreakable->Center();
		targets[listed].nativeBlast = pBreakable->Explodable();
		// Every blast below would otherwise break listed breakables early, before their own blast.
		pBreakable->pev->takedamage = DAMAGE_NO;
		listed++;
	}

	// Use() breaks them the way a trigger does: gibs, sound, targets, spawn object, respawn timer, own explodemagnitude blast.
	for (int i = 0; i < listed; i++)
	{
		// A target fired by an earlier break may already have broken or removed this one.
		CBaseEntity *pBreakable = targets[i].hBreakable;
		if (pBreakable && !FBitSet(pBreakable->pev->flags, FL_KILLME) && pBreakable->pev->solid != SOLID_NOT)
			pBreakable->Use(NULL, NULL, USE_ON, 0);
	}

	for (int i = 0; i < listed; i++)
	{
		if (!targets[i].nativeBlast && targets[i].hBreakable != NULL)
			KaboomBlast(targets[i].hBreakable, targets[i].vecCenter);
	}

	delete[] targets;

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_Kaboom");
	UTIL_LogPrintf("Instant mutator \"kaboom\" blew up %d \"func_breakable\" at %.2f\n", listed, gpGlobals->time);
}

static void ShuffleTargets(CBasePlayer **targets, int count)
{
	for (int i = count - 1; i > 0; i--)
	{
		const int j = RANDOM_LONG(0, i);
		CBasePlayer *swap = targets[i];
		targets[i] = targets[j];
		targets[j] = swap;
	}
}

#define FREEZER_WEAPON	"weapon_freezegun"

// Half the targets (picked at random) are frozen for the full FREEZE_MAX_TIME, the other half get a freeze gun.
// Freeze() never shatters; the next DMG_FREEZE hit stacks past FREEZE_SHATTER_TIME and does, until the ice thins.
static void InstantFreezer(void)
{
	CBasePlayer *targets[MAX_INSTANT_TARGETS];
	int count = 0;

	// The ice shell would give away Prop Hunt props and Shidden's translucent dealters.
	if (InstantWeaponsAllowed() && !g_pGameRules->IsPropHunt() && !g_pGameRules->IsShidden())
	{
		for (int i = 1; i <= gpGlobals->maxClients && count < MAX_INSTANT_TARGETS; i++)
		{
			CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
			if (IsInstantTarget(pl))
				targets[count++] = pl;
		}
	}

	ShuffleTargets(targets, count);
	// An odd player out lands on a random side.
	const int frozenCount = count / 2 + ((count & 1) ? RANDOM_LONG(0, 1) : 0);

	// NULL attacker: spawn protection, god mode and JvS Jesus still refuse the freeze.
	int canFreeze = 0, canArm = 0;
	for (int i = 0; i < count; i++)
	{
		if (i < frozenCount)
			canFreeze += targets[i]->CanIceFreeze(NULL) ? 1 : 0;
		else
			canArm += g_pGameRules->CanHaveNamedItem(targets[i], FREEZER_WEAPON) ? 1 : 0;
	}

	if (canFreeze == 0 || canArm == 0)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_NothingAllowedHere", "Freezer");
		return;
	}

	for (int i = 0; i < count; i++)
	{
		CBasePlayer *pl = targets[i];
		if (i < frozenCount)
		{
			if (!pl->CanIceFreeze(NULL))
				continue;

			if (pl->FreezeTimeLeft() < 5 * FREEZE_TICK)
				EMIT_SOUND(ENT(pl->pev), CHAN_BODY, "freezing.wav", 1, ATTN_NORM);

			pl->Freeze(FREEZE_MAX_TIME, FALSE, FREEZE_ICE_COLOR, FREEZE_SHELL_MAX);
			UTIL_ScreenFade(pl, Vector(0, 113, 230), 1, 2, 128, 0);
		}
		else if (g_pGameRules->CanHaveNamedItem(pl, FREEZER_WEAPON))
		{
			pl->GiveNamedItem(FREEZER_WEAPON);
			pl->SelectItem(FREEZER_WEAPON);
		}
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_Freezer");
}

#define INSURRECTION_MIN_GRUNTS		3
#define INSURRECTION_MAX_GRUNTS		6
#define INSURRECTION_MAX_ALIVE		12		// across repeated insurrections
#define INSURRECTION_TELEFRAG_RADIUS	64		// same as a player spawning on an occupied spot

// hgrunt.cpp pev->weapons bits
#define INSURRECTION_GRUNT_MP5		(( 1 << 0 ) | ( 1 << 1 ))	// HGRUNT_9MMAR | HGRUNT_HANDGRENADE
#define INSURRECTION_GRUNT_SHOTGUN	(( 1 << 3 ) | ( 1 << 1 ))	// HGRUNT_SHOTGUN | HGRUNT_HANDGRENADE

static BOOL IsInsurrectionBystander(CBaseEntity *pEntity)
{
	if (!pEntity || !pEntity->IsAlive())
		return FALSE;

	if (pEntity->IsPlayer())
		return !pEntity->pev->iuser1 && !((CBasePlayer *)pEntity)->IsSpectator();

	return FBitSet(pEntity->pev->flags, FL_MONSTER) ? TRUE : FALSE;
}

static BOOL IsInsurrectionSpotClear(CBaseEntity *pSpot)
{
	CBaseEntity *pEntity = NULL;
	while ((pEntity = UTIL_FindEntityInSphere(pEntity, pSpot->pev->origin, INSURRECTION_TELEFRAG_RADIUS)) != NULL)
	{
		if (IsInsurrectionBystander(pEntity))
			return FALSE;
	}

	return TRUE;
}

static CBasePlayer *NearestInstantTarget(const Vector &vecOrigin)
{
	CBasePlayer *pNearest = NULL;
	float flNearest = 0;
	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex(i);
		if (!IsInstantTarget(pl))
			continue;

		const float flDist = (pl->pev->origin - vecOrigin).Length();
		if (!pNearest || flDist < flNearest)
		{
			pNearest = pl;
			flNearest = flDist;
		}
	}

	return pNearest;
}

// Human grunts storm the deathmatch spawn points, telefragging whoever stands on one, and hunt the nearest player.
static void InstantInsurrection(void)
{
	int alive = 0;
	edict_t *pEdict = FIND_ENTITY_BY_STRING(NULL, "message", INSURRECTION_TAG);
	while (!FNullEnt(pEdict))
	{
		if (pEdict->v.deadflag == DEAD_NO && !FBitSet(pEdict->v.flags, FL_KILLME))
			alive++;
		pEdict = FIND_ENTITY_BY_STRING(pEdict, "message", INSURRECTION_TAG);
	}

	CBaseEntity *spots[64];
	int spotCount = 0;
	CBaseEntity *pSpot = NULL;
	while (spotCount < (int)ARRAYSIZE(spots) && (pSpot = UTIL_FindEntityByClassname(pSpot, "info_player_deathmatch")) != NULL)
		spots[spotCount++] = pSpot;

	int targetCount = 0;
	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		if (IsInstantTarget(UTIL_PlayerByIndex(i)))
			targetCount++;
	}

	int wanted = fmin(fmax(targetCount, INSURRECTION_MIN_GRUNTS), INSURRECTION_MAX_GRUNTS);
	wanted = fmin(wanted, fmin(spotCount, INSURRECTION_MAX_ALIVE - alive));

	// Grunts drop their MP5 or shotgun, which breaks weapon progression, loadout and weapon-count modes.
	// Prop Hunt props and Shidden dealters are players to the grunts, who would shoot them and give them away.
	if (!g_pGameRules->FAllowMonsters() || !InstantWeaponsAllowed() || g_pGameRules->IsPropHunt()
		|| g_pGameRules->IsShidden() || g_pGameRules->IsKickTheSnowball() || targetCount == 0 || wanted <= 0)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_NothingAllowedHere", "Insurrection");
		return;
	}

	// Clear spots first, like a spawning player; only when they run out are the occupied ones telefragged.
	for (int i = 0; i < spotCount; i++)
	{
		const int j = RANDOM_LONG(i, spotCount - 1);
		CBaseEntity *swap = spots[i];
		spots[i] = spots[j];
		spots[j] = swap;
	}

	int clearCount = 0;
	for (int i = 0; i < spotCount; i++)
	{
		if (IsInsurrectionSpotClear(spots[i]))
		{
			CBaseEntity *swap = spots[clearCount];
			spots[clearCount++] = spots[i];
			spots[i] = swap;
		}
	}

	CBaseEntity *created[INSURRECTION_MAX_GRUNTS];
	int createdCount = 0;
	for (int i = 0; i < wanted; i++)
	{
		edict_t *pent = CREATE_NAMED_ENTITY(MAKE_STRING("monster_human_grunt"));
		if (FNullEnt(pent))
			continue;

		CBaseEntity *pGrunt = CBaseEntity::Instance(pent);
		pGrunt->pev->origin = spots[i]->pev->origin;
		pGrunt->pev->angles = spots[i]->pev->angles;
		pGrunt->pev->weapons = RANDOM_LONG(0, 1) ? INSURRECTION_GRUNT_MP5 : INSURRECTION_GRUNT_SHOTGUN;
		pGrunt->pev->message = MAKE_STRING(INSURRECTION_TAG);
		SetBits(pGrunt->pev->spawnflags, SF_MONSTER_FADECORPSE);

		// Refused by sv_disallowlist or the mode: nothing else frees an edict spawned outside the map load.
		if (DispatchSpawn(pent) == -1 || FBitSet(pGrunt->pev->flags, FL_KILLME))
		{
			REMOVE_ENTITY(pent);
			continue;
		}

		created[createdCount++] = pGrunt;

		CBaseEntity *pEntity = NULL;
		while ((pEntity = UTIL_FindEntityInSphere(pEntity, spots[i]->pev->origin, INSURRECTION_TELEFRAG_RADIUS)) != NULL)
		{
			if (pEntity == pGrunt || !IsInsurrectionBystander(pEntity))
				continue;

			BOOL sameWave = FALSE;
			for (int k = 0; k < createdCount && !sameWave; k++)
				sameWave = (created[k] == pEntity);
			if (sameWave)
				continue;

			ClearMultiDamage();
			pEntity->pev->health = 0; // without this, player can walk as a ghost.
			if (pEntity->IsPlayer())
				((CBasePlayer *)pEntity)->Killed(pGrunt->pev, VARS(INDEXENT(0)), GIB_ALWAYS);
			else
				pEntity->Killed(pGrunt->pev, GIB_ALWAYS);
		}

		// MonsterInit has run; StartMonster (0.1 s later) keeps this, so the grunt goes looking for the player.
		CBasePlayer *pTarget = NearestInstantTarget(pGrunt->pev->origin);
		CBaseMonster *pMonster = pGrunt->MyMonsterPointer();
		if (pTarget && pMonster)
		{
			pMonster->m_hEnemy = pTarget;
			pMonster->m_vecEnemyLKP = pTarget->pev->origin;
			pMonster->SetConditions(bits_COND_NEW_ENEMY);
			pMonster->m_IdealMonsterState = MONSTERSTATE_COMBAT;
		}
	}

	if (createdCount == 0)
	{
		UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_NothingAllowedHere", "Insurrection");
		return;
	}

	UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_Insurrection");
	UTIL_LogPrintf("Instant mutator \"insurrection\" spawned %d \"monster_human_grunt\" at %.2f\n", createdCount, gpGlobals->time);
}

// Operators type these values into sv_addinstantmutator. Keep them in ASCII order of the trailing names
// (the names in server_commands.txt); a new instant goes in its alphabetical place and every later value shifts.
enum instant_mutator_e
{
	INSTANT_PLUS_1_HEALTH = 0,			// +1 health
	INSTANT_PLUS_100_ARMOR = 1,			// +100 armor
	INSTANT_PLUS_100_HEALTH = 2,		// +100 health
	INSTANT_1_HEALTH = 3,				// 1 health
	INSTANT_ACCEPT_ALL_COOKIES = 4,		// accept all cookies
	INSTANT_ALL_GUNS = 5,				// allguns
	INSTANT_BSOD = 6,					// bsod
	INSTANT_BUTTERFINGERS = 7,			// butterfingers
	INSTANT_DRUG_PARTY = 8,				// drugparty
	INSTANT_DRY_FIRE = 9,				// dryfire
	INSTANT_DUAL_WIELD = 10,			// dualwield
	INSTANT_EXTRA_AMMO = 11,			// extra ammo
	INSTANT_FREEZER = 12,				// freezer
	INSTANT_HOT_POTATO = 13,			// hot potato
	INSTANT_HOTFINGERS = 14,			// hotfingers
	INSTANT_HUMAN_ASSASSIN = 15,		// human assassin
	INSTANT_INSURRECTION = 16,			// insurrection
	INSTANT_KABOOM = 17,				// kaboom
	INSTANT_KNIFE_VOLLEY = 18,			// knifevolley
	INSTANT_LONG_JUMP = 19,				// longjump
	INSTANT_MAX_AMMO = 20,				// maxammo
	INSTANT_NICE = 21,					// nice
	INSTANT_NO_ARMOR = 22,				// noarmor
	INSTANT_NOTHING = 23,				// nothing
	INSTANT_NUKE_PARTY = 24,			// nukeparty
	INSTANT_PASS_IT_LEFT = 25,			// passitleft
	INSTANT_PET_CHUMTOAD = 26,			// pet chumtoad
	INSTANT_PET_SNARK = 27,				// pet snark
	INSTANT_PIPE_VOLLEY = 28,			// pipevolley
	INSTANT_PROX_PARTY = 29,			// proxparty
	INSTANT_RANDOM_DAMAGE = 30,			// random damage
	INSTANT_RANDOM_AMMO = 31,			// randomammo
	INSTANT_RANDOM_ITEM = 32,			// randomitem
	INSTANT_RANDOM_RUNE = 33,			// randomrune
	INSTANT_RANDOM_WEAPON = 34,			// randomweapon
	INSTANT_REMOVE_FUNC = 35,			// remove func_*
	INSTANT_ROBIN_HOOD = 36,			// robinhood
	INSTANT_ROULETTE = 37,				// roulette
	INSTANT_RUNE_BURST = 38,			// runeburst
	INSTANT_RUNE_SHUFFLE = 39,			// runeshuffle
	INSTANT_SIX_SEVEN = 40,				// six seven
	INSTANT_SWAP_HEALTH_ARMOR = 41,		// swap health and armor
	INSTANT_TRIPMINE = 42,				// tripmine
	INSTANT_UNARM = 43,					// unarm
	INSTANT_WRENCH_VOLLEY = 44,			// wrenchvolley
	INSTANT_MUTATOR_COUNT
};

void CGameRules::AddInstantMutator(int index)
{
	const BOOL forced = (index >= 0 && index < INSTANT_MUTATOR_COUNT);
	int instant = index;
	// allguns adds ~45 weapon edicts per player at once, enough to exhaust the edict pool on a full server.
	if (!forced)
	{
		do
			instant = RANDOM_LONG(0, INSTANT_MUTATOR_COUNT - 1);
		while (instant == INSTANT_ALL_GUNS && IsMultiplayer());
	}
	else if (instant == INSTANT_ALL_GUNS && IsMultiplayer())
	{
		ALERT(at_console, "Instant mutator \"%d\" (allguns) is single player only.\n", instant);
		return;
	}
	UTIL_LogPrintf("Instant mutator \"%d\" enabled at %.2f\n", instant, gpGlobals->time);
	BOOL broadcastChicken = TRUE;

	// Cases follow instant_mutator_e order.
	switch (instant)
	{
		case INSTANT_PLUS_1_HEALTH:
			for (int i = 1; i <= gpGlobals->maxClients; i++)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer() && !pl->IsSpectator() && pl->IsAlive() && !pl->HasDisconnected)
					pPlayer->pev->health = fmin(pPlayer->pev->health + 1.0f, pPlayer->pev->max_health);
			}
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_1Health");
			break;
		case INSTANT_PLUS_100_ARMOR:
			for (int i = 1; i <= gpGlobals->maxClients; i++)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer() && !pl->IsSpectator() && pl->IsAlive() && !pl->HasDisconnected)
					pPlayer->pev->armorvalue = fmin(pPlayer->pev->armorvalue + 100.0f, pPlayer->pev->max_health);
			}
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_100Armor");
			break;
		case INSTANT_PLUS_100_HEALTH:
			for (int i = 1; i <= gpGlobals->maxClients; i++)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer() && !pl->IsSpectator() && pl->IsAlive() && !pl->HasDisconnected)
					pPlayer->pev->health = fmin(pPlayer->pev->health + 100.0f, pPlayer->pev->max_health);
			}
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_100Health");
			break;
		case INSTANT_1_HEALTH:
			for (int i = 1; i <= gpGlobals->maxClients; i++)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer() && !pl->IsSpectator() && pl->IsAlive()
					&& !pl->HasDisconnected && !FBitSet(pPlayer->pev->flags, FL_GODMODE))
					pPlayer->pev->health = 1;
			}
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_1Health2");
			break;
		case INSTANT_ACCEPT_ALL_COOKIES:
			for (int i = 1; i <= gpGlobals->maxClients; ++i)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer() && !pl->IsSpectator() && !pl->IsObserver() && pl->IsAlive()
					&& !pl->HasDisconnected && !FBitSet(pPlayer->pev->flags, FL_FAKECLIENT))
				{
					// A listen server host that disconnects shuts the match down for everyone.
					const BOOL listenHost = !IS_DEDICATED_SERVER() && i == 1;
					MESSAGE_BEGIN(MSG_ONE, gmsgCookies, NULL, pPlayer->edict());
						WRITE_BYTE(listenHost ? 0 : 1);
					MESSAGE_END();
				}
				else if (pPlayer && pPlayer->IsPlayer() && !pl->HasDisconnected && !FBitSet(pPlayer->pev->flags, FL_FAKECLIENT))
				{
					// The chicken shares the local sound channel and would cut off acceptall.wav, so only clients without the wall get it.
					MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, gmsgPlayClientSound, NULL, pPlayer->edict());
						WRITE_BYTE(CLIENT_SOUND_CHICKEN);
					MESSAGE_END();
				}
			}
			broadcastChicken = FALSE;
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_AcceptAllCookies");
			break;
		case INSTANT_ALL_GUNS:
			InstantAllGuns();
			break;
		case INSTANT_BSOD:
			for (int i = 1; i <= gpGlobals->maxClients; ++i)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer() && !pl->IsSpectator() && !pl->IsObserver() && pl->IsAlive()
					&& !pl->HasDisconnected && !FBitSet(pPlayer->pev->flags, FL_FAKECLIENT))
				{
					MESSAGE_BEGIN(MSG_ONE, gmsgBSOD, NULL, pPlayer->edict());
					MESSAGE_END();
				}
				else if (pPlayer && pPlayer->IsPlayer() && !pl->HasDisconnected && !FBitSet(pPlayer->pev->flags, FL_FAKECLIENT))
				{
					// The chicken shares the local sound channel and would cut off bsod.wav, so only non-BSOD clients get it.
					MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, gmsgPlayClientSound, NULL, pPlayer->edict());
						WRITE_BYTE(CLIENT_SOUND_CHICKEN);
					MESSAGE_END();
				}
			}
			broadcastChicken = FALSE;
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_BlueScreenOfDeath");
			break;
		case INSTANT_BUTTERFINGERS:
			InstantButterfingers();
			break;
		case INSTANT_DRUG_PARTY:
			InstantMineParty(FALSE, TRUE, "Drug Party");
			break;
		case INSTANT_DRY_FIRE:
			InstantDryFire();
			break;
		case INSTANT_DUAL_WIELD:
			InstantDualWield();
			break;
		case INSTANT_EXTRA_AMMO:
			for (int i = 1; i <= gpGlobals->maxClients; ++i)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer() && !pl->IsSpectator() && pl->IsAlive() && !pl->HasDisconnected)
				{
					GiveCurrentWeaponAmmoBonus(pl);
				}
			}
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_ExtraAmmo");
			break;
		case INSTANT_FREEZER:
			InstantFreezer();
			break;
		case INSTANT_HOT_POTATO:
			for (int i = 1; i <= gpGlobals->maxClients; ++i)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer() && !pl->IsSpectator() && pl->IsAlive() && !pl->HasDisconnected)
				{
					// Spawn slightly above feet to avoid clipping
					UTIL_MakeAimVectors(pPlayer->pev->angles);
					Vector org = pPlayer->pev->origin + Vector(0, 0, 16) + gpGlobals->v_forward * 64;

					// Tiny toss so it doesn’t roll far; a little jitter avoids stacking
					Vector vel(
						RANDOM_FLOAT(-20.0f, 20.0f),
						RANDOM_FLOAT(-20.0f, 20.0f),
						RANDOM_FLOAT(5.0f, 25.0f)
					);
					CGrenade::ShootTimed(pPlayer->pev, org, vel, RANDOM_FLOAT(2.0f, 4.0f));
				}
			}
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_HotPotato");
			break;
		case INSTANT_HOTFINGERS:
			InstantHotfingers();
			break;
		case INSTANT_HUMAN_ASSASSIN:
			for (int i = 1; i <= gpGlobals->maxClients; ++i)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer() && !pl->IsSpectator() && pl->IsAlive() && !pl->HasDisconnected)
				{
					TraceResult tr;
					Vector trace_origin;
					vec3_t forward, right, up, vEntityForward = pPlayer->pev->v_angle;
					vEntityForward[0] = 0;
					vEntityForward[2] = 0;
					g_engfuncs.pfnAngleVectors(vEntityForward, forward, right, up);
					vEntityForward = forward;
					g_engfuncs.pfnAngleVectors(pPlayer->pev->v_angle, forward, right, up);
					float flAimDownFraction = pPlayer->pev->v_angle[0] > 0 ? pPlayer->pev->v_angle[0] / 90.f : 0;
					trace_origin = pPlayer->pev->origin;
					if ( pPlayer->pev->flags & FL_DUCKING )
						trace_origin = trace_origin - (flAimDownFraction + 1) * ( VEC_HULL_MIN - VEC_DUCK_HULL_MIN );
			
					Vector vTraceForward = (flAimDownFraction * vEntityForward) + (1 - flAimDownFraction) * forward;
					// find place to toss monster
					UTIL_TraceLine(trace_origin + vTraceForward * 24, trace_origin + forward * 96, dont_ignore_monsters, NULL, &tr);
					// UTIL_LogPrintf("tr.flFraction is %.2f, tr.fAllSolid is %d, tr.fStartSolid is %d\n", tr.flFraction, tr.fAllSolid, tr.fStartSolid);
					if (tr.fAllSolid == 0 && tr.fStartSolid == 0 && tr.flFraction > 0.45)
					{
						CBaseEntity *pAssassin = CBaseEntity::Create( "monster_human_assassin", tr.vecEndPos, g_vecZero, pPlayer->edict() );
					}
				}
			}
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_HumanAssassin");
			break;
		case INSTANT_INSURRECTION:
			InstantInsurrection();
			break;
		case INSTANT_KABOOM:
			InstantKaboom();
			break;
		case INSTANT_KNIFE_VOLLEY:
			InstantVolley("flying_knife", "weapon_knife", "knife_miss2.wav", "Knife Volley");
			break;
		case INSTANT_LONG_JUMP:
			InstantLongJump();
			break;
		case INSTANT_MAX_AMMO:
			InstantMaxAmmo();
			break;
		case INSTANT_NICE:
			for (int i = 1; i <= gpGlobals->maxClients; i++)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer() && !pl->IsSpectator() && pl->IsAlive() && !pl->HasDisconnected)
				{
					pPlayer->pev->health = 69;
					pPlayer->pev->armorvalue = 69;
				}
			}
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_Nice");
			break;
		case INSTANT_NO_ARMOR:
			InstantNoArmor();
			break;
		case INSTANT_NOTHING:
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_NothingSelected");
			break;
		case INSTANT_NUKE_PARTY:
			InstantMineParty(TRUE, FALSE, "Nuke Party");
			break;
		case INSTANT_PASS_IT_LEFT:
			InstantPassItLeft();
			break;
		case INSTANT_PET_CHUMTOAD:
			if (!g_pGameRules->MutatorAllowed("chumxplode"))
				break;

			for (int i = 1; i <= gpGlobals->maxClients; ++i)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer() && !pl->IsSpectator() && pl->IsAlive() && !pl->HasDisconnected)
				{
					TraceResult tr;
					Vector trace_origin;
					vec3_t forward, right, up, vEntityForward = pPlayer->pev->v_angle;
					vEntityForward[0] = 0;
					g_engfuncs.pfnAngleVectors(vEntityForward, forward, right, up);
					vEntityForward = forward;
					g_engfuncs.pfnAngleVectors(pPlayer->pev->v_angle, forward, right, up);
					float flAimDownFraction = pPlayer->pev->v_angle[0] > 0 ? pPlayer->pev->v_angle[0] / 90.f : 0;
					trace_origin = pPlayer->pev->origin;
					if ( pPlayer->pev->flags & FL_DUCKING )
						trace_origin = trace_origin - (flAimDownFraction + 1) * ( VEC_HULL_MIN - VEC_DUCK_HULL_MIN );
			
					Vector vTraceForward = (flAimDownFraction * vEntityForward) + (1 - flAimDownFraction) * forward;
					// find place to toss monster
					UTIL_TraceLine(trace_origin + vTraceForward * 24, trace_origin + forward * 60, dont_ignore_monsters, NULL, &tr);

					if (tr.fAllSolid == 0 && tr.fStartSolid == 0 && tr.flFraction > 0.25)
					{
						CBaseEntity *pSqueak = CBaseEntity::Create( "monster_chumtoad", tr.vecEndPos, pPlayer->pev->v_angle, pPlayer->edict() );
						if (pSqueak)
							pSqueak->pev->velocity = vTraceForward * 300 + pPlayer->pev->velocity;
					}
				}
			}
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_PetChumtoad");
			break;
		case INSTANT_PET_SNARK:
			for (int i = 1; i <= gpGlobals->maxClients; ++i)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer() && !pl->IsSpectator() && pl->IsAlive() && !pl->HasDisconnected)
				{
					TraceResult tr;
					Vector trace_origin;
					vec3_t forward, right, up, vEntityForward = pPlayer->pev->v_angle;
					vEntityForward[0] = 0;
					g_engfuncs.pfnAngleVectors(vEntityForward, forward, right, up);
					vEntityForward = forward;
					g_engfuncs.pfnAngleVectors(pPlayer->pev->v_angle, forward, right, up);
					float flAimDownFraction = pPlayer->pev->v_angle[0] > 0 ? pPlayer->pev->v_angle[0] / 90.f : 0;
					trace_origin = pPlayer->pev->origin;
					if ( pPlayer->pev->flags & FL_DUCKING )
						trace_origin = trace_origin - (flAimDownFraction + 1) * ( VEC_HULL_MIN - VEC_DUCK_HULL_MIN );
			
					Vector vTraceForward = (flAimDownFraction * vEntityForward) + (1 - flAimDownFraction) * forward;
					// find place to toss monster
					UTIL_TraceLine(trace_origin + vTraceForward * 24, trace_origin + forward * 60, dont_ignore_monsters, NULL, &tr);

					if (tr.fAllSolid == 0 && tr.fStartSolid == 0 && tr.flFraction > 0.25)
					{
						CBaseEntity *pSqueak = CBaseEntity::Create( "monster_snark", tr.vecEndPos, pPlayer->pev->v_angle, pPlayer->edict() );
						if (pSqueak)
							pSqueak->pev->velocity = vTraceForward * 300 + pPlayer->pev->velocity;
					}
				}
			}
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_PetSnark");
			break;
		case INSTANT_PIPE_VOLLEY:
			InstantVolley("flying_crowbar", "weapon_crowbar", "weapons/cbar_miss1.wav", "Pipe Volley");
			break;
		case INSTANT_PROX_PARTY:
			InstantMineParty(FALSE, FALSE, "Prox Party");
			break;
		case INSTANT_RANDOM_DAMAGE:
			for (int i = 1; i <= gpGlobals->maxClients; ++i)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer() && !pl->IsSpectator() && pl->IsAlive()
					&& !pl->HasDisconnected && !FBitSet(pPlayer->pev->flags, FL_GODMODE))
					pPlayer->TakeDamage(VARS(eoNullEntity), VARS(eoNullEntity), RANDOM_FLOAT(10.0f, 20.0f), DMG_SLASH);
			}
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_RandomDamage");
			break;
		case INSTANT_RANDOM_AMMO:
			InstantRandomAmmo();
			break;
		case INSTANT_RANDOM_ITEM:
			InstantRandomItem();
			break;
		case INSTANT_RANDOM_RUNE:
			InstantRandomRune();
			break;
		case INSTANT_RANDOM_WEAPON:
			InstantRandomWeapon();
			break;
		case INSTANT_REMOVE_FUNC:
			RemoveRandomFuncClass();
			break;
		case INSTANT_ROBIN_HOOD:
			InstantRobinHood();
			break;
		case INSTANT_ROULETTE:
			InstantRoulette();
			break;
		case INSTANT_RUNE_BURST:
			InstantRuneBurst();
			break;
		case INSTANT_RUNE_SHUFFLE:
			InstantRuneShuffle();
			break;
		case INSTANT_SIX_SEVEN:
			for (int i = 1; i <= gpGlobals->maxClients; i++)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer() && !pl->IsSpectator() && pl->IsAlive()
					&& !pl->HasDisconnected && !FBitSet(pPlayer->pev->flags, FL_GODMODE))
				{
					pPlayer->pev->health = 67;
					pPlayer->pev->armorvalue = 67;
				}
			}
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_SixSeeeeven");
			break;
		case INSTANT_SWAP_HEALTH_ARMOR:
			for (int i = 1; i <= gpGlobals->maxClients; i++)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer() && !pl->IsSpectator() && pl->IsAlive()
					&& !pl->HasDisconnected && !FBitSet(pPlayer->pev->flags, FL_GODMODE))
				{
					if (pPlayer->pev->armorvalue <= 0)
					{
					int temp = pPlayer->pev->health;
					pPlayer->pev->health = 1;
					pPlayer->pev->armorvalue = temp;
					}
					else
					{
						int temp = pPlayer->pev->health;
						pPlayer->pev->health = pPlayer->pev->armorvalue;
						pPlayer->pev->armorvalue = temp;
					}
				}
			}
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_SwapHealthAndArmor");
			break;
		case INSTANT_TRIPMINE:
			for (int i = 1; i <= gpGlobals->maxClients; ++i)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer() && !pl->IsSpectator() && pl->IsAlive() && !pl->HasDisconnected)
				{
					TraceResult tr;
					UTIL_MakeVectors( pPlayer->pev->v_angle + pPlayer->pev->punchangle );
					Vector org = pPlayer->pev->origin;
					Vector dist = org + gpGlobals->v_forward * 64;
					UTIL_TraceLine( dist, dist + Vector(0, 0, -128), dont_ignore_monsters, ENT( pPlayer->pev ), &tr );

					if (tr.fAllSolid == 0 && tr.fStartSolid == 0 && tr.flFraction < 1.0)
					{
						CBaseEntity *pEntity = CBaseEntity::Instance( tr.pHit );
						if (pEntity && !(pEntity->pev->flags & FL_CONVEYOR))
						{
							Vector angles = UTIL_VecToAngles( tr.vecPlaneNormal );
							CBaseEntity::Create( "monster_tripmine", tr.vecEndPos + tr.vecPlaneNormal * 8, angles, pPlayer->edict() );
						}
					}
				}
			}
			UTIL_ClientPrintAll(HUD_PRINTTALK, "#CI_Mut_Tripmine");
			break;
		case INSTANT_UNARM:
			InstantUnarm();
			break;
		case INSTANT_WRENCH_VOLLEY:
			InstantVolley("flying_wrench", "weapon_wrench", "wrench_miss1.wav", "Wrench Volley");
			break;
	}

	if (broadcastChicken)
	{
		MESSAGE_BEGIN( MSG_BROADCAST, gmsgPlayClientSound );
			WRITE_BYTE(CLIENT_SOUND_CHICKEN);
		MESSAGE_END();
	}

	// Continue chaos timer bar; an operator-invoked instant does not move the cadence, so it leaves the bar alone.
	if (!forced)
	{
		int mutatorTime = fmin(fmax(mutatortime.value, 10), 120);
		float choasIncrement = mutatorTime;
		MESSAGE_BEGIN(MSG_ALL, gmsgChaos);
			WRITE_BYTE(choasIncrement);
		MESSAGE_END();
	}
}

// exploder mutator tuning
#define EXPLODER_BLAST_DAMAGE	140.0f	// RadiusDamage derives the blast radius as damage * 2.5
#define EXPLODER_MIN_FUSE		4.0f
#define EXPLODER_MAX_FUSE		45.0f
#define EXPLODER_CHANCE			35		// percent chance to actually detonate when a fuse expires

// Every living participant carries a randomly timed fuse; when it burns down they
// get a percentage roll to detonate where they stand.
void CGameRules::ExploderMutatorThink(void)
{
	const BOOL enabled = MutatorEnabled(MUTATOR_EXPLODER);

	for (int i = 1; i <= gpGlobals->maxClients; i++)
	{
		CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex(i);

		if (!pPlayer || !pPlayer->IsPlayer())
			continue;

		if (!enabled || !pPlayer->IsAlive() || pPlayer->IsObserver() ||
			pPlayer->pev->deadflag != DEAD_NO || FBitSet(pPlayer->pev->flags, FL_GODMODE))
		{
			pPlayer->m_flExploderTime = 0;
			continue;
		}

		if (pPlayer->m_flExploderTime == 0)
		{
			pPlayer->m_flExploderTime = gpGlobals->time + RANDOM_FLOAT(EXPLODER_MIN_FUSE, EXPLODER_MAX_FUSE);
			continue;
		}

		if (pPlayer->m_flExploderTime > gpGlobals->time)
			continue;

		pPlayer->m_flExploderTime = gpGlobals->time + RANDOM_FLOAT(EXPLODER_MIN_FUSE, EXPLODER_MAX_FUSE);

		if (RANDOM_LONG(1, 100) > EXPLODER_CHANCE)
			continue;

		UTIL_LogPrintf("Mutator \"exploder\" detonated \"%s\" at %.2f\n", STRING(pPlayer->pev->netname), gpGlobals->time);

		CGrenade::Vest(pPlayer->pev, pPlayer->pev->origin, EXPLODER_BLAST_DAMAGE);
	}
}

void CGameRules::MutatorsThink(void)
{
	// Don't process mutators during round intermission
	if (m_bMutatorsPaused)
		return;

	if (m_flAddMutatorTime < gpGlobals->time)
	{
		// storage from votes
		if (strlen(mutatorlist.string))
		{
			char *mutator;
			char list[512];
			char second[512] = {""};
				const int listWritten = snprintf(list, sizeof(list), "%s", mutatorlist.string);
				if (listWritten < 0 || listWritten >= (int)sizeof(list))
				{
					ALERT(at_console, "[Mutators] sv_mutatorlist exceeded parser buffer and was truncated\n");
					list[sizeof(list) - 1] = '\0';
				}
			mutator = strtok( list, ";" );
			BOOL first = FALSE;
			while ( mutator != NULL && *mutator )
			{
				if (!first)
				{
					CVAR_SET_STRING("sv_addmutator", mutator);
					first = TRUE;
				}
				else
				{
						// Append "name;" without a leading separator.
						size_t secondLen = strlen(second);
						if (secondLen < sizeof(second) - 1)
						{
							int appendWritten = 0;
							if (secondLen)
								appendWritten = snprintf(second + secondLen, sizeof(second) - secondLen, ";%s", mutator);
							else
								appendWritten = snprintf(second, sizeof(second), "%s", mutator);

							if (appendWritten < 0 || appendWritten >= (int)(sizeof(second) - secondLen))
							{
								ALERT(at_console, "[Mutators] sv_mutatorlist remainder exceeded buffer and was truncated\n");
								second[sizeof(second) - 1] = '\0';
							}
						}
				}
				mutator = strtok( NULL, ";" );
			}
			CVAR_SET_STRING("sv_mutatorlist", second);
		}

		// Check new
		int mutatorTime = fmin(fmax(mutatortime.value, 10), 120);
		float choasIncrement = mutatorTime;

		if (strlen(addmutator.string))
		{
			char addMutatorName[64] = "";
			// ';' is the sv_mutatorlist separator; stop there so a queued "name;" still resolves.
			if (sscanf(addmutator.string, " %63[^; \t\r\n]", addMutatorName) != 1)
				addMutatorName[0] = '\0';

			char *idEnd = NULL;
			long requestedMutatorId = strtol(addMutatorName, &idEnd, 10);
			BOOL hasNumericMutatorId = (addMutatorName[0] != '\0' && idEnd != NULL && *idEnd == '\0');

			int resolvedMutatorIndex = -1;
			for (int i = 0; i < MAX_MUTATORS; i++)
			{
				if (!stricmp(addMutatorName, g_szMutators[i]) ||
					(hasNumericMutatorId && requestedMutatorId == (i + 1)))
				{
					resolvedMutatorIndex = i;
					break;
				}
			}

			// Mode filters match case-sensitively against canonical names, so never hand them raw user input.
			const char *filterMutatorName = (resolvedMutatorIndex >= 0) ? g_szMutators[resolvedMutatorIndex] : addMutatorName;

			if (g_pGameRules->MutatorAllowed(filterMutatorName))
			{
				if ((resolvedMutatorIndex + 1) == MUTATOR_CHAOS)
				{
					m_flChaosMutatorTime = gpGlobals->time + choasIncrement;
					MESSAGE_BEGIN(MSG_ALL, gmsgChaos);
						WRITE_BYTE(choasIncrement);
					MESSAGE_END();
					ALERT(at_console, "Mutator chaos enabled.\n");
				}
				else if (!stricmp(addMutatorName, "unchaos"))
				{
					m_flChaosMutatorTime = 0;
					ALERT(at_console, "Mutator chaos disabled.\n");
				}
				else if (!stricmp(addMutatorName, "clear"))
				{
					MESSAGE_BEGIN(MSG_ALL, gmsgAddMutator);
						WRITE_BYTE(254);
						WRITE_SHORT(mutatorTime);
					MESSAGE_END();

					m_flChaosMutatorTime = 0;

					mutators_t *t = m_Mutators;
					while (t != NULL)
					{
						t->timeToLive = gpGlobals->time;
						t = t->next;
					}
				}
				else
				{
					BOOL knownMutator = FALSE;

					for (int i = 0; i < MAX_MUTATORS; i++)
					{
						if (i == resolvedMutatorIndex)
						{
							knownMutator = TRUE;

							// Special pass
							if ((i + 1) == MUTATOR_THREE)
							{
								BOOL bar=FALSE, three=TRUE;
								AddRandomMutator("sv_mutatorlist", bar, three);
								AddRandomMutator("sv_mutatorlist", bar, three);
								AddRandomMutator("sv_mutatorlist", bar, three);
								continue;
							}

							// make sure not already in list.
							mutators_t *t = m_Mutators;
							BOOL add = TRUE;
							while (t != NULL)
							{
								if (t->mutatorId == (i + 1))
								{
									add = FALSE;
								}
								t = t->next;
							}

							if (add)
							{
								// Parse optional duration: "mutatorname duration"
								// duration == 0 means permanent (no TTL)
								int customDuration = -1;
								const char *space = strchr(addmutator.string, ' ');
								if (space)
								{
									char *endPtr;
									long parsed = strtol(space + 1, &endPtr, 10);
									if (endPtr != space + 1)
										customDuration = (int)parsed;
								}

								int sendDuration;
								if (customDuration == 0)
									sendDuration = 0; // permanent sentinel
								else if (customDuration > 0)
									sendDuration = customDuration;
								else
									sendDuration = mutatorTime; // default from mutatortime cvar

								MESSAGE_BEGIN(MSG_ALL, gmsgAddMutator);
									WRITE_BYTE(i + 1);
									WRITE_SHORT(sendDuration);
								MESSAGE_END();

								mutators_t *mutator = new mutators_t();
								mutator->mutatorId = i + 1;
								mutator->timeToLive = sendDuration == 0 ? -1 : gpGlobals->time + sendDuration;
								mutator->next = m_Mutators ? m_Mutators : NULL;
								m_Mutators = mutator;

								UTIL_LogPrintf("Mutator \"%s\" enabled at %.2f until %.2f\n", g_szMutators[i], gpGlobals->time, mutator->timeToLive);
								if ((i + 1) == MUTATOR_NELLIASCHOICE)
									RollNelliaChoiceDangerKey();

								m_flDetectedMutatorChange = gpGlobals->time + 1.0;
							}

							break;
						}
					}

					if (!knownMutator)
					{
						ALERT(at_console, "Mutator \"%s\" is unknown and cannot be applied.\n", addmutator.string);
					}
				}
			}
			else
			{
				ALERT(at_console, "Mutator \"%s\" has been filtered in this mode.\n", addmutator.string);
			}

			CVAR_SET_STRING("sv_addmutator", "");
		}

		if (strlen(addinstantmutator.string))
		{
			char *indexEnd = NULL;
			const long instantIndex = strtol(addinstantmutator.string, &indexEnd, 10);
			const BOOL isIndex = (indexEnd != addinstantmutator.string && *indexEnd == '\0');

			if (isIndex && instantIndex >= 0 && instantIndex < INSTANT_MUTATOR_COUNT)
				AddInstantMutator((int)instantIndex);
			else if (!isIndex || instantIndex != -1) // -1 is "none" in the server settings dialog
				ALERT(at_console, "Instant mutator \"%s\" is unknown, use an index from 0 to %d.\n", addinstantmutator.string, INSTANT_MUTATOR_COUNT - 1);

			CVAR_SET_STRING("sv_addinstantmutator", "");
		}

		// remove old
		int count = 0;
		mutators_t *m = m_Mutators;
		mutators_t *prev = NULL;
		BOOL mutatorListChanged = FALSE;
		char szMutators[(MAX_MUTATORS * 12) + 1] = "";
		int mutatorListPos = 0;
		while (m != NULL)
		{
			mutators_t *next = m->next;

			// ALERT(at_aiconsole, ">>> [%.2f] found m->mutatorId=%d [%.2f]\n", gpGlobals->time, m->mutatorId, m->timeToLive);

			if (m->timeToLive <= gpGlobals->time && m->timeToLive != -1)
			{
				UTIL_LogPrintf( "Mutator \"%s\" disabled at %.2f\n", g_szMutators[m->mutatorId-1], gpGlobals->time);
				if (m->mutatorId == MUTATOR_NELLIASCHOICE)
					ClearNelliaChoiceDangerKey();

				m_flDetectedMutatorChange = gpGlobals->time + 1.0;
				mutatorListChanged = TRUE;

				if (prev)
				{
					prev->next = m->next;
				}
				else
				{
					m_Mutators = m->next;
				}

				delete m;
			}
			else
			{
				if (mutatorListPos < (int)sizeof(szMutators) - 1)
				{
					int written = snprintf(
						szMutators + mutatorListPos,
						sizeof(szMutators) - mutatorListPos,
						"%d;",
						m->mutatorId);

					if (written > 0)
					{
						if (written >= (int)(sizeof(szMutators) - mutatorListPos))
							mutatorListPos = (int)sizeof(szMutators) - 1;
						else
							mutatorListPos += written;
					}
				}
				count++;
				prev = m;
			}

			m = next;
		}

		// Keep the mutator-id mirror in startspot without allocating new pooled
		// strings every tick when the value is unchanged.
		const char *currentMutators = FStringNull(gpGlobals->startspot) ? "" : STRING(gpGlobals->startspot);
		if (mutatorListChanged || strcmp(currentMutators, szMutators) != 0)
		{
			gpGlobals->startspot = ALLOC_STRING(szMutators);
		}
		// ALERT(at_aiconsole, "STRING(gpGlobals->startspot) is \"%s\"\n", STRING(gpGlobals->startspot) );

		// chaos mode (skip during round intermission)
		int adjcount = fmin(fmax(mutatorcount.value, 0), 7);
		if (!m_bMutatorsPaused && m_flChaosMutatorTime && m_flChaosMutatorTime < gpGlobals->time && count < adjcount)
		{
			m_flChaosMutatorTime = gpGlobals->time + choasIncrement;
			AddRandomMutator("sv_addmutator", TRUE);
		}

		// Instants (skip during round intermission)
		if (!m_bMutatorsPaused && instantmutators.value > 0)
		{
			if (m_flInstantMutatorTime == -1)
				m_flInstantMutatorTime = gpGlobals->time + choasIncrement;

			if (m_flInstantMutatorTime < gpGlobals->time)
			{
				AddInstantMutator();
				m_flInstantMutatorTime = gpGlobals->time + choasIncrement;
			}
		}
		else
			m_flInstantMutatorTime = -1;

		ExploderMutatorThink();

		m_flAddMutatorTime = gpGlobals->time + 1.0;
	}

	// Apply mutators
	if (m_flDetectedMutatorChange && m_flDetectedMutatorChange < gpGlobals->time)
	{
		RefreshSkillData();

		EnvMutators();

		if (MutatorEnabled(MUTATOR_NELLIASCHOICE))
		{
			if (!m_iNelliaChoiceDangerButton)
				RollNelliaChoiceDangerKey();
		}
		else
		{
			ClearNelliaChoiceDangerKey();
		}

		if (m_JopeCheck) {
			UTIL_ClientPrintAll(HUD_PRINTCENTER, "The JOPE is over with!\n");
			m_JopeCheck = FALSE;
			for (int i = 1; i <= gpGlobals->maxClients; i++)
			{
				CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
				CBasePlayer *pl = (CBasePlayer *)pPlayer;
				if (pPlayer && pPlayer->IsPlayer())
				{
					char *name = g_engfuncs.pfnInfoKeyValue(g_engfuncs.pfnGetInfoKeyBuffer( pl->edict() ), "j");
					if (name && strlen(name))
					{
						g_engfuncs.pfnSetClientKeyValue(pl->entindex(), g_engfuncs.pfnGetInfoKeyBuffer( pl->edict() ), "name", name);
						g_engfuncs.pfnSetClientKeyValue(pl->entindex(), g_engfuncs.pfnGetInfoKeyBuffer( pl->edict() ), "j", "");
					}
				}
			}
		}
		else
		{
			if (MutatorEnabled(MUTATOR_JOPE)) {
				m_JopeCheck = TRUE;
				UTIL_ClientPrintAll(HUD_PRINTCENTER, "You've been JOPED!\n");
			}
		}

		for (int i = 1; i <= gpGlobals->maxClients; i++)
		{
			CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
			CBasePlayer *pl = (CBasePlayer *)pPlayer;

			if (pPlayer && pPlayer->IsPlayer())
			{
				if (m_JopeCheck)
				{
					char name[64];
					strcpy(name, STRING(pl->pev->netname));
					g_engfuncs.pfnSetClientKeyValue(pl->entindex(), g_engfuncs.pfnGetInfoKeyBuffer( pl->edict() ), "j", name);
					g_engfuncs.pfnSetClientKeyValue(pl->entindex(), g_engfuncs.pfnGetInfoKeyBuffer( pl->edict() ), "name", "Jope");
				}

				if (MutatorEnabled(MUTATOR_CREDITS))
				{
					pl->m_iCreditMode = 1;
					pl->m_fCreditsTime = gpGlobals->time;
				}
				else
				{
					pl->m_fCreditsTime = 0;
				}
			}

			if (pPlayer && pPlayer->IsPlayer() && !pl->IsObserver())
			{
				pl->m_iShowMutatorMessage = gpGlobals->time + 2.0;

				if (MutatorEnabled(MUTATOR_SLIDE))
				{
					if (pl->IsAlive())
						pl->StartSelacoSlide(TRUE);
				}
				else if (pl->m_fSelacoForced)
				{
					pl->EndSelacoSlide(TRUE);
				}

				if (MutatorEnabled(MUTATOR_TOPSYTURVY)) {
					g_engfuncs.pfnSetPhysicsKeyValue(pPlayer->edict(), "topsy", "1");
				} else {
					g_engfuncs.pfnSetPhysicsKeyValue(pPlayer->edict(), "topsy", "0");
				}

				if (MutatorEnabled(MUTATOR_NEGATIVEPI)) {
					g_engfuncs.pfnSetPhysicsKeyValue(pPlayer->edict(), "negpi", "1");
				} else {
					g_engfuncs.pfnSetPhysicsKeyValue(pPlayer->edict(), "negpi", "0");
				}

				if (MutatorEnabled(MUTATOR_ICE))
					pPlayer->pev->friction = 0.3;
				else if (pPlayer->pev->friction > 0.2 && pPlayer->pev->friction < 0.4)
					pPlayer->pev->friction = 1.0;

				if (MutatorEnabled(MUTATOR_MEGASPEED))
					g_engfuncs.pfnSetPhysicsKeyValue(pPlayer->edict(), "haste", "1");
				else if (((CBasePlayer *)pPlayer)->m_fHasRune != RUNE_HASTE &&
						 !((CBasePlayer *)pPlayer)->IsArmoredMan &&
						 ((CBasePlayer *)pPlayer)->pev->fuser4 != RADAR_VIRUS)
					g_engfuncs.pfnSetPhysicsKeyValue(pPlayer->edict(), "haste", "0");

				if (!MutatorEnabled(MUTATOR_AUTOAIM)) {
					pl->ResetAutoaim();
				}

				if (MutatorEnabled(MUTATOR_SANTAHAT))
					pl->m_flNextSantaSound = gpGlobals->time + RANDOM_FLOAT(10,15);
				else
					pl->m_flNextSantaSound = 0;

				GiveMutators(pl);

				// Explosive Crowbar swaps the crowbar's view/player models, so re-deploy on either toggle edge.
				// Snarkbar needs the throw sequences, so it keeps the stock model (see CCrowbar::Deploy).
				if (pl->IsAlive() && pl->m_pActiveItem && FClassnameIs(pl->m_pActiveItem->pev, "weapon_crowbar"))
				{
					const BOOL wantsExplosiveModel = MutatorEnabled(MUTATOR_EXPCROWBAR) && !MutatorEnabled(MUTATOR_SNARKBAR);
					const char *pszWantedModel = wantsExplosiveModel ? "models/v_rocketcrowbar.mdl" : "models/v_crowbar.mdl";
					if (!FStrEq(STRING(pl->pev->viewmodel), pszWantedModel))
						pl->m_pActiveItem->Deploy();
				}

				if (MutatorEnabled(MUTATOR_INVISIBLE))
				{
					pl->MakeInvisible();
				}
				else
				{
					pl->MakeVisible();
				}

				if (pl->IsAlive())
				{
					if (MutatorEnabled(MUTATOR_999)) {
						pl->pev->max_health = 999;
						pl->pev->health = 999;
						pl->pev->armorvalue = 999;
					}
					else if (!pl->IsArmoredMan && pl->pev->fuser4 != RADAR_VIRUS)
					{
						pl->pev->max_health = 100;
						if (pl->pev->health > 100)
							pl->pev->health = 100;
						if (pl->pev->armorvalue > 100)
							pl->pev->armorvalue = 100;
					}
				}

				if (MutatorEnabled(MUTATOR_JEEPATHON)) {
					if (!pl->IsObserver())
					{
						pl->pev->body = 0;
						pl->SetBodygroup( 2, 1 );
					}
				}

				if (MutatorEnabled(MUTATOR_TOILET)) {
					if (!pl->IsObserver())
					{
						pl->pev->body = 0;
						if (RANDOM_LONG(0,1))
						{ // toilet
							pl->SetBodygroup( 0, 2 );
							pl->SetBodygroup( 1, 1 );
							pl->SetBodygroup( 2, 2 );
						}
						else
						{ // camera
							pl->SetBodygroup( 0, 1 );
							pl->SetBodygroup( 1, 2 );
						}
					}
				}

				if (!MutatorEnabled(MUTATOR_JEEPATHON) && !MutatorEnabled(MUTATOR_TOILET))
				{
					pl->pev->body = 0;
				}

				if (MutatorEnabled(MUTATOR_NOCLIP))
				{
					pl->pev->movetype = MOVETYPE_NOCLIP;
				}
				else
				{
					if (pl->pev->movetype == MOVETYPE_NOCLIP)
					{
						edict_t* pentSpawnSpot = EntSelectSpawnPoint( pl );
						if (pentSpawnSpot)
						{
							UTIL_SetOrigin(pl->pev, VARS(pentSpawnSpot)->origin + Vector(0,0,1));
							pl->pev->angles = VARS(pentSpawnSpot)->angles;
							CBaseEntity *ent = NULL;
							while ( (ent = UTIL_FindEntityInSphere( ent, pl->pev->origin, 64 )) != NULL )
							{
								// if ent is a client, kill em (unless they are ourselves)
								if ( ent->IsPlayer() && ent->IsAlive() && ent->edict() != pl->edict() && !ent->pev->iuser1 )
								{
									ClearMultiDamage();
									ent->pev->health = 0; // without this, player can walk as a ghost.
									((CBasePlayer *)ent)->Killed(pl->pev, VARS(INDEXENT(0)), GIB_ALWAYS);
								}
							}
						}
						else
						{
							TraceResult trace;
							UTIL_TraceHull(pl->pev->origin, pl->pev->origin, dont_ignore_monsters, head_hull, pl->edict(), &trace);
							if (trace.fStartSolid)
							{
								if (pl->IsPlayer() && pl->IsAlive()) {
									ClearMultiDamage();
									pl->pev->health = 0;
									pl->Killed( pl->pev, GIB_NEVER );
								}
							}
						}
						pl->pev->movetype = MOVETYPE_WALK;
					}
				}

				if (MutatorEnabled(MUTATOR_GODMODE))
				{
					pl->pev->flags |= FL_GODMODE;
				}
				else
				{
					// If a player is snowman, they have FL_NOTARGET set, so keep them in godmode.
					if ( FBitSet(pl->pev->flags, FL_GODMODE) && !FBitSet(pl->pev->flags, FL_NOTARGET) )
						pl->pev->flags &= ~FL_GODMODE;
				}

				if (!FBitSet(pl->pev->flags, FL_FAKECLIENT))
				{
					if (MutatorEnabled(MUTATOR_HALFLIFE))
					{
						if (!FBitSet(pl->m_iHideHUD, HIDEHUD_ICE))
						{
							pl->m_iHideHUD |= HIDEHUD_ICE;
							MESSAGE_BEGIN( MSG_ONE, gmsgHideWeapon, NULL, pl->edict() );
								WRITE_BYTE( pl->m_iHideHUD );
							MESSAGE_END();
						}
					}
					else
					{
						if (FBitSet(pl->m_iHideHUD, HIDEHUD_ICE))
						{
							pl->m_iHideHUD &= ~HIDEHUD_ICE;
							MESSAGE_BEGIN( MSG_ONE, gmsgHideWeapon, NULL, pl->edict() );
								WRITE_BYTE( pl->m_iHideHUD );
							MESSAGE_END();
						}
					}
				}
			}

			if (MutatorEnabled(MUTATOR_INFINITEAMMO) && infiniteammo.value != 1)
				CVAR_SET_FLOAT("sv_infiniteammo", 2);
			else
			{
				if (!MutatorEnabled(MUTATOR_INFINITEAMMO) && infiniteammo.value == 2)
					CVAR_SET_FLOAT("sv_infiniteammo", 0);
			}

			if (MutatorEnabled(MUTATOR_RANDOMWEAPON) && randomweapon.value != 1)
				CVAR_SET_FLOAT("mp_randomweapon", 2);
			else
			{
				if (!MutatorEnabled(MUTATOR_RANDOMWEAPON) && randomweapon.value == 2)
					CVAR_SET_FLOAT("mp_randomweapon", 0);
			}

			if (MutatorEnabled(MUTATOR_SPEEDUP) && CVAR_GET_FLOAT("sys_timescale") != 1.49f)
				CVAR_SET_FLOAT("sys_timescale", 1.49);
			else
			{
				if (!MutatorEnabled(MUTATOR_SPEEDUP) &&
					CVAR_GET_FLOAT("sys_timescale") > 1.48f && CVAR_GET_FLOAT("sys_timescale") < 1.50f)
					CVAR_SET_FLOAT("sys_timescale", 1.0);
			}

			if (MutatorEnabled(MUTATOR_SLOWBULLETS) && CVAR_GET_FLOAT("sv_slowbullets") != 2)
			{
				CVAR_SET_FLOAT("sv_slowbullets", 2);
			}
			else
			{
				if (!MutatorEnabled(MUTATOR_SLOWBULLETS) && CVAR_GET_FLOAT("sv_slowbullets") == 2)
					CVAR_SET_FLOAT("sv_slowbullets", 0);
			}

			if (MutatorEnabled(MUTATOR_EXPLOSIVEAI) && g_ExplosiveAI != 1)
			{
				g_ExplosiveAI = 1;
			}
			else
			{
				if (!MutatorEnabled(MUTATOR_EXPLOSIVEAI) && g_ExplosiveAI == 1)
					g_ExplosiveAI = 0;
			}

			if (MutatorEnabled(MUTATOR_ITEMSEXPLODE) && g_ItemsExplode != 1)
			{
				g_ItemsExplode = 1;

				CBaseEntity *pEntity = NULL;
				for (int itemIndex = 0; itemIndex < ARRAYSIZE(entityList); itemIndex++)
				{
					while ((pEntity = UTIL_FindEntityByClassname(pEntity, entityList[itemIndex])) != NULL)
					{
						// ALERT(at_aiconsole, "setting damage for %s at [x=%.2f,y=%.2f,z=%.2f]\n", entityList[itemIndex], pEntity->pev->origin.x, pEntity->pev->origin.y, pEntity->pev->origin.z);
						pEntity->pev->takedamage = DAMAGE_YES;
						pEntity->pev->health = 1;
					}
				}
			}
			else
			{
				if (!MutatorEnabled(MUTATOR_ITEMSEXPLODE) && g_ItemsExplode == 1)
				{
					g_ItemsExplode = 0;

					CBaseEntity *pEntity = NULL;
					for (int itemIndex = 0; itemIndex < ARRAYSIZE(entityList); itemIndex++)
					{
						while ((pEntity = UTIL_FindEntityByClassname(pEntity, entityList[itemIndex])) != NULL)
						{
							// ALERT(at_aiconsole, "setting damage for %s at [x=%.2f,y=%.2f,z=%.2f]\n", entityList[itemIndex], pEntity->pev->origin.x, pEntity->pev->origin.y, pEntity->pev->origin.z);
							pEntity->pev->takedamage = DAMAGE_NO;
							pEntity->pev->health = 0;
						}
					}
				}
			}

			if (MutatorEnabled(MUTATOR_NOTTHEBEES) && m_iNotTheBees != 1)
			{
				m_iNotTheBees = 1;
			}
			else
			{
				if (!MutatorEnabled(MUTATOR_NOTTHEBEES) && m_iNotTheBees == 1)
					m_iNotTheBees = 0;
			}

			if (MutatorEnabled(MUTATOR_DONTSHOOT) && !m_iDontShoot)
			{
				m_iDontShoot = TRUE;
			}
			else
			{
				if (!MutatorEnabled(MUTATOR_DONTSHOOT) && m_iDontShoot)
					m_iDontShoot = FALSE;
			}

			if (MutatorEnabled(MUTATOR_VOLATILE) && !m_iVolatile)
			{
				m_iVolatile = TRUE;
			}
			else
			{
				if (!MutatorEnabled(MUTATOR_VOLATILE) && m_iVolatile)
					m_iVolatile = FALSE;
			}
		}

		m_flDetectedMutatorChange = 0;
	}
}

void CGameRules::CheckGameMode( void )
{
	// Blank at map start
	if (!strlen(m_flCheckGameMode) || !strcmp(gamemode.string, "0"))
		strcpy(m_flCheckGameMode, gamemode.string);

	if (strcmp(m_flCheckGameMode, gamemode.string) != 0)
	{
		//m_flDetectedGameModeChange = gpGlobals->time + 5.0;
		strcpy(m_flCheckGameMode, gamemode.string);
		//UTIL_ClientPrintAll(HUD_PRINTTALK, "Game mode has changed to \"%s\". Ending current game in 5 seconds.\n", m_flCheckGameMode);
		SERVER_COMMAND( "restart\n" ); // Force a restart, so we can load the correct gamerules
		return;
	}

	// Hack for direct server start from GUI
	if (gamemode.value > 0 && g_GameMode != gamemode.value)
	{
		g_GameMode = gamemode.value;
		SERVER_COMMAND( "restart\n" );
		return;
	}

	// UNDONE: Hotswap gamemode?
	//if (m_flDetectedGameModeChange && m_flDetectedGameModeChange < gpGlobals->time)
	{
		// changelevel.
		// g_fGameOver = TRUE;

		/*
		for (int i = 1; i <= gpGlobals->maxClients; i++)
		{
			CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
			CBasePlayer *pl = (CBasePlayer *)pPlayer;
			if (pPlayer && pPlayer->IsPlayer() && !pl->IsObserver())
			{
				pl->m_iShowGameModeMessage = gpGlobals->time + 1.0;
			}
		}

		g_pGameRules->ResetGameMode();
		CBaseEntity *pWorld = CBaseEntity::Instance(NULL);
		if (pWorld)
			((CWorld *)pWorld)->SetGameMode();
		if (g_pGameRules)
			delete g_pGameRules;
		g_pGameRules = InstallGameRules();
		*/

		//m_flDetectedGameModeChange = 0;
	}
}

void CGameRules::UpdateMutatorMessage( CBasePlayer *pPlayer )
{
	if (pPlayer->m_iShowMutatorMessage != -1 && pPlayer->m_iShowMutatorMessage < gpGlobals->time) {
		// Display Mutators
		/*
		if (strlen(mutators.string) > 2 && strlen(mutators.string) < 64)
			pPlayer->DisplayHudMessage(UTIL_VarArgs("Mutators Active: %s", mutators.string),
			TXT_CHANNEL_MUTATOR_TITLE, .02, .18, 210, 210, 210, 2, .015, 2, 5, .25);
		*/

		pPlayer->m_iShowMutatorMessage = -1;
	}
}

void CGameRules::UpdateGameModeMessage( CBasePlayer *pPlayer )
{
	//if (pPlayer->m_iShowGameModeMessage != -1 && pPlayer->m_iShowGameModeMessage < gpGlobals->time) {
		//if (strlen(gamemode.string) > 1 && strcmp(gamemode.string, "ffa"))
		//	pPlayer->DisplayHudMessage(UTIL_VarArgs("Game Mode is %s", gamemode.string), TXT_CHANNEL_GAME_TITLE, .02, .14, 210, 210, 210, 2, .015, 2, 5, .25);
	//	pPlayer->m_iShowGameModeMessage = -1;
	//}
}

BOOL CGameRules::IsCtC()
{
	return g_GameMode == GAME_CTC;
}

BOOL CGameRules::IsChilldemic()
{
	return g_GameMode == GAME_CHILLDEMIC;
}

BOOL CGameRules::IsJVS()
{
	return g_GameMode == GAME_ICEMAN;
}

BOOL CGameRules::IsShidden()
{
	return g_GameMode == GAME_SHIDDEN;
}

BOOL CGameRules::IsInstagib()
{
	return g_GameMode == GAME_INSTAGIB;
}

BOOL CGameRules::IsPropHunt()
{
	return g_GameMode == GAME_PROPHUNT;
}

BOOL CGameRules::IsBusters()
{
	return g_GameMode == GAME_BUSTERS;
}

BOOL CGameRules::IsGunGame()
{
	return g_GameMode == GAME_GUNGAME;
}

BOOL CGameRules::IsHorde()
{
	return g_GameMode == GAME_HORDE;
}

BOOL CGameRules::IsSnowballFight()
{
	return g_GameMode == GAME_SNOWBALL;
}

BOOL CGameRules::IsCtF()
{
	return g_GameMode == GAME_CTF;
}

BOOL CGameRules::IsLoot()
{
	return g_GameMode == GAME_LOOT;
}

BOOL CGameRules::IsKickTheSnowball()
{
	return g_GameMode == GAME_KTS;
}

BOOL CGameRules::IsColdSpot()
{
	return g_GameMode == GAME_COLDSPOT;
}

void CGameRules::PauseMutators( void )
{
	if (m_bMutatorsPaused)
		return; // Already paused

	ALERT(at_console, "[Mutators] Pausing mutators for round intermission\n");
	m_bMutatorsPaused = TRUE;
	
	// Save the current chaos timer state
	m_flSavedChaosMutatorTime = m_flChaosMutatorTime > 0 ? (m_flChaosMutatorTime - gpGlobals->time) : 0;
	m_flPausedTimeDelta = gpGlobals->time;
	
	// Deep copy the mutator list
	m_SavedMutators = NULL;
	mutators_t *current = m_Mutators;
	mutators_t *lastSaved = NULL;
	
	while (current != NULL)
	{
		mutators_t *saved = new mutators_t();
		saved->mutatorId = current->mutatorId;
		saved->timeToLive = current->timeToLive;
		saved->next = NULL;
		
		if (m_SavedMutators == NULL)
			m_SavedMutators = saved;
		else
			lastSaved->next = saved;
		
		lastSaved = saved;
		current = current->next;
	}
	
	// Clear all active mutators by setting their TTL to expire immediately
	mutators_t *t = m_Mutators;
	while (t != NULL)
	{
		t->timeToLive = gpGlobals->time - 1.0f; // Force expiration
		t = t->next;
	}
	
	// Stop chaos mode
	if (m_flChaosMutatorTime > 0)
	{
		m_flChaosMutatorTime = 0;
		if (gmsgChaos)
		{
			MESSAGE_BEGIN(MSG_ALL, gmsgChaos);
				WRITE_BYTE(0);
			MESSAGE_END();
		}
	}
	
	// Notify clients to clear mutators
	if (gmsgAddMutator)
	{
		MESSAGE_BEGIN(MSG_ALL, gmsgAddMutator);
			WRITE_BYTE(254); // Clear all mutators signal
			WRITE_SHORT(0);
		MESSAGE_END();
	}
}

void CGameRules::RestoreMutators( void )
{
	if (!m_bMutatorsPaused)
		return; // Not paused

	ALERT(at_console, "[Mutators] Restoring mutators after round intermission\n");
	m_bMutatorsPaused = FALSE;
	
	// Calculate time elapsed during pause
	float pauseDuration = gpGlobals->time - m_flPausedTimeDelta;
	
	// Clean up expired mutators first
	mutators_t *t = m_Mutators;
	while (t != NULL)
	{
		mutators_t *next = t->next;
		if (t->timeToLive > 0 && t->timeToLive < gpGlobals->time)
		{
			delete t;
		}
		t = next;
	}
	
	// Restore saved mutators with adjusted timestamps
	int mutatorTime = fmin(fmax(mutatortime.value, 10), 120);
	m_Mutators = NULL;
	mutators_t *current = m_SavedMutators;
	mutators_t *lastRestored = NULL;
	
	while (current != NULL)
	{
		mutators_t *restored = new mutators_t();
		restored->mutatorId = current->mutatorId;
		
		// Adjust TTL: if it was permanent, keep it; otherwise extend by pause duration
		if (current->timeToLive == -1)
			restored->timeToLive = -1; // Permanent
		else if (current->timeToLive > 0)
			restored->timeToLive = current->timeToLive + pauseDuration; // Extend by pause time
		else
			restored->timeToLive = gpGlobals->time + mutatorTime; // Reset if expired
		
		restored->next = NULL;
		
		if (m_Mutators == NULL)
			m_Mutators = restored;
		else
			lastRestored->next = restored;
		
		lastRestored = restored;
		
		// Notify clients of restored mutator
		if (gmsgAddMutator)
		{
			int timeRemaining;
			if (restored->timeToLive == -1)
			{
				// Permanent mutator: use 0 as sentinel value
				timeRemaining = 0;
			}
			else
			{
				// Non-permanent mutator: compute remaining time and clamp to at least 1
				float remaining = restored->timeToLive - gpGlobals->time;
				timeRemaining = (int)remaining;
				if (timeRemaining <= 0)
					timeRemaining = 1;
			}
			MESSAGE_BEGIN(MSG_ALL, gmsgAddMutator);
				WRITE_BYTE(current->mutatorId);
				WRITE_SHORT(timeRemaining);
			MESSAGE_END();
			
			ALERT(at_console, "[Mutators] Restored mutator '%s' with %d seconds remaining\n",
				g_szMutators[current->mutatorId - 1], timeRemaining);
		}
		
		current = current->next;
	}
	
	// Restore chaos mode timer if it was active
	if (m_flSavedChaosMutatorTime > 0)
	{
		m_flChaosMutatorTime = gpGlobals->time + m_flSavedChaosMutatorTime;
		if (gmsgChaos)
		{
			MESSAGE_BEGIN(MSG_ALL, gmsgChaos);
				WRITE_BYTE((int)m_flSavedChaosMutatorTime);
			MESSAGE_END();
		}
		ALERT(at_console, "[Mutators] Restored chaos timer with %.2f seconds remaining\n", m_flSavedChaosMutatorTime);
	}
	
	// Clean up saved mutators list
	current = m_SavedMutators;
	while (current != NULL)
	{
		mutators_t *next = current->next;
		delete current;
		current = next;
	}
	m_SavedMutators = NULL;
	m_flSavedChaosMutatorTime = 0;
	m_flPausedTimeDelta = 0;
	
	// Trigger mutator detection to apply effects
	m_flDetectedMutatorChange = gpGlobals->time + 0.5;
}
