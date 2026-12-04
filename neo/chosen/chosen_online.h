/*
 Chosen online lobbies: the engine-neutral part (MIT license, see LICENSE).

 Used by Doom Chosen, Quake Chosen and Doom 3 Chosen (and in spirit the same as Half-Life Chosen's
 online.cpp). Lobbies live on a relay server (NotBlood Chosen's server/relay.py); the game's own
 UDP traffic travels through it (netrelay.h), so nobody forwards ports:

   host:    relay -> one local UDP socket per remote player -> the game's server port
   player:  the game connects to 127.0.0.1:<tunnel port> like to any server

 The engine gives a few callbacks (chosen_engine_t) and forwards its console commands
 online_host / online_join / online_list / online_say / online_leave / online_status /
 online_server / online_key / online_password / online_join_policy / online_allow / online_deny to
 Chosen_Command(). Chosen_Frame() every frame does
 the rest; nothing here blocks.
*/

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    const char *name;            /* "Doom Chosen": lobbies only match the same name and version */
    const char *version;         /* "1.0" */
    const char *publicServer;    /* used while online_server is empty */
    const char *defaultMap;      /* online_host without a map */
    int maxPlayersLimit;         /* the engine's player limit */

    void (*print)(const char *line);          /* a console line (no newline at the end) */
    const char *(*playerName)(void);
    const char *(*gameDir)(void);             /* game data / mod: everybody in a lobby needs the same */
    int (*gamePort)(void);                    /* the UDP port the host's game server listens on */
    /* host: the lobby is open, start the game server (map, players, bots) */
    void (*hostStart)(const char *map, int maxPlayers, int bots);
    /* player: the tunnel is up, connect to 127.0.0.1:port */
    void (*connectTo)(int port);
    /* optional: a chat line from the lobby (who may be empty) */
    void (*chat)(const char *who, const char *text);
    /* optional: the dashboard's stats as JSON (see NotBlood Chosen's online.cpp), NULL if none */
    const char *(*stats)(void);
} chosen_engine_t;

void Chosen_Init(const chosen_engine_t *engine);

/* argv[0] is the command name (online_host, ...); returns 0 when it isn't one of ours */
int Chosen_Command(int argc, const char *const *argv);

/* every frame */
void Chosen_Frame(void);
void Chosen_Shutdown(void);

/* for menus: the last status message, the lobbies of the last list (a line each:
   name \t host \t players \t max \t playing 0/1 \t locked 0/1) and whether a lobby is open/joined */
const char *Chosen_State(void);
const char *Chosen_Lobbies(void);
int Chosen_InLobby(void);
/* connecting, or waiting for the server's answer (a list, a lobby being opened or joined) */
int Chosen_Busy(void);

/* who may join while the host's game runs: "open", "ask" (the host answers each player) or "closed" */
const char *Chosen_GetJoinPolicy(void);
void Chosen_SetJoinPolicy(const char *policy);
/* host, policy "ask": the oldest player waiting for an answer ("" when nobody waits), and the answer */
const char *Chosen_JoinRequest(void);
void Chosen_AnswerJoin(int yes);

/* settings (the engine saves them in its config) */
const char *Chosen_GetServer(void);
const char *Chosen_GetKey(void);
void Chosen_SetServer(const char *server);
void Chosen_SetKey(const char *key);
void Chosen_SetPassword(const char *password);

#ifdef __cplusplus
}
#endif
