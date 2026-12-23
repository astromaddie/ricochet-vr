//
// Scoreboard, arena round messages, rewards, power-up names and the spectator
// line. See disc_hud.h.
//

#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"
#include "const.h"
#include "ammohistory.h"
#include "keydefs.h"
#include "vr_client.h"
#include "../dlls/discwar.h"
#include "disc_hud.h"

#include <string.h>
#include <stdio.h>

hud_player_info_t	g_PlayerInfoList[ MAX_PLAYERS + 1 ];
extra_player_info_t	g_PlayerExtraInfo[ MAX_PLAYERS + 1 ];

// The local player, as of the last snapshot
int g_iPlayerClass;
int g_iTeamNumber;
int g_iUser1;
int g_iUser2;
int					g_iCannotFire;

static CDiscHud g_DiscHud;
CDiscHud *gViewPort = &g_DiscHud;

extern WeaponsResource gWR;

#define REWARD_TIME			2.0f
#define OPPONENT_TIME		5.0f
#define KILLER_TIME			10.0f

//
// Text
//

// The message with this name in titles.txt, without its trailing line break.
static void Title( const char *name, char *out, int size )
{
	client_textmessage_t *msg = TextMessageGet( name );
	const char *text = ( msg && msg->pMessage ) ? msg->pMessage : name;

	strncpy( out, text, size - 1 );
	out[ size - 1 ] = 0;

	int len = strlen( out );
	while ( len > 0 && ( out[ len - 1 ] == '\n' || out[ len - 1 ] == '\r' ) )
		out[ --len ] = 0;
}

static void Append( char *out, int size, const char *text )
{
	int len = strlen( out );
	if ( len < size - 1 )
	{
		strncpy( out + len, text, size - len - 1 );
		out[ size - 1 ] = 0;
	}
}

// Fills the %s and %d in a titles.txt message. The file is the player's own and
// can say anything, so it never goes to printf.
static void Fill( const char *name, char *out, int size, const char *text, int a, int b )
{
	char format[256];
	char number[16];
	int numbers = 0;
	int len = 0;

	Title( name, format, sizeof( format ) );

	for ( const char *p = format; *p && len < size - 1; p++ )
	{
		if ( p[0] == '%' && ( p[1] == 's' || p[1] == 'd' ) )
		{
			const char *value = text ? text : "";
			if ( p[1] == 'd' )
			{
				sprintf( number, "%d", numbers++ ? b : a );
				value = number;
			}
			while ( *value && len < size - 1 )
				out[ len++ ] = *value++;
			p++;
		}
		else
		{
			out[ len++ ] = *p;
		}
	}
	out[ len ] = 0;
}

static int LineHeight( void )
{
	int width, height;
	GetConsoleStringSize( "X", &width, &height );
	return height > 0 ? height : 12;
}

static int TextWidth( const char *text )
{
	int width, height;
	GetConsoleStringSize( text, &width, &height );
	return width;
}

static void Text( int x, int y, const char *text, float r = 1, float g = 1, float b = 1 )
{
	gEngfuncs.pfnDrawSetTextColor( r, g, b );
	DrawConsoleString( x, y, text );
}

static void TextRight( int x, int y, const char *text, float r = 1, float g = 1, float b = 1 )
{
	Text( x - TextWidth( text ), y, text, r, g, b );
}

static void Box( int x, int y, int w, int h, int r, int g, int b, int a )
{
	gEngfuncs.pfnFillRGBABlend( x, y, w, h, r, g, b, a );
}

// Centred lines with a box behind them. Returns the y below.
static int Banner( int y, const char *text, int r, int g, int b, int a )
{
	char line[512];
	int height = LineHeight();
	int pad = height / 3;

	while ( *text )
	{
		int len = 0;
		while ( *text && *text != '\n' && len < (int)sizeof( line ) - 1 )
			line[ len++ ] = *text++;
		line[ len ] = 0;
		if ( *text == '\n' )
			text++;

		if ( !line[0] )
			continue;

		int width = TextWidth( line );
		int x = ( ScreenWidth - width ) / 2;

		Box( x - pad * 3, y, width + pad * 6, height + pad, r, g, b, a );
		Text( x, y + pad / 2, line );
		y += height + pad;
	}

	return y;
}

//
// Setup
//

void CDiscHud::Init( void )
{
	m_bScores = false;
	VidInit();
}

void CDiscHud::VidInit( void )
{
	memset( g_PlayerExtraInfo, 0, sizeof( g_PlayerExtraInfo ) );
	memset( g_PlayerInfoList, 0, sizeof( g_PlayerInfoList ) );
	m_iPowerups = 0;
	m_iRoundWindow = ROUND_NONE;
	m_szReward[0] = 0;
	m_szRewardBonus[0] = 0;
	m_flRewardEnd = 0;
	m_iLastKiller = 0;
	m_flLastKillerEnd = 0;
	g_iCannotFire = FALSE;
}

void CDiscHud::GetAllPlayersInfo( void )
{
	for ( int i = 1; i <= gEngfuncs.GetMaxClients() && i <= MAX_PLAYERS; i++ )
		GetPlayerInfo( i, &g_PlayerInfoList[i] );
}

int CDiscHud::Discs( void )
{
	int discs = gWR.GetAmmo( 1 );
	return discs < 0 ? 0 : ( discs > MAX_DISCS ? MAX_DISCS : discs );
}

//
// Messages
//

int CDiscHud::ReadClients( int *clients )
{
	int count = READ_BYTE();
	int kept = 0;

	for ( int i = 0; i < count; i++ )
	{
		int client = READ_SHORT();
		if ( client > 0 && client <= MAX_PLAYERS && kept < MAX_PLAYERS )
			clients[ kept++ ] = client;
	}
	return kept;
}

void CDiscHud::ClientList( const int *clients, int count, char *out, int size )
{
	char conjunction[32];
	client_textmessage_t *msg = TextMessageGet( "And" );

	// The spaces around this one are on purpose, so it isn't trimmed as a title.
	strncpy( conjunction, ( msg && msg->pMessage ) ? msg->pMessage : " and ", sizeof( conjunction ) - 1 );
	conjunction[ sizeof( conjunction ) - 1 ] = 0;
	conjunction[ strcspn( conjunction, "\r\n" ) ] = 0;

	out[0] = 0;
	for ( int i = 0; i < count; i++ )
	{
		const char *name = g_PlayerInfoList[ clients[i] ].name;
		if ( !name || !name[0] )
			continue;
		if ( out[0] )
			Append( out, size, i == count - 1 ? conjunction : ", " );
		Append( out, size, name );
	}
}

void CDiscHud::HideRounds( void )
{
	m_iRoundWindow = ROUND_NONE;
}

int CDiscHud::MsgFunc_StartRnd( const char *pszName, int iSize, void *pbuf )
{
	int clients[ MAX_PLAYERS ];

	BEGIN_READ( pbuf, iSize );
	int round = READ_BYTE();
	int seconds = READ_BYTE();
	int count = ReadClients( clients );

	if ( seconds == 0 )
	{
		m_iRoundWindow = ROUND_NONE;
		g_iCannotFire = FALSE;
		return 1;
	}

	g_iCannotFire = TRUE;
	Fill( seconds == 1 ? "Round_Start_1_Second" : "Round_Start_n_Seconds",
		m_szRound[0], sizeof( m_szRound[0] ), NULL, round, seconds );

	// A message with no players is only the countdown.
	if ( !count )
	{
		if ( m_iRoundWindow != ROUND_START )
			m_szRound[1][0] = m_szRound[2][0] = 0;
		m_iRoundWindow = ROUND_START;
		return 1;
	}

	GetAllPlayersInfo();

	int half = count / 2;
	ClientList( clients, half, m_szRound[1], sizeof( m_szRound[1] ) );
	ClientList( clients + half, count - half, m_szRound[2], sizeof( m_szRound[2] ) );

	// At the start of a battle, say who's on the other side and how they've done.
	if ( round == 1 )
	{
		int mine = -1;
		for ( int i = 0; i < count; i++ )
		{
			if ( g_PlayerInfoList[ clients[i] ].thisplayer )
				mine = i < half ? 0 : 1;
		}

		if ( mine >= 0 )
		{
			char line[256];

			m_szReward[0] = 0;
			for ( int i = mine ? 0 : half; i < ( mine ? half : count ); i++ )
			{
				Fill( "Opponent", line, sizeof( line ), g_PlayerInfoList[ clients[i] ].name,
					g_PlayerExtraInfo[ clients[i] ].deaths, g_PlayerExtraInfo[ clients[i] ].frags );
				if ( m_szReward[0] )
					Append( m_szReward, sizeof( m_szReward ), "\n" );
				Append( m_szReward, sizeof( m_szReward ), line );
			}
			m_szRewardBonus[0] = 0;
			m_flRewardEnd = gHUD.m_flTime + OPPONENT_TIME;
		}
	}

	m_iRoundWindow = ROUND_START;
	return 1;
}

int CDiscHud::MsgFunc_EndRnd( const char *pszName, int iSize, void *pbuf )
{
	int clients[ MAX_PLAYERS ];
	char leaders[256];

	BEGIN_READ( pbuf, iSize );
	int round = READ_BYTE();
	int seconds = READ_BYTE();
	int count = ReadClients( clients );

	if ( seconds == 0 )
	{
		m_iRoundWindow = ROUND_NONE;
		g_iCannotFire = FALSE;
		return 1;
	}

	g_iCannotFire = TRUE;
	GetAllPlayersInfo();

	Fill( "Round_Won", m_szRound[0], sizeof( m_szRound[0] ), NULL, round, 0 );
	ClientList( clients, count, m_szRound[1], sizeof( m_szRound[1] ) );

	count = ReadClients( clients );
	int winning = READ_BYTE();
	int losing = READ_BYTE();
	int over = READ_BYTE();

	ClientList( clients, count, leaders, sizeof( leaders ) );
	if ( over )
		Fill( "Round_Won_Scores", m_szRound[2], sizeof( m_szRound[2] ), leaders, winning, losing );
	else if ( winning == losing )
		Fill( "Round_Tied", m_szRound[2], sizeof( m_szRound[2] ), NULL, winning, 0 );
	else
		Fill( count == 1 ? "Round_Leads" : "Round_Lead", m_szRound[2], sizeof( m_szRound[2] ), leaders, winning, losing );

	m_iRoundWindow = ROUND_END;
	return 1;
}

int CDiscHud::MsgFunc_ScoreInfo( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	int cl = READ_BYTE();
	int frags = READ_SHORT();
	int deaths = READ_SHORT();
	int playerclass = READ_SHORT();
	int teamnumber = READ_SHORT();

	if ( cl > 0 && cl <= MAX_PLAYERS )
	{
		g_PlayerExtraInfo[cl].frags = frags;
		g_PlayerExtraInfo[cl].deaths = deaths;
		g_PlayerExtraInfo[cl].playerclass = playerclass;
		g_PlayerExtraInfo[cl].teamnumber = teamnumber;
	}
	return 1;
}

int CDiscHud::MsgFunc_TeamInfo( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	int cl = READ_BYTE();

	if ( cl > 0 && cl <= MAX_PLAYERS )
	{
		strncpy( g_PlayerExtraInfo[cl].teamname, READ_STRING(), MAX_TEAM_NAME - 1 );
		g_PlayerExtraInfo[cl].teamname[ MAX_TEAM_NAME - 1 ] = 0;
	}
	return 1;
}

int CDiscHud::MsgFunc_Powerup( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	m_iPowerups = READ_BYTE();
	return 1;
}

int CDiscHud::MsgFunc_Reward( const char *pszName, int iSize, void *pbuf )
{
	static const struct { int flag; const char *title; } rewards[] =
	{
		{ REWARD_DOUBLEKILL,	"Hit_Multiple" },
		{ REWARD_DECAPITATE,	"Hit_Decap" },
		{ REWARD_BOUNCE_THREE,	"Hit_Three" },
		{ REWARD_BOUNCE_TWO,	"Hit_Two" },
		{ REWARD_BOUNCE_ONE,	"Hit_One" },
		{ REWARD_BOUNCE_NONE,	"Hit_Direct" },
	};

	BEGIN_READ( pbuf, iSize );
	int reward = READ_SHORT();

	if ( RoundWindowUp() )
		return 1;

	m_szReward[0] = 0;
	m_szRewardBonus[0] = 0;
	for ( unsigned int i = 0; i < sizeof( rewards ) / sizeof( rewards[0] ); i++ )
	{
		if ( reward & rewards[i].flag )
		{
			Title( rewards[i].title, m_szReward, sizeof( m_szReward ) );
			break;
		}
	}
	if ( reward & REWARD_TELEPORT )
		Title( "Hit_Tele", m_szRewardBonus, sizeof( m_szRewardBonus ) );

	m_flRewardEnd = gHUD.m_flTime + REWARD_TIME;
	return 1;
}

int CDiscHud::MsgFunc_Frozen( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );

	if ( READ_BYTE() )
	{
		gHUD.m_Health.m_bitsDamage = DMG_FREEZE;
		gHUD.m_Health.m_iFlags |= HUD_ACTIVE;
	}
	else
	{
		gHUD.m_Health.m_bitsDamage = 0;
		gHUD.m_Health.m_iFlags &= ~HUD_ACTIVE;
	}
	return 1;
}

void CDiscHud::DeathMsg( int killer, int victim )
{
	cl_entity_t *local = gEngfuncs.GetLocalPlayer();

	if ( local && victim == local->index && killer > 0 && killer != victim )
	{
		m_iLastKiller = killer;
		m_flLastKillerEnd = gHUD.m_flTime + KILLER_TIME;
	}
}

//
// Input
//

int CDiscHud::KeyInput( int down, int keynum, const char *pszCurrentBinding )
{
	// Watching a round: next player, previous player, change the camera.
	if ( g_iUser1 && !gEngfuncs.Con_IsVisible() )
	{
		const char *binding = pszCurrentBinding ? pszCurrentBinding : "";

		if ( keynum == K_SPACE || !strcmp( binding, "+jump" ) || !strcmp( binding, "+attack" ) )
		{
			if ( down )
				ServerCmd( "ob_next" );
			return 0;
		}
		if ( keynum == K_CTRL || !strcmp( binding, "+duck" ) )
		{
			if ( down )
				ServerCmd( "ob_prev" );
			return 0;
		}
		if ( keynum == K_ENTER || !strcmp( binding, "+attack2" ) )
		{
			if ( down )
				ServerCmd( "ob_mode" );
			return 0;
		}
	}
	return 1;
}

//
// Drawing
//

void CDiscHud::Draw( float flTime, int intermission )
{
	if ( m_flRewardEnd > flTime + OPPONENT_TIME )
		m_flRewardEnd = flTime;		// the clock went back, at a level change

	if ( !intermission )
	{
		if ( RoundWindowUp() )
			DrawRound();
		else if ( g_iUser1 )
			DrawSpectator();
		else
		{
			DrawPowerups();
			if ( !VR_Active() )
				DrawFlatDiscs();
		}

		DrawReward( flTime );
	}

	if ( m_bScores || intermission )
		DrawScores();

	GetClientVoiceMgr()->Draw( flTime );
}

void CDiscHud::DrawRound( void )
{
	char versus[32];
	int lines = 4;
	int y = ScreenHeight - lines * ( LineHeight() + LineHeight() / 3 ) - (int)YRES( 24 );

	y = Banner( y, m_szRound[0], 0, 0, 0, 160 );
	if ( m_iRoundWindow == ROUND_START )
	{
		if ( !m_szRound[1][0] && !m_szRound[2][0] )
			return;
		Title( "Versus", versus, sizeof( versus ) );
		y = Banner( y, m_szRound[1], 128, 0, 0, 160 );
		y = Banner( y, versus, 0, 0, 0, 96 );
		Banner( y, m_szRound[2], 0, 0, 128, 160 );
	}
	else
	{
		y = Banner( y, m_szRound[1], 128, 0, 0, 160 );
		Banner( y, m_szRound[2], 128, 0, 0, 160 );
	}
}

void CDiscHud::DrawReward( float flTime )
{
	if ( flTime >= m_flRewardEnd )
		return;

	int y = Banner( ScreenHeight / 6, m_szReward, 0, 0, 0, 96 );
	Banner( y, m_szRewardBonus, 0, 0, 0, 96 );
}

void CDiscHud::DrawPowerups( void )
{
	static const struct { int flag; const char *title; } names[] =
	{
		{ POW_TRIPLE,	"Triple" },
		{ POW_FAST,		"Fast" },
		{ POW_FREEZE,	"Freeze" },
		{ POW_HARD,		"Hard" },
	};
	char text[256];
	char name[64];

	text[0] = 0;
	for ( unsigned int i = 0; i < sizeof( names ) / sizeof( names[0] ); i++ )
	{
		if ( !( m_iPowerups & names[i].flag ) )
			continue;
		if ( text[0] )
			Append( text, sizeof( text ), ", " );
		Title( names[i].title, name, sizeof( name ) );
		Append( text, sizeof( text ), name );
	}

	if ( text[0] )
		Banner( ScreenHeight - (int)YRES( 32 ), text, 0, 0, 0, 96 );
}

// On a flat screen there's no hand to show the discs in, so three boxes stand in
// for the original's icons.
void CDiscHud::DrawFlatDiscs( void )
{
	int discs = Discs();
	int size = (int)XRES( 24 );
	int gap = (int)XRES( 8 );
	int x = ( ScreenWidth - MAX_DISCS * size - ( MAX_DISCS - 1 ) * gap ) / 2;
	int y = ScreenHeight - (int)YRES( 64 );
	const float *color = g_iaDiscColors[ g_iTeamNumber > 0 && g_iTeamNumber < 32 ? g_iTeamNumber : 0 ];

	for ( int i = 0; i < MAX_DISCS; i++ )
	{
		if ( i < discs )
			Box( x, y, size, size / 3, (int)color[0], (int)color[1], (int)color[2], 200 );
		else
			Box( x, y, size, size / 3, 96, 96, 96, 80 );
		x += size + gap;
	}
}

void CDiscHud::DrawSpectator( void )
{
	char title[32];
	char text[256];
	char help[256];

	sprintf( title, "Spec_Mode%d", g_iUser1 );
	Title( title, text, sizeof( text ) );
	if ( text[0] && strcmp( text, title ) && g_iUser2 > 0 && g_iUser2 <= MAX_PLAYERS && g_iUser1 != 4 )
	{
		GetPlayerInfo( g_iUser2, &g_PlayerInfoList[ g_iUser2 ] );
		if ( g_PlayerInfoList[ g_iUser2 ].name )
		{
			Append( text, sizeof( text ), " : " );
			Append( text, sizeof( text ), g_PlayerInfoList[ g_iUser2 ].name );
		}
	}

	int y = Banner( ScreenHeight - (int)YRES( 72 ), text, 0, 0, 0, 96 );

	// The place in the queue, and the original's note about it.
	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	if ( g_iArenaMode && local && local->index > 0 && local->index <= MAX_PLAYERS )
	{
		int place = g_PlayerExtraInfo[ local->index ].playerclass;
		if ( place > 0 )
		{
			Title( "Queue", help, sizeof( help ) );
			sprintf( title, ": %d", place );
			Append( help, sizeof( help ), title );
			y = Banner( y, help, 0, 0, 0, 96 );
		}
		Title( "Spec_Help2", help, sizeof( help ) );
		Banner( y, help, 0, 0, 0, 96 );
	}
}

void CDiscHud::DrawScores( void )
{
	int order[ MAX_PLAYERS ];
	int count = 0;
	char text[128];

	GetAllPlayersInfo();

	for ( int i = 1; i <= gEngfuncs.GetMaxClients() && i <= MAX_PLAYERS; i++ )
	{
		if ( !g_PlayerInfoList[i].name || !g_PlayerInfoList[i].name[0] )
			continue;

		// Points first, then the fewest deaths, as the original sorts it.
		int at = count++;
		while ( at > 0 )
		{
			const extra_player_info_t &above = g_PlayerExtraInfo[ order[ at - 1 ] ];
			const extra_player_info_t &mine = g_PlayerExtraInfo[i];
			if ( above.frags > mine.frags || ( above.frags == mine.frags && above.deaths <= mine.deaths ) )
				break;
			order[ at ] = order[ at - 1 ];
			at--;
		}
		order[ at ] = i;
	}

	int height = LineHeight() + LineHeight() / 4;
	int width = (int)( ScreenWidth * 0.8f );
	int left = ( ScreenWidth - width ) / 2;
	int rows = count + 2;
	int top = ( ScreenHeight - rows * height ) / 2;
	if ( top < (int)YRES( 8 ) )
		top = (int)YRES( 8 );

	// Right edges of the columns.
	int queue = left + width * 44 / 100;
	int wins = left + width * 58 / 100;
	int points = left + width * 76 / 100;
	int ping = left + width * 98 / 100;

	Box( left, top, width, rows * height, 0, 0, 0, 160 );

	const char *server = gEngfuncs.pfnGetCvarString( "hostname" );
	const char *level = gEngfuncs.pfnGetLevelName();
	if ( gEngfuncs.ServerInfo_ValueForKey( "hostname" ) && gEngfuncs.ServerInfo_ValueForKey( "hostname" )[0] )
		server = gEngfuncs.ServerInfo_ValueForKey( "hostname" );
	const char *map = level ? strrchr( level, '/' ) : NULL;
	map = map ? map + 1 : ( level ? level : "" );
	_snprintf( text, sizeof( text ) - 1, "%s  %.*s", server && server[0] ? server : "Ricochet", (int)strcspn( map, "." ), map );
	text[ sizeof( text ) - 1 ] = 0;
	Text( left + (int)XRES( 6 ), top, text, 1.0f, 0.8f, 0.3f );

	int y = top + height;
	if ( g_iArenaMode )
	{
		Title( "PLACE", text, sizeof( text ) );
		TextRight( queue, y, text, 0.7f, 0.7f, 0.7f );
		Title( "WINS", text, sizeof( text ) );
		TextRight( wins, y, text, 0.7f, 0.7f, 0.7f );
	}
	Title( "POINTS", text, sizeof( text ) );
	TextRight( points, y, text, 0.7f, 0.7f, 0.7f );
	Title( "LATENCY", text, sizeof( text ) );
	TextRight( ping, y, text, 0.7f, 0.7f, 0.7f );
	y += height;

	for ( int row = 0; row < count && y + height < ScreenHeight; row++, y += height )
	{
		int i = order[ row ];
		const hud_player_info_t &player = g_PlayerInfoList[i];
		const extra_player_info_t &extra = g_PlayerExtraInfo[i];

		if ( player.thisplayer )
		{
			const float *color = g_iaDiscColors[ extra.teamnumber > 0 && extra.teamnumber < 32 ? extra.teamnumber : 0 ];
			Box( left, y, width, height, (int)( color[0] * 0.6f ), (int)( color[1] * 0.6f ), (int)( color[2] * 0.6f ), 200 );
		}
		else if ( i == m_iLastKiller && m_flLastKillerEnd > gHUD.m_flTime )
		{
			Box( left, y, width, height, 160, 0, 0, 120 );
		}

		Text( left + (int)XRES( 6 ), y, player.name );
		if ( GetClientVoiceMgr()->IsTalking( i ) )
			Text( left + (int)XRES( 12 ) + TextWidth( player.name ), y, "(voice)", 0.4f, 1.0f, 0.4f );

		if ( g_iArenaMode )
		{
			if ( extra.teamnumber == 0 && extra.playerclass > 0 )
			{
				sprintf( text, "%d", extra.playerclass );
				TextRight( queue, y, text );
			}
			sprintf( text, "%d", extra.deaths );
			TextRight( wins, y, text );
		}
		sprintf( text, "%d", extra.frags );
		TextRight( points, y, text );
		sprintf( text, "%d", player.ping );
		TextRight( ping, y, text );
	}
}
