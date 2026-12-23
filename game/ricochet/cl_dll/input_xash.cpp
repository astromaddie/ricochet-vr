//
// Look and move input from Xash3D, in place of the original's mouse and SDL
// joystick code. The engine reads the devices, the headset's sticks included, and
// hands over how far to turn and how fast to walk.
//

#include "hud.h"
#include "cl_util.h"
#include "camera.h"
#include "kbutton.h"
#include "cvardef.h"
#include "usercmd.h"
#include "const.h"
#include "in_defs.h"
#include "view.h"
#include "Exports.h"

extern "C"
{
	void CL_DLLEXPORT IN_ClientMoveEvent( float forwardmove, float sidemove );
	void CL_DLLEXPORT IN_ClientLookEvent( float relyaw, float relpitch );
}

extern cvar_t *cl_forwardspeed;
extern cvar_t *cl_sidespeed;
extern cvar_t *cl_pitchup;
extern cvar_t *cl_pitchdown;

bool bCanMoveMouse( void );

cvar_t	*in_joystick;
cvar_t	*sensitivity;

int		g_iVisibleMouse = 0;
int		mouse_x, mouse_y;

static float s_flForward, s_flSide;
static int s_iMoves;
static float s_flYaw, s_flPitch;

void CL_DLLEXPORT IN_ClientMoveEvent( float forwardmove, float sidemove )
{
	s_flForward += forwardmove;
	s_flSide += sidemove;
	s_iMoves++;
}

void CL_DLLEXPORT IN_ClientLookEvent( float relyaw, float relpitch )
{
	s_flYaw += relyaw;
	s_flPitch += relpitch;
}

void IN_Move( float frametime, usercmd_t *cmd )
{
	vec3_t viewangles;

	gEngfuncs.GetViewAngles( viewangles );

	if ( bCanMoveMouse() )
	{
		viewangles[YAW] += s_flYaw;
		viewangles[PITCH] += s_flPitch;
		viewangles[PITCH] = min( viewangles[PITCH], cl_pitchdown->value );
		viewangles[PITCH] = max( viewangles[PITCH], -cl_pitchup->value );
		gEngfuncs.SetViewAngles( viewangles );
	}

	if ( s_iMoves )
	{
		cmd->forwardmove += cl_forwardspeed->value * s_flForward / s_iMoves;
		cmd->sidemove += cl_sidespeed->value * s_flSide / s_iMoves;
	}

	IN_ClearStates();
}

void CL_DLLEXPORT IN_ClearStates( void )
{
	s_flForward = s_flSide = 0;
	s_flYaw = s_flPitch = 0;
	s_iMoves = 0;
}

void CL_DLLEXPORT IN_ActivateMouse( void ) {}
void CL_DLLEXPORT IN_DeactivateMouse( void ) {}
void CL_DLLEXPORT IN_MouseEvent( int mstate ) {}
void CL_DLLEXPORT IN_Accumulate( void ) {}
void IN_Commands( void ) {}

void IN_ResetMouse( void ) {}
void IN_ResetRelativeMouseState( void ) {}

void IN_Init( void )
{
	in_joystick = gEngfuncs.pfnRegisterVariable( "joystick", "0", FCVAR_ARCHIVE );
	sensitivity = gEngfuncs.pfnRegisterVariable( "sensitivity", "3", FCVAR_ARCHIVE );
}

void IN_Shutdown( void ) {}
