# Multiplayer

On `multiplayer` (since 2026-12-10). The game's Xbox Live mode (the
network battle and the network time attack; `docs/functions/network-mode.md`)
brought back with a self-hostable master server, `itc-server`, in Xbox
Live's place. The user's call (2026-12-10), reversing the 2026-11-14 call of
no multiplayer: Live's matchmaking is replaced by our own server; the game's
own netcode carries the race between the players.

## What the game does

Read from the lifted and generated code, 2026-12-10 (none of it ever ran
in the port).

### Matching (the type 12 mode's screens)

- **Screen 6, page 0** (`sub_822681D0`): a 3-item menu, the item in
  `[0x82816110]`: 0 a ranked match, 1 a player match (the host page,
  `sub_82268A78`, makes it the game type context `0x800A`: item 1 gives 1,
  `X_CONTEXT_GAME_TYPE_STANDARD`, without arbitration; item 0 gives 0,
  ranked, with `XSESSION_CREATE_USES_ARBITRATION` `0x10`), 2 back.
- **Screen 6, page 1** (`sub_82266028`): the item in `[0x82816114]`:
  - 0, **quick match**: a search (network state 9), page 4
    (`sub_82266658`) waits for it (message 39 with results, 40 without),
    page 9 (`sub_822662F0`) copies **result 0** into the session info
    (`0x826C7828`, 60 bytes) and joins (`sub_82148FD8`), page 5
    (`sub_82266750`) waits up to 10 s for the network state 4096.
  - 1 and 3, **custom match**: screen 7's search settings page
    (`sub_82269988`: three settings, machine +9692 of 4 choices, +9688 of
    7, +9684 of 4, then an OK row), the search (page 11, `sub_82268928`,
    state 8) and the list (page 3, `sub_8226A210`: up to 10 rows drawn by
    `sub_8226B830` on movie 39; accept stores the row in `[0x82816140]`
    and posts message 17, button 157 searches again, button 160 shows the
    host's gamer card). Dialog 11 (`sub_82277178`, `sub_822773E8`) shows
    the picked session's details; page 13 (`sub_8226AA48`) copies result
    `[0x82816140]` and joins. How items 1 and 3 differ isn't known.
  - 2, **create**: screen 7's host settings page (`sub_82269DD0`: +9696 of
    2 choices, +9692 of 3, +9688 of 7, then OK), page 7 (`sub_8226A500`)
    waits for the last request, page 12 (`sub_82268A78`) creates the
    session (state 5).
  - 4: a dialog (not followed).
  The labels are in the UI movies, not the code.
- **The session's properties**, written by the host (`sub_82268A78`,
  `sub_82148B60`) and shown in the list and dialog 11 (the helpers
  `sub_8225FB88` to `sub_8225FF68` read them from a result by id):
  `0x20000010`/`0x20000011` the host's gamertag (16 bytes,
  WideCharToMultiByte of the user table's name), `0x20000012` its XUID
  (the gamer card), `0x10000002` from `0x826C7288` (drawn as a car logo
  through `Leaderboard::CarLogo`), `0x1000000A` the host's 3-choice
  setting, `0x10000007` 0, `0x20000004`/`0x20000005`/`0x20000008` the
  host's per-user values (user table +332, +348, +364), `0x2000000D` from
  `[0x82816124]` (ranked only); contexts game type (`0x800A`), game mode
  (2, the 7-choice setting) and `0x800B` (`0x826C7278`).

### The network layer (`sub_8214B330`, `sub_8214D7A0`)

- **1 against 1**, host and guest: the session has two slots
  (`sub_8214E6C8`), the race two cars.
- **Two channels between the two consoles**: TCP port 1006
  (`sub_82148A80`; the host listens and accepts, the guest connects) for
  the lobby and control messages, UDP port 1000 (VDP, `sub_82148958`) for
  the race, keepalives and voice. `sub_8214AB48` sends on TCP to a peer,
  `sub_8214AA70` on UDP. Messages: a u16 length, a type byte, a fixed-size
  body per type (`sub_82148768`); 27 types (`sub_8214D7A0`'s table: join
  request and reply, player list, start, keepalive every 1 s with a 20 s
  drop, the car blobs 13 to 15, the race state 12, start and result
  handshakes 21 and 23, voice 10).
- **Xbox Live's part**: XSessionCreate, XSessionSearchEx (10 results),
  XSessionModify, Start, End, Delete, joins and leaves, XNetXnAddrToInAddr
  (the host's XNADDR to an IP), the overlapped results, the leaderboards.
  No QoS probing. No broadcast discovery: system link and Live share this
  code, only the create flags differ.
- **The race** (`sub_821743A8`, from `RaceWorld::Tick`): each tick, each
  side sends type 12 (75 bytes: the race clock, the pad inputs, a word,
  the orientation and the position; no velocity, sequence or ack) to the
  other. The remote car is simulated locally on the last inputs received
  and moved to the received position when a newer packet comes (a 30-entry
  ring by time stamp). Each race clock starts when that console hears the
  other's type 21, so they differ by about half the ping. Car-to-car
  contacts are worked out on each console. This is how it played on Live;
  it isn't changed.

## The architecture

- **`itc-server`** (this repo, `itc_recomp/server/`): the master server,
  in Xbox Live's matchmaking place. One UDP port, everything in memory.
- **The game's one UDP socket** (`src/net/`, to come) talks to the master
  server, the other player and the relay: the address the server sees is
  the one the other player sends to, which is what hole punching needs.
  Over it, a reliable ordered stream stands in for the game's TCP channel
  and plain datagrams for its UDP one.
- **Quick match by ping**: the search asks the server to have each host
  found probe the searcher; the searcher measures its ping to each and the
  game is given the results nearest first, so its "result 0" is the
  nearest host. The game's code is unchanged.
- **`itc.toml`**: `master_server = "host:port"` (to come), the player's
  name.

## The master server

`itc_recomp/server/` (`main.cpp`, `server.cpp`), the protocol in
`src/net/master_protocol.h` (shared with the game), sockets in
`src/net/udp_socket.*`, byte writing in `src/net/wire.h`. Its settings, on
the command line or in `itc-server.toml` next to it
(`itc_recomp/server/itc-server.toml`): `port` (28800), `server_name`,
`relay`, `relay_kbytes_per_second` (64), `max_sessions` (1024),
`max_sessions_per_address` (4), `requests_per_second` (50, per address),
`log_level`. It logs to standard output.

What it does, by message (all in the protocol header):

- **Hello / Welcome**: a player says who it is (a stable id and a name);
  the answer gives the address the server sees. Other requests need it
  first. Players silent for 60 s are forgotten; clients ping every 5 s.
- **Host / Hosted**: a session with the game's slots, flags, contexts and
  properties; the host gets the session's id and a token only it knows.
  Keepalives every 5 s (with the players who arrived), dropped after 30 s.
- **Search / Results**: open sessions whose contexts and properties match
  the filters, waiting longest first, at most 10, split over datagrams of
  at most 1,200 bytes. With `probe`, each host found is sent the searcher's
  address.
- **Join / Joined + Introduce**: the guest gets the host's public and LAN
  addresses and its own token; the host gets the guest's. Both then send
  to each other (hole punching). A join holds the slot for 20 s until the
  host's keepalive counts the guest.
- **Relay / Relayed**: for the two players of a session who can't reach
  each other, by token, at most `relay_kbytes_per_second` each way.

Checked by `itc_server_check` (`tests/server_check.cpp`): 19 steps against a
running server, all passing (2026-12-10).

## Next

1. The game's network code made native (a swarm): the type 12 mode's
   screens and the network manager, lifted today.
2. The client layer in `src/net/`: the master server client, the peer
   transport and the quick match ping.
3. The game's Live calls answered from it, its socket calls routed through
   it, a signed-in Live user and the multiplayer privilege plugged in, the
   main menu's Xbox Live item back.
4. Two games and a local server on one PC.
