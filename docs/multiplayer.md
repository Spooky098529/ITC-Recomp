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
- **The game's one UDP socket** (`net::Client`, `src/net/client.*`) talks to the master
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

## The client (`net::Client`)

`src/net/client.*`, the peer protocol in `src/net/peer_protocol.h`: the
game's side of the master server and the other player, on one background
thread and one UDP socket.

- **Master server**: Hello until welcomed, then a keepalive every 5 s;
  requests (host, search, join) retried every second, five times.
- **Search**: with the probe, pings each host found at 0, 0.25 and 0.5 s
  and gives the results sorted by ping after 0.8 s.
- **Link**: after a join both sides punch to every address they were given
  every 100 ms; after 3 s with no answer, the server's relay (if it allows
  it). Closed after 20 s of silence.
- **Stream** (for the game's TCP channel): go-back-N, a 16 KB window,
  resent after 200 ms. **Datagrams** (its UDP channel): as they come.

Checked by `itc_client_check` (`tests/client_check.cpp`): a host and a
guest against a running server, direct and relayed, all passing
(2026-12-10). Not yet in the game's build.

## The netcode made native

A swarm of nine units (2026-12-10, each port reviewed against its lifted
body by a second agent) made the game's network code hand ports: 505
functions, in `src/network/` (the network manager, `manager_a` and
`manager_b`; the session, leaderboard and race sync, `session`) and
`src/network_mode/screens_1` to `screens_6` (the type 12 mode's screens and
dialogs). 488 came out of the lift sweep's batches (038 to 040 emptied and
removed); 15 were never lifted and were ported from `generated/`. Their
Live, XNet and socket calls are made as before, by address, for the next
step to answer. Leftover registers the lifted bodies only passed along
are passed as 0 (the 2026-10-30 precedent).

## Handoff: where the work stands (2026-12-11)

**Next to do: step 3 below.** Start by reading the table under "How the
ports call out", the network manager's states (`Network::SetState`
`sub_8214B330` in `functions/network-manager.md`) and the matching flow
(above, "Matching"), then `src/net/client.h`.

For whoever picks this up. Branch `multiplayer`; read this file, then
`CLAUDE.md`'s rules (the exception under "Map Xbox features, don't port"
is what allows this work).

**Done and committed** (all pushed): `itc-server` and its check
(`078aae07`); the empty unit files (`ccceef77`); `net::Client` and its
check (`e23096ad`, not yet in the game's build); the swarm's 505 ports
(`4d0a2dc5`); their lifted bodies taken out and the ports running
(`31ee39d2`: the race sync's entry in `hooks/race_world.cpp` calls
`network::session::RaceSyncRegs`, `hooks/network.cpp`'s profile read goes
through `lifted::entry::e82149178`, `sub_8209F618` inlined in
`manager_b.cpp`, `SysProfileResults`' stale `blob_alloc` gone from
`schema/system-services.toml`); the rows (the commit after it:
[`functions/network-manager.md`](functions/network-manager.md), new, and
the last section of [`functions/network-mode.md`](functions/network-mode.md);
479 rows out of `lifted.md`; status Overridden, as every hand port behind
an `ITC_NATIVE_ENTRY` adapter; `check_function_statuses.py` clean).

**Checked at `31ee39d2`:** the build; `attract_race.sh 60` (57 s raced, no
error lines); `tick_replay.sh`'s digest identical to two runs from before
the swarm (logs of 2026-12-10). The committed baseline
(`pad_recordings/race_test.digest`) is stale since before this branch:
race 1 lines up elsewhere (1,481 pad reads skipped) on the builds before
the swarm too. Compare with a digest from the build before a change, not
with it, until someone records it again (`docs/pad-replay.md`).

**Taking ported functions out of the lift sweep's batches** (what
`31ee39d2` did; for any later port):

1. Build with the ports' entries beside the lifted bodies (they coexist).
2. `python3 itc_recomp/tools/entry_list.py` (reads the build's symbols:
   `lifted/entries.h`).
3. Delete the addresses' lines from each `src/lifted/batch_*.cpp`'s
   `kEntries` table *and* their keys from `src/lifted/signatures.json`
   (the tools treat what's in it as lifted: left there, `originals.cpp`
   keeps calling the removed bodies and the link fails).
4. `python3 -I itc_recomp/tools/lift.py reemit` (stops, writing nothing,
   if a schema `blob_alloc`/`host_alloc` site was in a removed body: move
   or drop it), then `python3 -I itc_recomp/tools/lift_originals.py --all`.
5. Delete batches left with an empty table (`std::size` of an empty
   array doesn't compile; they're picked up by a glob).
6. `python3 itc_recomp/tools/function_names.py`, build, and fix direct
   calls to the removed `lifted::fXXXXXXXX` / `lifted::eXXXXXXXX` bodies
   in `src/` (use `lifted::entry::eXXXXXXXX`).

**How the ports call out:** every Live, XNet and socket call goes by
address through `lifted::Call` (in `manager_a`/`manager_b`, a `CallAt`
helper with the original return address), to the game's wrappers, which
are still lifted and reach the imports. That is the seam for step 3:
answer at the wrappers (an `ITC_NATIVE_ENTRY` per address) or at the
imports (`imports::RegisterNativeImports`, `src/imports/native_imports.h`;
an import with no answer stops the program, `NoAnswer`). The wrappers
the ports call:

| Wrapper | What | Answer from |
|---|---|---|
| `sub_82459C20` socket, `C38` closesocket, `C48` ioctlsocket, `C60` bind, `C78` connect, `C90` listen, `CA0` accept, `CB8` select, `CD8` recvfrom, `D20` __WSAFDIsSet | the TCP (port 1006) and UDP (port 1000, VDP) sockets, `NetDll_*` | `net::Client`: the stream for TCP, datagrams for UDP; also the sends `sub_8214AB48` (TCP) and `sub_8214AA70` (UDP), whose `NetDll_send`/`sendto` aren't in the list above |
| `sub_82459D28` XNetXnAddrToInAddr | the peer's address for `connect` | a placeholder address per session |
| `sub_82575E50` XSessionCreate, `82575FE0` XSessionModify, `82576080` XSessionDelete, `825764A8` XSessionStart, `82576540` XSessionEnd, `825761D8`/`82576328` join/leave remote (probably), `82576130`/`82576280`/`825763D0` (other XSession messages, not read) | the session's life | `Client::Host`, `UpdateHost`, `CloseHost`, `Join`, `Leave` |
| `sub_825765F0` XSessionSearchEx | the search (`Network::SearchSessions`, `sub_82148D00`; results at `[0x826C6AB0]`, 92 bytes each) | `Client::Search`, results written in the game's layout, nearest first |
| `sub_82295700` overlapped result, `82294E20` CloseHandle | the game polls its overlapped `0x826C6080` | done when our request is |
| `sub_82295018` XUserSetPropertyEx, `82294F70` XUserSetContextEx | the host's properties and contexts (`sub_82148B60`) | kept for `Host`'s settings |
| `sub_825766E0` XSessionWriteStats, `822950C0` XUserReadStats, `82295208` stats enumerator, `82295D30` XEnumerate, `82576F30`/`82576FE8`/`82576900`/`82576BE0` (uploads, size queries) | leaderboards | plug in empty results (the leaderboards are optional, the user's call) |
| `sub_82576E78` XUserReadProfileSettings, `82576EE0` mute list, `822952D0` XShowGamerCardUI, `822952C8` XShowFriendsUI, `82295268` XUserGetXUID, `82295020` XUserGetName, `82295028` sign-in state | the player | the player id and `player_name` from `itc.toml`; UIs do nothing |

**Also for step 3:** the signed-in Live user (the mask `[0x826C795C]`),
the multiplayer privilege (`sub_8214F620`), `SaveSlots`; the main menu's
Xbox Live item (`--multiplayer_menu_items`, `title-screen.md`);
`src/net/client.cpp` and `itc_client_check` into `CMakeLists.txt`;
`master_server` and `player_name` (and a stable player id) in `itc.toml`.

**Open from the swarm's reviews** (all accepted, none blocking):
leftover registers passed as 0; a few calls with return address 0
(`screens_1`); frame-built tables read as C++ arrays (a cursor out of
range is out of bounds, never in play). The swarm's rows are written
(above), with the reviews' corrections; the reviews' fuller notes (fields
each unit wants typed in the schema, `schema_wanted`) were not kept in
the repo: the ports' comments carry the same offsets.

**Checks:** build; `itc_recomp/tools/attract_race.sh 60` and
`itc_recomp/tools/tick_replay.sh` against a baseline from the build
before (`docs/more-native.md`, the two checks): the ports must change
nothing outside the Live mode. Then `itc-server` locally and two games on
one PC.

## Next

1. ~~The game's network code made native~~ (done, above).
2. ~~The client layer in `src/net/`~~ (done, above); into the game's build.
3. The game's Live calls answered from it, its socket calls routed through
   it, a signed-in Live user and the multiplayer privilege plugged in, the
   main menu's Xbox Live item back; `master_server` and `player_name` in
   `itc.toml`.
4. Two games and a local server on one PC.
