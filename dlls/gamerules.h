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
// GameRules
//=========================================================

#ifndef	GAMERULES_H
#define	GAMERULES_H

//#include "weapons.h"
//#include "items.h"
class CBaseEntity;
class CBasePlayerItem;
class CBasePlayer;
class CItem;
class CBasePlayerAmmo;
class CBasePlayerWeapon;
class CBaseMonster;

// weapon respawning return codes
enum
{	
	GR_NONE = 0,
	
	GR_WEAPON_RESPAWN_YES,
	GR_WEAPON_RESPAWN_NO,
	
	GR_AMMO_RESPAWN_YES,
	GR_AMMO_RESPAWN_NO,
	
	GR_ITEM_RESPAWN_YES,
	GR_ITEM_RESPAWN_NO,

	GR_PLR_DROP_GUN_ALL,
	GR_PLR_DROP_GUN_ACTIVE,
	GR_PLR_DROP_GUN_NO,

	GR_PLR_DROP_AMMO_ALL,
	GR_PLR_DROP_AMMO_ACTIVE,
	GR_PLR_DROP_AMMO_NO,
};

// Player relationship return codes
enum
{
	GR_NOTTEAMMATE = 0,
	GR_TEAMMATE,
	GR_ENEMY,
	GR_ALLY,
	GR_NEUTRAL,
};

struct mutators_t
{
	int mutatorId;
	float timeToLive;
	mutators_t *next;
};

class CGameRules
{
public:
	virtual ~CGameRules();
	virtual void RefreshSkillData( void );// fill skill data struct with proper values
	virtual void Think( void ) = 0;// GR_Think - runs every server frame, should handle any timer tasks, periodic events, etc.
	virtual BOOL IsAllowedToSpawn( CBaseEntity *pEntity ) = 0;  // Can this item spawn (eg monsters don't spawn in deathmatch).

	virtual BOOL FAllowFlashlight( void ) = 0;// Are players allowed to switch on their flashlight?
	virtual BOOL FShouldSwitchWeapon( CBasePlayer *pPlayer, CBasePlayerItem *pWeapon ) = 0;// should the player switch to this weapon?
	virtual BOOL GetNextBestWeapon( CBasePlayer *pPlayer, CBasePlayerItem *pCurrentWeapon, BOOL dropBox, BOOL explode ) = 0;// I can't use this weapon anymore, get me the next best one.

// Functions to verify the single/multiplayer status of a game
	virtual BOOL IsMultiplayer( void ) = 0;// is this a multiplayer game? (either coop or deathmatch)
	virtual BOOL IsDeathmatch( void ) = 0;//is this a deathmatch game?
	virtual BOOL IsTeamplay( void ) { return FALSE; };// is this deathmatch game being played with team rules?
	virtual BOOL IsCoOp( void ) = 0;// is this a coop game?
	virtual BOOL IsRoundBased() = 0;

	virtual const char *GetGameDescription( void ) { return "Cold Ice Remastered"; }  // this is the game name that gets seen in the server browser
	
// Client connection/disconnection
	virtual BOOL ClientConnected( edict_t *pEntity, const char *pszName, const char *pszAddress, char szRejectReason[ 128 ] ) = 0;// a client just connected to the server (player hasn't spawned yet)
	virtual void InitHUD( CBasePlayer *pl ) = 0;		// the client dll is ready for updating
	virtual void ClientDisconnected( edict_t *pClient ) = 0;// a client just disconnected from the server
	virtual void UpdateGameMode( CBasePlayer *pPlayer ) = 0;// the client needs to be informed of the current game mode

// Client damage rules
	virtual float FlPlayerFallDamage( CBasePlayer *pPlayer ) = 0;// this client just hit the ground after a fall. How much damage?
	virtual BOOL  FPlayerCanTakeDamage( CBasePlayer *pPlayer, CBaseEntity *pAttacker ) {return TRUE;};// can this player take damage from this attacker?
	virtual BOOL ShouldAutoAim( CBasePlayer *pPlayer, edict_t *target ) { return TRUE; }
	virtual void FPlayerTookDamage( float flDamage, CBasePlayer *pVictim, CBaseEntity *pKiller) {}

// Client spawn/respawn control
	virtual void PlayerSpawn( CBasePlayer *pPlayer ) = 0;// called by CBasePlayer::Spawn just before releasing player into the game
	virtual void PlayerThink( CBasePlayer *pPlayer ) = 0; // called by CBasePlayer::PreThink every frame, before physics are run and after keys are accepted
	virtual BOOL FPlayerCanRespawn( CBasePlayer *pPlayer ) = 0;// is this player allowed to respawn now?
	virtual float FlPlayerSpawnTime( CBasePlayer *pPlayer ) = 0;// When in the future will this player be able to spawn?
	virtual edict_t *GetPlayerSpawnSpot( CBasePlayer *pPlayer );// Place this player on their spawnspot and face them the proper direction.

	virtual BOOL AllowAutoTargetCrosshair( void ) { return TRUE; };
	virtual BOOL ClientCommand( CBasePlayer *pPlayer, const char *pcmd ) { return FALSE; };  // handles the user commands;  returns TRUE if command handled properly
	virtual void ClientUserInfoChanged( CBasePlayer *pPlayer, char *infobuffer ) {}		// the player has changed userinfo;  can change it now

// Client kills/scoring
	virtual int IPointsForKill( CBasePlayer *pAttacker, CBasePlayer *pKilled ) = 0;// how many points do I award whoever kills this player?
	virtual void PlayerKilled( CBasePlayer *pVictim, entvars_t *pKiller, entvars_t *pInflictor ) = 0;// Called each time a player dies
	virtual void MonsterKilled( CBaseMonster *pVictim, entvars_t *pKiller ) {};// Called each time a monster dies
	virtual void DeathNotice( CBasePlayer *pVictim, entvars_t *pKiller, entvars_t *pInflictor )=  0;// Call this from within a GameRules class to report an obituary.
// Weapon retrieval
	virtual BOOL CanHavePlayerItem( CBasePlayer *pPlayer, CBasePlayerItem *pWeapon );// The player is touching an CBasePlayerItem, do I give it to him?
	virtual void PlayerGotWeapon( CBasePlayer *pPlayer, CBasePlayerItem *pWeapon ) = 0;// Called each time a player picks up a weapon from the ground
	virtual BOOL CanHavePlayerAmmo( CBasePlayer *pPlayer, CBasePlayerAmmo *pAmmo );
	
// Weapon spawn/respawn control
	virtual int WeaponShouldRespawn( CBasePlayerItem *pWeapon ) = 0;// should this weapon respawn?
	virtual float FlWeaponRespawnTime( CBasePlayerItem *pWeapon ) = 0;// when may this weapon respawn?
	virtual float FlWeaponTryRespawn( CBasePlayerItem *pWeapon ) = 0; // can i respawn now,  and if not, when should i try again?
	virtual Vector VecWeaponRespawnSpot( CBasePlayerItem *pWeapon ) = 0;// where in the world should this weapon respawn?

// Item retrieval
	virtual BOOL CanHaveNamedItem( CBasePlayer *pPlayer, const char *pszItemName ) = 0;
	virtual BOOL CanHaveItem( CBasePlayer *pPlayer, CItem *pItem ) = 0;// is this player allowed to take this item?
	virtual void PlayerGotItem( CBasePlayer *pPlayer, CItem *pItem ) = 0;// call each time a player picks up an item (battery, healthkit, longjump)

// Item spawn/respawn control
	virtual int ItemShouldRespawn( CItem *pItem ) = 0;// Should this item respawn?
	virtual float FlItemRespawnTime( CItem *pItem ) = 0;// when may this item respawn?
	virtual Vector VecItemRespawnSpot( CItem *pItem ) = 0;// where in the world should this item respawn?

// Ammo retrieval
	virtual BOOL CanHaveAmmo( CBasePlayer *pPlayer, const char *pszAmmoName, int iMaxCarry );// can this player take more of this ammo?
	virtual void PlayerGotAmmo( CBasePlayer *pPlayer, char *szName, int iCount ) = 0;// called each time a player picks up some ammo in the world

// Ammo spawn/respawn control
	virtual int AmmoShouldRespawn( CBasePlayerAmmo *pAmmo ) = 0;// should this ammo item respawn?
	virtual float FlAmmoRespawnTime( CBasePlayerAmmo *pAmmo ) = 0;// when should this ammo item respawn?
	virtual Vector VecAmmoRespawnSpot( CBasePlayerAmmo *pAmmo ) = 0;// where in the world should this ammo item respawn?
																			// by default, everything spawns

// Healthcharger respawn control
	virtual float FlHealthChargerRechargeTime( void ) = 0;// how long until a depleted HealthCharger recharges itself?
	virtual float FlHEVChargerRechargeTime( void ) { return 0; }// how long until a depleted HealthCharger recharges itself?

// What happens to a dead player's weapons
	virtual int DeadPlayerWeapons( CBasePlayer *pPlayer ) = 0;// what do I do with a player's weapons when he's killed?

// What happens to a dead player's ammo	
	virtual int DeadPlayerAmmo( CBasePlayer *pPlayer ) = 0;// Do I drop ammo when the player dies? How much?

	virtual BOOL IsAllowedSingleWeapon( CBaseEntity *pEntity ) = 0;
	virtual BOOL IsAllowedToDropWeapon( CBasePlayer *pPlayer ) = 0;
	virtual BOOL IsAllowedToHolsterWeapon( void ) = 0;

// Teamplay stuff
	virtual const char *GetTeamID( CBaseEntity *pEntity ) = 0;// what team is this entity on?
	virtual int PlayerRelationship( CBaseEntity *pPlayer, CBaseEntity *pTarget ) = 0;// What is the player's relationship with this entity?
	virtual int GetTeamIndex( const char *pTeamName ) { return -1; }
	virtual const char *GetIndexedTeamName( int teamIndex ) { return ""; }
	virtual BOOL IsValidTeam( const char *pTeamName ) { return TRUE; }
	virtual void ChangePlayerTeam( CBasePlayer *pPlayer, const char *pTeamName, BOOL bKill, BOOL bGib ) {}
	virtual const char *SetDefaultPlayerTeam( CBasePlayer *pPlayer ) { return ""; }

// Sounds
	virtual BOOL PlayTextureSounds( void ) { return TRUE; }
	virtual BOOL PlayFootstepSounds( CBasePlayer *pl, float fvol ) { return TRUE; }

// Monsters
	virtual BOOL FAllowMonsters( void ) = 0;//are monsters allowed

	virtual float WeaponMultipler( void ) = 0;
	virtual BOOL AllowRuneSpawn( const char *szRune ) = 0;

#if defined( GRAPPLING_HOOK )
	virtual BOOL AllowGrapplingHook( CBasePlayer *pPlayer ) = FALSE;
#endif

	int GiveCurrentWeaponAmmoBonus( CBasePlayer *pPlayer );
	virtual void EnvMutators( void );
	virtual void SpawnMutators( CBasePlayer *pPlayer );
	virtual BOOL WeaponMutators( CBasePlayerWeapon *pWeapon );
	virtual void GiveMutators( CBasePlayer *pPlayer );
	virtual BOOL MutatorEnabled(int mutatorId);
	virtual mutators_t *GetMutators( void );
	virtual void AddInstantMutator( int index = -1 );
	virtual void AddRandomMutator( const char *cvarName, BOOL withBar=FALSE, BOOL perm=FALSE );
	virtual void MutatorsThink( void );
	virtual BOOL CheckNelliaChoiceDangerKey( CBasePlayer *pPlayer );
	void ExploderMutatorThink( void );
	virtual BOOL MutatorAllowed(const char *mutator) = FALSE;
	virtual void CheckGameMode( void );
	virtual void PauseMutators( void );
	virtual void RestoreMutators( void );
	virtual void UpdateMutatorMessage( CBasePlayer *pPlayer );
	virtual void UpdateGameModeMessage( CBasePlayer *pPlayer );
	virtual void ResetGameMode( void ) {};

	virtual BOOL IsCtC();
	virtual void CaptureCharm( CBasePlayer *pPlayer ) { };
	virtual CBaseEntity *DropCharm( CBasePlayer *pPlayer, Vector origin ) { return NULL; };
	virtual BOOL CanRandomizeWeapon(const char *name) { return TRUE; }
	virtual BOOL IsArmoredMan( CBasePlayer *pPlayer ) = 0;

	virtual BOOL IsChilldemic();
	virtual BOOL IsJVS();
	virtual BOOL IsShidden();
	virtual BOOL IsInstagib();
	virtual BOOL IsPropHunt();
	virtual BOOL IsBusters();
	virtual BOOL IsGunGame();
	virtual BOOL IsHorde();
	virtual BOOL IsSnowballFight();
	virtual BOOL IsCtF();
	virtual BOOL IsLoot();
	virtual BOOL IsKickTheSnowball();
	virtual BOOL IsColdSpot();

	virtual BOOL AllowMeleeDrop() = 0;

	// Immediately end a multiplayer game
	virtual void EndMultiplayerGame( void ) {}
	virtual void VoteForMutator( void ) {}

	int m_iVoteCount[32];
	int m_iVoteUnderway;

	char szSkyColorRed[64] = "", szSkyColorGreen[64] = "", szSkyColorBlue[64] = "";

protected:
	BOOL m_iNotTheBees = 0;
	BOOL m_iDontShoot = 0;
	BOOL m_iVolatile = 0;
	int m_iMutatorPool[128];// Array to hold available mutator indices
	int m_iMutatorPoolSize = 0;

private:
	char m_flCheckGameMode[64] = "";
	float m_flDetectedGameModeChange = 0;
	BOOL m_JopeCheck = FALSE;

	float m_flAddMutatorTime = 5; // 5 seconds min, start check
	float m_flChaosMutatorTime = 0;
	float m_flInstantMutatorTime = 0;
	float m_flDetectedMutatorChange = 0;
	int m_iNelliaChoiceDangerButton = 0;
	char m_szNelliaChoiceDangerKey[32] = "";
	mutators_t *m_Mutators = NULL;

	// Round-based mutator pause/restore system
	BOOL m_bMutatorsPaused = FALSE;
	mutators_t *m_SavedMutators = NULL;
	float m_flSavedChaosMutatorTime = 0;
	float m_flPausedTimeDelta = 0;

	void RollNelliaChoiceDangerKey( void );
	void ClearNelliaChoiceDangerKey( void );
};

extern CGameRules *InstallGameRules( void );


//=========================================================
// CHalfLifeRules - rules for the single player Half-Life 
// game.
//=========================================================
class CHalfLifeRules : public CGameRules
{
public:
	CHalfLifeRules ( void );

// GR_Think
	virtual void Think( void );
	virtual BOOL IsAllowedToSpawn( CBaseEntity *pEntity );
	virtual BOOL FAllowFlashlight( void ) { return TRUE; };

	virtual BOOL FShouldSwitchWeapon( CBasePlayer *pPlayer, CBasePlayerItem *pWeapon );
	virtual BOOL GetNextBestWeapon( CBasePlayer *pPlayer, CBasePlayerItem *pCurrentWeapon, BOOL dropBox, BOOL explode );
	
// Functions to verify the single/multiplayer status of a game
	virtual BOOL IsMultiplayer( void );
	virtual BOOL IsDeathmatch( void );
	virtual BOOL IsCoOp( void );

	virtual BOOL IsRoundBased( void );

	virtual BOOL AllowMeleeDrop( void );

// Client connection/disconnection
	virtual BOOL ClientConnected( edict_t *pEntity, const char *pszName, const char *pszAddress, char szRejectReason[ 128 ] );
	virtual void InitHUD( CBasePlayer *pl );		// the client dll is ready for updating
	virtual void ClientDisconnected( edict_t *pClient );
	virtual void UpdateGameMode( CBasePlayer *pPlayer );

// Client damage rules
	virtual float FlPlayerFallDamage( CBasePlayer *pPlayer );
	
// Client spawn/respawn control
	virtual void PlayerSpawn( CBasePlayer *pPlayer );
	virtual void PlayerThink( CBasePlayer *pPlayer );
	virtual BOOL FPlayerCanRespawn( CBasePlayer *pPlayer );
	virtual float FlPlayerSpawnTime( CBasePlayer *pPlayer );

	virtual BOOL AllowAutoTargetCrosshair( void );

// Client kills/scoring
	virtual int IPointsForKill( CBasePlayer *pAttacker, CBasePlayer *pKilled );
	virtual void PlayerKilled( CBasePlayer *pVictim, entvars_t *pKiller, entvars_t *pInflictor );
	virtual void MonsterKilled( CBaseMonster *pVictim, entvars_t *pKiller );
	virtual void DeathNotice( CBasePlayer *pVictim, entvars_t *pKiller, entvars_t *pInflictor );

// Weapon retrieval
	virtual void PlayerGotWeapon( CBasePlayer *pPlayer, CBasePlayerItem *pWeapon );

// Weapon spawn/respawn control
	virtual int WeaponShouldRespawn( CBasePlayerItem *pWeapon );
	virtual float FlWeaponRespawnTime( CBasePlayerItem *pWeapon );
	virtual float FlWeaponTryRespawn( CBasePlayerItem *pWeapon );
	virtual Vector VecWeaponRespawnSpot( CBasePlayerItem *pWeapon );

// Item retrieval
	virtual BOOL CanHaveNamedItem( CBasePlayer *pPlayer, const char *pszItemName );
	virtual BOOL CanHaveItem( CBasePlayer *pPlayer, CItem *pItem );
	virtual void PlayerGotItem( CBasePlayer *pPlayer, CItem *pItem );

// Item spawn/respawn control
	virtual int ItemShouldRespawn( CItem *pItem );
	virtual float FlItemRespawnTime( CItem *pItem );
	virtual Vector VecItemRespawnSpot( CItem *pItem );

// Ammo retrieval
	virtual void PlayerGotAmmo( CBasePlayer *pPlayer, char *szName, int iCount );

// Ammo spawn/respawn control
	virtual int AmmoShouldRespawn( CBasePlayerAmmo *pAmmo );
	virtual float FlAmmoRespawnTime( CBasePlayerAmmo *pAmmo );
	virtual Vector VecAmmoRespawnSpot( CBasePlayerAmmo *pAmmo );

// Healthcharger respawn control
	virtual float FlHealthChargerRechargeTime( void );

// What happens to a dead player's weapons
	virtual int DeadPlayerWeapons( CBasePlayer *pPlayer );

// What happens to a dead player's ammo	
	virtual int DeadPlayerAmmo( CBasePlayer *pPlayer );

	virtual BOOL IsAllowedSingleWeapon( CBaseEntity *pEntity );
	virtual BOOL IsAllowedToDropWeapon( CBasePlayer *pPlayer );
	virtual BOOL IsAllowedToHolsterWeapon( void );

// Monsters
	virtual BOOL FAllowMonsters( void );

// Cold Ice
	virtual float WeaponMultipler( void );
	virtual BOOL AllowRuneSpawn( const char *szRune );
	virtual BOOL MutatorAllowed(const char *mutator);

#if defined( GRAPPLING_HOOK )
	virtual BOOL AllowGrapplingHook( CBasePlayer *pPlayer );
#endif

	virtual BOOL IsArmoredMan( CBasePlayer *pPlayer ) { return FALSE; }

// Teamplay stuff	
	virtual const char *GetTeamID( CBaseEntity *pEntity ) {return "";};
	virtual int PlayerRelationship( CBaseEntity *pPlayer, CBaseEntity *pTarget );
};

#define VOTE_GAMEPLAY_TRANSITION 1
#define VOTE_GAMEPLAY_OPEN 2
#define VOTE_GAMEOPTIONS_TRANSITION 7
#define VOTE_GAMEOPTIONS_OPEN 8
#define VOTE_SERVEROPTIONS_TRANSITION 9
#define VOTE_SERVEROPTIONS_OPEN 10
#define VOTE_MUTATORS_TRANSITION 3
#define VOTE_MUTATORS_OPEN 4
#define VOTE_MAPS_TRANSITION 5
#define VOTE_MAPS_OPEN 6
#define VOTE_TRANSITION_TIME 2 // seconds between intermission vote phases (5 phases, so the schedule is voting*5 + 5*gap)

// Which vote panel bots are voting in (CHalfLifeMultiplay::ScheduleBotVotes).
enum bot_vote_kind_e
{
	BOT_VOTE_NONE = 0,
	BOT_VOTE_GAMEPLAY,
	BOT_VOTE_MAP,
	BOT_VOTE_MUTATOR,
	BOT_VOTE_GAMEOPTIONS,
	BOT_VOTE_SERVEROPTIONS,
	BOT_VOTE_BOTOPTIONS
};

// Bot-options manifest cap (botoptions.txt rows). Defined here because
// CHalfLifeMultiplay sizes its RTV vote arrays with it.
#define MAX_BOT_OPTIONS 16

//=========================================================
// CHalfLifeMultiplay - rules for the basic half life multiplayer
// competition
//=========================================================
class CHalfLifeMultiplay : public CGameRules
{
public:
	CHalfLifeMultiplay();

// GR_Think
	virtual void Think( void );
	virtual void RefreshSkillData( void );
	virtual BOOL IsAllowedToSpawn( CBaseEntity *pEntity );
	virtual BOOL FAllowFlashlight( void );

	virtual BOOL FShouldSwitchWeapon( CBasePlayer *pPlayer, CBasePlayerItem *pWeapon );
	virtual BOOL GetNextBestWeapon( CBasePlayer *pPlayer, CBasePlayerItem *pCurrentWeapon, BOOL dropBox, BOOL explode );

// Functions to verify the single/multiplayer status of a game
	virtual BOOL IsMultiplayer( void );
	virtual BOOL IsDeathmatch( void );
	virtual BOOL IsCoOp( void );

	virtual BOOL IsRoundBased( void );

	virtual BOOL AllowMeleeDrop( void );

// Client connection/disconnection
	// If ClientConnected returns FALSE, the connection is rejected and the user is provided the reason specified in
	//  svRejectReason
	// Only the client's name and remote address are provided to the dll for verification.
	virtual BOOL ClientConnected( edict_t *pEntity, const char *pszName, const char *pszAddress, char szRejectReason[ 128 ] );
	virtual void InitHUD( CBasePlayer *pl );		// the client dll is ready for updating
	virtual void ClientDisconnected( edict_t *pClient );
	virtual void UpdateGameMode( CBasePlayer *pPlayer );  // the client needs to be informed of the current game mode

// Client damage rules
	virtual float FlPlayerFallDamage( CBasePlayer *pPlayer );
	virtual BOOL  FPlayerCanTakeDamage( CBasePlayer *pPlayer, CBaseEntity *pAttacker );

// Client spawn/respawn control
	virtual void PlayerSpawn( CBasePlayer *pPlayer );
	virtual void PlayerThink( CBasePlayer *pPlayer );
	virtual BOOL FPlayerCanRespawn( CBasePlayer *pPlayer );
	virtual float FlPlayerSpawnTime( CBasePlayer *pPlayer );
	virtual edict_t *GetPlayerSpawnSpot( CBasePlayer *pPlayer );

	virtual BOOL AllowAutoTargetCrosshair( void );
	virtual BOOL ClientCommand( CBasePlayer *pPlayer, const char *pcmd );

// Client kills/scoring
	virtual int IPointsForKill( CBasePlayer *pAttacker, CBasePlayer *pKilled );
	virtual void PlayerKilled( CBasePlayer *pVictim, entvars_t *pKiller, entvars_t *pInflictor );
	virtual void DeathNotice( CBasePlayer *pVictim, entvars_t *pKiller, entvars_t *pInflictor );

	virtual BOOL ShouldAutoAim( CBasePlayer *pPlayer, edict_t *target );

// Weapon retrieval
	virtual void PlayerGotWeapon( CBasePlayer *pPlayer, CBasePlayerItem *pWeapon );
	virtual BOOL CanHavePlayerItem( CBasePlayer *pPlayer, CBasePlayerItem *pWeapon );// The player is touching an CBasePlayerItem, do I give it to him?
	virtual BOOL CanHavePlayerAmmo( CBasePlayer *pPlayer, CBasePlayerAmmo *pAmmo );

// Weapon spawn/respawn control
	virtual int WeaponShouldRespawn( CBasePlayerItem *pWeapon );
	virtual float FlWeaponRespawnTime( CBasePlayerItem *pWeapon );
	virtual float FlWeaponTryRespawn( CBasePlayerItem *pWeapon );
	virtual Vector VecWeaponRespawnSpot( CBasePlayerItem *pWeapon );

// Item retrieval
	virtual BOOL CanHaveNamedItem( CBasePlayer *pPlayer, const char *pszItemName );
	virtual BOOL CanHaveItem( CBasePlayer *pPlayer, CItem *pItem );
	virtual void PlayerGotItem( CBasePlayer *pPlayer, CItem *pItem );

// Item spawn/respawn control
	virtual int ItemShouldRespawn( CItem *pItem );
	virtual float FlItemRespawnTime( CItem *pItem );
	virtual Vector VecItemRespawnSpot( CItem *pItem );

// Ammo retrieval
	virtual void PlayerGotAmmo( CBasePlayer *pPlayer, char *szName, int iCount );

// Ammo spawn/respawn control
	virtual int AmmoShouldRespawn( CBasePlayerAmmo *pAmmo );
	virtual float FlAmmoRespawnTime( CBasePlayerAmmo *pAmmo );
	virtual Vector VecAmmoRespawnSpot( CBasePlayerAmmo *pAmmo );

// Healthcharger respawn control
	virtual float FlHealthChargerRechargeTime( void );
	virtual float FlHEVChargerRechargeTime( void );

// What happens to a dead player's weapons
	virtual int DeadPlayerWeapons( CBasePlayer *pPlayer );

// What happens to a dead player's ammo	
	virtual int DeadPlayerAmmo( CBasePlayer *pPlayer );

	virtual BOOL IsAllowedSingleWeapon( CBaseEntity *pEntity );
	virtual BOOL IsAllowedToDropWeapon( CBasePlayer *pPlayer );
	virtual BOOL IsAllowedToHolsterWeapon( void );

// Teamplay stuff	
	virtual const char *GetTeamID( CBaseEntity *pEntity ) {return "";}
	virtual int PlayerRelationship( CBaseEntity *pPlayer, CBaseEntity *pTarget );

	virtual BOOL PlayTextureSounds( void ) { return FALSE; }
	virtual BOOL PlayFootstepSounds( CBasePlayer *pl, float fvol );

// Monsters
	virtual BOOL FAllowMonsters( void );

	virtual float WeaponMultipler( void );
	virtual BOOL AllowRuneSpawn( const char *szRune );

#if defined( GRAPPLING_HOOK )
	virtual BOOL AllowGrapplingHook( CBasePlayer *pPlayer );
#endif

	// Immediately end a multiplayer game
	virtual void EndMultiplayerGame( void ) { GoToIntermission(); }
	virtual void VoteForMutator( void );
	virtual void VoteForGameplayRTV( void );
	virtual void VoteForMapRTV( void );
	virtual void VoteForGameOptions( BOOL fromRTV );
	virtual void VoteForServerOptions( BOOL fromRTV );
	virtual void VoteForBotOptions( void );           // RTV-only; never part of the intermission sequence
	int RandomizeMutator( void );

	virtual BOOL IsArmoredMan( CBasePlayer *pPlayer ) { return FALSE; }

	// Cold Ice Remastered Game Modes
	virtual int CheckClients( void );
	virtual void InsertClientsIntoArena (float fragcount);
	virtual BOOL HasGameTimerExpired( void );
	virtual void CheckRounds( void );
	virtual void SetRoundLimits( void );
	virtual void SuckToSpectator( CBasePlayer *pPlayer );
	virtual void SuckAllToSpectator( void );
	virtual void RemoveAndFillItems( void );
	virtual void DisplayWinnersGoods( CBasePlayer *pPlayer );
	virtual void ResetGameMode( void );
	virtual void CaptureCharm( CBasePlayer *pPlayer ) { };
	virtual CBaseEntity *DropCharm( CBasePlayer *pPlayer, Vector origin ) { return NULL; };
	virtual BOOL CanRandomizeWeapon(const char *name) { return TRUE; }
	virtual BOOL MutatorAllowed(const char *mutator);

	void SavePlayerModel(CBasePlayer *pPlayer);
	void ResetPlayerSettings(CBasePlayer *pPlayer);
	void VoteThink( void );                           // public: RTV timers, early vote close, manifest streaming; every frame in every mode
	void CheckRTVVoteEarlyClose( void );              // public: close an open RTV vote once every eligible human has voted
	void SettleOpenRTVVotes( void );                  // public: GoToIntermission tallies every still-open RTV (no restart, no game end)
	void ScheduleBotVotes( int kind );                // public: a vote panel opened; queue delayed bot votes (BOT_VOTE_*)
	void ProcessBotVotes( void );                     // public: cast due bot votes for the open vote (VoteThink)
	BOOL BotVotesPending( void );                     // public: a bot still has to vote in the open vote (holds early close)
	void CheckGameplayRTV( BOOL forceClose = FALSE );
	void CheckMapRTV( BOOL forceClose = FALSE );
	void CheckMutatorRTV( BOOL forceClose = FALSE );
	void CheckGameOptionsRTV( BOOL forceClose = FALSE );   // public: mid-game game-options RTV timer (forceClose ends it early)
	void CheckServerOptionsRTV( BOOL forceClose = FALSE ); // public: mid-game server-options RTV timer (forceClose ends it early)
	void CheckBotOptionsRTV( BOOL forceClose = FALSE );// public: bot-options RTV timer (forceClose ends it early)
	void PumpClientManifestSends( void );             // public: paced, one-chunk-per-client manifest streaming
	void SendGameOptionsToClient( edict_t *client );  // public: queue a paced game-options resend (gameoptions_resend)
	void SendServerOptionsToClient( edict_t *client );// public: queue a paced server-options resend (serveroptions_resend)
	void SendBotOptionsToClient( edict_t *client );   // public: queue a paced bot-options resend (botoptions_resend)
	void BuildActiveGameOptions( void );              // public: filter g_GameOptions[] for the current g_GameMode
	void BuildActiveServerOptions( void );            // public: currently all g_ServerOptions[] rows
	void BuildActiveBotOptions( void );               // public: currently all g_BotOptions[] rows
	void TallyGameOptionsVote( BOOL fromRTV );        // public: count + apply per-item votes
	void TallyServerOptionsVote( BOOL fromRTV );      // public: count + apply per-item votes
	void TallyBotOptionsVote( BOOL allowRestart );    // public: count + apply per-item votes (RTV only)

	// Game-options voting state (per intermission / per RTV cycle).
	// m_iActiveGameOptions[] holds indices into g_GameOptions[] for items
	// whose 'game' filter matches the current mode (or "*"). Tally is a 2D
	// matrix: player entindex -> per-active-item option vote.
	// Public so client.cpp::VoteOption() / ::GameOptionsVote() can read+write
	// without virtual-function plumbing; mirrors the public m_iVoteCount[] on
	// the base class.
	int      m_iActiveGameOptions[64];
	int      m_iActiveGameOptionsCount;
	int      m_iGameOptionsVotes[32][64];      // [entindex-1][activeItemIdx] -> option index, -1 unvoted
	float    m_fGameOptionsLastSent[32];
	int      m_iGameOptionsRevisionSent[32];
	BOOL     m_bGameOptionsRTVOnly;
	edict_t *m_pGameOptionsRTVInitiator;
	float    m_fGameOptionsVoteTime;            // mid-game RTV open expiry (0 = inactive)

	// Server-options voting state (global rows; no game-mode filter key).
	int      m_iActiveServerOptions[64];
	int      m_iActiveServerOptionsCount;
	int      m_iServerOptionsVotes[32][64];     // [entindex-1][activeItemIdx] -> option index, -1 unvoted
	float    m_fServerOptionsLastSent[32];
	int      m_iServerOptionsRevisionSent[32];
	BOOL     m_bServerOptionsRTVOnly;
	edict_t *m_pServerOptionsRTVInitiator;
	float    m_fServerOptionsVoteTime;          // mid-game RTV open expiry (0 = inactive)

	// Bot-options voting state (RTV-only, global rows from botoptions.txt).
	int      m_iActiveBotOptions[MAX_BOT_OPTIONS];
	int      m_iActiveBotOptionsCount;
	int      m_iBotOptionsVotes[32][MAX_BOT_OPTIONS]; // [entindex-1][activeItemIdx] -> option index, -1 unvoted
	float    m_fBotOptionsLastSent[32];
	int      m_iBotOptionsRevisionSent[32];
	edict_t *m_pBotOptionsRTVInitiator;
	float    m_fBotOptionsVoteTime;             // RTV open expiry (0 = inactive)

	int      m_iElectedGameMode;                 // gameplay-vote winner pending mp_gamemode apply; -1 = use g_GameMode
	float    m_fGameplayVoteTime;               // mid-game gamemodes RTV open expiry (0 = inactive)
	float    m_fMapVoteTime;                    // mid-game maps RTV open expiry (0 = inactive)
	BOOL     MutatorRTVVoteOpen( void ) { return m_fMutatorVoteTime > gpGlobals->time; }
	BOOL     m_bSkipIntermissionVoting;         // set by gameplay/maps RTV success to keep intermission short/no extra votes
	float    m_fLastVoteCastTime;               // time of the latest vote on any panel; early close fires VOTE_EARLY_CLOSE_DELAY after it
	float    m_fEarlyCloseNoticeEnd;            // nominal end of the vote window the "all votes are in" notice was printed for
	float    m_fIdleCloseNoticeEnd;             // same, for the "waiting on one player" idle-close notice

	// Delayed bot voting (ScheduleBotVotes / ProcessBotVotes). One vote is open at a time.
	int      m_iBotVoteKind;                    // BOT_VOTE_* of the open vote, BOT_VOTE_NONE when idle
	float    m_fBotVoteDeadline;                // every bot has finished voting by this time
	float    m_fBotVoteNext[32];                // [entindex-1] time of the bot's next pick, 0 = done / not voting
	int      m_iBotVoteRow[32];                 // [entindex-1] next row to vote on (per-row option ballots)

	// Per-client manifest stream cursors. -1 means idle/no pending stream.
	int      m_iMapListStreamNext[32];
	int      m_iMapListStreamSeq[32];
	int      m_iGameOptionsStreamNext[32];
	int      m_iGameOptionsStreamSeq[32];
	int      m_iServerOptionsStreamNext[32];
	int      m_iServerOptionsStreamSeq[32];
	int      m_iBotOptionsStreamNext[32];
	int      m_iBotOptionsStreamSeq[32];
	float    m_fBotOptionsStreamStart[32];      // bot manifest is held until this time (sent after connect settles)
	float    m_fManifestNextSend[32];           // per-client pacing: no manifest chunk before this time

protected:
	virtual void ChangeLevel( void );
	virtual void GoToIntermission( void );
	float m_flIntermissionEndTime;
	float m_flIntermissionVoteShift;   // seconds cut from the intermission vote schedule (early close, skipped phases)
	BOOL m_iEndIntermissionButtonHit;
	int m_iDecidedMapIndex;
	void SendMOTDToClient( edict_t *client );
	void SendMapListToClient( edict_t *client );
	void CheckIntermissionVoteEarlyClose( int timeLeft );
	int CountEligibleVoters( int ballot, int *pVoted );
	float VoteEarlyCloseTime( int ballot, float nominalEnd );
	void EarlyCloseRTVWindow( float &voteEnd, int ballot );
	BOOL BotVoteKindOpen( int kind );

	// Cold Ice Remastered Game Modes
	float m_fSendArmoredManMessage = 0;
	BOOL g_GameInProgress;
	float flUpdateTime;
	float m_flRoundTimeLimit;
	int m_iSuccessfulRounds;
	int m_iPlayRoundOver;
	BOOL _30secwarning;
	BOOL _15secwarning;
	BOOL _3secwarning;
	int m_iPlayersInArena[32];
	int m_iCountDown;
	BOOL m_iFirstBloodDecided;
	int m_iPlayersInGame;
	float m_fWaitForPlayersTime;

	float m_fShowTimer;
	float m_fShowFrags;

	float m_fMutatorVoteTime;
};

extern CGameRules*	g_pGameRules;
#define MAX_MUTATORS MUTATOR_XRAY
extern const char *g_szMutators[MAX_MUTATORS];

// pev->message of the grunts the insurrection instant mutator spawns; RemoveAndFillItems clears them between rounds.
#define INSURRECTION_TAG "insurrection"

// Dynamic server map list, parsed from mapcycle.txt at runtime.
// Each entry has a name and a size class (0=small, 1=medium, 2=large, 3=mega,
// MAP_SIZE_NONE when the line has no valid \size\ key; the vote menu then shows no label).
// Maps are stored alphabetically. RANDOM is not stored here; clients append it
// at array index g_iServerMapCount when constructing their UI.
#define MAX_SERVER_MAPS 128
#define MAP_SIZE_SMALL  0
#define MAP_SIZE_MEDIUM 1
#define MAP_SIZE_LARGE  2
#define MAP_SIZE_MEGA   3
#define MAP_SIZE_NONE   255	// sent as a byte; the client draws no size label
extern char g_szServerMaps[MAX_SERVER_MAPS][32];
extern int  g_iServerMapSizes[MAX_SERVER_MAPS];
extern int  g_iServerMapCount;

void BuildServerMapList( void );          // (re)parse mapcyclefile into the arrays above
void EnsureServerMapList( void );         // build only if not yet built / file changed

// Dynamic game-options manifest, parsed from gameoptions.txt at runtime.
// Each item is one cvar with 2..5 voter-selectable options, filterable by
// game mode short-name (or "*" for any mode). File order is preserved.
// See workspace/ai/game_options_system.md for the full file-format spec.
#define MAX_GAME_OPTIONS         64
#define MAX_GAME_OPTION_VALUES   5
#define MAX_GAME_OPTION_TITLE    64
#define MAX_GAME_OPTION_CVAR     32
#define MAX_GAME_OPTION_LABEL    24
#define MAX_GAME_OPTION_GAME     16
#define MAX_GAME_OPTION_VALUE    32

struct game_option_t
{
	char game[MAX_GAME_OPTION_GAME];
	char cvar[MAX_GAME_OPTION_CVAR];
	char title[MAX_GAME_OPTION_TITLE];
	BOOL restart;
	int  numOptions;
	char labels[MAX_GAME_OPTION_VALUES][MAX_GAME_OPTION_LABEL];
	char values[MAX_GAME_OPTION_VALUES][MAX_GAME_OPTION_VALUE];
};

extern game_option_t g_GameOptions[MAX_GAME_OPTIONS];
extern int           g_iGameOptionsCount;
extern int           g_iGameOptionsRevision;
extern int           g_iGameOptionsParseErrors;

#define GAME_OPTIONS_PARSE_LOG_LINES 16
#define GAME_OPTIONS_PARSE_LOG_WIDTH 128
extern char g_szGameOptionsParseLog[GAME_OPTIONS_PARSE_LOG_LINES][GAME_OPTIONS_PARSE_LOG_WIDTH];
extern int  g_iGameOptionsParseLogCount;

void BuildGameOptionsList( void );        // (re)parse gameoptions.txt; bumps revision
void EnsureGameOptionsList( void );       // build only if not yet built / file changed

// Dynamic server-options manifest, parsed from serveroptions.txt at runtime.
// Each item is one global cvar with 2..5 voter-selectable options.
// Unlike game-options, there is no per-mode "game" token.
#define MAX_SERVER_OPTIONS         64
#define MAX_SERVER_OPTION_VALUES   5
#define MAX_SERVER_OPTION_TITLE    64
#define MAX_SERVER_OPTION_CVAR     32
#define MAX_SERVER_OPTION_LABEL    24
#define MAX_SERVER_OPTION_VALUE    32

struct server_option_t
{
	char cvar[MAX_SERVER_OPTION_CVAR];
	char title[MAX_SERVER_OPTION_TITLE];
	BOOL restart;
	int  numOptions;
	char labels[MAX_SERVER_OPTION_VALUES][MAX_SERVER_OPTION_LABEL];
	char values[MAX_SERVER_OPTION_VALUES][MAX_SERVER_OPTION_VALUE];
};

extern server_option_t g_ServerOptions[MAX_SERVER_OPTIONS];
extern int             g_iServerOptionsCount;
extern int             g_iServerOptionsRevision;
extern int             g_iServerOptionsParseErrors;

#define SERVER_OPTIONS_PARSE_LOG_LINES 16
#define SERVER_OPTIONS_PARSE_LOG_WIDTH 128
extern char g_szServerOptionsParseLog[SERVER_OPTIONS_PARSE_LOG_LINES][SERVER_OPTIONS_PARSE_LOG_WIDTH];
extern int  g_iServerOptionsParseLogCount;

void BuildServerOptionsList( void );      // (re)parse serveroptions.txt; bumps revision
void EnsureServerOptionsList( void );     // build only if not yet built / file changed

// Dynamic bot-options manifest, parsed from botoptions.txt at runtime.
// Same row format, caps and parser as server-options (global rows, no "game"
// token), capped at MAX_BOT_OPTIONS rows. Voted only through the "botoptions"
// chat RTV; never part of the end-of-game vote sequence.
// See workspace/ai/bot_options_system.md for the full spec.
typedef server_option_t bot_option_t;

extern bot_option_t g_BotOptions[MAX_BOT_OPTIONS];
extern int          g_iBotOptionsCount;
extern int          g_iBotOptionsRevision;
extern int          g_iBotOptionsParseErrors;
extern char         g_szBotOptionsParseLog[SERVER_OPTIONS_PARSE_LOG_LINES][SERVER_OPTIONS_PARSE_LOG_WIDTH];
extern int          g_iBotOptionsParseLogCount;

void BuildBotOptionsList( void );         // (re)parse botoptions.txt; bumps revision
void EnsureBotOptionsList( void );        // build only if not yet built

// client.cpp: a connected human who counts toward RTV quorum and early vote close
// (not a bot, HLTV proxy or disconnecting client; spectators count).
BOOL RTVIsEligibleHumanVoter( CBasePlayer *pPlayer );
// client.cpp: pull the shared RTV gate's vote window end in when a vote closes early.
void RTVGateVoteClosedEarly( float voteEndsAt );

#endif	//GAMERULES_H