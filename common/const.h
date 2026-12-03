/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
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
#ifndef CONST_H
#define CONST_H
//
// Constants shared by the engine and dlls
// This header file included by engine files and DLL files.
// Most came from server.h

// edict->flags
#define	FL_FLY					(1<<0)	// Changes the SV_Movestep() behavior to not need to be on ground
#define	FL_SWIM					(1<<1)	// Changes the SV_Movestep() behavior to not need to be on ground (but stay in water)
#define	FL_CONVEYOR				(1<<2)
#define	FL_CLIENT				(1<<3)
#define	FL_INWATER				(1<<4)
#define	FL_MONSTER				(1<<5)
#define	FL_GODMODE				(1<<6)
#define	FL_NOTARGET				(1<<7)
#define	FL_SKIPLOCALHOST		(1<<8)	// Don't send entity to local host, it's predicting this entity itself
#define	FL_ONGROUND				(1<<9)	// At rest / on the ground
#define	FL_PARTIALGROUND		(1<<10)	// not all corners are valid
#define	FL_WATERJUMP			(1<<11)	// player jumping out of water
#define FL_FROZEN				(1<<12) // Player is frozen for 3rd person camera
#define FL_FAKECLIENT			(1<<13)	// JAC: fake client, simulated server side; don't send network messages to them
#define FL_DUCKING				(1<<14)	// Player flag -- Player is fully crouched
#define FL_FLOAT				(1<<15)	// Apply floating force to this entity when in water
#define FL_GRAPHED				(1<<16) // worldgraph has this ent listed as something that blocks a connection

// UNDONE: Do we need these?
#define FL_IMMUNE_WATER			(1<<17)
#define	FL_IMMUNE_SLIME			(1<<18)
#define FL_IMMUNE_LAVA			(1<<19)

#define FL_PROXY				(1<<20)	// This is a spectator proxy
#define FL_ALWAYSTHINK			(1<<21)	// Brush model flag -- call think every frame regardless of nextthink - ltime (for constantly changing velocity/path)
#define FL_BASEVELOCITY			(1<<22)	// Base velocity has been applied this frame (used to convert base velocity into momentum)
#define FL_MONSTERCLIP			(1<<23)	// Only collide in with monsters who have FL_MONSTERCLIP set
#define FL_ONTRAIN				(1<<24) // Player is _controlling_ a train, so movement commands should be ignored on client during prediction.
#define FL_WORLDBRUSH			(1<<25)	// Not moveable/removeable brush entity (really part of the world, but represented as an entity for transparency or something)
#define FL_SPECTATOR            (1<<26) // This client is a spectator, don't run touch functions, etc.
#define FL_CUSTOMENTITY			(1<<29)	// This is a custom entity
#define FL_KILLME				(1<<30)	// This entity is marked for death -- This allows the engine to kill ents at the appropriate time
#define FL_DORMANT				(1<<31)	// Entity is dormant, no updates to client


// Goes into globalvars_t.trace_flags
#define FTRACE_SIMPLEBOX		(1<<0)	// Traceline with a simple box


// walkmove modes
#define	WALKMOVE_NORMAL		0 // normal walkmove
#define WALKMOVE_WORLDONLY	1 // doesn't hit ANY entities, no matter what the solid type
#define WALKMOVE_CHECKONLY	2 // move, but don't touch triggers

// edict->movetype values
#define	MOVETYPE_NONE			0		// never moves
//#define	MOVETYPE_ANGLENOCLIP	1
//#define	MOVETYPE_ANGLECLIP		2
#define	MOVETYPE_WALK			3		// Player only - moving on the ground
#define	MOVETYPE_STEP			4		// gravity, special edge handling -- monsters use this
#define	MOVETYPE_FLY			5		// No gravity, but still collides with stuff
#define	MOVETYPE_TOSS			6		// gravity/collisions
#define	MOVETYPE_PUSH			7		// no clip to world, push and crush
#define	MOVETYPE_NOCLIP			8		// No gravity, no collisions, still do velocity/avelocity
#define	MOVETYPE_FLYMISSILE		9		// extra size to monsters
#define	MOVETYPE_BOUNCE			10		// Just like Toss, but reflect velocity when contacting surfaces
#define MOVETYPE_BOUNCEMISSILE	11		// bounce w/o gravity
#define MOVETYPE_FOLLOW			12		// track movement of aiment
#define	MOVETYPE_PUSHSTEP		13		// BSP model that needs physics/world collisions (uses nearest hull for world collision)

// edict->solid values
// NOTE: Some movetypes will cause collisions independent of SOLID_NOT/SOLID_TRIGGER when the entity moves
// SOLID only effects OTHER entities colliding with this one when they move - UGH!
#define	SOLID_NOT				0		// no interaction with other objects
#define	SOLID_TRIGGER			1		// touch on edge, but not blocking
#define	SOLID_BBOX				2		// touch on edge, block
#define	SOLID_SLIDEBOX			3		// touch on edge, but not an onground
#define	SOLID_BSP				4		// bsp clip, touch on edge, block

// edict->deadflag values
#define	DEAD_NO					0 // alive
#define	DEAD_FAKING				1 
#define	DEAD_DYING				2 // playing death animation or still falling off of a ledge waiting to hit ground
#define	DEAD_DEAD				3 // dead. lying still.
#define DEAD_RESPAWNABLE		4
#define DEAD_DISCARDBODY		5

#define	DAMAGE_NO				0
#define	DAMAGE_YES				1
#define	DAMAGE_AIM				2

// entity effects
#define	EF_BRIGHTFIELD			1	// swirling cloud of particles
#define	EF_MUZZLEFLASH 			2	// single frame ELIGHT on entity attachment 0
#define	EF_BRIGHTLIGHT 			4	// DLIGHT centered at entity origin
#define	EF_DIMLIGHT 			8	// player flashlight
#define EF_INVLIGHT				16	// get lighting from ceiling
#define EF_NOINTERP				32	// don't interpolate the next frame
#define EF_LIGHT				64	// rocket flare glow sprite
#define EF_NODRAW				128	// don't draw entity
#define EF_VIEWMODEL 			256
#define EF_SNIPERLASER			512 // sniper laser effect
#define EF_FIBERCAMERA			1024// fiber camera


// entity flags
//#define EFLAG_SLERP				1	// do studio interpolation of this entity
#define EFLAG_SLERP (1 << 0)
#define EFLAG_PAINTBALL (1 << 1)
#define EFLAG_DEADHANDS (1 << 2)
#define EFLAG_SLIDE (1 << 3)
#define EFLAG_SLIDE_RETRACT (1 << 4)
#define EFLAG_PLAYERKICK (1 << 5)
#define EFLAG_TAUNT (1 << 6)
#define EFLAG_CANCEL (1 << 7)
#define EFLAG_HURRICANE (1 << 8)
#define EFLAG_FORCEGRAB (1 << 9)
#define EFLAG_THROW (1 << 10)
#define EFLAG_PUNCH (1 << 11)
#define EFLAG_GRENADE (1 << 12)
#define EFLAG_PROTECT (1 << 13)

//
// temp entity events
//
#define	TE_BEAMPOINTS		0		// beam effect between two points
// coord coord coord (start position) 
// coord coord coord (end position) 
// short (sprite index) 
// byte (starting frame) 
// byte (frame rate in 0.1's) 
// byte (life in 0.1's) 
// byte (line width in 0.1's) 
// byte (noise amplitude in 0.01's) 
// byte,byte,byte (color)
// byte (brightness)
// byte (scroll speed in 0.1's)

#define	TE_BEAMENTPOINT		1		// beam effect between point and entity
// short (start entity) 
// coord coord coord (end position) 
// short (sprite index) 
// byte (starting frame) 
// byte (frame rate in 0.1's) 
// byte (life in 0.1's) 
// byte (line width in 0.1's) 
// byte (noise amplitude in 0.01's) 
// byte,byte,byte (color)
// byte (brightness)
// byte (scroll speed in 0.1's)

#define	TE_GUNSHOT			2		// particle effect plus ricochet sound
// coord coord coord (position) 

#define	TE_EXPLOSION		3		// additive sprite, 2 dynamic lights, flickering particles, explosion sound, move vertically 8 pps
// coord coord coord (position) 
// short (sprite index)
// byte (scale in 0.1's)
// byte (framerate)
// byte (flags)
//
// The Explosion effect has some flags to control performance/aesthetic features:
#define TE_EXPLFLAG_NONE		0	// all flags clear makes default Half-Life explosion
#define TE_EXPLFLAG_NOADDITIVE	1	// sprite will be drawn opaque (ensure that the sprite you send is a non-additive sprite)
#define TE_EXPLFLAG_NODLIGHTS	2	// do not render dynamic lights
#define TE_EXPLFLAG_NOSOUND		4	// do not play client explosion sound
#define TE_EXPLFLAG_NOPARTICLES	8	// do not draw particles


#define	TE_TAREXPLOSION		4		// Quake1 "tarbaby" explosion with sound
// coord coord coord (position) 

#define	TE_SMOKE			5		// alphablend sprite, move vertically 30 pps
// coord coord coord (position) 
// short (sprite index)
// byte (scale in 0.1's)
// byte (framerate)

#define	TE_TRACER			6		// tracer effect from point to point
// coord, coord, coord (start) 
// coord, coord, coord (end)

#define	TE_LIGHTNING		7		// TE_BEAMPOINTS with simplified parameters
// coord, coord, coord (start) 
// coord, coord, coord (end) 
// byte (life in 0.1's) 
// byte (width in 0.1's) 
// byte (amplitude in 0.01's)
// short (sprite model index)

#define	TE_BEAMENTS			8		
// short (start entity) 
// short (end entity) 
// short (sprite index) 
// byte (starting frame) 
// byte (frame rate in 0.1's) 
// byte (life in 0.1's) 
// byte (line width in 0.1's) 
// byte (noise amplitude in 0.01's) 
// byte,byte,byte (color)
// byte (brightness)
// byte (scroll speed in 0.1's)

#define	TE_SPARKS			9		// 8 random tracers with gravity, ricochet sprite
// coord coord coord (position) 

#define	TE_LAVASPLASH		10		// Quake1 lava splash
// coord coord coord (position) 

#define	TE_TELEPORT			11		// Quake1 teleport splash
// coord coord coord (position) 

#define TE_EXPLOSION2		12		// Quake1 colormaped (base palette) particle explosion with sound
// coord coord coord (position) 
// byte (starting color)
// byte (num colors)

#define TE_BSPDECAL			13		// Decal from the .BSP file 
// coord, coord, coord (x,y,z), decal position (center of texture in world)
// short (texture index of precached decal texture name)
// short (entity index)
// [optional - only included if previous short is non-zero (not the world)] short (index of model of above entity)

#define TE_IMPLOSION		14		// tracers moving toward a point
// coord, coord, coord (position)
// byte (radius)
// byte (count)
// byte (life in 0.1's) 

#define TE_SPRITETRAIL		15		// line of moving glow sprites with gravity, fadeout, and collisions
// coord, coord, coord (start) 
// coord, coord, coord (end) 
// short (sprite index)
// byte (count)
// byte (life in 0.1's) 
// byte (scale in 0.1's) 
// byte (velocity along vector in 10's)
// byte (randomness of velocity in 10's)

#define TE_BEAM				16		// obsolete

#define TE_SPRITE			17		// additive sprite, plays 1 cycle
// coord, coord, coord (position) 
// short (sprite index) 
// byte (scale in 0.1's) 
// byte (brightness)

#define TE_BEAMSPRITE		18		// A beam with a sprite at the end
// coord, coord, coord (start position) 
// coord, coord, coord (end position) 
// short (beam sprite index) 
// short (end sprite index) 

#define TE_BEAMTORUS		19		// screen aligned beam ring, expands to max radius over lifetime
// coord coord coord (center position) 
// coord coord coord (axis and radius) 
// short (sprite index) 
// byte (starting frame) 
// byte (frame rate in 0.1's) 
// byte (life in 0.1's) 
// byte (line width in 0.1's) 
// byte (noise amplitude in 0.01's) 
// byte,byte,byte (color)
// byte (brightness)
// byte (scroll speed in 0.1's)

#define TE_BEAMDISK			20		// disk that expands to max radius over lifetime
// coord coord coord (center position) 
// coord coord coord (axis and radius) 
// short (sprite index) 
// byte (starting frame) 
// byte (frame rate in 0.1's) 
// byte (life in 0.1's) 
// byte (line width in 0.1's) 
// byte (noise amplitude in 0.01's) 
// byte,byte,byte (color)
// byte (brightness)
// byte (scroll speed in 0.1's)

#define TE_BEAMCYLINDER		21		// cylinder that expands to max radius over lifetime
// coord coord coord (center position) 
// coord coord coord (axis and radius) 
// short (sprite index) 
// byte (starting frame) 
// byte (frame rate in 0.1's) 
// byte (life in 0.1's) 
// byte (line width in 0.1's) 
// byte (noise amplitude in 0.01's) 
// byte,byte,byte (color)
// byte (brightness)
// byte (scroll speed in 0.1's)

#define TE_BEAMFOLLOW		22		// create a line of decaying beam segments until entity stops moving
// short (entity:attachment to follow)
// short (sprite index)
// byte (life in 0.1's) 
// byte (line width in 0.1's) 
// byte,byte,byte (color)
// byte (brightness)

#define TE_GLOWSPRITE		23		
// coord, coord, coord (pos) short (model index) byte (scale / 10)

#define TE_BEAMRING			24		// connect a beam ring to two entities
// short (start entity) 
// short (end entity) 
// short (sprite index) 
// byte (starting frame) 
// byte (frame rate in 0.1's) 
// byte (life in 0.1's) 
// byte (line width in 0.1's) 
// byte (noise amplitude in 0.01's) 
// byte,byte,byte (color)
// byte (brightness)
// byte (scroll speed in 0.1's)

#define TE_STREAK_SPLASH	25		// oriented shower of tracers
// coord coord coord (start position) 
// coord coord coord (direction vector) 
// byte (color)
// short (count)
// short (base speed)
// short (ramdon velocity)

#define TE_BEAMHOSE			26		// obsolete

#define TE_DLIGHT			27		// dynamic light, effect world, minor entity effect
// coord, coord, coord (pos) 
// byte (radius in 10's) 
// byte byte byte (color)
// byte (brightness)
// byte (life in 10's)
// byte (decay rate in 10's)

#define TE_ELIGHT			28		// point entity light, no world effect
// short (entity:attachment to follow)
// coord coord coord (initial position) 
// coord (radius)
// byte byte byte (color)
// byte (life in 0.1's)
// coord (decay rate)

#define TE_TEXTMESSAGE		29
// short 1.2.13 x (-1 = center)
// short 1.2.13 y (-1 = center)
// byte Effect 0 = fade in/fade out
			// 1 is flickery credits
			// 2 is write out (training room)

// 4 bytes r,g,b,a color1	(text color)
// 4 bytes r,g,b,a color2	(effect color)
// ushort 8.8 fadein time
// ushort 8.8  fadeout time
// ushort 8.8 hold time
// optional ushort 8.8 fxtime	(time the highlight lags behing the leading text in effect 2)
// string text message		(512 chars max sz string)
#define TE_LINE				30
// coord, coord, coord		startpos
// coord, coord, coord		endpos
// short life in 0.1 s
// 3 bytes r, g, b

#define TE_BOX				31
// coord, coord, coord		boxmins
// coord, coord, coord		boxmaxs
// short life in 0.1 s
// 3 bytes r, g, b

#define TE_KILLBEAM			99		// kill all beams attached to entity
// short (entity)

#define TE_LARGEFUNNEL		100
// coord coord coord (funnel position)
// short (sprite index) 
// short (flags) 

#define	TE_BLOODSTREAM		101		// particle spray
// coord coord coord (start position)
// coord coord coord (spray vector)
// byte (color)
// byte (speed)

#define	TE_SHOWLINE			102		// line of particles every 5 units, dies in 30 seconds
// coord coord coord (start position)
// coord coord coord (end position)

#define TE_BLOOD			103		// particle spray
// coord coord coord (start position)
// coord coord coord (spray vector)
// byte (color)
// byte (speed)

#define TE_DECAL			104		// Decal applied to a brush entity (not the world)
// coord, coord, coord (x,y,z), decal position (center of texture in world)
// byte (texture index of precached decal texture name)
// short (entity index)

#define TE_FIZZ				105		// create alpha sprites inside of entity, float upwards
// short (entity)
// short (sprite index)
// byte (density)

#define TE_MODEL			106		// create a moving model that bounces and makes a sound when it hits
// coord, coord, coord (position) 
// coord, coord, coord (velocity)
// angle (initial yaw)
// short (model index)
// byte (bounce sound type)
// byte (life in 0.1's)

#define TE_EXPLODEMODEL		107		// spherical shower of models, picks from set
// coord, coord, coord (origin)
// coord (velocity)
// short (model index)
// short (count)
// byte (life in 0.1's)

#define TE_BREAKMODEL		108		// box of models or sprites
// coord, coord, coord (position)
// coord, coord, coord (size)
// coord, coord, coord (velocity)
// byte (random velocity in 10's)
// short (sprite or model index)
// byte (count)
// byte (life in 0.1 secs)
// byte (flags)

#define TE_GUNSHOTDECAL		109		// decal and ricochet sound
// coord, coord, coord (position)
// short (entity index???)
// byte (decal???)

#define TE_SPRITE_SPRAY		110		// spay of alpha sprites
// coord, coord, coord (position)
// coord, coord, coord (velocity)
// short (sprite index)
// byte (count)
// byte (speed)
// byte (noise)

#define TE_ARMOR_RICOCHET	111		// quick spark sprite, client ricochet sound. 
// coord, coord, coord (position)
// byte (scale in 0.1's)

#define TE_PLAYERDECAL		112		// ???
// byte (playerindex)
// coord, coord, coord (position)
// short (entity???)
// byte (decal number???)
// [optional] short (model index???)

#define TE_BUBBLES			113		// create alpha sprites inside of box, float upwards
// coord, coord, coord (min start position)
// coord, coord, coord (max start position)
// coord (float height)
// short (model index)
// byte (count)
// coord (speed)

#define TE_BUBBLETRAIL		114		// create alpha sprites along a line, float upwards
// coord, coord, coord (min start position)
// coord, coord, coord (max start position)
// coord (float height)
// short (model index)
// byte (count)
// coord (speed)

#define TE_BLOODSPRITE		115		// spray of opaque sprite1's that fall, single sprite2 for 1..2 secs (this is a high-priority tent)
// coord, coord, coord (position)
// short (sprite1 index)
// short (sprite2 index)
// byte (color)
// byte (scale)

#define TE_WORLDDECAL		116		// Decal applied to the world brush
// coord, coord, coord (x,y,z), decal position (center of texture in world)
// byte (texture index of precached decal texture name)

#define TE_WORLDDECALHIGH	117		// Decal (with texture index > 256) applied to world brush
// coord, coord, coord (x,y,z), decal position (center of texture in world)
// byte (texture index of precached decal texture name - 256)

#define TE_DECALHIGH		118		// Same as TE_DECAL, but the texture index was greater than 256
// coord, coord, coord (x,y,z), decal position (center of texture in world)
// byte (texture index of precached decal texture name - 256)
// short (entity index)

#define TE_PROJECTILE		119		// Makes a projectile (like a nail) (this is a high-priority tent)
// coord, coord, coord (position)
// coord, coord, coord (velocity)
// short (modelindex)
// byte (life)
// byte (owner)  projectile won't collide with owner (if owner == 0, projectile will hit any client).

#define TE_SPRAY			120		// Throws a shower of sprites or models
// coord, coord, coord (position)
// coord, coord, coord (direction)
// short (modelindex)
// byte (count)
// byte (speed)
// byte (noise)
// byte (rendermode)

#define TE_PLAYERSPRITES	121		// sprites emit from a player's bounding box (ONLY use for players!)
// byte (playernum)
// short (sprite modelindex)
// byte (count)
// byte (variance) (0 = no variance in size) (10 = 10% variance in size)

#define TE_PARTICLEBURST	122		// very similar to lavasplash.
// coord (origin)
// short (radius)
// byte (particle color)
// byte (duration * 10) (will be randomized a bit)

#define TE_FIREFIELD			123		// makes a field of fire.
// coord (origin)
// short (radius) (fire is made in a square around origin. -radius, -radius to radius, radius)
// short (modelindex)
// byte (count)
// byte (flags)
// byte (duration (in seconds) * 10) (will be randomized a bit)
//
// to keep network traffic low, this message has associated flags that fit into a byte:
#define TEFIRE_FLAG_ALLFLOAT	1 // all sprites will drift upwards as they animate
#define TEFIRE_FLAG_SOMEFLOAT	2 // some of the sprites will drift upwards. (50% chance)
#define TEFIRE_FLAG_LOOP		4 // if set, sprite plays at 15 fps, otherwise plays at whatever rate stretches the animation over the sprite's duration.
#define TEFIRE_FLAG_ALPHA		8 // if set, sprite is rendered alpha blended at 50% else, opaque
#define TEFIRE_FLAG_PLANAR		16 // if set, all fire sprites have same initial Z instead of randomly filling a cube. 
#define TEFIRE_FLAG_ADDITIVE	32 // if set, sprite is rendered non-opaque with additive

#define TE_PLAYERATTACHMENT			124 // attaches a TENT to a player (this is a high-priority tent)
// byte (entity index of player)
// coord (vertical offset) ( attachment origin.z = player origin.z + vertical offset )
// short (model index)
// short (life * 10 );

#define TE_KILLPLAYERATTACHMENTS	125 // will expire all TENTS attached to a player.
// byte (entity index of player)

#define TE_MULTIGUNSHOT				126 // much more compact shotgun message
// This message is used to make a client approximate a 'spray' of gunfire.
// Any weapon that fires more than one bullet per frame and fires in a bit of a spread is
// a good candidate for MULTIGUNSHOT use. (shotguns)
//
// NOTE: This effect makes the client do traces for each bullet, these client traces ignore
//		 entities that have studio models.Traces are 4096 long.
//
// coord (origin)
// coord (origin)
// coord (origin)
// coord (direction)
// coord (direction)
// coord (direction)
// coord (x noise * 100)
// coord (y noise * 100)
// byte (count)
// byte (bullethole decal texture index)

#define TE_USERTRACER				127 // larger message than the standard tracer, but allows some customization.
// coord (origin)
// coord (origin)
// coord (origin)
// coord (velocity)
// coord (velocity)
// coord (velocity)
// byte ( life * 10 )
// byte ( color ) this is an index into an array of color vectors in the engine. (0 - )
// byte ( length * 10 )



#define	MSG_BROADCAST		0		// unreliable to all
#define	MSG_ONE				1		// reliable to one (msg_entity)
#define	MSG_ALL				2		// reliable to all
#define	MSG_INIT			3		// write to the init string
#define MSG_PVS				4		// Ents in PVS of org
#define MSG_PAS				5		// Ents in PAS of org
#define MSG_PVS_R			6		// Reliable to PVS
#define MSG_PAS_R			7		// Reliable to PAS
#define MSG_ONE_UNRELIABLE	8		// Send to one client, but don't put in reliable stream, put in unreliable datagram ( could be dropped )
#define	MSG_SPEC			9		// Sends to all spectator proxies

// contents of a spot in the world
#define	CONTENTS_EMPTY		-1
#define	CONTENTS_SOLID		-2
#define	CONTENTS_WATER		-3
#define	CONTENTS_SLIME		-4
#define	CONTENTS_LAVA		-5
#define	CONTENTS_SKY		-6
/* These additional contents constants are defined in bspfile.h
#define	CONTENTS_ORIGIN		-7		// removed at csg time
#define	CONTENTS_CLIP		-8		// changed to contents_solid
#define	CONTENTS_CURRENT_0		-9
#define	CONTENTS_CURRENT_90		-10
#define	CONTENTS_CURRENT_180	-11
#define	CONTENTS_CURRENT_270	-12
#define	CONTENTS_CURRENT_UP		-13
#define	CONTENTS_CURRENT_DOWN	-14

#define CONTENTS_TRANSLUCENT	-15
*/
#define	CONTENTS_LADDER				-16

#define	CONTENT_FLYFIELD			-17
#define	CONTENT_GRAVITY_FLYFIELD	-18
#define	CONTENT_FOG					-19

#define CONTENT_EMPTY	-1
#define CONTENT_SOLID	-2
#define	CONTENT_WATER	-3
#define CONTENT_SLIME	-4
#define CONTENT_LAVA	-5
#define CONTENT_SKY		-6

// channels
#define CHAN_AUTO			0
#define CHAN_WEAPON			1
#define	CHAN_VOICE			2
#define CHAN_ITEM			3
#define	CHAN_BODY			4
#define CHAN_STREAM			5			// allocate stream channel from the static or dynamic area
#define CHAN_STATIC			6			// allocate channel from the static area 
#define CHAN_NETWORKVOICE_BASE	7		// voice data coming across the network
#define CHAN_NETWORKVOICE_END	500		// network voice data reserves slots (CHAN_NETWORKVOICE_BASE through CHAN_NETWORKVOICE_END).
#define CHAN_BOT			501			// channel used for bot chatter.

// attenuation values
#define ATTN_NONE		0
#define	ATTN_NORM		(float)0.8
#define ATTN_IDLE		(float)2
#define ATTN_STATIC		(float)1.25 

// pitch values
#define	PITCH_NORM		100			// non-pitch shifted
#define PITCH_LOW		95			// other values are possible - 0-255, where 255 is very high
#define PITCH_HIGH		120

// volume values
#define VOL_NORM		1.0

// plats
#define	PLAT_LOW_TRIGGER	1

// Trains
#define	SF_TRAIN_WAIT_RETRIGGER	1
#define SF_TRAIN_START_ON		4		// Train is initially moving
#define SF_TRAIN_PASSABLE		8		// Train is not solid -- used to make water trains

// buttons
#ifndef IN_BUTTONS_H
#include "in_buttons.h"
#endif

// Break Model Defines

#define BREAK_TYPEMASK	0x4F
#define BREAK_GLASS		0x01
#define BREAK_METAL		0x02
#define BREAK_FLESH		0x04
#define BREAK_WOOD		0x08

#define BREAK_SMOKE		0x10
#define BREAK_TRANS		0x20
#define BREAK_CONCRETE	0x40
#define BREAK_2			0x80

// Colliding temp entity sounds

#define BOUNCE_GLASS	BREAK_GLASS
#define	BOUNCE_METAL	BREAK_METAL
#define BOUNCE_FLESH	BREAK_FLESH
#define BOUNCE_WOOD		BREAK_WOOD
#define BOUNCE_SHRAP	0x10
#define BOUNCE_SHELL	0x20
#define	BOUNCE_CONCRETE BREAK_CONCRETE
#define BOUNCE_SHOTSHELL 0x80

// Temp entity bounce sound types
#define TE_BOUNCE_NULL		0
#define TE_BOUNCE_SHELL		1
#define TE_BOUNCE_SHOTSHELL	2

// Rendering constants
enum 
{	
	kRenderNormal,			// src
	kRenderTransColor,		// c*a+dest*(1-a)
	kRenderTransTexture,	// src*a+dest*(1-a)
	kRenderGlow,			// src*a+dest -- No Z buffer checks
	kRenderTransAlpha,		// src*srca+dest*(1-srca)
	kRenderTransAdd,		// src*a+dest
};

enum 
{	
	kRenderFxNone = 0, 
	kRenderFxPulseSlow, 
	kRenderFxPulseFast, 
	kRenderFxPulseSlowWide, 
	kRenderFxPulseFastWide, 
	kRenderFxFadeSlow, 
	kRenderFxFadeFast, 
	kRenderFxSolidSlow, 
	kRenderFxSolidFast, 	   
	kRenderFxStrobeSlow, 
	kRenderFxStrobeFast, 
	kRenderFxStrobeFaster, 
	kRenderFxFlickerSlow, 
	kRenderFxFlickerFast,
	kRenderFxNoDissipation,
	kRenderFxDistort,			// Distort/scale/translate flicker
	kRenderFxHologram,			// kRenderFxDistort + distance fade
	kRenderFxDeadPlayer,		// kRenderAmt is the player index
	kRenderFxExplode,			// Scale up really big!
	kRenderFxGlowShell,			// Glowing Shell
	kRenderFxClampMinScale,		// Keep this sprite from getting very small (SPRITES only!)
	kRenderFxLightMultiplier,   //CTM !!!CZERO added to tell the studiorender that the value in iuser2 is a lightmultiplier
};


typedef unsigned int	func_t;
typedef unsigned int	string_t;

typedef unsigned char 		byte;
typedef unsigned short 		word;
#define _DEF_BYTE_

#undef true
#undef false

#if !defined(__cplusplus) && (!defined(__STDC_VERSION__) || __STDC_VERSION__ <= 201710L)
typedef enum {false, true}	qboolean;
#else
typedef int qboolean;
#endif

typedef struct
{
	byte r, g, b;
} color24;

typedef struct
{
	unsigned r, g, b, a;
} colorVec;

#ifdef _WIN32
#pragma pack(push,2)
#endif

typedef struct
{
	unsigned short r, g, b, a;
} PackedColorVec;

#ifdef _WIN32
#pragma pack(pop)
#endif
typedef struct link_s
{
	struct link_s	*prev, *next;
} link_t;

typedef struct edict_s edict_t;

typedef struct
{
	vec3_t	normal;
	float	dist;
} plane_t;

typedef struct
{
	qboolean	allsolid;	// if true, plane is not valid
	qboolean	startsolid;	// if true, the initial point was in a solid area
	qboolean	inopen, inwater;
	float	fraction;		// time completed, 1.0 = didn't hit anything
	vec3_t	endpos;			// final position
	plane_t	plane;			// surface normal at impact
	edict_t	*ent;			// entity the surface is on
	int		hitgroup;		// 0 == generic, non zero is specific body part
} trace_t;

#define ACROBATICS_SELACO_SLIDE 0
#define ACROBATICS_ROLL_RIGHT 1
#define ACROBATICS_ROLL_LEFT 2
#define ACROBATICS_FLIP_BACK 3
#define ACROBATICS_FLIP_FRONT 4
#define ACROBATICS_HURRICANE_KICK 5
#define ACROBATICS_WALLCLIMB 6

#define MUTATOR_CHAOS 1
#define MUTATOR_999 2
#define MUTATOR_AMIDEAD 3
#define MUTATOR_AMMOREGEN 4
#define MUTATOR_ASTRONAUT 5
#define MUTATOR_AUTOAIM 6
#define MUTATOR_AUTORUN 7
#define MUTATOR_BACKWARDS 8
#define MUTATOR_BARRELS 9
#define MUTATOR_BERSERKER 10
#define MUTATOR_BIGFOOT 11
#define MUTATOR_BIGHEAD 12
#define MUTATOR_BLUR 13
#define MUTATOR_BUSTERS 14
#define MUTATOR_CANTAIM 15
#define MUTATOR_CHUMXPLODE 16
#define MUTATOR_CLOSEUP 17
#define MUTATOR_COOLFLESH 18
#define MUTATOR_COWBOY 19
#define MUTATOR_CRATE 20
#define MUTATOR_CREDITS 21
#define MUTATOR_DEALTER 22
#define MUTATOR_DISCOMODE 23
#define MUTATOR_DONTSHOOT 24
#define MUTATOR_DRUNK 25
#define MUTATOR_DUCKED 26
#define MUTATOR_EXPCROWBAR 27
#define MUTATOR_EXPLODER 28
#define MUTATOR_EXPLOSIVEAI 29
#define MUTATOR_FADETOBLACK 30
#define MUTATOR_FASTANIMATION 31
#define MUTATOR_FASTWEAPONS 32
#define MUTATOR_FIREBULLETS 33
#define MUTATOR_FIRESTARTER 34
#define MUTATOR_FLOORISLAVA 35
#define MUTATOR_FLY 36
#define MUTATOR_FOG 37
#define MUTATOR_FRAGSWAP 38
#define MUTATOR_GODMODE 39
#define MUTATOR_GOLDENEYE 40
#define MUTATOR_GOLDENGUNS 41
#define MUTATOR_GRENADES 42
#define MUTATOR_HALFLIFE 43
#define MUTATOR_HEADSHOT 44
#define MUTATOR_HEAVY 45
#define MUTATOR_HITSTUN 46
#define MUTATOR_ICE 47
#define MUTATOR_INFINITEAMMO 48
#define MUTATOR_INSTAGIB 49
#define MUTATOR_INVERSE 50
#define MUTATOR_INVISIBLE 51
#define MUTATOR_ITEMSEXPLODE 52
#define MUTATOR_JACK 53
#define MUTATOR_JEEPATHON 54
#define MUTATOR_JOPE 55
#define MUTATOR_LIGHTSOUT 56
#define MUTATOR_LINEMODE 57
#define MUTATOR_LOOPBACK 58
#define MUTATOR_MARSHMELLO 59
#define MUTATOR_MAXPACK 60
#define MUTATOR_MCCLANE 61
#define MUTATOR_MEGASPEED 62
#define MUTATOR_MINIME 63
#define MUTATOR_MIRROR 64
#define MUTATOR_MYFAVTEXTURE 65
#define MUTATOR_NAPKIN 66
#define MUTATOR_NEGATIVEPI 67
#define MUTATOR_NELLIASCHOICE 68
#define MUTATOR_NOBACKGROUNDS 69
#define MUTATOR_NOCLIP 70
#define MUTATOR_NODUCK 71
#define MUTATOR_NOHUD 72
#define MUTATOR_NOJUMP 73
#define MUTATOR_NOMOUSE 74
#define MUTATOR_NORADAR 75
#define MUTATOR_NORELOAD 76
#define MUTATOR_NOTIFY 77
#define MUTATOR_NOTTHEBEES 78
#define MUTATOR_OLDTIME 79
#define MUTATOR_PACIFIST 80
#define MUTATOR_PAINTBALL 81
#define MUTATOR_PAPER 82
#define MUTATOR_PINBALL 83
#define MUTATOR_PIRATEHAT 84
#define MUTATOR_PLANTED 85
#define MUTATOR_PLUMBER 86
#define MUTATOR_POGO 87
#define MUTATOR_PORTAL 88
#define MUTATOR_PREDATOR 89
#define MUTATOR_PUMPKIN 90
#define MUTATOR_PUSHY 91
#define MUTATOR_RAILGUNS 92
#define MUTATOR_RANDOMWEAPON 93
#define MUTATOR_RATS 94
#define MUTATOR_REGEN 95
#define MUTATOR_REVIVE 96
#define MUTATOR_RICOCHET 97
#define MUTATOR_ROCKETBEES 98
#define MUTATOR_ROCKETCROWBAR 99
#define MUTATOR_ROCKETENEMIES 100
#define MUTATOR_ROCKETJUMP 101
#define MUTATOR_ROCKETS 102
#define MUTATOR_SANIC 103
#define MUTATOR_SANTAHAT 104
#define MUTATOR_SILDENAFIL 105
#define MUTATOR_SKYHOOK 106
#define MUTATOR_SLEEPY 107
#define MUTATOR_SLIDE 108
#define MUTATOR_SLOWBULLETS 109
#define MUTATOR_SLOWMO 110
#define MUTATOR_SLOWWEAPONS 111
#define MUTATOR_SNARKBAR 112
#define MUTATOR_SNOWBALL 113
#define MUTATOR_SPEEDUP 114
#define MUTATOR_STAHP 115
#define MUTATOR_STOMPONHEAD 116
#define MUTATOR_SUPERJUMP 117
#define MUTATOR_THIRDPERSON 118
#define MUTATOR_THREE 119
#define MUTATOR_TINNITUS 120
#define MUTATOR_TOILET 121
#define MUTATOR_TOPSYTURVY 122
#define MUTATOR_TRIPLEBANG 123
#define MUTATOR_TURRETS 124
#define MUTATOR_UPSIDEDOWN 125
#define MUTATOR_VAMPIRE 126
#define MUTATOR_VESTED 127
#define MUTATOR_VICTOR 128
#define MUTATOR_VIRTUALBOY 129
#define MUTATOR_VOLATILE 130
#define MUTATOR_VVVVVV 131
#define MUTATOR_WATERHURT 132
#define MUTATOR_WEAKENEMIES 133
#define MUTATOR_XRAY 134

#define MAX_MUTATORS_CL	(MUTATOR_XRAY + 1) // MUTATOR_XRAY + RANDOM

// Mutator vote IDs ("vote N") past the real mutators 1..MUTATOR_XRAY. Shared by
// the server tally and the client panel. Synthetic slots, not in g_szMutators[].
#define MUTATOR_VOTE_RANDOM		(MAX_MUTATORS_CL)		// server picks a real mutator
#define MUTATOR_VOTE_INSTANT	(MAX_MUTATORS_CL + 1)	// toggles sv_instantmutators
#define MUTATOR_VOTE_CLEAR		(MAX_MUTATORS_CL + 2)	// "No mutators, please."; wins ties
#define MUTATOR_VOTE_SLOTS		(MUTATOR_VOTE_CLEAR)	// vote IDs 1..MUTATOR_VOTE_SLOTS

#define GAME_FFA 0
#define GAME_ARENA 1
#define GAME_LMS 2
#define GAME_BUSTERS 3
#define GAME_CHILLDEMIC 4
#define GAME_COLDSKULL 5
#define GAME_COLDSPOT 6
#define GAME_CTC 7
#define GAME_CTF 8
#define GAME_GUNGAME 9
#define GAME_HORDE 10
#define GAME_INSTAGIB 11
#define GAME_ICEMAN 12
#define GAME_KTS 13
#define GAME_LOOT 14
#define GAME_PROPHUNT 15
#define GAME_SHIDDEN 16
#define GAME_SNOWBALL 17
#define GAME_TEAMPLAY 18

#define TEAM_SKELETONS RADAR_VIRUS
#define TEAM_HUNTERS 0
#define TEAM_PROPS 1
#define PROP_BODY_MAX 70   // body indices 1..51 render via w_weapons.mdl, 52..70 via w_ammo.mdl

// Prop +use morph (see ai/prophunt_gamerules.md).  A prop within USE radius of
// a w_weapons.mdl / w_ammo.mdl entity and pressing +use morphs onto that item:
// the item is hidden (EF_NODRAW + SOLID_NOT) and the prop's fuser4 is set to
// the body slot that matches the item's pev->body.  Walking outside the HOLD
// radius for GRACE seconds restores the item; returning before then cancels
// the timer.
#define PROP_ANCHOR_USE_RADIUS   80.0f
#define PROP_ANCHOR_HOLD_RADIUS  128.0f
#define PROP_ANCHOR_GRACE        2.0f

#define TOTAL_GAME_MODES GAME_TEAMPLAY

#define CLIENT_SOUND_PREPAREFORBATTLE 1
#define CLIENT_SOUND_OUTSTANDING 2
#define CLIENT_SOUND_HULIMATING_DEAFEAT 3
#define CLIENT_SOUND_MASSACRE 4
#define CLIENT_SOUND_KILLINGMACHINE 5
#define CLIENT_SOUND_PICKUPYOURWEAPON 6
#define CLIENT_SOUND_LMS 7
#define CLIENT_SOUND_PREPARETOFIGHT 8
#define CLIENT_SOUND_TAKENLEAD 9
#define CLIENT_SOUND_TIEDLEAD 10
#define CLIENT_SOUND_LOSTLEAD 11
#define CLIENT_SOUND_WHICKEDSICK 12
#define CLIENT_SOUND_UNSTOPPABLE 13
#define CLIENT_SOUND_MANIAC 14
#define CLIENT_SOUND_IMPRESSIVE 15
#define CLIENT_SOUND_EXCELLENT 16
#define CLIENT_SOUND_BULLSEYE 17
#define CLIENT_SOUND_HEADSHOT 18
#define CLIENT_SOUND_FIRSTBLOOD 19
#define CLIENT_SOUND_VOTEGAME 20
#define CLIENT_SOUND_VOTEMAP 21
#define CLIENT_SOUND_GREATJOB 22
#define CLIENT_SOUND_VOTESTARTED 23
#define CLIENT_SOUND_VOTEMUTATOR 24
#define CLIENT_SOUND_CTF_TAKEN 25
#define CLIENT_SOUND_CTF_CAPTURE 26
#define CLIENT_SOUND_WAVE_BEGINS 27
#define CLIENT_SOUND_WAVE_ENDED 28
#define CLIENT_SOUND_GOGOGO 29
#define CLIENT_SOUND_FIVE 30
#define CLIENT_SOUND_FOUR 31
#define CLIENT_SOUND_THREE 32
#define CLIENT_SOUND_ROUND_OVER 33
#define CLIENT_SOUND_CHICKEN 34
#define CLIENT_SOUND_LEVEL_UP 35
#define CLIENT_SOUND_SIREN 36
#define CLIENT_SOUND_EBELL 37
#define CLIENT_SOUND_NOPE 38
#define CLIENT_SOUND_SOCCER 39
#define CLIENT_SOUND_GOL 40
#define CLIENT_SOUND_AIRHORN 41
#define CLIENT_SOUND_CLAPPING 42
#define CLIENT_SOUND_VOTEGAMEOPTIONS 43

#define SKIN_NORMAL 0
#define SKIN_INVERSE 1
#define SKIN_ICE 2
#define SKIN_EDITION 3
#define SKIN_SILVER 4
#define SKIN_GOLD 5
#define SKIN_MUTATOR 99

#define SLEEVE_ORANGE 0
#define SLEEVE_BLUE 1
#define SLEEVE_RED 2
#define SLEEVE_YELLOW 3
#define SLEEVE_GREEN 4

#define TXT_CHANNEL_RUNE_TITLE		6
#define TXT_CHANNEL_RUNE_DESC		7
#define TXT_CHANNEL_WEAPON_TITLE	8
#define TXT_CHANNEL_GAME_TITLE		9
#define TXT_CHANNEL_MUTATOR_TITLE	10
#define TXT_CHANNEL_GAME_INFO		11
#define TXT_CHANNEL_TAUNT			12

#define RADAR_TEAM_BLUE		0
#define RADAR_TEAM_RED		1
#define RADAR_TEAM_YELLOW	2
#define RADAR_TEAM_GREEN	3
#define RADAR_VIRUS			4
#define RADAR_COLD_SPOT		5
#define RADAR_CHUMTOAD		6
#define RADAR_BUSTER		7
#define RADAR_HORDE			8
#define RADAR_JESUS			9
#define RADAR_FLAG_BLUE		10
#define RADAR_FLAG_RED		11
#define RADAR_BASE_BLUE		12
#define RADAR_BASE_RED		13
#define RADAR_ARENA_RED		14
#define RADAR_ARENA_BLUE	15
#define RADAR_LOOT			16
#define RADAR_SNOWBALL		17

#endif

