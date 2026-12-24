/*
steam_helper.c - gets sign-in tickets and server lists from the Steam client that's running on this machine
Copyright (C) 2026 Madison

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
documentation files (the "Software"), to deal in the Software without restriction, including without limitation
the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and
to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of
the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO
THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
IN THE SOFTWARE.

It speaks Xash3D FWGS's steam broker protocol, with two additions. See README.md. It's a program of its own because
the engine is GPL and Valve's library isn't. Nothing of Valve's is in here: the library is loaded from wherever
this machine already has it.

    steam-helper APPID GAMEDIR        prints "port N" and serves that game until its parent exits
    steam-helper APPID GAMEDIR list   prints the public servers and exits
    steam-helper APPID GAMEDIR check  says whether Steam is running, signed in and owns the game

It never prints a ticket or a SteamID.
*/
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define MAX_PAYLOAD 4096
#define MAX_SERVERS 500
#define LIST_SECONDS 12

static uint32_t app_id;
static const char *game_dir;
static volatile sig_atomic_t stopping;

static void Log( const char *format, ... )
{
	va_list args;

	va_start( args, format );
	fputs( "[steam] ", stderr );
	vfprintf( stderr, format, args );
	fputc( '\n', stderr );
	va_end( args );
}

static double Now( void )
{
	struct timespec t;

	clock_gettime( CLOCK_MONOTONIC, &t );
	return t.tv_sec + t.tv_nsec * 1e-9;
}

/*
================================================================================
Valve's library: the C functions of steam_api_flat.h that this needs
================================================================================
*/
typedef struct { char key[256], value[256]; } filter_t;

// gameserveritem_t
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

// ISteamMatchmakingServerListResponse, as a C++ object with three virtual functions
typedef struct responder_s responder_t;
typedef struct
{
	void (*answered)( responder_t *, void *request, int index );
	void (*failed)( responder_t *, void *request, int index );
	void (*complete)( responder_t *, void *request, int response );
} responder_calls_t;
struct responder_s { const responder_calls_t *calls; };

static struct
{
	int (*InitFlat)( char *message );
	void (*Shutdown)( void );
	void (*RunCallbacks)( void );
	void *(*User)( void );
	void *(*Apps)( void );
	void *(*Servers)( void );
	bool (*LoggedOn)( void *user );
	uint64_t (*SteamID)( void *user );
	bool (*Owned)( void *apps, uint32_t app );
	int (*Initiate)( void *user, void *blob, int size, uint64_t server, uint32_t ip, uint16_t port, bool secure );
	void (*Terminate)( void *user, uint32_t ip, uint16_t port );
	void *(*Request)( void *servers, uint32_t app, filter_t **filters, uint32_t count, responder_t *responder );
	void (*Release)( void *servers, void *request );
	server_t *(*Details)( void *servers, void *request, int index );
} steam;
static bool steam_ready;

static const char *LoadLibrary( void )
{
	static const struct { void *where; const char *name; } calls[] =
	{
		{ &steam.InitFlat, "SteamAPI_InitFlat" },
		{ &steam.Shutdown, "SteamAPI_Shutdown" },
		{ &steam.RunCallbacks, "SteamAPI_RunCallbacks" },
		{ &steam.User, "SteamAPI_SteamUser_v023" },
		{ &steam.Apps, "SteamAPI_SteamApps_v009" },
		{ &steam.Servers, "SteamAPI_SteamMatchmakingServers_v002" },
		{ &steam.LoggedOn, "SteamAPI_ISteamUser_BLoggedOn" },
		{ &steam.SteamID, "SteamAPI_ISteamUser_GetSteamID" },
		{ &steam.Owned, "SteamAPI_ISteamApps_BIsSubscribedApp" },
		{ &steam.Initiate, "SteamAPI_ISteamUser_InitiateGameConnection_DEPRECATED" },
		{ &steam.Terminate, "SteamAPI_ISteamUser_TerminateGameConnection_DEPRECATED" },
		{ &steam.Request, "SteamAPI_ISteamMatchmakingServers_RequestInternetServerList" },
		{ &steam.Release, "SteamAPI_ISteamMatchmakingServers_ReleaseRequest" },
		{ &steam.Details, "SteamAPI_ISteamMatchmakingServers_GetServerDetails" },
	};
	const char *places[] =
	{
		getenv( "STEAM_HELPER_LIBRARY" ),
		"/opt/steamvr/bin/linuxarm64/libsteam_api.so", // SteamVR's own copy, on the Frame
		"/run/host/opt/steamvr/bin/linuxarm64/libsteam_api.so", // the same from inside Steam's container
		"libsteam_api.so",
	};
	void *library = NULL;

	for( size_t i = 0; i < sizeof( places ) / sizeof( places[0] ) && !library; i++ )
		if( places[i] ) library = dlopen( places[i], RTLD_NOW );
	if( !library ) return "library";
	for( size_t i = 0; i < sizeof( calls ) / sizeof( calls[0] ); i++ )
	{
		void *call = dlsym( library, calls[i].name );

		if( !call )
		{
			Log( "this Steam library has no %s", calls[i].name );
			return "library";
		}
		memcpy( calls[i].where, &call, sizeof( call ));
	}
	return NULL;
}

// Only when something needs it, because from here on Steam shows you as playing the game.
// Gives NULL, or the reason it can't: library, nosteam, offline or notowned.
static const char *StartSteam( void )
{
	static bool loaded;
	char message[1024] = "", app[16];
	const char *problem;
	int result;

	if( !steam_ready )
	{
		if( !loaded && ( problem = LoadLibrary( ))) return problem;
		loaded = true;
		snprintf( app, sizeof( app ), "%u", app_id );
		setenv( "SteamAppId", app, 1 );
		setenv( "SteamGameId", app, 1 );
		if(( result = steam.InitFlat( message )) != 0 )
		{
			message[sizeof( message ) - 1] = 0;
			Log( "Steam wouldn't start (%d): %s", result, message );
			return result == 2 ? "nosteam" : "init";
		}
		steam_ready = true;
	}
	if( !steam.LoggedOn( steam.User( )))
	{
		// a client that has just started needs a moment
		const double end = Now() + 3.0;

		while( !steam.LoggedOn( steam.User( )) && Now() < end )
		{
			steam.RunCallbacks();
			usleep( 50000 );
		}
		if( !steam.LoggedOn( steam.User( ))) return "offline";
	}
	if( !steam.Owned( steam.Apps(), app_id )) return "notowned";
	return NULL;
}

static void StopSteam( void )
{
	if( steam_ready ) steam.Shutdown();
	steam_ready = false;
}

/*
================================================================================
The engine's connection
================================================================================
*/
static struct
{
	int socket;
	bool active;
	uint8_t in[MAX_PAYLOAD + 6];
	size_t in_size;
	uint32_t server_ip;
	uint16_t server_port;
	bool ticket_out;
} client = { .socket = -1 };

static void SendFrame( const void *payload, size_t size )
{
	uint8_t frame[MAX_PAYLOAD + 6] = "SBRK";
	size_t sent = 0;

	if( client.socket < 0 || size > MAX_PAYLOAD ) return;
	frame[4] = size & 0xff;
	frame[5] = size >> 8;
	memcpy( frame + 6, payload, size );
	while( sent < size + 6 )
	{
		const ssize_t n = send( client.socket, frame + sent, size + 6 - sent, MSG_NOSIGNAL );

		if( n < 0 && errno == EINTR && !stopping ) continue;
		if( n <= 0 ) return; // the read side notices that it's gone
		sent += n;
	}
	explicit_bzero( frame, sizeof( frame ));
}

static void SendText( const char *format, ... )
{
	char text[1024];
	va_list args;
	int size;

	va_start( args, format );
	size = vsnprintf( text, sizeof( text ), format, args );
	va_end( args );
	if( size > 0 ) SendFrame( text, size < (int)sizeof( text ) ? (size_t)size : sizeof( text ) - 1 );
}

static void EndTicket( void )
{
	if( client.ticket_out && steam_ready )
		steam.Terminate( steam.User(), client.server_ip, client.server_port );
	client.ticket_out = false;
}

static void Put32( uint8_t *out, uint32_t v )
{
	for( int i = 0; i < 4; i++ ) out[i] = v >> ( i * 8 );
}

// sb_connect IP:PORT SERVER_STEAMID SECURE CHALLENGE
static void Connect( const char *line )
{
	char address[64], ip[64];
	unsigned long long server;
	int secure, challenge, port, size;
	uint8_t reply[27 + 2048] = "sb_connect\n";
	struct in_addr parsed;
	const char *problem;

	if( sscanf( line, "sb_connect %63s %llu %d %d", address, &server, &secure, &challenge ) != 4
		|| sscanf( address, "%63[0-9.]:%d", ip, &port ) != 2 || port <= 0 || port > 65535
		|| inet_pton( AF_INET, ip, &parsed ) != 1 )
	{
		Log( "a request it didn't understand" );
		return;
	}
	EndTicket();
	if(( problem = StartSteam( )))
	{
		Log( "no ticket: %s", problem );
		SendText( "sb_error\n%d %s", challenge, problem );
		return;
	}
	client.server_ip = ntohl( parsed.s_addr );
	client.server_port = port;
	size = steam.Initiate( steam.User(), reply + 27, 2048, server, client.server_ip, client.server_port, secure != 0 );
	if( size <= 0 || size > 2048 )
	{
		Log( "Steam gave no ticket" );
		SendText( "sb_error\n%d noticket", challenge );
		return;
	}
	client.ticket_out = true;
	const uint64_t id = steam.SteamID( steam.User( ));
	Put32( reply + 11, challenge );
	Put32( reply + 15, (uint32_t)id );
	Put32( reply + 19, (uint32_t)( id >> 32 ));
	Put32( reply + 23, size );
	SendFrame( reply, 27 + size );
	explicit_bzero( reply, sizeof( reply ));
	Log( "gave the game a ticket for %s", address );
}

/*
================================================================================
Server list
================================================================================
*/
static struct
{
	void *request;
	double end;
	int count;
	bool print, done;
} list;

static void Clean( char *text, size_t size )
{
	text[size - 1] = 0;
	for( ; *text; text++ )
		if( (unsigned char)*text < 32 || *text == '\\' || *text == '"' || *text == ';' ) *text = ' ';
}

static void ListAnswered( responder_t *self, void *request, int index )
{
	const server_t *found = steam.Details( steam.Servers(), request, index );
	server_t s;
	struct in_addr ip;
	char address[INET_ADDRSTRLEN] = "";

	if( !found || list.count >= MAX_SERVERS ) return;
	s = *found;
	Clean( s.game_dir, sizeof( s.game_dir ));
	Clean( s.map, sizeof( s.map ));
	Clean( s.name, sizeof( s.name ));
	if( strcasecmp( s.game_dir, game_dir )) return;
	if( s.players > s.max_players ) return; // a relay for spectators: it shows 255 players and lets nobody in
	ip.s_addr = htonl( s.ip );
	inet_ntop( AF_INET, &ip, address, sizeof( address ));
	list.count++;
	if( list.print )
		printf( "%4d ms %2d/%-2d bots %-2d %s %s %-20s %s\n", s.ping, s.players, s.max_players, s.bots,
			s.secure ? "VAC" : "   ", s.password ? "locked" : "      ", s.map, s.name );
	else SendText( "sb_server\n%s:%u\n%d\n%d\n%d\n%d\n%d\n%d\n%s\n%s", address, s.port, s.ping, s.players,
		s.max_players, s.bots, s.password, s.secure, s.map, s.name );
}

static void ListFailed( responder_t *self, void *request, int index ) { }
static void ListComplete( responder_t *self, void *request, int response ) { list.done = true; }

static void StopList( void )
{
	if( list.request ) steam.Release( steam.Servers(), list.request );
	list.request = NULL;
}

static const char *StartList( bool print )
{
	static const responder_calls_t calls = { ListAnswered, ListFailed, ListComplete };
	static responder_t responder = { &calls };
	static filter_t filter;
	filter_t *filters = &filter;
	const char *problem = StartSteam();

	if( problem ) return problem;
	StopList();
	snprintf( filter.key, sizeof( filter.key ), "gamedir" );
	snprintf( filter.value, sizeof( filter.value ), "%s", game_dir );
	memset( &list, 0, sizeof( list ));
	list.print = print;
	list.end = Now() + LIST_SECONDS;
	list.request = steam.Request( steam.Servers(), app_id, &filters, 1, &responder );
	return list.request ? NULL : "nolist";
}

static void UpdateList( void )
{
	if( !list.request || ( !list.done && Now() < list.end )) return;
	StopList();
	Log( "%d public servers", list.count );
	if( !list.print ) SendText( "sb_serversdone\n%d", list.count );
}

/*
================================================================================
Requests
================================================================================
*/
static void Drop( void )
{
	EndTicket();
	StopList();
	if( client.socket >= 0 ) close( client.socket );
	client.socket = -1;
	client.active = false;
	client.in_size = 0;
	StopSteam();
}

static void Request( char *line )
{
	const char *problem;

	if( !strncmp( line, "sb_gamedir ", 11 ))
	{
		client.active = !strcasecmp( line + 11, game_dir );
		if( !client.active ) Log( "that isn't the game this was started for" );
	}
	else if( !strcmp( line, "sb_terminate" )) Drop();
	else if( !client.active ) return;
	else if( !strncmp( line, "sb_connect ", 11 )) Connect( line );
	else if( !strncmp( line, "sb_disconnect", 13 )) EndTicket();
	else if( !strcmp( line, "sb_servers" ))
	{
		if(( problem = StartList( false )))
		{
			Log( "no server list: %s", problem );
			SendText( "sb_error\n0 %s", problem );
		}
	}
}

static void Read( void )
{
	const ssize_t n = recv( client.socket, client.in + client.in_size, sizeof( client.in ) - client.in_size, 0 );

	if( n < 0 && errno == EINTR ) return;
	if( n <= 0 ) { Drop(); return; }
	client.in_size += n;
	while( client.socket >= 0 && client.in_size >= 6 )
	{
		const size_t size = client.in[4] | client.in[5] << 8;
		char line[256];

		if( memcmp( client.in, "SBRK", 4 ) || size > MAX_PAYLOAD ) { Drop(); return; }
		if( client.in_size < size + 6 ) return;
		const size_t length = size < sizeof( line ) ? size : sizeof( line ) - 1;
		memcpy( line, client.in + 6, length );
		line[length] = 0;
		client.in_size -= size + 6;
		memmove( client.in, client.in + size + 6, client.in_size );
		Request( line );
	}
}

static void Stop( int signal ) { stopping = 1; }

static int Serve( void )
{
	struct sockaddr_in address = { .sin_family = AF_INET, .sin_addr.s_addr = htonl( INADDR_LOOPBACK ) };
	socklen_t size = sizeof( address );
	const int listener = socket( AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0 );
	const char *port = getenv( "STEAM_HELPER_PORT" );

	if( port ) address.sin_port = htons( atoi( port ));
	if( listener < 0 || bind( listener, (struct sockaddr *)&address, size ) || listen( listener, 1 )
		|| getsockname( listener, (struct sockaddr *)&address, &size ))
	{
		Log( "couldn't listen: %s", strerror( errno ));
		return 1;
	}
	printf( "port %u\n", ntohs( address.sin_port ));
	fflush( stdout );
	while( !stopping )
	{
		struct pollfd fds[2] = { { listener, POLLIN, 0 }, { client.socket, POLLIN, 0 } };

		if( poll( fds, 2, steam_ready ? 50 : -1 ) < 0 && errno != EINTR ) break;
		if( stopping ) break;
		if( client.socket >= 0 && fds[1].revents ) Read();
		if( fds[0].revents & POLLIN )
		{
			const int s = accept4( listener, NULL, NULL, SOCK_CLOEXEC );
			const int one = 1;

			if( s >= 0 && client.socket >= 0 ) close( s ); // one game at a time
			else if( s >= 0 )
			{
				setsockopt( s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof( one ));
				client.socket = s;
			}
		}
		if( steam_ready )
		{
			steam.RunCallbacks();
			UpdateList();
		}
	}
	Drop();
	return 0;
}

int main( int argc, char **argv )
{
	const struct sigaction action = { .sa_handler = Stop };
	const char *problem;

	if( argc < 3 || !( app_id = strtoul( argv[1], NULL, 10 )))
	{
		fprintf( stderr, "usage: steam-helper APPID GAMEDIR [list|check]\n" );
		return 2;
	}
	game_dir = argv[2];
	sigaction( SIGTERM, &action, NULL );
	sigaction( SIGINT, &action, NULL );
	if( argc > 3 && !strcmp( argv[3], "check" ))
	{
		problem = StartSteam();
		puts( problem ? problem : "ok" );
		StopSteam();
		return problem != NULL;
	}
	if( argc > 3 && !strcmp( argv[3], "list" ))
	{
		if(( problem = StartList( true ))) { puts( problem ); StopSteam(); return 1; }
		while( list.request && !stopping )
		{
			steam.RunCallbacks();
			UpdateList();
			usleep( 20000 );
		}
		StopList();
		StopSteam();
		return 0;
	}
	// The launcher turns into the game, so its exit is ours too
	prctl( PR_SET_PDEATHSIG, SIGTERM );
	if( getppid() == 1 && !getenv( "STEAM_HELPER_PORT" )) return 0;
	return Serve();
}
