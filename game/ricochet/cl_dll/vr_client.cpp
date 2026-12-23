//
// The headset's side of the client. See vr_client.h.
//

#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "usercmd.h"
#include "entity_types.h"
#include "cl_entity.h"
#include "com_model.h"
#include "pmtrace.h"
#include "pm_defs.h"
#include "event_api.h"
#include "triangleapi.h"
#include "studio_util.h"
#include "../dlls/discwar.h"
#include "disc_hud.h"
#include "vr_client.h"

#include <string.h>
#include <math.h>

// The held discs are smaller than the ones in the air, which are 78 cm across.
#define HELD_SCALE			0.36f
#define HELD_FORWARD		4.0f		// the hand holds the near edge
#define STACK_STEP			1.0f
#define POWERUP_SCALE		0.09f

// The server throws from here, however the hand is held:
// origin + view_ofs * 0.25 + forward * 16, with the view 28 units up.
#define MUZZLE_BELOW_EYE	21.0f
#define MUZZLE_FORWARD		16.0f

#define MAX_HELD			8

typedef struct
{
	cl_entity_t	ent;
	int			hand;
	vec3_t		offset;			// forward, left and up in the hand
	float		scale;
	bool		upright;		// stands up instead of turning with the hand
} held_t;

static held_t s_held[ MAX_HELD ];
static int s_numheld;

static cvar_t *vr_scale;
static cvar_t *vr_aim_dot;
static HSPRITE s_hDot;
static float s_flAimYaw;
static float s_flNextDisc;
static int s_iLastDiscs;

static struct model_s *s_pDisc, *s_pHardDisc;
static struct model_s *s_pPowerups[4];

static float Cvar( const char *name )
{
	return gEngfuncs.pfnGetCvarFloat( (char *)name );
}

void VR_ClientInit( void )
{
	vr_scale = gEngfuncs.pfnGetCvarPointer( "vr_worldscale" );
	vr_aim_dot = CVAR_CREATE( "vr_aim_dot", "1", FCVAR_ARCHIVE );
}

void VR_ClientVidInit( void )
{
	vr_scale = gEngfuncs.pfnGetCvarPointer( "vr_worldscale" );
	s_hDot = SPR_Load( "sprites/laserdot.spr" );
	s_pDisc = s_pHardDisc = NULL;
	memset( s_pPowerups, 0, sizeof( s_pPowerups ) );
	s_numheld = 0;
	s_iLastDiscs = 0;
	s_flNextDisc = 0;
}

bool VR_Active( void )
{
	return vr_scale != NULL;
}

void VR_Buzz( float amount )
{
	if ( VR_Active() )
		gEngfuncs.Cvar_SetValue( "vr_haptics_weapon", amount );
}

void VR_ClientFrame( void )
{
	if ( VR_Active() && (int)Cvar( "vr_spectator" ) != g_iUser1 )
		gEngfuncs.Cvar_SetValue( "vr_spectator", g_iUser1 );
}

//
// Where the hands are
//

void VR_HandPose( int hand, float *origin, float *angles )
{
	float yaw = Cvar( "vr_hmd_yaw" ) * ( M_PI / 180.0f );
	float forward[2] = { cosf( yaw ), sinf( yaw ) };
	float right[2] = { sinf( yaw ), -cosf( yaw ) };
	float x, y;

	// The player's eyes as the game sees them, and the head's own offset from there.
	origin[0] = Cvar( "vr_player_pos_x" );
	origin[1] = Cvar( "vr_player_pos_y" );
	origin[2] = Cvar( "vr_player_pos_z" );
	if ( Cvar( "vr_6dof" ) > 0 )
	{
		origin[0] -= Cvar( "vr_offset_x" );
		origin[1] -= Cvar( "vr_offset_y" );
	}

	if ( hand == VR_HAND_THROW )
	{
		x = Cvar( "vr_weapon_x" );
		y = Cvar( "vr_weapon_y" );
		origin[2] += Cvar( "vr_weapon_z" );

		angles[0] = Cvar( "vr_player_pitch" );
		angles[1] = Cvar( "vr_player_yaw" );
		angles[2] = Cvar( "vr_weapon_roll" );
	}
	else
	{
		x = Cvar( "vr_hand_x" );
		y = Cvar( "vr_hand_y" );
		origin[2] += Cvar( "vr_camera_z" ) + Cvar( "vr_hand_z" );

		angles[0] = Cvar( "vr_hand_pitch" );
		angles[1] = Cvar( "vr_player_yaw" ) + Cvar( "vr_hand_yaw" );
		angles[2] = Cvar( "vr_hand_roll" );
	}

	origin[0] += right[0] * x - forward[0] * y;
	origin[1] += right[1] * x - forward[1] * y;
}

//
// Aiming
//

// The disc leaves the middle of the player's chest and flies level, so throwing at
// the hand's own yaw would land it beside the mark by as far as the arm is out.
// This gives the yaw from the chest to what the hand points at, level with the disc.
static float AimYaw( float yaw )
{
	vec3_t hand, angles, body, end;
	float rad = yaw * ( M_PI / 180.0f );

	VR_HandPose( VR_HAND_THROW, hand, angles );
	body[0] = Cvar( "vr_player_pos_x" );
	body[1] = Cvar( "vr_player_pos_y" );
	body[2] = Cvar( "vr_player_pos_z" ) - MUZZLE_BELOW_EYE;
	hand[2] = body[2];

	end[0] = hand[0] + cosf( rad ) * 4096;
	end[1] = hand[1] + sinf( rad ) * 4096;
	end[2] = hand[2];

	pmtrace_t *tr = gEngfuncs.PM_TraceLine( hand, end, PM_TRACELINE_PHYSENTSONLY, 2, -1 );
	if ( tr && !tr->startsolid )
		VectorCopy( tr->endpos, end );

	float dx = end[0] - body[0];
	float dy = end[1] - body[1];
	if ( dx * dx + dy * dy < 48.0f * 48.0f )
		return yaw;

	return atan2f( dy, dx ) * ( 180.0f / M_PI );
}

void VR_AimCommand( usercmd_t *cmd )
{
	if ( !VR_Active() || g_iUser1 )
		return;

	// An arm throw goes where the arm went, for as long as the engine holds it.
	float yaw = Cvar( "vr_weapon_throw_active" ) > 0.5f ? Cvar( "vr_weapon_throw_yaw" ) : cmd->viewangles[1];

	s_flAimYaw = AimYaw( yaw );

	float turn = ( s_flAimYaw - cmd->viewangles[1] ) * ( M_PI / 180.0f );
	float forward = cmd->forwardmove;
	float side = cmd->sidemove;

	cmd->forwardmove = forward * cosf( turn ) - side * sinf( turn );
	cmd->sidemove = forward * sinf( turn ) + side * cosf( turn );
	cmd->viewangles[1] = s_flAimYaw;
}

static void Quad( const float *center, const float *right, const float *up, float size )
{
	static const float corners[4][4] = { { -1, 1, 0, 0 }, { 1, 1, 1, 0 }, { 1, -1, 1, 1 }, { -1, -1, 0, 1 } };
	triangleapi_t *tri = gEngfuncs.pTriAPI;

	tri->Begin( TRI_QUADS );
	for ( int i = 0; i < 4; i++ )
	{
		tri->TexCoord2f( corners[i][2], corners[i][3] );
		tri->Vertex3f(
			center[0] + ( right[0] * corners[i][0] + up[0] * corners[i][1] ) * size,
			center[1] + ( right[1] * corners[i][0] + up[1] * corners[i][1] ) * size,
			center[2] + ( right[2] * corners[i][0] + up[2] * corners[i][1] ) * size );
	}
	tri->End();
}

// The mark a throw would hit. It stands in for the crosshair, which only makes
// sense when discs fly along the view.
void VR_DrawAim( void )
{
	if ( !VR_Active() || !vr_aim_dot || !vr_aim_dot->value || !s_hDot )
		return;
	if ( Cvar( "vr_throw_arm" ) )
		return;		// the swing decides where it goes
	if ( g_iUser1 || gHUD.m_Health.m_iHealth <= 0 || gHUD.m_iIntermission || !gViewPort->Discs() )
		return;

	vec3_t start, end, right, up;
	float rad = s_flAimYaw * ( M_PI / 180.0f );
	float dir[2] = { cosf( rad ), sinf( rad ) };

	start[0] = Cvar( "vr_player_pos_x" ) + dir[0] * MUZZLE_FORWARD;
	start[1] = Cvar( "vr_player_pos_y" ) + dir[1] * MUZZLE_FORWARD;
	start[2] = Cvar( "vr_player_pos_z" ) - MUZZLE_BELOW_EYE;
	end[0] = start[0] + dir[0] * 4096;
	end[1] = start[1] + dir[1] * 4096;
	end[2] = start[2];

	pmtrace_t *tr = gEngfuncs.PM_TraceLine( start, end, PM_TRACELINE_PHYSENTSONLY, 2, -1 );
	if ( !tr || tr->startsolid || tr->fraction >= 1.0f )
		return;

	int hit = gEngfuncs.pEventAPI->EV_IndexFromTrace( tr );
	bool player = hit > 0 && hit <= gEngfuncs.GetMaxClients();
	float distance = tr->fraction * 4096;

	end[0] = tr->endpos[0] - dir[0] * 2;
	end[1] = tr->endpos[1] - dir[1] * 2;
	end[2] = tr->endpos[2];

	right[0] = dir[1];
	right[1] = -dir[0];
	right[2] = 0;
	up[0] = up[1] = 0;
	up[2] = 1;

	struct model_s *sprite = (struct model_s *)gEngfuncs.GetSpritePointer( s_hDot );
	if ( !sprite || !gEngfuncs.pTriAPI->SpriteTexture( sprite, 0 ) )
		return;

	float size = distance * 0.012f;
	size = size < 2.0f ? 2.0f : size;

	gEngfuncs.pTriAPI->RenderMode( kRenderTransAdd );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	if ( player )
		gEngfuncs.pTriAPI->Color4f( 1.0f, 0.3f, 0.2f, 1.0f );
	else
		gEngfuncs.pTriAPI->Color4f( 0.9f, 0.9f, 1.0f, 1.0f );
	Quad( end, right, up, player ? size * 1.5f : size );
	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
}

//
// What the hands hold
//

static struct model_s *Model( struct model_s **cache, const char *name )
{
	if ( !*cache )
		*cache = gEngfuncs.CL_LoadModel( name, NULL );
	return *cache;
}

static held_t *Hold( int hand, struct model_s *model, float forward, float left, float up, float scale )
{
	if ( !model || s_numheld >= MAX_HELD )
		return NULL;
	if ( !( (int)Cvar( "vr_hands_seen" ) & ( hand == VR_HAND_THROW ? 1 : 2 ) ) )
		return NULL;		// that controller hasn't woken up yet

	held_t *held = &s_held[ s_numheld++ ];
	cl_entity_t *ent = &held->ent;
	vec3_t angles;

	memset( held, 0, sizeof( *held ) );
	held->hand = hand;
	held->offset[0] = forward;
	held->offset[1] = left;
	held->offset[2] = up;
	held->scale = scale;

	ent->model = model;
	ent->curstate.scale = 1.0f;
	ent->curstate.renderamt = 255;
	ent->curstate.animtime = gEngfuncs.GetClientTime();
	ent->latched.prevanimtime = ent->curstate.animtime;

	// The engine culls and lights with this one, so it only has to be close.
	VR_HandPose( hand, ent->origin, angles );
	VectorCopy( ent->origin, ent->curstate.origin );
	return held;
}

static void Tint( held_t *held, bool ready )
{
	if ( !held )
		return;

	const float *color = g_iaDiscColors[ g_iTeamNumber > 0 && g_iTeamNumber < 32 ? g_iTeamNumber : 0 ];

	if ( ready )
	{
		held->ent.curstate.renderfx = kRenderFxGlowShell;
		held->ent.curstate.renderamt = 60;
		held->ent.curstate.rendercolor.r = (int)color[0];
		held->ent.curstate.rendercolor.g = (int)color[1];
		held->ent.curstate.rendercolor.b = (int)color[2];
	}
	else
	{
		held->ent.curstate.rendermode = kRenderTransTexture;
		held->ent.curstate.renderamt = 70;
	}
}

void VR_AddHandEntities( void )
{
	static const struct { int flag; const char *model; } powerups[4] =
	{
		{ POW_TRIPLE,	"models/pow_triple.mdl" },
		{ POW_FAST,		"models/pow_fast.mdl" },
		{ POW_HARD,		"models/pow_hard.mdl" },
		{ POW_FREEZE,	"models/pow_freeze.mdl" },
	};

	s_numheld = 0;

	if ( !VR_Active() || g_iUser1 || gHUD.m_iIntermission || gHUD.m_Health.m_iHealth <= 0 )
		return;

	float now = gEngfuncs.GetClientTime();
	int discs = gViewPort->Discs();
	int active = gViewPort->Powerups();

	// The hand is empty until the next throw is allowed.
	if ( discs < s_iLastDiscs )
		s_flNextDisc = now + ( ( active & POW_FAST ) ? 0.2f : 0.5f );
	else if ( discs == s_iLastDiscs + 1 )
		VR_Buzz( 0.15f );		// caught one
	if ( s_flNextDisc > now + 1.0f )
		s_flNextDisc = 0;		// the clock went back
	s_iLastDiscs = discs;

	struct model_s *disc = ( active & POW_HARD ) ?
		Model( &s_pHardDisc, "models/disc_hard.mdl" ) : Model( &s_pDisc, "models/disc.mdl" );

	Tint( Hold( VR_HAND_THROW, disc, HELD_FORWARD, 0, 0, HELD_SCALE ), discs > 0 && now >= s_flNextDisc );

	for ( int i = 1; i < MAX_DISCS; i++ )
		Tint( Hold( VR_HAND_OFF, disc, HELD_FORWARD, 0, ( i - 1 ) * STACK_STEP, HELD_SCALE ), i < discs );

	int shown = 0;
	for ( int i = 0; i < 4; i++ )
	{
		if ( !( active & powerups[i].flag ) )
			continue;

		held_t *held = Hold( VR_HAND_OFF, Model( &s_pPowerups[i], powerups[i].model ),
			HELD_FORWARD, 0, 4.0f + shown * 6.0f, POWERUP_SCALE );
		if ( held )
		{
			held->upright = true;
			held->ent.curstate.frame = fmodf( now * 0.25f, 1.0f ) * 255.0f;
		}
		shown++;
	}

	for ( int i = 0; i < s_numheld; i++ )
		gEngfuncs.CL_CreateVisibleEntity( ET_NORMAL, &s_held[i].ent );
}

bool VR_HandTransform( const cl_entity_t *ent, float (*matrix)[4] )
{
	const char *at = (const char *)ent;

	if ( at < (const char *)s_held || at >= (const char *)( s_held + s_numheld ) )
		return false;

	const held_t *held = (const held_t *)( (const char *)ent - offsetof( held_t, ent ) );
	vec3_t origin, angles;

	VR_HandPose( held->hand, origin, angles );
	if ( held->upright )
		angles[0] = angles[2] = 0;

	AngleMatrix( angles, matrix );
	for ( int i = 0; i < 3; i++ )
	{
		matrix[i][3] = origin[i] + matrix[i][0] * held->offset[0] +
			matrix[i][1] * held->offset[1] + matrix[i][2] * held->offset[2];
		for ( int j = 0; j < 3; j++ )
			matrix[i][j] *= held->scale;
	}
	return true;
}
