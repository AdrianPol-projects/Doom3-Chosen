// Chosen online lobbies, engine-neutral (MIT license, see LICENSE); see chosen_online.h.
// The protocol is NotBlood Chosen's relay protocol (server/relay.py), the same as Half-Life Chosen's
// online.cpp, so one relay server runs games of every Chosen port and its dashboard shows them.

#include <chrono>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>

#include "netrelay.h"
#include "chosen_online.h"

namespace {

enum Step
{
    kStepIdle,
    kStepConnecting,   // relay connection, then the action below
    kStepWaitHosted,
    kStepWaitJoined,
    kStepWaitPort,     // joined: waiting for the tunnel's local UDP port
    kStepWaitList,
    kStepHost,         // a lobby is open (this game is the host)
    kStepClient,       // playing in someone's lobby
};

enum Action { kActNone, kActHost, kActJoin, kActList };

chosen_engine_t E;
std::string server, key, password, state, lobbies;
int nStep = kStepIdle;
int nAction = kActNone;
std::string lobbyName, hostMap;
int nMaxPlayers = 4, nBots = 0;
// who may come in while the host's game runs (the relay's join policy): open, ask (the host answers each
// player with online_allow / online_deny) or closed (the lobby is locked)
std::string joinPolicy = "open";
struct JoinRequest { std::string id, player; };
std::deque<JoinRequest> joinRequests;
std::chrono::steady_clock::time_point stepStart, nextStats;

std::string version(void) { return std::string(E.name) + " " + E.version; }

const char *serverAddress(void)
{
#ifdef __EMSCRIPTEN__
    // in the browser an empty server is the relay this page came from (netrelay.cpp asks the page)
    if (server.empty())
        return "";
#endif
    return server.empty() ? (E.publicServer ? E.publicServer : "") : server.c_str();
}

void say(const char *fmt, ...)
{
    char buf[512];
    va_list va;
    va_start(va, fmt);
    vsnprintf(buf, sizeof(buf), fmt, va);
    va_end(va);
    state = buf;
    if (E.print)
        E.print((std::string("Online: ") + buf).c_str());
}

void setStep(int step)
{
    nStep = step;
    stepStart = std::chrono::steady_clock::now();
}

bool stepTimedOut(int seconds) { return std::chrono::steady_clock::now() - stepStart > std::chrono::seconds(seconds); }

std::string msgField(const std::string &s, int nField)
{
    size_t a = 0;
    while (nField-- > 0)
    {
        a = s.find('\t', a);
        if (a == std::string::npos)
            return "";
        a++;
    }
    size_t b = s.find_first_of("\t\n", a);
    return s.substr(a, b == std::string::npos ? std::string::npos : b - a);
}

std::string cleanField(const char *pzText)
{
    std::string s;
    for (const char *p = pzText ? pzText : ""; *p; p++)
        if ((unsigned char)*p >= 32 && *p != '\t' && *p != '"' && *p != ';')
            s += *p;
    return s;
}

std::string gameDir(void) { return cleanField(E.gameDir ? E.gameDir() : ""); }
std::string playerName(void)
{
    std::string n = cleanField(E.playerName ? E.playerName() : "");
    return n.empty() ? "Player" : n.substr(0, 15);
}

// the password itself never leaves the machine: the server compares a hash (as in NotBlood Chosen)
std::string passwordHash(void)
{
    std::string pw = cleanField(password.c_str());
    if (pw.empty())
        return "";
    for (char &c : pw)
        c = (char)tolower((unsigned char)c);
    pw = "notblood-lobby:" + pw;
    return relaySha256Hex(pw.data(), pw.size());
}

void fail(const char *pzWhy)
{
    say("%s", pzWhy);
    relayClose();
    setStep(kStepIdle);
    nAction = kActNone;
}

void start(int action)
{
#ifndef __EMSCRIPTEN__
    if (!serverAddress()[0])
    {
        say("no server: set one with  online_server <address>");
        return;
    }
#endif
    if (nStep == kStepHost || nStep == kStepClient)
    {
        say("already in a lobby; online_leave first");
        return;
    }
    nAction = action;
    if (relayStatus() != kRelayOnline)
    {
        say("connecting to %s ...", serverAddress());
        relayConnect(serverAddress(), key.c_str(), version().c_str());
    }
    setStep(kStepConnecting);   // Chosen_Frame sends the request once connected
}

void sendRequest(void)
{
    if (nAction == kActHost)
    {
        // host <name> <max players> <host name> <mod> <version> <password hash> <join policy>
        relaySendText(("host\t" + lobbyName + "\t" + std::to_string(nMaxPlayers) + "\t" + playerName() + "\t" + gameDir() +
                       "\t" + version() + "\t" + passwordHash() + "\t" + joinPolicy).c_str());
        setStep(kStepWaitHosted);
    }
    else if (nAction == kActJoin)
    {
        relaySendText(("join\t" + lobbyName + "\t" + playerName() + "\t" + gameDir() + "\t" + version() + "\t" + passwordHash()).c_str());
        setStep(kStepWaitJoined);
    }
    else if (nAction == kActList)
    {
        relaySendText("list");
        setStep(kStepWaitList);
    }
}

void listLobbies(const std::string &all)
{
    // after the first line: name host players max state mod version [bots private map]
    size_t p = all.find('\n');
    int n = 0;
    lobbies.clear();
    while (p != std::string::npos)
    {
        size_t e = all.find('\n', p + 1);
        std::string line = all.substr(p + 1, e == std::string::npos ? std::string::npos : e - p - 1);
        p = e;
        // only this port's lobbies of the same game (IWAD, game folder)
        if (msgField(line, 6).compare(0, strlen(E.name), E.name) || msgField(line, 5) != gameDir())
            continue;
        bool const playing = msgField(line, 4) != "waiting", locked = msgField(line, 8) == "1";
        say("\"%s\": host %s, %s/%s players, %s%s%s%s", msgField(line, 0).c_str(), msgField(line, 1).c_str(),
            msgField(line, 2).c_str(), msgField(line, 3).c_str(), msgField(line, 5).empty() ? "?" : msgField(line, 5).c_str(),
            msgField(line, 6) == version() ? "" : (" (" + msgField(line, 6) + ")").c_str(), playing ? ", playing" : "",
            locked ? ", locked" : "");
        lobbies += msgField(line, 0) + "\t" + msgField(line, 1) + "\t" + msgField(line, 2) + "\t" + msgField(line, 3) + "\t" +
            (playing ? "1" : "0") + "\t" + (locked ? "1" : "0") + "\n";
        n++;
    }
    if (!n)
        say("no %s lobbies on %s right now", E.name, serverAddress());
    else
        say("%d lobb%s: online_join \"name\"", n, n == 1 ? "y" : "ies");
}

void handleText(const std::string &msg)
{
    std::string cmd = msgField(msg, 0);
    if (cmd == "error")
    {
        if (nStep == kStepWaitHosted || nStep == kStepWaitJoined || nStep == kStepWaitList)
            fail(msgField(msg, 1).c_str());
        else
            say("server: %s", msgField(msg, 1).c_str());
    }
    else if (cmd == "hosted" && nStep == kStepWaitHosted)
    {
        relaySetHostGamePort(E.gamePort ? E.gamePort() : 0);
        // the host's game starts right away: who comes in after that follows the join policy
        relaySendText("state\tplaying");
        joinRequests.clear();
        setStep(kStepHost);
        say("lobby \"%s\" is open (%s): others pick it in ONLINE, on the server's page or type  online_join \"%s\"",
            lobbyName.c_str(), joinPolicy == "open" ? "anybody can join" : joinPolicy == "ask" ? "you let players in" : "locked",
            lobbyName.c_str());
        if (E.hostStart)
            E.hostStart(hostMap.c_str(), nMaxPlayers, nBots);
    }
    else if (cmd == "joined" && nStep == kStepWaitJoined)
    {
        setStep(kStepWaitPort);
        say("joined \"%s\", opening the tunnel ...", msgField(msg, 1).c_str());
    }
    else if (cmd == "lobbies" && nStep == kStepWaitList)
    {
        listLobbies(msg);
        relayClose();
        setStep(kStepIdle);
        nAction = kActNone;
    }
    else if (cmd == "chat")
    {
        std::string who = msgField(msg, 1), text = msgField(msg, 2);
        if (E.chat)
            E.chat(who.c_str(), text.c_str());
        else if (E.print)
            E.print((who.empty() ? text : who + ": " + text).c_str());
    }
    else if (cmd == "join_request" && nStep == kStepHost)
    {
        // join_request <id> <player>: a player waits for this host's answer (online_allow / online_deny)
        joinRequests.push_back({ msgField(msg, 1), msgField(msg, 2) });
        say("%s wants to join: online_allow or online_deny", msgField(msg, 2).c_str());
    }
    else if (cmd == "join_wait" && nStep == kStepWaitJoined)
    {
        setStep(kStepWaitJoined);  // the host decides; the relay gives up after the time it says
        say("the game is running: waiting for the host to let you in ...");
    }
    else if (cmd == "peer_join")
        say("%s joined the lobby", msgField(msg, 2).c_str());
    else if (cmd == "host_left")
        say("the host left the lobby");
}

std::string joinArgs(int argc, const char *const *argv, int first)
{
    std::string s;
    for (int i = first; i < argc; i++)
        s += std::string(i > first ? " " : "") + argv[i];
    return s;
}

} // namespace

extern "C" {

void Chosen_Init(const chosen_engine_t *engine) { E = *engine; }

int Chosen_Command(int argc, const char *const *argv)
{
    if (argc < 1 || strncmp(argv[0], "online_", 7))
        return 0;
    std::string c = argv[0] + 7;
    if (c == "host")
    {
        if (argc < 2)
        {
            say("usage: online_host <lobby name> [map] [players] [bots]");
            return 1;
        }
        lobbyName = cleanField(argv[1]).substr(0, 24);
        hostMap = argc >= 3 ? cleanField(argv[2]) : (E.defaultMap ? E.defaultMap : "");
        int const limit = E.maxPlayersLimit > 1 ? E.maxPlayersLimit : 8;
        nMaxPlayers = argc >= 4 ? atoi(argv[3]) : limit;
        nMaxPlayers = nMaxPlayers < 2 ? 2 : nMaxPlayers > limit ? limit : nMaxPlayers;
        nBots = argc >= 5 ? atoi(argv[4]) : 0;
        nBots = nBots < 0 ? 0 : nBots > nMaxPlayers - 1 ? nMaxPlayers - 1 : nBots;
        start(kActHost);
    }
    else if (c == "join")
    {
        if (argc < 2)
        {
            say("usage: online_join <lobby name>");
            return 1;
        }
        lobbyName = cleanField(joinArgs(argc, argv, 1).c_str()).substr(0, 24);
        start(kActJoin);
    }
    else if (c == "list")
        start(kActList);
    else if (c == "say")
    {
        std::string t = cleanField(joinArgs(argc, argv, 1).c_str());
        if (relayStatus() != kRelayOnline || (nStep != kStepHost && nStep != kStepClient))
            say("not in a lobby");
        else if (!t.empty())
            relaySendText(("chat\t" + t.substr(0, 120)).c_str());
    }
    else if (c == "leave")
    {
        relayClose();
        setStep(kStepIdle);
        nAction = kActNone;
        say("left the lobby");
    }
    else if (c == "status")
    {
        static const char *const steps[] = { "idle", "connecting", "opening the lobby", "joining", "opening the tunnel",
            "listing lobbies", "hosting", "playing in a lobby" };
        say("%s, server %s%s%s, %u packets through the relay", steps[nStep], serverAddress(), lobbyName.empty() ? "" : ", lobby ",
            lobbyName.c_str(), relayTraffic());
    }
    else if (c == "join_policy")
    {
        if (argc >= 2)
            Chosen_SetJoinPolicy(argv[1]);
        say("online_join_policy is %s (open: anybody can join the running game, ask: you let each player in, "
            "closed: locked)", joinPolicy.c_str());
    }
    else if (c == "allow" || c == "deny")
    {
        if (!Chosen_JoinRequest()[0])
            say("nobody is waiting to join");
        else
            Chosen_AnswerJoin(c == "allow");
    }
    else if (c == "server" || c == "key" || c == "password")
    {
        std::string &v = c == "server" ? server : c == "key" ? key : password;
        if (argc >= 2)
            v = cleanField(argv[1]);
        else
            say("%s is \"%s\"%s", argv[0], c == "password" ? (v.empty() ? "" : "***") : v.c_str(),
                c == "server" && v.empty() ? (std::string(" (the public server ") + serverAddress() + ")").c_str() : "");
    }
    else
        return 0;
    return 1;
}

void Chosen_Frame(void)
{
    if (nStep == kStepIdle)
        return;

    int const status = relayStatus();
    if (status == kRelayClosed)
    {
        fail(relayError()[0] ? relayError() : "the connection to the server ended");
        return;
    }
    if (nStep == kStepConnecting)
    {
        if (status == kRelayOnline)
            sendRequest();
        else if (stepTimedOut(15))
            fail("can't reach the server");
        return;
    }

    char msg[8192];
    while (relayReadText(msg, sizeof(msg)))
        handleText(msg);

    if ((nStep == kStepWaitHosted || nStep == kStepWaitJoined || nStep == kStepWaitList) && stepTimedOut(nStep == kStepWaitJoined ? 70 : 10))
        fail("the server didn't answer in time");

    if (nStep == kStepWaitPort)
    {
        if (int const port = relayClientPort())
        {
            setStep(kStepClient);
            if (E.connectTo)
                E.connectTo(port);
        }
        else if (stepTimedOut(5))
            fail("couldn't open the local end of the tunnel");
    }

    auto const now = std::chrono::steady_clock::now();
    if (nStep == kStepHost && E.stats && now >= nextStats)
    {
        nextStats = now + std::chrono::milliseconds(200);
        if (const char *s = E.stats())
            relaySendText((std::string("stats\t") + s).c_str());
    }
}

void Chosen_Shutdown(void)
{
    relayClose();
    nStep = kStepIdle;
}

const char *Chosen_State(void) { return state.c_str(); }
const char *Chosen_Lobbies(void) { return lobbies.c_str(); }
int Chosen_InLobby(void) { return nStep == kStepHost || nStep == kStepClient; }
int Chosen_Busy(void) { return nStep != kStepIdle && !Chosen_InLobby(); }
const char *Chosen_GetServer(void) { return server.c_str(); }
const char *Chosen_GetKey(void) { return key.c_str(); }
void Chosen_SetServer(const char *s) { server = cleanField(s); }
void Chosen_SetKey(const char *k) { key = cleanField(k); }
void Chosen_SetPassword(const char *p) { password = cleanField(p); }

const char *Chosen_GetJoinPolicy(void) { return joinPolicy.c_str(); }

void Chosen_SetJoinPolicy(const char *policy)
{
    std::string p = cleanField(policy);
    if (p != "open" && p != "ask" && p != "closed")
        return;
    joinPolicy = p;
    if (nStep == kStepHost && relayStatus() == kRelayOnline)
        relaySendText(("join_policy\t" + joinPolicy).c_str());
}

const char *Chosen_JoinRequest(void) { return joinRequests.empty() ? "" : joinRequests.front().player.c_str(); }

void Chosen_AnswerJoin(int yes)
{
    if (joinRequests.empty())
        return;
    JoinRequest r = joinRequests.front();
    joinRequests.pop_front();
    if (relayStatus() == kRelayOnline)
        relaySendText(("join_answer\t" + r.id + "\t" + (yes ? "yes" : "no")).c_str());
    say(yes ? "letting %s in" : "%s stays out", r.player.c_str());
}

} // extern "C"
