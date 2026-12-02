/*
Doom 3 Chosen: lobbies through the Chosen relay server (MIT license, see neo/chosen/LICENSE).
The lobby logic is neo/chosen/chosen_online.cpp, shared with the other Chosen ports.

Doom 3's multiplayer code is not safe against malicious players (see README.md): so Doom 3 Chosen
only has PRIVATE lobbies. Hosting and joining need online_password, which only the friends you
trust know; the relay lets nobody in without it.

Console:
  online_password PW        required: the host and every player set the same
  online_host "name" [map] [players]   opens the lobby and starts a deathmatch server
  online_join "name"        joins it through the relay (no port forwarding)
  online_list, online_say text, online_leave, online_status
  online_server ADDRESS, online_key KEY   your own relay (empty: the public doom3.pi-mole.com)
*/

#include "sys/platform.h"
#include "framework/Common.h"
#include "framework/CmdSystem.h"
#include "framework/CVarSystem.h"
#include "framework/Licensee.h"

#include "chosen/chosen_online.h"

#define CHOSEN_NAME "Doom 3 Chosen"
#define CHOSEN_VERSION "1.0"
#define CHOSEN_PUBLIC_SERVER "doom3.pi-mole.com"

static idCVar online_server( "online_server", "", CVAR_SYSTEM | CVAR_ARCHIVE, "relay server for online lobbies (empty: " CHOSEN_PUBLIC_SERVER ")" );
static idCVar online_key( "online_key", "", CVAR_SYSTEM | CVAR_ARCHIVE, "key of the relay server" );
static idCVar online_password( "online_password", "", CVAR_SYSTEM, "password of the private lobby (required)" );

static void Chosen_Print( const char *line ) {
	common->Printf( "%s\n", line );
}

static const char *Chosen_PlayerName( void ) {
	return cvarSystem->GetCVarString( "ui_name" );
}

static const char *Chosen_GameDir( void ) {
	const char *game = cvarSystem->GetCVarString( "fs_game" );
	return game[0] ? game : BASE_GAMEDIR;
}

static int Chosen_GamePort( void ) {
	int port = cvarSystem->GetCVarInteger( "net_port" );
	return port > 0 ? port : PORT_SERVER;
}

static void Chosen_HostStart( const char *map, int maxPlayers, int bots ) {
	cmdSystem->BufferCommandText( CMD_EXEC_APPEND, va( "si_gameType Deathmatch; si_maxPlayers %d; si_map %s; spawnServer\n", maxPlayers, map ) );
}

static void Chosen_ConnectTo( int port ) {
	cmdSystem->BufferCommandText( CMD_EXEC_APPEND, va( "connect 127.0.0.1:%d\n", port ) );
}

static void Chosen_Command_f( const idCmdArgs &args ) {
	const char *argv[16];
	int argc = args.Argc();
	idStr cmd = args.Argv( 0 );

	if ( ( cmd == "online_host" || cmd == "online_join" ) && !online_password.GetString()[0] ) {
		common->Printf( "Doom 3's multiplayer code is not safe with strangers: Doom 3 Chosen only has private lobbies.\n"
			"Set the same  online_password  as your friends first, and only play with people you trust.\n" );
		return;
	}
	if ( argc > 16 ) {
		argc = 16;
	}
	for ( int i = 0; i < argc; i++ ) {
		argv[i] = args.Argv( i );
	}
	Chosen_SetServer( online_server.GetString() );
	Chosen_SetKey( online_key.GetString() );
	Chosen_SetPassword( online_password.GetString() );
	Chosen_Command( argc, argv );
}

void Chosen_EngineInit( void ) {
	static const chosen_engine_t engine = {
		CHOSEN_NAME, CHOSEN_VERSION, CHOSEN_PUBLIC_SERVER, "game/mp/d3dm1", 8,
		Chosen_Print, Chosen_PlayerName, Chosen_GameDir, Chosen_GamePort, Chosen_HostStart, Chosen_ConnectTo, NULL, NULL,
	};
	static const char *const commands[] = { "online_host", "online_join", "online_list", "online_say", "online_leave", "online_status" };

	Chosen_Init( &engine );
	for ( int i = 0; i < (int)( sizeof( commands ) / sizeof( commands[0] ) ); i++ ) {
		cmdSystem->AddCommand( commands[i], Chosen_Command_f, CMD_FL_SYSTEM, "online lobbies (Doom 3 Chosen)" );
	}
}

void Chosen_EngineFrame( void ) {
	Chosen_Frame();
}

void Chosen_EngineShutdown( void ) {
	Chosen_Shutdown();
}
