//
// Scoreboard, arena round messages, rewards, power-up names and the spectator
// line. Valve's client draws all of this with VGUI1, which only exists as a
// 32-bit x86 library, so here it's drawn with the engine's own 2D calls. The
// messages, timings and wording follow vgui_discobjects.cpp, vgui_ScorePanel.cpp
// and vgui_TeamFortressViewport.cpp.
//

#ifndef DISC_HUD_H
#define DISC_HUD_H

#define XRES(x)					((x) * ((float)ScreenWidth / 640))
#define YRES(y)					((y) * ((float)ScreenHeight / 480))

#define DISC_ICON_WIDTH			XRES(32)
#define DISC_ICON_SPACER		XRES(72)

extern int					g_iArenaMode;
extern int					g_iCannotFire;
extern float				g_iaDiscColors[33][3];

class CDiscHud
{
public:
	void	Init( void );
	void	VidInit( void );
	void	Draw( float flTime, int intermission );

	int		MsgFunc_StartRnd( const char *pszName, int iSize, void *pbuf );
	int		MsgFunc_EndRnd( const char *pszName, int iSize, void *pbuf );
	int		MsgFunc_ScoreInfo( const char *pszName, int iSize, void *pbuf );
	int		MsgFunc_TeamInfo( const char *pszName, int iSize, void *pbuf );
	int		MsgFunc_Powerup( const char *pszName, int iSize, void *pbuf );
	int		MsgFunc_Reward( const char *pszName, int iSize, void *pbuf );
	int		MsgFunc_Frozen( const char *pszName, int iSize, void *pbuf );

	// The round windows go away when the server changes the game mode.
	void	HideRounds( void );

	int		KeyInput( int down, int keynum, const char *pszCurrentBinding );

	void	ShowScoreBoard( void )		{ m_bScores = true; }
	void	HideScoreBoard( void )		{ m_bScores = false; }
	bool	IsScoreBoardVisible( void )	{ return m_bScores; }

	void	DeathMsg( int killer, int victim );
	void	GetAllPlayersInfo( void );

	// Discs the player can throw now, and the power-up on them (POW_ flags).
	int		Discs( void );
	int		Powerups( void )			{ return m_iPowerups; }

	// A round is about to start or has just ended, so throws do nothing.
	bool	RoundWindowUp( void )		{ return m_iRoundWindow != ROUND_NONE; }

private:
	enum { ROUND_NONE = 0, ROUND_START, ROUND_END };

	void	DrawRound( void );
	void	DrawReward( float flTime );
	void	DrawPowerups( void );
	void	DrawSpectator( void );
	void	DrawScores( void );
	void	DrawFlatDiscs( void );

	int		ReadClients( int *clients );
	void	ClientList( const int *clients, int count, char *out, int size );

	bool	m_bScores;
	int		m_iPowerups;

	int		m_iRoundWindow;
	char	m_szRound[3][512];			// title, first line, second line

	char	m_szReward[512];
	char	m_szRewardBonus[128];
	float	m_flRewardEnd;

	int		m_iLastKiller;
	float	m_flLastKillerEnd;
};

extern CDiscHud *gViewPort;

#endif
