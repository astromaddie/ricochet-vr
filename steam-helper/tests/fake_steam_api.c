// A stand-in for Valve's libsteam_api.so, so the helper can be tested without Steam or an account. Point
// STEAM_HELPER_LIBRARY at it. FAKE_STEAM picks what goes wrong: nosteam, offline, notowned, noticket or slow.
// Its ticket is plainly not one, and a server that checks turns it down.
//
//     gcc -shared -fPIC fake_steam_api.c -o fake_steam_api.so
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct
{
	uint16_t port, query_port;
	uint32_t ip;
	int32_t ping;
	bool answered, do_not_refresh;
	char game_dir[32], map[32], description[64];
	uint32_t app;
	int32_t players, max_players, bots;
	bool password, secure;
	uint32_t last_played;
	int32_t version;
	char name[64], tags[128];
	uint8_t steam_id[8];
} server_t;

typedef struct responder_s { void (**calls)(); } responder_t;

// 192.0.2.x is set aside for documentation, so there's never anybody there
static server_t servers[] =
{
	{ 27030, 27030, 0x7f000001, 5, true, false, "ricochet", "rc_deathmatch", "Ricochet", 60, 1, 8, 0, false, false, 0, 48, "Our own test server" },
	{ 27015, 27015, 0xc0000201, 48, true, false, "ricochet", "rc_arena", "Ricochet", 60, 6, 16, 2, false, true, 0, 48, "Secure \\ server; \"quoted\"" },
	{ 27015, 27015, 0xc0000202, 131, true, false, "Ricochet", "rc_deathmatch2", "Ricochet", 60, 0, 32, 0, true, false, 0, 48, "Locked server" },
	{ 27015, 27015, 0xc0000203, 20, true, false, "valve", "crossfire", "Half-Life", 70, 9, 32, 0, false, true, 0, 48, "Another game" },
};
static responder_t *waiting;
static int object;

static bool Fake( const char *what )
{
	const char *mode = getenv( "FAKE_STEAM" );

	return mode && !strcmp( mode, what );
}

int SteamAPI_InitFlat( char *message )
{
	if( !Fake( "nosteam" )) return 0;
	strcpy( message, "fake: no Steam" );
	return 2;
}

void SteamAPI_Shutdown( void ) { fputs( "[fake steam] shut down\n", stderr ); }
void *SteamAPI_SteamUser_v023( void ) { return &object; }
void *SteamAPI_SteamApps_v009( void ) { return &object; }
void *SteamAPI_SteamMatchmakingServers_v002( void ) { return &object; }
bool SteamAPI_ISteamUser_BLoggedOn( void *self ) { return !Fake( "offline" ); }
uint64_t SteamAPI_ISteamUser_GetSteamID( void *self ) { return 1; }
bool SteamAPI_ISteamApps_BIsSubscribedApp( void *self, uint32_t app ) { return !Fake( "notowned" ); }

int SteamAPI_ISteamUser_InitiateGameConnection_DEPRECATED( void *self, void *blob, int size, uint64_t server, uint32_t ip,
	uint16_t port, bool secure )
{
	static const char text[] = "NOT A STEAM TICKET";

	fprintf( stderr, "[fake steam] ticket asked for %08x:%u, server %s SteamID, secure %d\n", ip, port,
		server ? "with a" : "without a", secure );
	if( Fake( "noticket" )) return 0;
	if( Fake( "slow" )) sleep( 12 );
	memcpy( blob, text, sizeof( text ));
	return sizeof( text );
}

void SteamAPI_ISteamUser_TerminateGameConnection_DEPRECATED( void *self, uint32_t ip, uint16_t port )
{
	fprintf( stderr, "[fake steam] ticket for %08x:%u ended\n", ip, port );
}

void *SteamAPI_ISteamMatchmakingServers_RequestInternetServerList( void *self, uint32_t app, char ***filters,
	uint32_t count, responder_t *responder )
{
	waiting = responder;
	return &object;
}

void SteamAPI_ISteamMatchmakingServers_ReleaseRequest( void *self, void *request ) { waiting = NULL; }
server_t *SteamAPI_ISteamMatchmakingServers_GetServerDetails( void *self, void *request, int i ) { return &servers[i]; }

void SteamAPI_RunCallbacks( void )
{
	responder_t *responder = waiting;

	if( !responder ) return;
	waiting = NULL;
	for( int i = 0; i < (int)( sizeof( servers ) / sizeof( servers[0] )); i++ )
		((void (*)( void *, void *, int ))responder->calls[0])( responder, &object, i );
	((void (*)( void *, void *, int ))responder->calls[2])( responder, &object, 0 );
}
