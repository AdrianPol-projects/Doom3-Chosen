/*
Doom 3 Chosen: lobbies through the Chosen relay server (MIT license, see neo/chosen/LICENSE).
The lobby logic is neo/chosen/chosen_online.cpp, shared with the other Chosen ports.

Lobbies are public: anybody can find and join them (in the game's ONLINE window, the console or the
server's web page). A password makes a lobby private. Doom 3's own multiplayer code was never hardened
against malicious players (see README.md).

Console:
  online_host "name" [map] [players]   opens the lobby and starts a deathmatch server
  online_join "name"        joins it through the relay (no port forwarding)
  online_password PW        optional: a private lobby (the host and every player set the same)
  online_join_policy open|ask|closed   who may join the running game; online_allow / online_deny answer
  online_list, online_say text, online_leave, online_status
  online_server ADDRESS, online_key KEY   your own relay (empty: the public doom3.pi-mole.com)
*/

#include "sys/platform.h"
#include "framework/Common.h"
#include "framework/CmdSystem.h"
#include "framework/CVarSystem.h"
#include "framework/Licensee.h"
#include "framework/FileSystem.h"
#include "framework/Session_local.h"
#include "framework/async/AsyncNetwork.h"
#include "ui/UserInterface.h"

#include "chosen/chosen_online.h"

#define CHOSEN_NAME "Doom 3 Chosen"
#define CHOSEN_VERSION "1.5"
#define CHOSEN_PUBLIC_SERVER "doom3.pi-mole.com"

static idCVar online_server( "online_server", "", CVAR_SYSTEM | CVAR_ARCHIVE, "relay server for online lobbies (empty: " CHOSEN_PUBLIC_SERVER ")" );
static idCVar online_key( "online_key", "", CVAR_SYSTEM | CVAR_ARCHIVE, "key of the relay server" );
static idCVar online_password( "online_password", "", CVAR_SYSTEM, "password of a private lobby (empty: public)" );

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
	// the lobby's bots join once the map runs (spawnServer loads it before the next command)
	for ( int i = 0; i < bots; i++ ) {
		cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "addbot\n" );
	}
}

// Doom 3 Chosen: bots (framework/async/AsyncServer.cpp, chosen/ChosenBots.cpp)
static void Chosen_AddBot_f( const idCmdArgs &args ) {
	int n = args.Argc() > 1 ? atoi( args.Argv( 1 ) ) : 1;
	if ( !idAsyncNetwork::server.IsActive() ) {
		common->Printf( "addbot: host a multiplayer game first\n" );
		return;
	}
	for ( int i = 0; i < n && idAsyncNetwork::server.AddBot() >= 0; i++ ) {
	}
}

static void Chosen_KickBots_f( const idCmdArgs &args ) {
	idAsyncNetwork::server.KickBots();
}

static void Chosen_ConnectTo( int port ) {
	cmdSystem->BufferCommandText( CMD_EXEC_APPEND, va( "connect 127.0.0.1:%d\n", port ) );
}

static void Chosen_Command_f( const idCmdArgs &args ) {
	const char *argv[16];
	int argc = args.Argc();
	idStr cmd = args.Argv( 0 );

	// public lobbies; a password makes one private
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

// the main menu's ONLINE window (below)
static const int kMenuLobbies = 6;
static void Chosen_MenuHost_f( const idCmdArgs &args );
static void Chosen_MenuJoin_f( const idCmdArgs &args );
static void Chosen_PolicyNext_f( const idCmdArgs &args );

void Chosen_EngineInit( void ) {
	static const chosen_engine_t engine = {
		CHOSEN_NAME, CHOSEN_VERSION, CHOSEN_PUBLIC_SERVER, "game/mp/d3dm1", 8,
		Chosen_Print, Chosen_PlayerName, Chosen_GameDir, Chosen_GamePort, Chosen_HostStart, Chosen_ConnectTo, NULL, NULL,
	};
	static const char *const commands[] = { "online_host", "online_join", "online_list", "online_say", "online_leave", "online_status",
		"online_join_policy", "online_allow", "online_deny" };

	Chosen_Init( &engine );
	for ( int i = 0; i < (int)( sizeof( commands ) / sizeof( commands[0] ) ); i++ ) {
		cmdSystem->AddCommand( commands[i], Chosen_Command_f, CMD_FL_SYSTEM, "online lobbies (Doom 3 Chosen)" );
	}
	cmdSystem->AddCommand( "addbot", Chosen_AddBot_f, CMD_FL_SYSTEM, "addbot [count]: bots join the multiplayer game you host (bot_skill 0-3)" );
	cmdSystem->AddCommand( "kickbots", Chosen_KickBots_f, CMD_FL_SYSTEM, "the bots leave the game" );
	// the main menu's ONLINE window runs these
	cmdSystem->AddCommand( "online_menu_host", Chosen_MenuHost_f, CMD_FL_SYSTEM, "host a lobby with the ONLINE window's settings" );
	cmdSystem->AddCommand( "online_policy_next", Chosen_PolicyNext_f, CMD_FL_SYSTEM, "the ONLINE window's join policy button" );
	for ( int i = 0; i < kMenuLobbies; i++ ) {
		cmdSystem->AddCommand( va( "online_join%d", i ), Chosen_MenuJoin_f, CMD_FL_SYSTEM, "join a lobby of the ONLINE window's list" );
	}
}

// ---- the ONLINE window in the main menu ----------------------------------------------------------
//
// Doom 3 draws its menus from guis/mainmenu.gui in the game's own pk4 files, which can't be shipped
// changed (they are id's). So at every start, before the menu loads, Doom 3 Chosen reads the
// player's own guis/mainmenu.gui, adds an ONLINE button and the ONLINE window to the end of its
// Desktop window, and writes the result as a loose file into the player's save folder
// (fs_savepath/<game>/guis/mainmenu.gui), which Doom 3 reads before the pk4 files. The game files
// are never changed: delete that file (or set online_menu 0) and the menu is the original again.

static idCVar online_menu( "online_menu", "1", CVAR_SYSTEM | CVAR_ARCHIVE | CVAR_BOOL, "add the ONLINE window to the main menu (a patched copy of guis/mainmenu.gui in the save folder)" );
static idCVar online_lobbyname( "online_lobbyname", "", CVAR_SYSTEM | CVAR_ARCHIVE, "lobby name for the ONLINE window" );
static idCVar online_map( "online_map", "game/mp/d3dm1", CVAR_SYSTEM | CVAR_ARCHIVE, "map for the ONLINE window" );
static idCVar online_players( "online_players", "8", CVAR_SYSTEM | CVAR_ARCHIVE | CVAR_INTEGER, "players for the ONLINE window" );

#define CHOSEN_MENU_MARK "// Doom 3 Chosen " CHOSEN_VERSION " ONLINE window"
#define CHOSEN_MENU_FILE "guis/mainmenu.gui"

static const char kMenuGui[] =
	"\n" CHOSEN_MENU_MARK " (added at start, see Chosen.cpp; the original is in the game's pk4)\n"
	"windowDef ChosenOnlineButton {\n"
	"	rect 548, 6, 86, 22\n"
	"	backcolor 0, 0, 0, 0.6\n"
	"	bordersize 1\n"
	"	bordercolor 1, 0.5, 0.1, 1\n"
	"	text \"ONLINE\"\n"
	"	textscale 0.3\n"
	"	textalign 1\n"
	"	forecolor 1, 0.7, 0.3, 1\n"
	"	onAction {\n"
	"		set \"ChosenOnline::visible\" \"1\" ;\n"
	"		set \"cmd\" \"exec online_list\" ;\n"
	"	}\n"
	"}\n"
	"windowDef ChosenOnline {\n"
	"	rect 80, 50, 480, 380\n"
	"	visible 0\n"
	"	backcolor 0, 0, 0, 0.92\n"
	"	bordersize 1\n"
	"	bordercolor 1, 0.5, 0.1, 1\n"
	"	windowDef ChosenTitle { rect 10, 6, 460, 24 text \"ONLINE LOBBIES  (public; a password makes yours private)\" textscale 0.3 forecolor 1, 0.7, 0.3, 1 }\n"
	"	windowDef ChosenL1 { rect 10, 36, 110, 20 text \"Password (opt.)\" textscale 0.25 forecolor 1, 1, 1, 1 }\n"
	"	editDef ChosenPassword { rect 130, 36, 330, 20 cvar \"online_password\" liveUpdate 1 maxchars 24 textscale 0.25 forecolor 1, 1, 1, 1 backcolor 0.2, 0.2, 0.2, 1 }\n"
	"	windowDef ChosenL2 { rect 10, 60, 110, 20 text \"Lobby\" textscale 0.25 forecolor 1, 1, 1, 1 }\n"
	"	editDef ChosenName { rect 130, 60, 330, 20 cvar \"online_lobbyname\" liveUpdate 1 maxchars 24 textscale 0.25 forecolor 1, 1, 1, 1 backcolor 0.2, 0.2, 0.2, 1 }\n"
	"	windowDef ChosenL3 { rect 10, 84, 110, 20 text \"Map\" textscale 0.25 forecolor 1, 1, 1, 1 }\n"
	"	editDef ChosenMap { rect 130, 84, 330, 20 cvar \"online_map\" liveUpdate 1 maxchars 40 textscale 0.25 forecolor 1, 1, 1, 1 backcolor 0.2, 0.2, 0.2, 1 }\n"
	"	windowDef ChosenL4 { rect 10, 108, 110, 20 text \"Players\" textscale 0.25 forecolor 1, 1, 1, 1 }\n"
	"	editDef ChosenPlayers { rect 130, 108, 60, 20 cvar \"online_players\" liveUpdate 1 maxchars 2 numeric 1 textscale 0.25 forecolor 1, 1, 1, 1 backcolor 0.2, 0.2, 0.2, 1 }\n"
	"	windowDef ChosenPolicy { rect 210, 108, 250, 20 bordersize 1 bordercolor 1, 0.5, 0.1, 1 text \"gui::online_policy\" textscale 0.22 textalign 1 forecolor 1, 1, 1, 1\n"
	"		onAction { set \"cmd\" \"exec online_policy_next\" ; } }\n"
	"	windowDef ChosenHost { rect 10, 140, 140, 22 bordersize 1 bordercolor 1, 0.5, 0.1, 1 text \"HOST A LOBBY\" textscale 0.25 textalign 1 forecolor 1, 1, 1, 1\n"
	"		onAction { set \"cmd\" \"exec online_menu_host\" ; } }\n"
	"	windowDef ChosenFind { rect 170, 140, 140, 22 bordersize 1 bordercolor 1, 0.5, 0.1, 1 text \"FIND LOBBIES\" textscale 0.25 textalign 1 forecolor 1, 1, 1, 1\n"
	"		onAction { set \"cmd\" \"exec online_list\" ; } }\n"
	"	windowDef ChosenLeave { rect 330, 140, 140, 22 bordersize 1 bordercolor 1, 0.5, 0.1, 1 text \"LEAVE\" textscale 0.25 textalign 1 forecolor 1, 1, 1, 1\n"
	"		onAction { set \"cmd\" \"exec online_leave\" ; } }\n"
	"	windowDef ChosenLobby0 { rect 10, 174, 460, 20 text \"gui::online_lobby0\" textscale 0.25 forecolor 0.8, 0.9, 1, 1 onAction { set \"cmd\" \"exec online_join0\" ; } }\n"
	"	windowDef ChosenLobby1 { rect 10, 196, 460, 20 text \"gui::online_lobby1\" textscale 0.25 forecolor 0.8, 0.9, 1, 1 onAction { set \"cmd\" \"exec online_join1\" ; } }\n"
	"	windowDef ChosenLobby2 { rect 10, 218, 460, 20 text \"gui::online_lobby2\" textscale 0.25 forecolor 0.8, 0.9, 1, 1 onAction { set \"cmd\" \"exec online_join2\" ; } }\n"
	"	windowDef ChosenLobby3 { rect 10, 240, 460, 20 text \"gui::online_lobby3\" textscale 0.25 forecolor 0.8, 0.9, 1, 1 onAction { set \"cmd\" \"exec online_join3\" ; } }\n"
	"	windowDef ChosenLobby4 { rect 10, 262, 460, 20 text \"gui::online_lobby4\" textscale 0.25 forecolor 0.8, 0.9, 1, 1 onAction { set \"cmd\" \"exec online_join4\" ; } }\n"
	"	windowDef ChosenLobby5 { rect 10, 284, 460, 20 text \"gui::online_lobby5\" textscale 0.25 forecolor 0.8, 0.9, 1, 1 onAction { set \"cmd\" \"exec online_join5\" ; } }\n"
	"	windowDef ChosenState { rect 10, 306, 460, 20 text \"gui::online_state\" textscale 0.22 forecolor 1, 1, 0.6, 1 }\n"
	"	windowDef ChosenAllow { rect 10, 330, 110, 22 bordersize 1 bordercolor 0.3, 1, 0.3, 1 text \"gui::online_allow\" textscale 0.22 textalign 1 forecolor 1, 1, 1, 1\n"
	"		onAction { set \"cmd\" \"exec online_allow\" ; } }\n"
	"	windowDef ChosenDeny { rect 130, 330, 110, 22 bordersize 1 bordercolor 1, 0.3, 0.3, 1 text \"gui::online_deny\" textscale 0.22 textalign 1 forecolor 1, 1, 1, 1\n"
	"		onAction { set \"cmd\" \"exec online_deny\" ; } }\n"
	"	windowDef ChosenClose { rect 370, 352, 100, 22 bordersize 1 bordercolor 1, 0.5, 0.1, 1 text \"CLOSE\" textscale 0.25 textalign 1 forecolor 1, 1, 1, 1\n"
	"		onAction { set \"ChosenOnline::visible\" \"0\" ; } }\n"
	"}\n";

static char lobbyNames[kMenuLobbies][32];

// before the session loads the main menu (Common.cpp)
void Chosen_PatchMainMenu( void ) {
	idStr savePath = cvarSystem->GetCVarString( "fs_savepath" );
	idStr basePath = cvarSystem->GetCVarString( "fs_basepath" );
	void *buffer = NULL;
	int len;

	if ( !online_menu.GetBool() ) {
		// back to the original: our copy goes
		len = fileSystem->ReadFile( CHOSEN_MENU_FILE, &buffer );
		if ( len > 0 && strstr( (const char *)buffer, "// Doom 3 Chosen " ) ) {
			fileSystem->RemoveFile( CHOSEN_MENU_FILE );
		}
		if ( buffer ) {
			fileSystem->FreeFile( buffer );
		}
		return;
	}
	if ( !savePath.Icmp( basePath ) ) {
		common->Printf( "Doom 3 Chosen: the save folder is the game folder, so the main menu can't get its ONLINE window (a loose file there\n"
			"loses against the pk4 files); use the console: online_host, online_join.\n" );
		return;
	}

	// an older patched copy (another version, or before the original changed) is made again
	len = fileSystem->ReadFile( CHOSEN_MENU_FILE, &buffer );
	if ( len > 0 && strstr( (const char *)buffer, "// Doom 3 Chosen " ) ) {
		bool const bCurrent = strstr( (const char *)buffer, CHOSEN_MENU_MARK ) != NULL;
		fileSystem->FreeFile( buffer );
		if ( bCurrent ) {
			return;
		}
		fileSystem->RemoveFile( CHOSEN_MENU_FILE );
		len = fileSystem->ReadFile( CHOSEN_MENU_FILE, &buffer );
	}
	if ( len <= 0 || !buffer ) {
		common->Printf( "Doom 3 Chosen: no %s found, so no ONLINE window in the main menu\n", CHOSEN_MENU_FILE );
		return;
	}

	// the windows go just before the last closing brace: the end of the Desktop window
	idStr gui( (const char *)buffer, 0, len );
	fileSystem->FreeFile( buffer );
	int const desktop = gui.Find( "Desktop", false );
	int const close = gui.Last( '}' );
	if ( desktop < 0 || close < desktop ) {
		common->Printf( "Doom 3 Chosen: %s doesn't look like Doom 3's main menu, left as it is\n", CHOSEN_MENU_FILE );
		return;
	}
	idStr patched = gui.Left( close );
	patched += kMenuGui;
	patched += gui.Right( gui.Length() - close );
	patched += "\n" CHOSEN_MENU_MARK "\n";
	if ( fileSystem->WriteFile( CHOSEN_MENU_FILE, patched.c_str(), patched.Length(), "fs_savepath" ) <= 0 ) {
		common->Printf( "Doom 3 Chosen: couldn't write the main menu with the ONLINE window to the save folder\n" );
		return;
	}
	common->Printf( "Doom 3 Chosen: main menu with the ONLINE window written to the save folder (%s)\n", CHOSEN_MENU_FILE );
}

static void Chosen_MenuHost_f( const idCmdArgs &args ) {
	idStr name = online_lobbyname.GetString();
	if ( !name.Length() ) {
		name = cvarSystem->GetCVarString( "ui_name" );
	}
	cmdSystem->BufferCommandText( CMD_EXEC_APPEND, va( "online_host \"%s\" \"%s\" %d\n", name.c_str(), online_map.GetString(),
		idMath::ClampInt( 2, 8, online_players.GetInteger() ) ) );
}

// the ONLINE window's join policy button: open -> ask -> closed -> open
static void Chosen_PolicyNext_f( const idCmdArgs &args ) {
	idStr p = Chosen_GetJoinPolicy();
	Chosen_SetJoinPolicy( p == "open" ? "ask" : p == "ask" ? "closed" : "open" );
}

static void Chosen_MenuJoin_f( const idCmdArgs &args ) {
	int const i = atoi( args.Argv( 0 ) + strlen( "online_join" ) );
	if ( i >= 0 && i < kMenuLobbies && lobbyNames[i][0] ) {
		cmdSystem->BufferCommandText( CMD_EXEC_APPEND, va( "online_join \"%s\"\n", lobbyNames[i] ) );
	}
}

// the lobbies and the last message for the ONLINE window (gui::online_lobby0.., gui::online_state)
static void Chosen_UpdateMenu( void ) {
	static idStr lastLobbies, lastState = "-";
	idUserInterface *gui = sessLocal.guiMainMenu;
	if ( !gui ) {
		return;
	}
	static idStr lastPolicy, lastRequest = "-";
	bool changed = false;
	if ( lastState != Chosen_State() ) {
		lastState = Chosen_State();
		gui->SetStateString( "online_state", lastState.c_str() );
		changed = true;
	}
	if ( lastPolicy != Chosen_GetJoinPolicy() ) {
		lastPolicy = Chosen_GetJoinPolicy();
		gui->SetStateString( "online_policy", lastPolicy == "open" ? "Join during game: anybody" :
			lastPolicy == "ask" ? "Join during game: I let them in" : "Join during game: locked" );
		changed = true;
	}
	if ( lastRequest != Chosen_JoinRequest() ) {
		lastRequest = Chosen_JoinRequest();
		gui->SetStateString( "online_allow", lastRequest.Length() ? va( "LET %s IN", lastRequest.c_str() ) : "" );
		gui->SetStateString( "online_deny", lastRequest.Length() ? "NO" : "" );
		changed = true;
	}
	if ( changed ) {
		gui->StateChanged( com_frameTime );
	}
	if ( lastLobbies == Chosen_Lobbies() ) {
		return;
	}
	lastLobbies = Chosen_Lobbies();
	const char *p = lastLobbies.c_str();
	for ( int i = 0; i < kMenuLobbies; i++ ) {
		char field[4][32];
		memset( field, 0, sizeof( field ) );
		for ( int f = 0; f < 4 && *p && *p != '\n'; f++ ) {
			int n = 0;
			while ( *p && *p != '\t' && *p != '\n' ) {
				if ( n < 31 ) {
					field[f][n++] = *p;
				}
				p++;
			}
			if ( *p == '\t' ) {
				p++;
			}
		}
		while ( *p && *p != '\n' ) {
			p++;
		}
		if ( *p == '\n' ) {
			p++;
		}
		idStr::Copynz( lobbyNames[i], field[0], sizeof( lobbyNames[i] ) );
		gui->SetStateString( va( "online_lobby%d", i ), field[0][0] ? va( "%s   %s/%s players   (click to join)", field[0], field[2], field[3] ) : "" );
	}
	gui->StateChanged( com_frameTime );
}

void Chosen_EngineFrame( void ) {
	Chosen_Frame();
	Chosen_UpdateMenu();
}

void Chosen_EngineShutdown( void ) {
	Chosen_Shutdown();
}
