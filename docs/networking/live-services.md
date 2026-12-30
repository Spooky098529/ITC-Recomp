# The original: sessions and Live services

Part of [`../networking.md`](../networking.md), whose "Where the parts disagree" wins over this file.
Written 2026-12-29 from the original code alone. **It describes the original**, whose networking was never
seen running. What replaces it is in [`our-netcode.md`](our-netcode.md); the tables say where each
function's work is done now.

Source: `itc_recomp/generated/default/*.cpp` read statically; nothing was run. Statements with an address come from the code there. "Probably" marks inference. Names are ours unless they are Xbox API names. The title resource (XDBF) comes from `itc/xex_image/default.bin`.

## 1. Summary

- Two separate users of Live: the **battle** (session object at `0x826C7820`, two players, host and one client) and the **time attack** (`[0x82816E3C]`, a session without peers that only exists to write a leaderboard row).
- The battle uses Live for: advertising a hosted match, searching (10 results at most), resolving the host's address, arbitration, a skill read/write and one leaderboard (view 0x12).
- After the search everything goes player to player: UDP port 1000 and TCP port 1006 on the host. Live carries no game data.
- A master server must do three things: give each player an id, list hosted matches with about 16 values each, and make the host reachable by the client.
- Create, modify, join, leave, start, end, arbitration, skill, presence, privileges, profile, mute list, friends and gamer card can all be answered in the game with fixed values.
- Leaderboards (battle, 16 time attack boards) and ghost replays (1.3 MB each) are optional server features. An empty answer is accepted for the boards.
- No session migration wrapper exists in the area. When the host goes, the match ends.
- Everything is polled: a shared XOVERLAPPED is started, then checked each tick.

## 2. How it works

### 2.1 Overlapped I/O pattern

1. The caller zeroes an XOVERLAPPED (0x1C bytes) and passes it. The wrapper calls `XMsgStartIORequest` (`0x825DB4B4`), which returns 997 (pending).
2. Each tick: `[ov+0] == 997` means still busy.
3. When it isn't: `XGetOverlappedExtendedError(ov)` (`0x82295700`) < 0 means failure, otherwise the output buffer is ready.

There are two overlappeds. `0x826C6080` is shared by the search, all stats reads and writes, the whole time attack, the profile read and storage, so only one of those runs at a time. The battle session has its own at `0x826C787C` (object +0x5C). A native version can complete everything at once except the search and leaderboard reads, which go to a server: those need a "busy / failed / done" state and must not block the game's thread.

### 2.2 Battle session object: states (object +0x8C)

`0x8214ED30`(object, new state, argument) sets the state and makes the request. `0x8214F160` polls each tick and raises an event through `0x8214C320`. Read in full.

| State | Meaning | Request | On success | On failure |
|---|---|---|---|---|
| 0 | none / deleted | | | |
| 1 | creating | `XSessionCreate` | →2, event 0 | nothing: only the 10 s timeout ends it |
| 2 | created, idle | | | |
| 4 | arbitration registering | `XSessionArbitrationRegister` (`0x8214EC80`) | →5, event 1 | →2, event 2, "Arbitration registration failed." |
| 5 | arbitrated | | | |
| 6 | starting | `XSessionStart` | →7, event 3 | →2, event 4, "XSessionStart() failed." |
| 7 | in progress | | | |
| 8 | ending | `XSessionEnd` | →9, event 5 | →7, event 6, "XSessionEnd() failed." |
| 9 | ended | | | |
| 10 | modifying | `XSessionModify` (`0x8214E778`) | →2, event 8 | |
| 11 | deleting | `XSessionDelete` | handle closed, →0, event 7 | |
| 12 | unknown | none found | →2, event 9 (ignored) | |

Modify is accepted only in states 2 to 10. It takes flag bits 0x10 and 0x700 from its argument and keeps the slot counts.

### 2.3 Network state (`0x826C6AA8`) as seen from the Live side

`0x8214B330` sets it.

| State | Meaning |
|---|---|
| 2 | player match chosen |
| 3 | idle, back in the menus |
| 4 | defaults for a match to create |
| 5 | hosting: advertise, create the session, listen on TCP 1006 (`0x82148B60`) |
| 7 / 8 | custom search: defaults / searching (`0x82148D00`) |
| 9 | quick match: search with defaults (course any, other cars any, win points any) |
| 10 | client: join request sent, waiting for the reply |
| 11 | leaderboard read |
| 0x1000 | in the lobby |
| 0x1001 | client accepted, changing its session to the host's settings |
| 0x1003 | ranked start requested by the host (`0x8214B0A8`: message 5 to each peer, clears each peer's +0x128) |
| 0x1004 | arbitration |
| 0x1005 | arbitrated, probably waiting for the peers |
| 0x1006 | starting (`XSessionStart`) |
| 0x1007 | racing |
| 0x1008 | race over: player match →`XSessionEnd`; ranked → prepares the stats write |
| 0x100A | stats written →`XSessionEnd` |
| 0x100B | ended |
| 0x100C | leaving →`XSessionDelete` |
| 0x100D–0x1011 | time attack: menu, options, race session, leaderboard, last page |

Events from 2.2 move it on (`0x8214C320`, read in full):

| Event | Effect |
|---|---|
| 0 created | host: marks itself invited (`0x826C7794` = 1), joins itself, →0x1000. Client: resolves the host's address, sends the join request, →10 |
| 1 arbitrated | 0x1004→0x1005. Client sends message 6 to the host; the host runs `0x82149FC0` |
| 2 | 0x1004→0x1000 |
| 3 started | 0x1006→0x1007 |
| 4 | 0x1006→0x1000 (probably) |
| 5 ended | 0x1008 or 0x100A→0x100B |
| 6 | 0x1008→0x1007 (0x100A too, probably) |
| 7 deleted | 0x100C→3 |
| 8 modified | 0x1001: nonce taken from the host, joins host and self, TCP connect to the host's port 1006, →0x1000 |

### 2.4 Hosting a match

1. The create screen `0x82268A78` copies its options into the globals of 3.2 and stamps the 10 s timer `0x826C72EC`.
2. `0x82148B60` publishes them with `XUserSetContext` / `XUserSetProperty` (3.3) and creates the session with the host flag.
3. It listens on TCP port 1006 (socket `0x82618B5C`, backlog 5).
4. Created → lobby (0x1000). Options changed in the lobby (`0x822692D8`) call `0x82148B60` and Modify again, so **the advertisement must be updatable**.
5. Joining is decided by the host's own code (`0x8214CFB8`), not by Live. It answers 2 ("no longer available") unless it is host and in states 0x1000–0x1007 or 0x100B, 1 ("full") when no slot is free, else 0. It counts slots itself in `0x8214A198`. The server doesn't need to reserve slots.

### 2.5 Searching and joining

1. Own ranking is read first (view 0x12, `0x822603D8`); quick and custom flows both wait for it (`0x822663E0`, `0x8226A500`). **A failed read stops the flow** with a dialog; an empty answer doesn't.
2. Search: `0x82148D00`, 10 results. Failure or zero results → "none found" dialog (`0x82266658`, `0x8226A660`).
3. Quick match takes result 0 (`0x822662F0`). Custom lists them (7 visible rows, `0x8226B830`, details `0x8226B940`) and takes `[0x82816140]` (`0x8226AA48`). Result order therefore matters for quick match.
4. The result's XSESSION_INFO (60 bytes) is copied to `0x826C7828`, and `0x82148FD8(0)` creates the same session as a client (no host flag).
5. Created → `XNetXnAddrToInAddr`(host XNADDR, XNKID) gives an IPv4 address in `0x826C7320`. Failure: "Could not resolve host's IP address."
6. The client sends the join request (message 0) by UDP to port 1000: machine id, user count, names, XUIDs, region, points, battles, wins, private flag. State 10.
7. The reply (`0x8214B870`): 0 accepted (host's player data, machine id, course, win points, other cars, session flags, nonce), 1 "This game is full.", 2 "This game is no longer available.". Accepted → Modify to the host's flags (0x1001), then joins both players and opens TCP (event 8).
8. No reply in 10,000 ms from `0x826C72EC` → state 3 and a dialog (`0x82260758`, `0x82266750`, `0x8226A778`, `0x8226A940`).

XNKEY is only carried inside XSESSION_INFO. No direct `XNetRegisterKey` call was found, and no import for it is in the thunk list.

### 2.6 Ranked match: arbitration, end and stats

- Arbitration registers with the shared nonce and a 0x12C timeout. The result list goes to `[0x826C78A8]`. The host (`0x82149FC0`) sets peer +0x128 when the peer's u64 **machine id** is among the registrants and drops every peer that isn't. A local stand-in must list both machine ids, or skip this check.
- Host with no peers in 0x1005 → 0x1000, "Can't have an arbitrated session with only one…".
- After the race (`0x8214A728`, sub-state `0x826C6AAC`), `0x82149430` writes per player: skill view 0xFFFF0000 and view 0x12 (3.5). It waits for the opponent's points in message 0x1A (`0x826C6634`, −1 = not arrived). Then 0x100A → `XSessionEnd` (`0x82265668`). The writes' results aren't checked: a failed write is silent.
- **Each machine writes both players' rows**: its own first, then the host writes every peer's and the client writes the host's (`0x8214A728`). Live's arbitration merged the two reports. A server must accept one report a player a match (key: session nonce or id + player id), or the native version must write only its own row.
- Leaving an arbitrated session while starting or racing first writes a losing skill row (`0x8214E9C8`, `0x8214EB28`).
- Points won (`0x821059D0`): ((7, or the loser's win count × 100, + 300 if won) × level factor 70–200 × SP factor 100/110/130/150) / 10000.
- Skill is read synchronously before a ranked join (`0x8214B260`→`0x821492B8`). Zeros are replaced by mu 3.0, sigma 1.0.

### 2.7 Time attack

`0x82293460` → `0x82293358` runs each tick and needs a user signed in to Live. Step = object +0x13CD38. Read in full.

| Step | Request | Next |
|---|---|---|
| 0 | create: flags 4 (stats only), 1 public slot (`0x822917B8`) | 1 |
| 1 | join with own XUID (`0x82291858`) | 2 |
| 2 | start (`0x82291920`) | 3 |
| 3 | read own row (`0x82292A48`); error `0x80159002` also continues | 5 |
| 5 | racing | 4 when a lap is to be written |
| 4 | write the lap (`0x82292B28`) | 6 |
| 6 | end (`0x822919A0`) | 9 |
| 9 | read the board around own XUID (`0x82292DB8`) | 10 |
| 10 | upload the replay when chosen (`0x82293028`) | 7 |
| 7 | leave (`0x82291A40`) | 8 |
| 8 | delete (`0x82291AD0`) | 11 |
| 11 | done | |

Any other failure deletes the session: before the race → state 0x100D (`0x82292E98`), after it → step 11 (`0x82293190`). The order of 4 and 5 is as in the code: 4 writes, 5 waits. The session can be dropped entirely; only read, write and replay storage have an effect.

Boards are read 100 rows at a time by rank or around a XUID (`0x82292CC0`, `0x82282BC8`). A lap is written with lap time, 3,600,000 − lap, region and car. The replay upload is offered only for a rank in the top 20 (`0x822914A8`, `0x8221E5E8`), and downloads only for rows below index 20 (`0x822860D8`).

### 2.8 Sign-in, invites, notifications

- `0x8214F290` polls a notification listener (`0x826C794C`): 0xA sign-in changed, 9 system UI, 0xE profile settings, 0x2000001 Live connection. It keeps bit masks: `0x826C7954` signed in, `0x826C795C` signed in **to Live** (state 2).
- `0x8209ED58` leaves the mode when the player's Live bit in `0x826C795C` goes away. That bit must stay set while playing, or a battle is thrown out. Ours sets it while the server knows the player (`live::SignInAs`).
- The battle and time attack pages (`0x8227C9F0`, `0x8227CB38`) also need privilege 254, through `0x8214F620`. Ours answers 1.
- Invites: notification 0x2000002 (`0x82149080`) → `0x8214BA60` → `XInviteGetAcceptedInfo` → joins that XSESSION_INFO with the private flag. Without the notification none of it runs.
- Notification 0x11 on listener `0x826C6AB8`: mute list changed → `0x8214AC68`.
- Friends UI: lobby, player match only (`0x8226F708`, `0x82148F80`).

## 3. Data

### 3.1 Battle session object `0x826C7820`

| Offset | Address | Type | Field |
|---|---|---|---|
| +0x00 | 7820 | handle | session, −1 none |
| +0x04 | 7824 | u32 | 1 host, 0 client |
| +0x08 | 7828 | 60 bytes | XSESSION_INFO: XNKID 8, XNADDR 36 (+0x10), XNKEY 16 (+0x34) |
| +0x48 | 7868 | u64 | nonce |
| +0x50 | 7870 | u32 | session flags |
| +0x54 | 7874 | u32 | user index |
| +0x58 | 7878 | u32 | pointer to the error text, 0 none |
| +0x5C | 787C | 0x1C | XOVERLAPPED |
| +0x78, +0x7C | 7898, 789C | u32 | public, private slots |
| +0x80, +0x84 | 78A0, 78A4 | u32 | public, private slots in use |
| +0x88 | 78A8 | pointer | arbitration results {+0 count, +4 list of 0x18 bytes, u64 machine id at +0} |
| +0x8C | 78AC | u32 | state (2.2) |

Slots (`0x8214E6C8`): normal match 1 public + 1 private; private match (`[0x826C72E8]` ≠ 0) 0 + 2. The host always fills a private slot, so a stranger gets the public one. **Two players at most.**

Flags: 0x2E player match (presence, stats, matchmaking, peer network), 0x3E ranked (+0x10 arbitration), | 1 for the host.

### 3.2 The match being hosted or searched

| Address | Type | Meaning |
|---|---|---|
| 0x826C6E14 | u32 | 0 ranked, 1 player match |
| 0x826C7278 | u32 | game mode, always 0 |
| 0x826C727C | u32 | course 0–5, 6 = random / any |
| 0x826C7280 | u32 | win points 1, 2, 3; 0 = any |
| 0x826C7284 | u32 | other cars; 2 = any in a search; hosting always writes 0 |
| 0x826C7288 | i32 | own region |
| 0x826C728C | u32 | level option in a ranked search, 0–3 |
| 0x826C7290, 7298, 72A0 | i64 | own battles, wins, points |
| 0x826C72A8, 72B0 | i64 | own name, 16 chars packed big-endian |
| 0x826C72B8 | u64 | own XUID |
| 0x826C72C0, 72C8, 72D0 | i64 | own average points; × 0.8; × 1.2 |
| 0x826C72E8 | u32 | private match |
| 0x826C72EC | u32 | tick count for the 10 s timeout |
| 0x826C6AB0 | pointer | search results |
| 0x826C78B8, 78D8 | arrays | search contexts (8 bytes: id, value) and properties (24 bytes: id +0, type +8, value +16) |

### 3.3 Match attributes: advertised, filtered, returned

| Id | Type | Name | Advertised | Search filter | Read from results by |
|---|---|---|---|---|---|
| 0x800A | context | game type | yes | always, equal | not read |
| 0x800B | context | game mode | yes, 0 | always, equal | not read |
| 2 | context | course | yes | when ≠ 6 | 0x8225FD78 |
| 0x1000000A | i32 | win points | yes | when ≠ 0 | 0x8225FDD0 |
| 0x10000007 | i32 | other cars | yes | when ≠ 2 | 0x8225FF68 |
| 0x10000002 | i32 | host's region | yes | no | 0x8225FD18 |
| 0x20000008 | i64 | host's points | yes | no | 0x8225FE30 |
| 0x20000005 | i64 | host's battles | yes | no | 0x8225FF00 |
| 0x20000004 | i64 | host's wins | yes | no | 0x8225FE98 |
| 0x20000010, 11 | i64 ×2 | host's name | yes | no | 0x8225FB88 |
| 0x20000012 | i64 | host's XUID | yes | no | 0x8225FCB8 (gamer card only) |
| 0x2000000D | i64 | host's average points | ranked only | target of the two below | not read |
| 0x2000000F, 0x2000000E | i64 | minimum, maximum average | no | ranked, by level | |

A host that advertises course 6 (random) or win points 0 (any): whether a specific search should match it isn't in the client. That was the server's rule.

Queries (procedure index, `0x82148D00`, checked in the raw code):

| Index | When | Level parameters |
|---|---|---|
| 0 | player match | none |
| 1 | ranked, level option 1 | minimum = average × 0.8, maximum = average × 1.2 |
| 2 | ranked, level option 2 | 0x2000000E = own average |
| 3 | ranked, level option 3 | 0x2000000E = own average |
| 3 | ranked, level option 0 | none |

The queries themselves lived on Live and aren't in the XDBF. Options 2 and 3 send the same value to different queries, so one is probably "weaker" and the other "stronger". Which is which is **not known**. Option 0 is probably "any".

### 3.4 Search results

`[0x826C6AB0]`: +0 u32 count, +4 pointer to 92-byte entries.

| Offset | Field | Read |
|---|---|---|
| +0x00 | XSESSION_INFO, 60 bytes | yes, copied whole |
| +0x3C–0x4B | open public, open private, filled public, filled private | **never** |
| +0x4C, +0x50 | property count, context count | yes |
| +0x54, +0x58 | properties (24 bytes each), contexts (8 bytes each) | yes |

The accessors don't handle a missing attribute: they read past the end. Every result must carry all of them. Since the counts aren't shown, the server should leave out full matches itself.

### 3.5 Stats views (XDBF)

| View | Rating | Columns |
|---|---|---|
| 0x12 network battle | 0x20000008 points | 1 wins (20000004), 2 battles (20000005), 3 region (1000000B) |
| 1–0x10 time attack | 0x20000009 | 1 lap ms (20000006), 2 region (1000000B), 3 car (1000000C) |
| 0xFFFF0000 | skill | 0x3F mu, 0x40 sigma |

Time attack views, with other cars / without: C1 right 1 / 8, C1 left 2 / 9, NTL right 3 / 0xB, No. 3 4 / 0xC, No. 4 5 / 0xD, all left 6 / 0xE, all right 7 / 0xF, NTL left 0x10 / 0xA (`0x8227F9D8` maps course to view).

Battle writes are one battle's difference ({battles 1, wins 1 or 0, points won, region}), so the server must **add** the first three. A time attack row keeps the best lap: rating is 3,600,000 − lap, higher is better.

Results: +0 view count, +4 → view {+0 id, +4 total rows, +8 row count, +0xC rows}. Row, 48 bytes: +0 u64 XUID, +8 u32 rank, +0x10 i64 rating, +0x18 char[16] name, +0x28 column count, +0x2C columns. Column, 24 bytes, value at +0x10.

### 3.6 Player record (0x180 bytes)

Own at `0x826C7670`, host at `0x826C7318`, peers in the list `0x826C7308` (begin 730C, end 7310).

| Offset | Type | Field |
|---|---|---|
| +0x00 | u64 | machine id |
| +0x08 | IPv4 | address |
| +0x0C | u8 | user count |
| +0x0E | UTF-16[16] ×4 | names |
| +0x90 | u64 ×4 | XUIDs |
| +0xB0 | u32 ×4 | voice / mute flags |
| +0xC0, +0xE0 | f64 ×4 | skill mu, sigma |
| +0x100 | u32 ×4 | wins in this match |
| +0x124 | u32 | invited (private slot) |
| +0x128 | u32 | registered for arbitration |
| +0x12C | u32 ×4 | user indexes |
| +0x13C, +0x14C, +0x15C, +0x16C | u32 ×4 | region, points, battles, wins |

The machine id is the key for finding, updating and removing a player (`0x8214D560`, `0x82149FC0`), so it must be unique. Ours uses the player's id on the server.

### 3.7 Time attack object `[0x82816E3C]` (0x13CD50 bytes)

| Offset | Field |
|---|---|
| +0x20, +0x30 | stats write: view header, 4 properties |
| +0x90 | read pending |
| +0x94, +0x98 | match own row by XUID, the XUID |
| +0xA0 | command, −1 none |
| +0xA8 | own XUID |
| +0xB4 | read status: 1 reading, 2 rows, 3 none, 4 error |
| +0xB8 | row found |
| +0xBC, +0xC0 | view, rank to read |
| +0xC8, +0xD0 | u64 lap ms; best lap on the board (3,600,000 by default) |
| +0xD8, +0xDC | car, region |
| +0xE0, +0xE4, +0xE8 | write done, privilege, write error |
| +0xEC | replay choice: 0 none, 1 waiting, 2 upload, 3 skip |
| +0xF8 | name, 8-bit |
| +0x1F8, +0x22C | download probe buffer, bytes total |
| +0x440 | replay, 0x13C8F0 bytes |
| +0x13CD30 | read around own XUID |
| +0x13CD34 | server path buffer |
| +0x13CD38, +0x13CD3C, +0x13CD40 | step, lap, write index |

Other globals: handle `0x826C6ABC`, session info `0x826C6650`, nonce `0x826C6AC0`, XUIDs `0x826C62E0` with count `0x826C6AC8`, stats spec `0x826C6410`, view `0x826C72F4`, results `0x826C6AD4`.

## 4. Messages

### 4.1 XMsg requests

Player-to-player messages belong to another area. These are the calls to the console's system. All go through `0x825DB4B4`(app, message, overlapped, buffer, size). Without an overlapped they return 0, or 1627 on an error. "obj" is the session object from `XamSessionRefObjByHandle`.

| App, message | Call | Argument block | Size |
|---|---|---|---|
| FB B0006 | XUserSetContext | +0 user, +8 u64 0, +16 id, +20 value | 0x18 |
| FB B0007 | XUserSetProperty | +0 user, +8 u64 0, +16 id, +20 size, +24 value* | 0x20 |
| FB B0008 | XUserWriteAchievements | count, list* | 8 |
| FB B0010 | XSessionCreate | obj, flags, public, private, user, info*, nonce* | 0x1C |
| FB B0011 | XSessionDelete | obj, 0, 0 | 0x10 |
| FB B0012 | XSessionJoinLocal | obj, count, 0, user indexes*, private flags* | 0x14 |
| FB B0012 | XSessionJoinRemote | obj, count, XUIDs*, 0, private flags* | 0x14 |
| FB B0013 | XSessionLeaveLocal / Remote | as join, last 0 | 0x14 |
| FB B0014 | XSessionStart | obj, flags, 0 | 0x10 |
| FB B0015 | XSessionEnd | obj, 0, 0 | 0x10 |
| FB B0018 | XSessionModify | obj, flags, public, private | 0x10 |
| FB B001A | XSessionArbitrationRegister | obj, flags, u64 nonce, timeout 0x12C, size, results* | 0x20 |
| FB B001C | XSessionSearchEx | procedure, user, results wanted, u16 properties, u16 contexts, properties*, contexts*, size, results*, users | 0x24 |
| FB B0021 | XUserReadStats | title, XUID count, XUIDs*, spec count, specs*, size, results* | 0x1C |
| FB B0025 | XSessionWriteStats | obj, +8 u64 XUID, +16 view count, +20 views* | 0x18 |
| FC 58004 | logon id | in-process | |
| FC 5800E | XUserMuteListQuery | user, +8 u64 XUID, +16 out* | |
| FC 58023 | XInviteGetAcceptedInfo | user, info* | |
| FC 58035 | XStorageBuildServerPath | user, +8 u64 XUID, +16 facility, info*, info size, file name*, out*, size* | |

The caller asks for the size first in: search (1326 × n + 8 bytes; `0x80155207` when too small), arbitration (0x7A, needs 0xE08), stats read (122).

### 4.2 Suggested master server requests

Written before the server was. What it does is in [`../networking.md`](../networking.md), "The server".

What the game needs, not a wire format.

| Request | Fields | Answer |
|---|---|---|
| hello | player name, version | player id (u64, used as XUID and machine id), the address the server sees |
| host | the attributes of 3.3, private flag, ports | match id (8 bytes) |
| update | match id, changed attributes, open or not | |
| keep-alive | match id | server drops the match when it stops |
| remove | match id | |
| search | type, mode, course?, win points?, other cars?, level option + own average | up to 10: match id, host id, address, all attributes |
| join | match id | host's address; tells the host the client's address (for NAT) |
| battle result (optional) | match id, player id, won, points, region | count once a player a match |
| board read (optional) | view, by rank or around an id, 100 rows | rows of 3.5, total |
| lap write (optional) | view, lap ms, region, car | |
| replay put / get (optional) | view, id, 1,296,624 bytes | |

## 5. Services needed

| Service | Callers read | On failure | Smallest replacement |
|---|---|---|---|
| Session create (host) | info, nonce | 10 s timeout | local success; nonce random; **server: register the match** |
| Session create (client) | nothing | same | local success |
| Session modify | nothing | | local; **server: update** when hosting |
| Session search | info, attributes; count | "none found" dialog | **server** |
| XNetXnAddrToInAddr | the address | error text, leave | address from the server's search or join answer |
| Session delete | nothing | | local; **server: remove** when hosting |
| Join / leave, local / remote | nothing | ignored | nothing (the game counts slots itself) |
| Session start / end | success only | back to lobby / racing | local success; server may hide a started match |
| Arbitration register | machine ids | back to lobby | local: list both players |
| Migration | not used | | nothing |
| XNetGetTitleXnAddr, machine id | own id | | u64 id from the server |
| Skill read / write | mu, sigma | mu 3.0, sigma 1.0 | local: none |
| Battle board read (own row, top 100) | rank, rating, columns 1–3, name, XUID, total rows | **stops quick and custom match** | local empty answer, or server |
| Battle stats write | only that it finished | silent | local success, or server |
| Time attack read | lap (column 1), region, car, rank, name, total | dialog; own-row read ends the session | empty answer, or server |
| Time attack write | success | session ends | local success, or server |
| Storage upload / download | bytes total = 0x13C8F0 | the page's error | fail, or server |
| Storage server path | the string | | local, any key |
| Sign-in state | 2 = Live | menus locked, thrown out of the mode | fixed 2 |
| Name, XUID | everywhere | | config's Player Name (15 chars at most), id from the server |
| Privilege 254 | allowed or not | page refuses | fixed 1 |
| Profile settings (`0x82149178`, 26 ids) | region and settings | | fixed values; region probably worth a default |
| Mute list | muted or not | not muted | fixed: not muted |
| Contexts, properties | nothing | | copied straight into the "host" request |
| Presence (0x8001, `0x822934B8`) | nothing | | drop |
| Invites | session info | | drop; no notification |
| Friends, gamer card, player review, sign-in UI | nothing | | drop, or hide the menu items |
| Achievements (1, 10, 50, 100 wins; `0x82264B90`) | nothing | | drop |
| Logon id, XLiveBase marshaling | | | drop, only serves the above |

If the server can't be reached: search and own-row read should fail, which gives the game's own dialogs. Creating a match has no failure path of its own except the timeout.

## 6. Functions

"Port" is what became of it: hand ported in `src/`, only lifted, or dropped (answered with a fixed value), or not in the build (nothing reaches it any more). "—" under Read means the function isn't networking and wasn't read; its name and file come from the existing docs.

### 6.1 0x82290000–0x82297000 and 0x82575B00–0x82577700

| Address | Name | Read | Notes |
|---|---|---|---|
| 0x82290040 | Replays::CheckRoom | — | Not networking; `save-interface.md`. Port: hand ported |
| 0x822900E0 | Replays::ReadEntry | — | Not networking; `save-interface.md`. Port: hand ported |
| 0x822902A0 | Replays::Count | — | Not networking; `save-interface.md`. Port: hand ported |
| 0x82290378 | Replays::BuildList | — | Not networking; `save-interface.md`. Port: hand ported |
| 0x82290530 | Replays::SaveNew | — | Not networking; `save-interface.md`. Port: hand ported |
| 0x822905A0 | Replays::SaveAs | — | Not networking; `save-interface.md`. Port: hand ported |
| 0x822905C0 | Replays::Delete | — | Not networking; `save-interface.md`. Port: lifted |
| 0x82290640 |  | — | Not networking; `save-interface.md`. Port: lifted |
| 0x82290698 | Achievements::AllBeaten | — | Not networking; `achievements.md`. Port: hand ported |
| 0x82290710 | Achievements::BeatsCourseTime | — | Not networking; `achievements.md`. Port: hand ported |
| 0x82290788 | Achievements::Check | — | Not networking; `achievements.md`. Port: hand ported |
| 0x82290A30 | Achievements::Write | — | Not networking; `achievements.md`. Port: hand ported |
| 0x82290AB8 | Notice::State | In full | 0 none, 1 up for 30 ticks, 2 moving; not Live, the notice shown over the screens. Port: lifted |
| 0x82290B30 | UiMovie::SetFrames | — | Not networking; `race-loading.md`. Port: hand ported |
| 0x82290B98 |  | In outline | the notice's layout; not Live. Port: lifted |
| 0x82290D48 | Notice::Show | In full | picks one of 9 texts; not Live. Port: lifted |
| 0x82290D90 |  | In outline | jump table piece of 0x82290D48. Port: none |
| 0x82290EA0 | Notice::Hide (probably) | In outline | not Live. Port: lifted |
| 0x82290F78 |  | In outline | the notice; not Live. Port: lifted |
| 0x82290FE0 |  | In outline | the notice; not Live. Port: lifted |
| 0x82291060 |  | In outline | the notice; not Live. Port: lifted |
| 0x822910B0 | Notice::Request | In full | r3 = the next notice; 3 after a failed invite read. Port: lifted |
| 0x822910F0 | Notice::Tick | In full | not Live. Port: lifted |
| 0x822912A0 |  | — | Not networking; `data-load.md`. Port: hand ported |
| 0x82291328 |  | — | Not networking; `data-load.md`. Port: hand ported |
| 0x82291408 |  | — | Not networking; `data-load.md`. Port: lifted |
| 0x82291478 | TimeAttack::Region | In full | object +0xDC, from 0x826C7288 when −1. Port: lifted |
| 0x822914A8 | Leaderboard::Rank | In full | own row in the last read; top 20 test for uploads. Port: hand ported |
| 0x82291520 | TimeAttack::TakeUser | In full | own XUID, name, region into the object. Port: lifted |
| 0x822915C0 | TimeAttack::Init | In full | Port: hand ported |
| 0x82291670 | TimeAttack::Release | In full | Port: hand ported |
| 0x822916D0 | TimeAttack::DrawMenu | In full | debug text (state 0). Port: lifted |
| 0x82291760 | TimeAttack::MenuCommand | In full | command 0 → step 11, state 0x100D. Port: lifted |
| 0x822917B8 | TimeAttack::Create | In full | step 0: XSessionCreate, flags 4. Port: lifted |
| 0x82291858 | TimeAttack::Join | In full | step 1. Port: lifted |
| 0x82291920 | TimeAttack::Start | In full | step 2. Port: lifted |
| 0x822919A0 | TimeAttack::End | In full | step 6. Port: lifted |
| 0x82291A40 | TimeAttack::Leave | In full | step 7. Port: lifted |
| 0x82291AD0 | TimeAttack::Delete | In full | step 8. Port: lifted |
| 0x82291B50 | TimeAttack::PollRead | In full | finds the own row in a finished read (+0xB8). Port: lifted |
| 0x82291C48 | TimeAttack::DrawDone | In full | debug text (state 0x100D). Port: lifted |
| 0x82291D28 | TimeAttack::DrawOptions | In full | debug text (state 0x100E). Port: lifted |
| 0x82291F20 | TimeAttack::DrawRace | In full | debug text by step (state 0x100F). Port: lifted |
| 0x82292020 | Leaderboard::UpdateStatus | In full | state 0x1010: sets +0xB4 and the board's best lap +0xD0, draws rows. Port: lifted |
| 0x82292338 | Replay::PollDownload | In full | 1 when 0x13C8F0 bytes arrived. Port: lifted |
| 0x822923B8 | Overlapped::Done | In full | shared overlapped ≠ 997. Port: lifted |
| 0x822923D8 | Replay::ProbeDownload | In full | 4-byte download: does a replay exist. Port: lifted |
| 0x82292518 | Replay::Download | In full | the whole replay to +0x440. Port: lifted |
| 0x82292648 | Leaderboard::SetUpSpec | In full | columns 1, 2, 3 of view 0x826C72F4. Port: hand ported |
| 0x82292690 |  | In outline | jump table piece of 0x82292648. Port: merged into its caller |
| 0x822926B8 | TimeAttack::Make | In full | allocates 0x13CD50 bytes. Port: hand ported |
| 0x82292710 | TimeAttack::Free | In full | Port: hand ported |
| 0x82292768 | Leaderboard::ShowGamerCard | In full | r3 = a row; only when signed in to Live. Port: lifted |
| 0x822927A8 |  | In full | tail of 0x82292768. Port: none |
| 0x822927B0 | TimeAttack::SetLiveState | In full | state 0x100D or others through 0x8214B330. Port: hand ported |
| 0x82292828 | TimeAttack::Draw | In full | debug text by network state. Port: lifted |
| 0x82292938 | TimeAttack::LastPage | In full | button → sign-in UI; state 0x1011. Port: lifted |
| 0x822929E8 | TimeAttack::OptionsCommand | In full | 0 → state 0x100F and create, 1 → 0x100D. Port: lifted |
| 0x82292A48 | TimeAttack::ReadOwn | In full | step 3: XUserReadStats, size first. Port: lifted |
| 0x82292B28 | TimeAttack::WriteLap | In full | step 4: XSessionWriteStats. Port: lifted |
| 0x82292CC0 | Leaderboard::Read | In full | 100 rows by rank or around a XUID. Port: hand ported |
| 0x82292DB8 | TimeAttack::ReadAround | In full | step 9. Port: lifted |
| 0x82292E98 | TimeAttack::PollBefore | In full | steps 0–4; failure → delete, 0x100D. Port: lifted |
| 0x82292FB0 | TimeAttack::RaceTick | In full | step 5; command 1 writes the lap. Port: lifted |
| 0x82293028 | Replay::Upload | In full | step 10, when +0xEC is 2. Port: lifted |
| 0x82293190 | TimeAttack::PollAfter | In full | steps 6–10; failure → step 11. Port: lifted |
| 0x82293288 | TimeAttack::AfterTick | In full | step 11: next page by command. Port: lifted |
| 0x82293358 | TimeAttack::Tick | In full | by network state. Port: lifted |
| 0x82293460 | TimeAttack::TickAll | In full | Port: hand ported |
| 0x822934B8 | Presence::SetForMode | In full | context 0x8001. Port: dropped (plugged) |
| 0x82293504 |  | In outline | piece of 0x822934B8. Port: merged into its caller |
| 0x82293568 | rand | — | Not networking; `race-overlays.md`. Port: hand ported |
| 0x82293590 | sqrtf | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82293598 | Matrix::MultiplyTo | — | Not networking; `matrix-math.md`. Port: merged into its caller |
| 0x822935A0 | Matrix::Set | — | Not networking; `matrix-math.md`. Port: hand ported |
| 0x82293600 | Matrix::ProjectPoint | — | Not networking; `matrix-math.md`. Port: hand ported |
| 0x822936D8 | Matrix::Transpose | — | Not networking; `matrix-math.md`. Port: merged into its caller |
| 0x822936E0 | Matrix::SetIdentity | — | Not networking; `matrix-math.md`. Port: hand ported |
| 0x822936F0 | Matrix::FromQuaternion | — | Not networking; `matrix-math.md`. Port: hand ported |
| 0x822937D8 | Matrix::FromQuaternionAndRow | — | Not networking; `matrix-math.md`. Port: hand ported |
| 0x82293818 | Matrix::SetTranslation | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82293880 | Matrix::Rotate | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x822938F0 | Matrix::TransformPoint | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82293988 | Matrix::MultiplyReversed | — | Not networking; `matrix-math.md`. Port: hand ported |
| 0x82293998 | Matrix::InverseRotate | — | Not networking; `matrix-math.md`. Port: hand ported |
| 0x82293A48 | Hermite::Basis | — | Not networking; `camera-modes.md`. Port: hand ported |
| 0x82293AD8 | Quaternion::FromMatrix | — | Not networking; `matrix-math.md`. Port: hand ported |
| 0x82293CB0 | Quaternion::LengthSquared | — | Not networking; `matrix-math.md`. Port: hand ported |
| 0x82293CD8 |  | — | Not networking; `lifted.md`. Port: lifted |
| 0x82293D78 | Quaternion::Multiply | — | Not networking; `matrix-math.md`. Port: hand ported |
| 0x82293DF0 | Quaternion::XAxis | — | Not networking; `matrix-math.md`. Port: hand ported |
| 0x82293E68 | Quaternion::FromAxisAngle | — | Not networking; `matrix-math.md`. Port: hand ported |
| 0x82293F10 | Quaternion::NormalizeSelf | — | Not networking; `matrix-math.md`. Port: hand ported |
| 0x82293F68 |  | — | Not networking; `lifted.md`. Port: lifted |
| 0x82293FD0 |  | — | Not networking; `lifted.md`. Port: lifted |
| 0x82294028 | Vec3::Add | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82294068 | Vec3::Sub | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x822940A8 | Vec4::ScaleTo | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x822940E0 | Vec4::Copy | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82294108 | Vec3::CrossW1 | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82294170 | Vec3::Dot | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x822941B0 | Vec3::Normalize | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82294200 | Vec3::Direction | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82294270 | Vec3::Length | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82294298 | Vec3::NormalizeSelf | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x822942A0 | Vec3::Sum | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x822942E0 | Vec3::Difference | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82294320 | Vec3::AddTo | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82294330 | Vec3::SubFrom | — | Not networking; `vehicle-accessors.md`. Port: merged into its caller |
| 0x82294340 | Vec4::ScaleBy | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82294348 | Vec4::DivideBy | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82294360 |  | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x822943C8 |  | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82294430 | Vec4::Scaled | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82294470 |  | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x822944B0 |  | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82294518 | Vec3::Cross | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82294568 | Vec3::Lerp | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x822945F8 |  | — | Not networking; `lifted.md`. Port: lifted |
| 0x82294608 | Vec3::DotOf | — | Not networking; `vehicle-accessors.md`. Port: hand ported |
| 0x82294610 | Ucl::Unpack | — | Not networking; `files-and-saves.md`. Port: hand ported |
| 0x82294730 | DataFile::GetEntry | — | Not networking; `files-and-saves.md`. Port: hand ported |
| 0x822947A0 |  | — | Not networking; `lifted.md`. Port: lifted |
| 0x822947E8 |  | — | Not networking; `lifted.md`. Port: lifted |
| 0x822947F4 |  | — | No row in the existing docs; probably a piece of the function before it |
| 0x822947F8 | Ucl::UnpackBlock | — | Not networking; `files-and-saves.md`. Port: hand ported |
| 0x82294B68 | ListNode::ListNode | — | Not networking; `archive.md`. Port: hand ported |
| 0x82294B80 | List::List | — | Not networking; `archive.md`. Port: hand ported |
| 0x82294BA8 | List::Append | — | Not networking; `archive.md`. Port: hand ported |
| 0x82294C00 | List::Remove | — | Not networking; `archive.md`. Port: hand ported |
| 0x82294C88 | List::DeleteNodes | — | Not networking; `archive.md`. Port: not in the build |
| 0x82294CF0 | List::Clear | — | Not networking; `archive.md`. Port: not in the build |
| 0x82294D38 | RequestQueue::~RequestQueue | — | Not networking; `archive.md`. Port: not in the build |
| 0x82294D48 | List::~List (deleting) | — | Not networking; `archive.md`. Port: lifted |
| 0x82294DA0 | GlobalMemoryStatus | — | Not networking; `functions.md`. Port: dropped (plugged) |
| 0x82294E20 | CloseHandle | In full | also closes sessions and enumerators. Port: hand ported |
| 0x82294E58 | XUserWriteAchievements | In full | FB B0008. Port: dropped (plugged) |
| 0x82294ED8 | XUserSetContextEx | In full | FB B0006. Port: dropped (plugged) |
| 0x82294F70 | XUserSetContext | In full | Port: dropped (plugged) |
| 0x82294F78 | XUserSetPropertyEx | In full | FB B0007. Port: not in the build |
| 0x82295018 | XUserSetProperty | In full | no overlapped; used by 0x82148B60. Port: lifted |
| 0x82295020 | XUserGetName | In full | Port: hand ported |
| 0x82295028 | XUserGetSigninState | In full | must become 2. Port: hand ported |
| 0x82295030 | XUserCheckPrivilege | In full | 254 multiplayer. Port: dropped (plugged) |
| 0x822950C0 | XUserReadStats | In full | FB B0021. Port: lifted |
| 0x822951A8 | XUserCreateStatsEnumeratorByRank | In full | Port: lifted |
| 0x82295208 | XUserCreateStatsEnumeratorByXuid | In full | Port: lifted |
| 0x82295268 | XUserGetXUID | In full | Port: hand ported |
| 0x822952B8 | XNotifyCreateListener | In full | Port: dropped (plugged) |
| 0x822952C0 | XShowSigninUI | In full | Port: dropped (plugged) |
| 0x822952C8 | XShowFriendsUI | In full | Port: not in the build |
| 0x822952D0 | XShowGamerCardUI | In full | Port: not in the build |
| 0x822952D8 | XShowPlayerReviewUI | In full | Port: not in the build |
| 0x822952E0 | XShowDeviceSelectorUI | In full | not Live. Port: dropped (plugged) |
| 0x822952E8 | XShowMessageBoxUI | In full | Port: none |
| 0x82295310 |  | — | Not networking; `system-services.md`. Port: lifted |
| 0x82295330 | VirtualFree | — | Not networking; `heap.md`. Port: hand ported |
| 0x82295398 | VirtualAlloc | — | Not networking; `heap.md`. Port: hand ported |
| 0x822953E8 |  | — | Not networking; `files-and-saves.md`. Port: dropped (plugged) |
| 0x82295450 | ReadFileEx | — | Not networking; `files-and-saves.md`. Port: dropped (plugged) |
| 0x822954C8 |  | — | Not networking; `system-services.md`. Port: none |
| 0x82295500 | Sleep | — | Not networking; `functions.md`. Port: not in the build |
| 0x82295508 | CreateFile | — | Not networking; `files-and-saves.md`. Port: hand ported |
| 0x822956F0 | GetTickCount | — | Not networking; `functions.md`. Port: hand ported |
| 0x82295700 | XGetOverlappedExtendedError | In full | null → last error; pending → 996; else ov +0x18. Port: lifted |
| 0x82295728 |  | — | No row in the existing docs; probably a piece of the function before it |
| 0x82295890 | XMemCpy | — | Not networking; `c-runtime.md`. Port: hand ported |
| 0x82295BC8 | XContentCreate | — | Not networking; `files-and-saves.md`. Port: dropped (plugged) |
| 0x82295BE8 | XContentDelete | — | Not networking; `files-and-saves.md`. Port: dropped (plugged) |
| 0x82295BF0 | XContentClose | — | Not networking; `files-and-saves.md`. Port: dropped (plugged) |
| 0x82295BF8 | XContentSetThumbnail | — | Not networking; `files-and-saves.md`. Port: dropped (plugged) |
| 0x82295C00 | XContentGetCreator | — | Not networking; `files-and-saves.md`. Port: not in the build |
| 0x82295C08 | XContentCreateEnumerator | — | Not networking; `files-and-saves.md`. Port: dropped (plugged) |
| 0x82295C10 | XContentGetDeviceData | — | Not networking; `files-and-saves.md`. Port: dropped (plugged) |
| 0x82295C18 |  | — | Not networking; `files-and-saves.md`. Port: hand ported |
| 0x82295C98 | XGetOverlappedResult | — | Not networking; `files-and-saves.md`. Port: hand ported |
| 0x82295D30 | XEnumerate | In full | also reads the stats enumerators. Port: dropped (plugged) |
| 0x82295D48 |  | — | Not networking; `files-and-saves.md`. Port: hand ported |
| 0x82295D50 | WriteFile | — | Not networking; `files-and-saves.md`. Port: hand ported |
| 0x82295E78 | CreateEvent | — | Not networking; `functions.md`. Port: lifted |
| 0x82295F18 | GetLastError | — | Not networking; `functions.md`. Port: hand ported |
| 0x82295F20 | GetOverlappedResult | — | Not networking; `files-and-saves.md`. Port: hand ported |
| 0x82295FC8 | ReadFile | — | Not networking; `files-and-saves.md`. Port: dropped (plugged) |
| 0x82296130 | lstrcmpA | — | Not networking; `mode-tick.md`. Port: hand ported |
| 0x822961E0 |  | — | No row in the existing docs; probably a piece of the function before it |
| 0x82296270 | OutputDebugStringA | — | Not networking; `functions.md`. Port: hand ported |
| 0x822962B0 | XMemSet | — | Not networking; `c-runtime.md`. Port: hand ported |
| 0x822964C8 | XPhysicalAlloc | — | Not networking; `heap.md`. Port: hand ported |
| 0x82296550 | XPhysicalAllocEx | — | Not networking; `heap.md`. Port: hand ported |
| 0x822965C0 | XPhysicalSize | — | Not networking; `heap.md`. Port: hand ported |
| 0x822965C8 | XPhysicalFree | — | Not networking; `heap.md`. Port: hand ported |
| 0x822965D8 | XQueryMemoryProtect | — | Not networking; `heap.md`. Port: none |
| 0x822965E0 | GetFileSize | — | Not networking; `files-and-saves.md`. Port: dropped (plugged) |
| 0x82296648 | MultiByteToWideChar | — | Not networking; `functions.md`. Port: hand ported |
| 0x82296720 | WideCharToMultiByte | — | Not networking; `functions.md`. Port: hand ported |
| 0x822967E0 | XLaunchNewImage | — | Not networking; `system-services.md`. Port: not in the build |
| 0x82296870 | swprintf | — | Not networking; `functions.md`. Port: hand ported |
| 0x822968B8 | GetLocalTime | — | Not networking; `functions.md`. Port: hand ported |
| 0x82296950 |  | — | Not networking; `system-services.md`. Port: none |
| 0x82296A08 |  | — | No row in the existing docs; probably a piece of the function before it |
| 0x82296AB0 | CheckPal50 | — | Not networking; `system-services.md`. Port: dropped (plugged) |
| 0x82296E40 |  | — | No row in the existing docs; probably a piece of the function before it |
| 0x82296E68 |  | — | Not networking; `frame-driver.md`. Port: none |
| 0x82296E70 | SetLastError | — | Not networking; `functions.md`. Port: hand ported |
| 0x82296E88 | SetLastErrorFromStatus | — | Not networking; `functions.md`. Port: hand ported |
| 0x82296EC0 | GetLastError | In full | Port: hand ported |
| 0x82296EE0 | CheckTitleId | In full | Port: hand ported |
| 0x82296F48 | SleepEx | — | Not networking; `lifted.md`. Port: lifted |
| 0x82296FD0 | SetLastError | — | Not networking; `functions.md`. Port: hand ported |
| 0x82296FE0 | XMemCpy's line copy | — | Not networking; `c-runtime.md`. Port: merged into its caller |
| 0x82575B08 | XNetStartup | In full | Port: hand ported |
| 0x82575B68 | LiveBase::FindSchema | In full | binary search of the schema index. Port: lifted |
| 0x82575BF0 | LiveBase::BufferSizes | In full | Port: lifted |
| 0x82575C90 | LiveBase::LogonId | In outline | FC 58004. Port: lifted |
| 0x82575D78 | LiveBase::AllocBuffers | In outline | XamAlloc. Port: lifted |
| 0x82575E50 | XSessionCreate | In full | FB B0010, checks the flags. Port: not in the build |
| 0x82575FE0 | XSessionModify | In full | FB B0018. Port: not in the build |
| 0x82576080 | XSessionDelete | In full | FB B0011. Port: not in the build |
| 0x82576130 | XSessionJoinLocal | In full | FB B0012. Port: lifted |
| 0x825761D8 | XSessionJoinRemote | In full | FB B0012. Port: lifted |
| 0x82576280 | XSessionLeaveLocal | In full | FB B0013. Port: lifted |
| 0x82576328 | XSessionLeaveRemote | In full | FB B0013. Port: lifted |
| 0x825763D0 | XSessionArbitrationRegister | In full | FB B001A. Port: lifted |
| 0x825764A8 | XSessionStart | In full | FB B0014. Port: not in the build |
| 0x82576540 | XSessionEnd | In full | FB B0015. Port: not in the build |
| 0x825765F0 | XSessionSearchEx | In full | FB B001C. Port: not in the build |
| 0x825766E0 | XSessionWriteStats | In full | FB B0025; skips guest XUIDs. Port: lifted |
| 0x825767A0 | LiveBase::AddArgument64 | In full | appends a type 4 (64-bit) value. Port: lifted |
| 0x825767D0 | XInviteGetAcceptedInfo | In full | FC 58023. Port: lifted |
| 0x82576900 | XStorageDownloadToMemory | In outline | the time attack replay. Port: lifted |
| 0x82576BE0 | XStorageUploadFromMemory | In outline | the time attack replay. Port: lifted |
| 0x82576E78 | XUserReadProfileSettings | In full | Port: hand ported |
| 0x82576EE0 | XUserMuteListQuery | In full | FC 5800E. Port: answered by ours |
| 0x82576F30 | XStorageBuildServerPath | In full | FC 58035, by user. Port: lifted |
| 0x82576FE8 | XStorageBuildServerPathByXuid | In full | FC 58035, user 254. Port: lifted |
| 0x82577088 | LiveBase::ReadU8 | In full | Port: lifted |
| 0x825770B8 | LiveBase::ReadPair | In full | Port: lifted |
| 0x82577110 | LiveBase::ReadU16 | In full | Port: lifted |
| 0x82577140 | LiveBase::ReadTagged | In full | Port: lifted |
| 0x82577190 | LiveBase::SkipSchema | In outline | recursive walk of a schema. Port: lifted |
| 0x825774D0 | LiveBase::SchemaEntry | In full | copies a 24-byte entry. Port: lifted |
| 0x82577528 | LiveBase::SchemaWord | In full | Port: lifted |
| 0x82577560 | XNet::Configure (probably) | Not read | Port: hand ported |
| 0x82577630 | LiveBase::OpenSchema | In full | Port: lifted |
| 0x825776A8 | LiveBase::StartTask | In full | fills the request, ov = 997. Port: lifted |

### 6.2 Callers outside the range

What became of each is in the other parts' tables: [`transport.md`](transport.md), [`menu-and-lobby.md`](menu-and-lobby.md)
and [`car-select-and-results.md`](car-select-and-results.md).

| Address | Name | Read | Notes |
|---|---|---|---|
| 0x82148B60 | Battle::Advertise | In full | sets contexts and properties, creates the host session, listens on TCP 1006 |
| 0x82148D00 | Battle::Search | In full, raw code checked | 3.3 |
| 0x82148F80, 0x82148F88 | Battle::ShowFriends | In full | lobby, player match |
| 0x82148FD8 | Battle::CreateClient | In full | r3 = invited (private slot) |
| 0x82149080 | Battle::PollInvite | In full | notification 0x2000002 |
| 0x82149178 | Profile::Read | In full | 26 settings, ids at 0x82008EA0 |
| 0x821492B8 | Skill::Read | In full | synchronous |
| 0x82149430 | Battle::WriteStats | In full | per player |
| 0x821495E8 | Battle::ReadBoard | In full, raw code checked | view 0x12 |
| 0x82149DC0 | Peer::Drop | In outline | by address; client: sets the error text; host: tells the others (message 2 with no users) |
| 0x82149FC0 | Arbitration::Check | In full | host only |
| 0x8214A198 | Slots::Count | In full | |
| 0x8214A728 | Battle::StatsTick | In full | after a ranked race |
| 0x8214AFE8, 0x8214B0A8 | Lobby::StartPlayer, Lobby::StartRanked | In full | host's start: message 4; message 5 and state 0x1003 |
| 0x8214B260 | Skill::ReadForPeer | In full | ranked |
| 0x8214B330 | Network::SetState | In full | |
| 0x8214B870 | Join::OnReply | In full | |
| 0x8214BA60 | Invite::Accept | In full | |
| 0x8214C320 | Network::OnSessionEvent | In full | 2.3 |
| 0x8214CFB8 | Join::OnRequest | In full | host |
| 0x8214D560 | Peer::OnUpdate | In full | user count 0 = the player left |
| 0x8214E268 | Network::Update | In outline | native, `src/hooks/network.cpp` |
| 0x8214E678 | Session::Destroy | In full | |
| 0x8214E6C8 | Session::SetSlots | In full | |
| 0x8214E778 | Session::Modify | In full | |
| 0x8214E850, 0x8214E908 | Session::JoinLocal, JoinRemote | In full | |
| 0x8214E9C8, 0x8214EB28 | Session::LeaveLocal, LeaveRemote | In full | forfeit write |
| 0x8214EC80 | Session::Arbitrate | In full | |
| 0x8214ED30 | Session::SetState | In full | 2.2 |
| 0x8214EE60–0x8214F100 | Session poll handlers | In full | one a state |
| 0x8214F160 | Session::Poll | In full | |
| 0x8214F290 | SignIn::Poll | In full | |
| 0x8214F620 | CheckMultiplayerPrivilege | In full | answered: 1 |
| 0x821059D0 | Battle::PointsWon | In full | |
| 0x8209E698, 0x8209E9A8, 0x8209ED58 | Invite and sign-out mode switches | In full | |
| 0x8225FB88–0x8225FF68 | SearchResult accessors | In full | 3.3 |
| 0x8225FFC8 | Region::Flag | In full | region number → flag picture |
| 0x822601F0 | Battle::TakeOwnRow | In full | no rows → zeros |
| 0x822603D8, 0x82260A30, 0x822659F0 | Board read starts | In full | |
| 0x82260758 | Join::TimedOut | In full | 10,000 ms |
| 0x82260800 | Lobby::Leave | In full | message 9, state 0x100C |
| 0x82262040 | Battle leaderboard screen | In outline | |
| 0x82264B90 | Battle result | In outline | achievements on a ranked win |
| 0x82265668 | Result: stats state | In full | drives 0x8214A728 |
| 0x82265930, 0x822662F0, 0x822663E0, 0x82266658, 0x82266750 | Quick match | In full | start, join, own row, search result, timeout |
| 0x82268928, 0x8226A500, 0x8226A660, 0x8226A778, 0x8226A940, 0x8226AA48 | Custom match | In full | start, own row, search result, timeouts, join |
| 0x82268A78 | Create match | In full | |
| 0x822692D8, 0x82269988 | Create / search option pages | In outline | course 7 values, win points, level 4 values |
| 0x8226B830, 0x8226B940 | Result list, details | In outline | |
| 0x8226F708, 0x8226FE68, 0x8226F470, 0x82271630 | Lobby | In outline | start, settings, car, friends, leave |
| 0x8227C9F0, 0x8227CB38 | Battle and time attack entries | In full | first hand ported in `src/network_mode/mode_select.cpp` |
| 0x8227F9D8 | TimeAttack::View | In full | course, other cars → view; its order table 0x82011A10 not read |
| 0x82282BC8 | Board page read | In outline | |
| 0x8221BE90, 0x8221C008, 0x8221C360, 0x8221D908, 0x8221E510, 0x8221E5E8, 0x8221E980 | Time attack results | In outline | write, upload choice |
| 0x82285C90, 0x82285DC8, 0x82285F58, 0x822860D8, 0x82287220 | Replay download pages | In outline | |

## 7. Corrections to existing docs

- `docs/functions/system-services.md` and `itc_recomp/src/hooks/network.cpp` label UDP port 1000 and its functions as system link. It is the Live battle's player-to-player traffic.
- `Session::IsActive` (`0x82260908`) asks whether the opponent is muted (`XUserMuteListQuery` with the peer's XUID).
- `docs/functions/network-mode.md`: the `Session::*` rows are about `[0x82816E3C]`, which is the time attack's object only. The battle's session is `0x826C7820`. Its +228 is the privilege.
- `0x826C7960` = system UI up, `0x826C7964` = sign-in dialog wanted.
- `system-services.md`, unnamed or "probably" rows now settled: `0x82576130` / `0x825761D8` join local / remote, `0x82576280` / `0x82576328` leave local / remote, `0x825763D0` arbitration register, `0x822950C0` XUserReadStats, `0x825766E0` XSessionWriteStats, `0x825767D0` XInviteGetAcceptedInfo, `0x82576EE0` XUserMuteListQuery, `0x82576F30` / `0x82576FE8` XStorageBuildServerPath, `0x82576900` / `0x82576BE0` storage download / upload.
- `lifted.md`: `0x82295700` is XGetOverlappedExtendedError.

## 8. Open questions and risks

Open:

- Level options 2 and 3 (queries 2 and 3): by their texts "higher" and "lower". What Live's rule did exactly can't be seen; ours is in [`ranked.md`](ranked.md).
- Whether a search for a given course or win points found a host set to "random". It can't be seen; with ours it doesn't.
- Session state 12: no code was found that enters it.
- The order table at `0x82011A10` (course → view).
- XLiveBase marshaling was read only as far as needed to see it can be dropped.

Risks a port of it would have had (ours goes through the server):

- **NAT.** Live gave clients a working path to the host; the game then needs UDP 1000 and TCP 1006 on the host. Behind a home router both need port forwarding, or the server must help (UDP hole punching, a relay). The TCP connection is the harder half.
- The game stores one IPv4 address per peer and assumes fixed ports. Two players behind one router, or two copies on one PC, need ports kept per peer.
- Ids: XUID and machine id must differ between players.
- Names go in 16 bytes when advertised and 16 UTF-16 units in the lobby: 15 characters, best kept to ASCII.
- Results are trusted as they come: missing attributes read out of bounds. Validate in the client.
- Both machines report both players' results (2.6): adding them all up doubles every score. Two reports that disagree need a rule.
- Points and wins come from each client. A server board can be cheated.
- The board read before a search must succeed or be answered as empty when the server has no boards.
- The shared overlapped `0x826C6080` means one request at a time; a native version that allows more must check the callers that poll it.
