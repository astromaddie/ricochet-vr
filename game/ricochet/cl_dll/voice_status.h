//
// Who is talking, without VGUI.
//
// The original draws this with VGUI labels and lets a player block others from
// the scoreboard. This keeps the part the server needs (it sends no voice to a
// client that hasn't answered ReqState), and draws the talkers' names and the
// speaker icon above their heads.
//

#ifndef VOICE_STATUS_H
#define VOICE_STATUS_H

#include "cl_entity.h"
#include "../../game_shared/voice_common.h"

class CVoiceStatus
{
public:
	void Init( void );
	void VidInit( void );

	void Frame( double time );
	void Draw( float flTime );
	void CreateEntities( void );

	// entindex -1 is the local player before the server has heard them, -2 is
	// the server saying that it has.
	void UpdateSpeakerStatus( int entindex, qboolean bTalking );

	bool IsTalking( int client ) const;

	void SendState( void );

private:
	bool		m_bTalking[ VOICE_MAX_PLAYERS + 1 ];
	bool		m_bLocalTalking;
	HSPRITE		m_hHeadSprite;
	cl_entity_t	m_HeadEntities[ VOICE_MAX_PLAYERS ];
};

CVoiceStatus *GetClientVoiceMgr( void );

#endif
