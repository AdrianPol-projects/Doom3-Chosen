// Test of chosen_online with a real relay server (NotBlood Chosen's server/relay.py):
//   test_online host <relay host:port> <game port>   opens lobby "ctest", echoes UDP on the game port
//   test_online join <relay host:port>               joins it and checks a datagram comes back
#include "../chosen_online.h"
#include <arpa/inet.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

static int gamePort = 27960, connectPort = 0;
static std::string hosted;

static void print(const char *s) { printf("%s\n", s); fflush(stdout); }
static const char *name() { return "tester"; }
static const char *dir() { return "doom2"; }
static int port() { return gamePort; }
static void hostStart(const char *map, int players, int bots) { hosted = std::string(map) + "/" + std::to_string(players) + "/" + std::to_string(bots); }
static void connectTo(int p) { connectPort = p; }
static const char *stats() { return "{\"v\":1,\"mode\":\"Deathmatch\",\"level\":\"MAP01\",\"diff\":\"\",\"players\":[],\"enemies\":[]}"; }

static void run(std::initializer_list<const char *> a) { Chosen_Command((int)a.size(), a.begin()); }

static bool pump(int ms, bool (*done)(void))
{
    auto t0 = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(ms))
    {
        Chosen_Frame();
        if (done && done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    chosen_engine_t e = { "Test Chosen", "1.0", "", "MAP01", 4, print, name, dir, port, hostStart, connectTo, nullptr, stats };
    Chosen_Init(&e);
    run({ "online_server", argv[2] });
    std::string mode = argv[1];
    if (mode == "host")
    {
        gamePort = atoi(argv[3]);
        int s = socket(AF_INET, SOCK_DGRAM, 0);
        sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(gamePort); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (bind(s, (sockaddr *)&a, sizeof(a))) { perror("bind"); return 1; }
        run({ "online_host", "ctest", "MAP07", "4", "2" });
        if (!pump(10000, [] { return !hosted.empty(); })) { printf("FAIL: not hosted\n"); return 1; }
        if (hosted != "MAP07/4/2") { printf("FAIL: hostStart got %s\n", hosted.c_str()); return 1; }
        timeval tv{ 0, 20000 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        auto t0 = std::chrono::steady_clock::now(); int echoed = 0;
        while (std::chrono::steady_clock::now() - t0 < std::chrono::seconds(20) && echoed < 1)
        {
            Chosen_Frame();
            char buf[1500]; sockaddr_in from{}; socklen_t fl = sizeof(from);
            int n = recvfrom(s, buf, sizeof(buf), 0, (sockaddr *)&from, &fl);
            if (n > 0) { std::string r = "pong:" + std::string(buf, n); sendto(s, r.data(), r.size(), 0, (sockaddr *)&from, fl); echoed++; }
        }
        pump(1500, nullptr);
        printf(echoed ? "HOST OK\n" : "FAIL: nothing arrived\n");
        return echoed ? 0 : 1;
    }
    run({ "online_list" });
    pump(4000, nullptr);
    if (!strstr(Chosen_Lobbies(), "ctest\ttester\t")) { printf("FAIL: lobby list: %s\n", Chosen_Lobbies()); return 1; }
    run({ "online_join", "ctest" });
    if (!pump(10000, [] { return connectPort != 0; })) { printf("FAIL: no connect\n"); return 1; }
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(connectPort); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    timeval tv{ 0, 20000 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    auto t0 = std::chrono::steady_clock::now(); bool ok = false; int sent = 0;
    while (std::chrono::steady_clock::now() - t0 < std::chrono::seconds(10) && !ok)
    {
        if (sent++ % 25 == 0) sendto(s, "ping", 4, 0, (sockaddr *)&a, sizeof(a));
        Chosen_Frame();
        char buf[1500]; int n = recv(s, buf, sizeof(buf), 0);
        if (n > 0) ok = std::string(buf, n) == "pong:ping";
    }
    run({ "online_say", "hello", "all" });
    run({ "online_status" });
    run({ "online_leave" });
    printf(ok ? "JOIN OK\n" : "FAIL: no answer through the tunnel\n");
    return ok ? 0 : 1;
}
