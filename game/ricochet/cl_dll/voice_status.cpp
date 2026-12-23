//
// Who is talking, without VGUI. See voice_status.h.
//

#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"
#include "entity_types.h"
#include "const.h"
#include "disc_hud.h"

#include <string.h>
#include <stdio.h>

static CVoiceStatus g_VoiceStatus;

CVoiceStatus *GetClientVoiceMgr( void )
{
	return &g_VoiceStatus;
}

// Which players this client may hear. The server applies it; there's nothing to
// do with it here, but it has to be hooked or the engine reports it as unknown.
static int __MsgFunc_VoiceMask( const char *pszName, int iSize, void *pbuf )
{
	return 1;
}

static int __MsgFunc_ReqState( const char *pszName, int iSize, void *pbuf )
{
	g_VoiceStatus.SendState();
	return 1;
}

void CVoiceStatus::Init( void )
{
	CVAR_CREATE( "voice_modenable", "1", FCVAR_ARCHIVE );

	HOOK_MESSAGE( VoiceMask );
	HOOK_MESSAGE( ReqState );

	memset( m_bTalking, 0, sizeof( m_bTalking ) );
	m_bLocalTalking = false;
	m_hHeadSprite = 0;
}

void CVoiceStatus::VidInit( void )
{
	m_hHeadSprite = SPR_Load( "sprites/voiceicon.spr" );
	memset( m_bTalking, 0, sizeof( m_bTalking ) );
	m_bLocalTalking = false;
}

void CVoiceStatus::SendState( void )
{
	char cmd[32];

	const char *level = gEngfuncs.pfnGetLevelName();
	if ( !level || !level[0] )
		return;

	sprintf( cmd, "VModEnable %d", CVAR_GET_FLOAT( "voice_modenable" ) != 0.0f ? 1 : 0 );
	ServerCmd( cmd );
}

void CVoiceStatus::Frame( double time )
{
}

bool CVoiceStatus::IsTalking( int client ) const
{
	return client > 0 && client <= VOICE_MAX_PLAYERS && m_bTalking[ client ];
}

void CVoiceStatus::UpdateSpeakerStatus( int entindex, qboolean bTalking )
{
	if ( entindex == -1 )
	{
		m_bLocalTalking = bTalking != 0;
		return;
	}

	if ( entindex > 0 && entindex <= VOICE_MAX_PLAYERS )
		m_bTalking[ entindex ] = bTalking != 0;
}

void CVoiceStatus::Draw( float flTime )
{
	int width, height;
	int y = ScreenHeight / 3;

	for ( int i = 1; i <= VOICE_MAX_PLAYERS; i++ )
	{
		if ( !m_bTalking[i] || i > gEngfuncs.GetMaxClients() )
			continue;

		GetPlayerInfo( i, &g_PlayerInfoList[i] );
		if ( !g_PlayerInfoList[i].name )
			continue;

		GetConsoleStringSize( g_PlayerInfoList[i].name, &width, &height );
		gEngfuncs.pfnDrawSetTextColor( 0.4f, 1.0f, 0.4f );
		DrawConsoleString( ScreenWidth - width - 10, y, g_PlayerInfoList[i].name );
		y += height;
	}

	if ( m_bLocalTalking )
	{
		GetConsoleStringSize( "(voice)", &width, &height );
		gEngfuncs.pfnDrawSetTextColor( 1.0f, 1.0f, 0.4f );
		DrawConsoleString( ScreenWidth - width - 10, y, "(voice)" );
	}
}

void CVoiceStatus::CreateEntities( void )
{
	if ( !m_hHeadSprite )
		return;

	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	struct model_s *model = (struct model_s *)gEngfuncs.GetSpritePointer( m_hHeadSprite );
	int used = 0;

	if ( !local || !model )
		return;

	for ( int i = 1; i <= VOICE_MAX_PLAYERS; i++ )
	{
		if ( !m_bTalking[i] )
			continue;

		cl_entity_t *client = gEngfuncs.GetEntityByIndex( i );

		// Not in view of the server's snapshot, dead, watching, or us.
		if ( !client || client == local || client->curstate.messagenum < local->curstate.messagenum )
			continue;
		if ( client->curstate.effects & EF_NODRAW )
			continue;

		cl_entity_t *ent = &m_HeadEntities[ used++ ];
		memset( ent, 0, sizeof( *ent ) );
		ent->curstate.rendermode = kRenderTransAdd;
		ent->curstate.renderamt = 255;
		ent->baseline.renderamt = 255;
		ent->curstate.renderfx = kRenderFxNoDissipation;
		ent->curstate.framerate = 1;
		ent->curstate.scale = 0.5f;
		ent->model = model;
		VectorCopy( client->origin, ent->origin );
		ent->origin[2] += 45;

		gEngfuncs.CL_CreateVisibleEntity( ET_NORMAL, ent );
	}
}
