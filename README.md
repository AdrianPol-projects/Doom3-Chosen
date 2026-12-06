# Doom 3 Chosen

**Doom 3 with private online lobbies through a server of its own (no port forwarding)**: the idea of
[NotBlood Chosen](https://github.com/AdrianPol-projects/NotBlood-Chosen) and the other Chosen ports, for
Doom 3. It is [dhewm 3](https://github.com/dhewm/dhewm3) (`README-dhewm3.md`) with the Chosen lobbies.

## Only with people you trust

dhewm 3's maintainer found that **Doom 3's multiplayer code is not safe**: a malicious server or player
can probably run code on the other machines (see `README-dhewm3.md`). It is fine among people who trust
each other. So Doom 3 Chosen has **only private lobbies**: hosting and joining need a lobby password,
and the relay lets nobody in without it. Share the password only with friends, never in public.

## Playing

Unzip, copy the `base` folder of your Doom 3 (Steam, GOG: `pak000.pk4` ... `pak008.pk4`; for
Resurrection of Evil also `d3xp`) next to `dhewm3`, and start it. Single player is unchanged.

## Public online lobbies

Anybody can play online, with no account, no key and no port forwarding: the public server
**[doom3.pi-mole.com](https://doom3.pi-mole.com/)** keeps a list of lobbies that everyone sees and can join. Desktop and browser players play
together (everybody needs the same version).

- **Host a lobby:** main menu › **ONLINE** › HOST A LOBBY (or the console: `online_host "name" [map] [players]`; bots: `addbot`). In a web browser: open **https://doom3.pi-mole.com/play/**, pick your game files once
  (they stay in the browser), then host the same way.
- **Join a lobby:** main menu › ONLINE › FIND LOBBIES, then click a lobby (or `online_join "name"`). Or open **https://doom3.pi-mole.com/**, the live page with every lobby, and click
  **Join in browser** under one: the game starts in the browser and goes straight into that lobby.
- **Lobby settings** (the host):
  - **Password** (optional): makes the lobby private: only players who type the same password get in.
  - **Join during game:** *anybody* can join the running game, *the host lets them in* (each player waits until
    you answer: the ONLINE window's *LET ... IN* / *NO* buttons, or `online_allow` / `online_deny`), or *locked* (nobody new gets in).
    The ONLINE window's *Join during game* button switches it; console: `online_join_policy open|ask|closed`.
- **Limits:** the server is a small Raspberry Pi, so it runs at most **4 public lobbies of this game at once**
  (and a limited number of players). When they are all taken, a new lobby says the server is busy: try again later.
  Whoever has the server's **key** (`online_key KEY`) can always host and connect, even when the public slots are full.
  On the server's page the small **Key** button at the top takes the key: the page then also lists the priority
  lobbies (hosted with the key), and the browser game started from that page uses the key too.

**Careful:** Doom 3's own multiplayer code (from 2004) was never made safe against players who attack it on
purpose. Public lobbies are open to strangers; with people you don't trust, use a password.


### The ONLINE window in the main menu (how it works)

Doom 3 draws its menus from `guis/mainmenu.gui` inside the game's own `pak*.pk4` files. Those are id
Software's files, so Doom 3 Chosen can't ship a changed copy, and it never changes your game files.
Instead, **every time it starts** (before the menu loads) it:

1. reads `guis/mainmenu.gui` from **your own** Doom 3 (or Resurrection of Evil) files,
2. adds an **ONLINE** button (top right) and the ONLINE window to the end of the menu's Desktop window,
3. saves that as a separate file in your **save folder**: `<save folder>/base/guis/mainmenu.gui`
   (Windows: `Documents/My Games/dhewm3`, Linux: `~/.local/share/dhewm3`). Doom 3 reads loose files
   in the save folder before its pk4 files, so this copy is the menu you see.

If the file is already there for this version, nothing is written. To get the original menu back, set
`online_menu 0` in the console (the copy is deleted at the next start) or delete that file. When the
save folder is the game folder (some portable setups) a loose file can't win over the pk4 files: the
window is left out and the console works as below. It is drawn in Doom 3's own menu style but is new
work; with other mods' menus it is added the same way.

The window has the lobby password (required), lobby name, map and players, **HOST A LOBBY**, **FIND
LOBBIES**, **LEAVE**, the lobby list (click one to join) and the last message.

### The console

In the console (Ctrl+Alt+~):

```
online_password ourSecret               required: the host and every friend set the same
online_host "Friday frags" [map] [players]   opens the lobby and starts a deathmatch (game/mp/d3dm1, 8)
online_join "Friday frags"              joins it through the relay
online_list                             the lobbies (yours shows as locked)
online_say hi, online_leave, online_status
online_server ADDRESS, online_key KEY   your own relay (empty: the public doom3.pi-mole.com)
```

The game's UDP traffic travels through the relay (NotBlood Chosen's `server/`), so the host needs no
open ports. Doom 3 lets players in only while the server waits or between maps, as before.

> **Status: test builds** (Windows x64, Linux x86_64) from `.github/workflows/build.yml`; versions are
> on [Releases](https://github.com/AdrianPol-projects/Doom3-Chosen/releases). The lobby code is the
> one of every Chosen port (tested against a real relay, `neo/chosen/test`); nobody has played Doom 3
> Chosen online yet.

**In a web browser:** every Doom 3 Chosen server (the relay) serves the game at `/play/`: it is
[d3wasm](https://github.com/gabrielcuvillier/d3wasm) (`web/d3wasm`) started by the Chosen web launcher. Pick
your `base` folder (or the demo's `demo00.pk4`) once; the files stay in the browser, nothing is uploaded, and
saves are kept there too. The browser version has the same ONLINE window, private lobbies and bots as the
desktop one, and plays with desktop players: Doom 3's own server (which d3wasm had left out) is back in, and its
sockets are the page's in-memory sockets (`neo/chosen/webnet.cpp`), which the relay tunnel carries over the
server's WebSocket.

**Bots:** the host types `addbot` (or `addbot 3`) in the console, `kickbots` sends them away, `bot_skill 0-3`
sets how well they aim. A lobby's bot count adds them when the game starts, and they come back after every
map change. They are simple Doom 3 Chosen bots (`neo/chosen/ChosenBots.cpp`): they fight the nearest enemy
they can see and otherwise run around avoiding walls and drops; they don't pick up items on purpose or use
the map's routes. Doom 3 and Resurrection of Evil both have them.

**Not in it:** Android, the dashboard's scores, co-op saves (Doom 3's multiplayer has no co-op).

## Licenses

dhewm 3 / Doom 3 GPL source: GPL 3 with id's additional terms (`COPYING.txt`). Doom 3 Chosen's own
files (`neo/chosen/`, `neo/framework/Chosen.cpp`): MIT (`neo/chosen/LICENSE`). No game data is
included. Doom 3 is a trademark of id Software; this project isn't made or endorsed by id Software.
Upstream: dhewm3 505c5c85303b5db3e4a6290550c7dc239c169b6c.
