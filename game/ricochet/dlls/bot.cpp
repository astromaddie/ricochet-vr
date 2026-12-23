/*
Bots for Ricochet, inside the game library. What they do comes from Ricobot, which
carries this licence:

Ricobot (C) Copyright 2004, Wei Mingzhi
All rights reserved.

Redistribution and use in source and binary forms with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice,
this list of conditions and the following disclaimer. 

2. Redistributions in binary form must reproduce the above copyright notice,
this list of conditions and the following disclaimer in the documentation
and/or other materials provided with the distribution. 

3. Neither the name of this project nor the names of its contributors may be
used to endorse or promote products derived from this software without
specific prior written permission.

THIS SOFTWARE IS PROVIDED BY WEI MINGZHI "AS IS" AND ANY EXPRESS OR IMPLIED
WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
EVENT SHALL THE CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

//
// Ricobot wrapped the game library from outside and kept its own copies of the
// engine's tables. Here the bots are part of the game, so they can ask the player
// class directly, and they turn and think by the clock instead of by the frame.
//
// bot_quota is how many bots to keep in the match, and survives map changes.
// bot_skill runs from 1 (easy) to 5 (hard). "bot add [name]" and "bot kick" on the
// server console do one at a time.
//

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "client.h"
#include "bot.h"

#include "discwar.h"
#include "disc_arena.h"

#define BOT_TURN_SPEED		600.0f		// degrees a second
#define BOT_SAME_LEVEL		72.0f		// discs fly level, so only these can be hit
#define BOT_SIGHT			2500.0f
#define BOT_DECAP_RANGE		128.0f
#define BOT_PAD_RANGE		240.0f
#define MAX_BOTS			32

static cvar_t bot_quota = { "bot_quota", "3", FCVAR_SERVER | FCVAR_ARCHIVE };
static cvar_t bot_skill = { "bot_skill", "3", FCVAR_SERVER | FCVAR_ARCHIVE };
static cvar_t bot_dontshoot = { "bot_dontshoot", "0", FCVAR_SERVER };

typedef struct
{
	bool	used;
	EHANDLE	enemy;
	float	yaw, pitch;			// where it's turning to
	float	aimError;
	float	nextAimError;
	float	msec;				// time not yet given to the move code
	Vector	target;				// the pad it's walking to
	bool	hasTarget;
	float	targetTime;
} bot_t;

static bot_t s_bots[ MAX_BOTS + 1 ];	// by player number
static float s_flNextJoin;

static const char *s_names[] =
{
	"Bounce", "Carom", "Deflect", "Orbit", "Rebound", "Skim", "Tangent", "Vector",
	"Banks", "Discus", "Glide", "Halo", "Ringer", "Slipstream", "Topspin", "Wobble",
};

extern DLL_GLOBAL BOOL g_fGameOver;

static int CountBots( void )
{
	int count = 0;
	for ( int i = 1; i <= gpGlobals->maxClients && i <= MAX_BOTS; i++ )
		count += s_bots[i].used;
	return count;
}

static const char *PickName( void )
{
	int first = RANDOM_LONG( 0, ARRAYSIZE( s_names ) - 1 );

	for ( int n = 0; n < (int)ARRAYSIZE( s_names ); n++ )
	{
		const char *name = s_names[ ( first + n ) % ARRAYSIZE( s_names ) ];
		bool taken = false;

		for ( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBaseEntity *player = UTIL_PlayerByIndex( i );
			if ( player && FStrEq( STRING( player->pev->netname ), name ) )
				taken = true;
		}
		if ( !taken )
			return name;
	}
	return "Bot";
}

static bool AddBot( const char *name )
{
	char reject[ 128 ] = "";
	char used[ 32 ];

	strncpy( used, name && *name ? name : PickName(), sizeof( used ) - 1 );
	used[ sizeof( used ) - 1 ] = 0;

	edict_t *ent = (*g_engfuncs.pfnCreateFakeClient)( used );
	if ( FNullEnt( ent ) )
	{
		ALERT( at_console, "No room for another bot\n" );
		return false;
	}

	int index = ENTINDEX( ent );
	if ( index < 1 || index > MAX_BOTS )
		return false;

	if ( ent->pvPrivateData )
		FREE_PRIVATE( ent );
	ent->pvPrivateData = NULL;
	ent->v.frags = 0;

	s_bots[ index ] = bot_t();
	s_bots[ index ].used = true;

	ClientConnect( ent, used, "127.0.0.1", reject );
	ClientPutInServer( ent );
	ent->v.flags |= FL_FAKECLIENT;
	return true;
}

static void KickBot( void )
{
	for ( int i = min( gpGlobals->maxClients, MAX_BOTS ); i >= 1; i-- )
	{
		if ( !s_bots[i].used )
			continue;
		SERVER_COMMAND( UTIL_VarArgs( "kick #%d\n", GETPLAYERUSERID( INDEXENT( i ) ) ) );
		s_bots[i].used = false;
		return;
	}
}

static void BotCommand( void )
{
	const char *what = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "";

	if ( FStrEq( what, "add" ) )
	{
		if ( AddBot( CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : NULL ) && CountBots() > bot_quota.value )
			CVAR_SET_FLOAT( "bot_quota", CountBots() );
	}
	else if ( FStrEq( what, "kick" ) )
	{
		CVAR_SET_FLOAT( "bot_quota", max( 0, CountBots() - 1 ) );
		KickBot();
	}
	else
		ALERT( at_console, "bot add [name] | bot kick. bot_quota sets how many to keep.\n" );
}

void Bot_Init( void )
{
	CVAR_REGISTER( &bot_quota );
	CVAR_REGISTER( &bot_skill );
	CVAR_REGISTER( &bot_dontshoot );
	g_engfuncs.pfnAddServerCommand( "bot", BotCommand );
}

// The engine drops fake clients when the map changes, and the clock starts again.
void Bot_ServerActivate( void )
{
	memset( (void *)s_bots, 0, sizeof( s_bots ) );
	s_flNextJoin = gpGlobals->time + 2.0f;
}

void Bot_Disconnected( edict_t *ent )
{
	int index = ENTINDEX( ent );
	if ( index >= 1 && index <= MAX_BOTS )
		s_bots[ index ].used = false;
}

//
// What a bot does
//

static float TurnTowards( float current, float ideal, float most )
{
	float turn = UTIL_AngleDiff( ideal, current );
	turn = turn > most ? most : turn < -most ? -most : turn;
	return UTIL_AngleMod( current + turn );
}

// Would walking there in a straight line step off the platform? From POD-Bot, by way
// of Ricobot.
static bool DeadlyDrop( CBasePlayer *self, const Vector &to )
{
	TraceResult tr;
	Vector at = self->pev->origin;
	Vector step = ( to - at );
	float distance = step.Length2D();

	step.z = 0;
	step = step.Normalize() * 16;

	UTIL_TraceHull( at, at - Vector( 0, 0, 1000 ), ignore_monsters, head_hull, self->edict(), &tr );
	float last = min( tr.flFraction, 0.036f ) * 1000;

	for ( ; distance > 16; distance -= 16 )
	{
		at = at + step;
		UTIL_TraceHull( at, at - Vector( 0, 0, 1000 ), ignore_monsters, head_hull, self->edict(), &tr );
		if ( tr.fStartSolid )
			return false;

		float height = tr.flFraction * 1000;
		if ( last < height - 100 )
			return true;
		last = height;
	}
	return false;
}

static bool CanHit( CBasePlayer *self, CBaseEntity *other )
{
	return other && other != self && other->IsPlayer() && other->IsAlive() &&
		other->pev->playerclass == 0 &&							// not in the queue
		!( (CBasePlayer *)other )->IsObserver() &&
		other->pev->groupinfo == self->pev->groupinfo &&		// in the same arena
		other->pev->team != self->pev->team &&
		fabs( other->pev->origin.z - self->pev->origin.z ) < BOT_SAME_LEVEL &&
		self->FInViewCone( other ) && self->FVisible( other );
}

static CBaseEntity *FindEnemy( CBasePlayer *self, bot_t *bot )
{
	if ( CanHit( self, bot->enemy ) )
		return bot->enemy;

	CBaseEntity *nearest = NULL;
	float range = BOT_SIGHT;

	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBaseEntity *other = UTIL_PlayerByIndex( i );
		if ( !CanHit( self, other ) )
			continue;

		float distance = ( other->pev->origin - self->pev->origin ).Length();
		if ( distance < range )
		{
			range = distance;
			nearest = other;
		}
	}
	return nearest;
}

static int Shoot( CBasePlayer *self, CBaseEntity *enemy, int skill )
{
	Vector to = enemy->pev->origin - self->pev->origin;

	UTIL_MakeVectors( Vector( 0, self->pev->v_angle.y, 0 ) );
	if ( DotProduct( gpGlobals->v_forward.Make2D(), to.Make2D().Normalize() ) <= 0.9f )
		return 0;

	int discs = self->AmmoInventory( self->GetAmmoIndex( "disc" ) );
	if ( to.Length() < BOT_DECAP_RANGE && discs >= 3 && !self->HasPowerup( POW_HARD ) &&
		RANDOM_LONG( 1, 100 ) < skill * 20 )
		return IN_ATTACK2;

	return IN_ATTACK;
}

static void PickPad( CBasePlayer *self, bot_t *bot )
{
	Vector pads[8];
	int count = 0;
	CBaseEntity *pad = NULL;

	while ( count < 8 && ( pad = UTIL_FindEntityInSphere( pad, self->pev->origin, BOT_PAD_RANGE ) ) != NULL )
	{
		if ( !FClassnameIs( pad->pev, "trigger_jump" ) )
			continue;

		Vector center = VecBModelOrigin( pad->pev );
		if ( fabs( self->pev->absmin.z - pad->pev->absmax.z ) < 32 && !DeadlyDrop( self, center ) )
			pads[ count++ ] = center;
	}

	if ( count )
	{
		bot->target = pads[ RANDOM_LONG( 0, count - 1 ) ];
		bot->hasTarget = true;
		bot->targetTime = gpGlobals->time;
	}
}

// Somebody flying in over the pad would be run into
static bool PadInUse( CBasePlayer *self, bot_t *bot )
{
	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBaseEntity *other = UTIL_PlayerByIndex( i );
		if ( !other || other == self || other->pev->playerclass != 0 ||
			other->pev->groupinfo != self->pev->groupinfo || ( other->pev->flags & FL_ONGROUND ) )
			continue;

		Vector to = other->pev->origin - self->pev->origin;
		if ( to.z < 0 || to.z > 128 )
			continue;
		if ( DotProduct( to.Make2D().Normalize(), ( bot->target - self->pev->origin ).Make2D().Normalize() ) > 0.9f )
			return true;
	}
	return false;
}

static void Think( CBasePlayer *self, bot_t *bot )
{
	entvars_t *pev = self->pev;
	int buttons = 0;
	float forward = 0, side = 0;
	int skill = bot_skill.value < 1 ? 1 : bot_skill.value > 5 ? 5 : (int)bot_skill.value;

	pev->flags |= FL_FAKECLIENT;

	// The move code counts in whole milliseconds
	bot->msec += gpGlobals->frametime * 1000;
	int msec = min( (int)bot->msec, 100 );
	if ( msec < 1 )
		return;
	bot->msec = min( bot->msec - msec, 100.0f );

	if ( !self->IsAlive() )
	{
		bot->enemy = NULL;
		bot->hasTarget = false;
		if ( RANDOM_LONG( 0, 1 ) )
			buttons = IN_ATTACK;
	}
	else if ( !self->IsObserver() )
	{
		CBaseEntity *enemy = bot_dontshoot.value ? NULL : FindEnemy( self, bot );
		bot->enemy = enemy;

		if ( enemy )
		{
			if ( bot->nextAimError < gpGlobals->time )
			{
				float most = ( 5 - skill ) * 2.5f;
				bot->aimError = RANDOM_FLOAT( -most, most );
				bot->nextAimError = gpGlobals->time + 0.7f;
			}
			bot->yaw = UTIL_VecToYaw( enemy->pev->origin - pev->origin ) + bot->aimError;
			buttons = Shoot( self, enemy, skill );
		}

		// The maps stack spawn points on one pad, so a bot can land on somebody's head. Hop down beside them.
		CBaseEntity *ground = pev->groundentity ? CBaseEntity::Instance( pev->groundentity ) : NULL;
		if ( ( pev->flags & FL_ONGROUND ) && ground && ground->IsPlayer() )
		{
			Vector away = pev->origin - ground->pev->origin;
			away.z = 0;
			if ( away.Length() < 1 )
			{
				UTIL_MakeVectors( Vector( 0, RANDOM_FLOAT( 0, 360 ), 0 ) );
				away = gpGlobals->v_forward;
			}
			pev->velocity = away.Normalize() * 150 + Vector( 0, 0, 120 );
			pev->flags &= ~FL_ONGROUND;
			pev->groundentity = NULL;
		}

		if ( pev->flags & FL_ONGROUND )
		{
			// Give up on a pad that hasn't worked, being pushed off a line to it say
			if ( !bot->hasTarget || gpGlobals->time - bot->targetTime > 4 )
			{
				bot->hasTarget = false;
				PickPad( self, bot );
			}
			if ( bot->hasTarget && PadInUse( self, bot ) )
				bot->hasTarget = false;
		}
		else
			bot->hasTarget = false;

		if ( bot->hasTarget )
		{
			float yaw = UTIL_VecToYaw( bot->target - pev->origin );
			if ( !enemy )
				bot->yaw = yaw;

			float turn = ( pev->v_angle.y - yaw ) * ( M_PI / 180 );
			forward = pev->maxspeed * cos( turn );
			side = pev->maxspeed * sin( turn );
		}
		else if ( !enemy )
			bot->yaw = UTIL_AngleMod( bot->yaw + 90 * msec * 0.001f );	// look around

		pev->v_angle.x = 0;
		pev->v_angle.y = TurnTowards( pev->v_angle.y, bot->yaw, BOT_TURN_SPEED * msec * 0.001f );
		pev->v_angle.z = 0;
		pev->angles = pev->v_angle;
	}

	pev->button = buttons;
	g_engfuncs.pfnRunPlayerMove( self->edict(), pev->v_angle, forward, side, 0, buttons, 0, msec );
}

void Bot_StartFrame( void )
{
	if ( g_fGameOver || gpGlobals->maxClients < 2 )
		return;

	if ( s_flNextJoin <= gpGlobals->time )
	{
		int want = min( (int)bot_quota.value, gpGlobals->maxClients - 1 );
		int have = CountBots();

		s_flNextJoin = gpGlobals->time + 0.5f;
		if ( have < want )
		{
			if ( !AddBot( NULL ) )
				s_flNextJoin = gpGlobals->time + 10.0f;
		}
		else if ( have > max( want, 0 ) )
			KickBot();
	}

	for ( int i = 1; i <= gpGlobals->maxClients && i <= MAX_BOTS; i++ )
	{
		if ( !s_bots[i].used )
			continue;

		CBasePlayer *self = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if ( self )
			Think( self, &s_bots[i] );
	}
}
