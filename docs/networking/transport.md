# The original: connections and packets

Part of [`../networking.md`](../networking.md), whose "Where the parts disagree" wins over this file.
Written 2026-12-29 from the original code alone. **It describes the original**, whose networking was never
seen running. What replaces it is in [`our-netcode.md`](our-netcode.md); the tables say where each
function's work is done now.

Source: `itc_recomp/generated/default/*.cpp`, by reading only; nothing was run. Unless a line says otherwise the function behind it was read in full. Names are ours. Guest data is big-endian. Globals are written short: `826C6AA8` is `0x826C6AA8`.

## 1. Summary

- **There is no System Link code in this range.** All of it is the Xbox Live battle's. Both sockets, UDP port 1000 and TCP port 1006, are used by the Live battle. The docs' "system link" labels are wrong (section 7).
- `826C7824` is not a System Link/Live switch: it is **"I am the host"** (1 on creating, 0 on joining).
- Always two players: one host, one guest, peer to peer. The TCP side holds one guest only.
- One state word (`826C6AA8`) runs it, with an XSession object (`826C7820`) under it: each finished XSession call raises an event that moves the state on.
- 27 packet ids (0 to 0x1A), each with a fixed size; id 3 has neither sender nor handler, 7 and 0x16 have no sender.
- TCP has no framing: one `recvfrom` is taken as one message. UDP packets are mostly sent once, never retried.
- Heartbeat each second; a peer silent for 20 s is dropped. Join times out after 10 s. Any failed send drops the peer.
- No host migration. The host leaves: the guest gets an error. No QoS probes, no LAN broadcast.
- No encryption in game code: XNet does it from the session's key. The port gets none for free.
- None of it runs in our version: `src/multiplayer/` does its work over one UDP socket to the server, encrypted. Section 6 says what became of each function.

## 2. How it works

### Why this isn't System Link

- The session's flags are always 0x2E (presence, stats, matchmaking, peer network), plus 0x10 (arbitration) when ranked; the host bit is added at creation. Set in `sub_82148FD8` and `sub_8214B330`. A System Link session would have 0x20 alone; none is ever made.
- Sessions are only found by Live search (`sub_82148D00`), an invite (`sub_8214BA60`), or created (`sub_82268A78` then state 5). Nothing broadcasts or listens for one.
- The same sends serve ranked and unranked games.

### Boot and the tick

`Network::SetUp` (`0x8214E190`): sign-in set-up, `Network::StartUp`, the UDP socket, a wait for the console's XNADDR, its machine id into `826C7670`, voice, state 0.

`Network::Update` (`0x8214E268`), once a tick from `sub_82107910`:

1. Returns at once while the shared overlapped `826C6080` is pending (997).
2. Sign-in changes: rebuilds the local user table (`826C7670`), reads the profile. On a Live connection change, reads XNADDR and machine id again.
3. An accepted invite: `82816118` = 1, return.
4. Mute list changed: packet 0xB. Voice waiting: packet 0xA.
5. `sub_8214F160`: polls the session object's running call, which may raise an event.
6. Only when the state is 0x1000 to 0x100C and no error text (`826C7878`) is set: `sub_8214D7A0` (receive), then `sub_8214ADC0` (heartbeats).

While joining (state 0xA) step 6 doesn't run. The waiting screens call the receive themselves: `sub_82260758`, `sub_82266750`, `sub_8226A778`.

### Sockets

| Socket | Global | How |
|---|---|---|
| UDP | `826C6AA0` | `socket(2, 2, 254)`: VDP, bound to port 1000, non-blocking, made at boot |
| TCP, listening (host) or connected (guest) | `82618B5C` (-1 at start) | `socket(2, 1, 6)`, bound to port 1006, non-blocking, made for each session |
| TCP, the guest's connection, on the host | `82618B60` (-1 at start) | from `accept`, only while it is -1 |

- Host: opens and listens (backlog 5) on entering state 5. Guest: opens and connects to port 1006 on event 8, once its session has been modified. `826C6AA4` = 1 when select finds the guest's socket writable, that is, connected.
- VDP is UDP whose first two bytes give the length of the encrypted part. That is why every packet starts with its size, and why voice sits after it (not encrypted).
- **`sub_8214AA70(packet, address)`**: UDP. **`sub_8214AB48(packet, address)`**: TCP; the host sends on `82618B60`, the guest on `82618B5C` (checked in the assembly; the address is not used to choose). Address 0 means "to myself": both then send by UDP to 127.0.0.1:1000.
- Both drop the peer (`sub_82149DC0`) when fewer bytes went out than asked, "would block" included. `WSAGetLastError` is called but not used.
- **Receive** (`0x8214D7A0`): accept if hosting, select with a zero timeout (skipped in state 0x100C), then `recvfrom` with a 1,277-byte buffer, looping while UDP data comes from port 1000, then TCP. Ids above 0x1A are ignored. Three jump tables: UDP `0x82008F78`, host's TCP `0x82008F58`, guest's TCP `0x82008F38`.
- Only the source port is checked. That was safe on Xbox: XNet refuses consoles without the session's key.

### Keys and addresses

XSessionCreate gives the host an XSESSION_INFO of 60 bytes: session id (8), host XNADDR (36), key (16). The guest gets it from search or invite, makes its own session object with it, and turns it into an address with `XNetXnAddrToInAddr` (`826C7320`). The host learns the guest's address from packet 0's source. This XSESSION_INFO is what a master server must replace: an id and a way to reach the host.

### The state word `826C6AA8`

Set through `sub_8214B330` unless "direct" is noted.

| State | Meaning | Set by |
|---|---|---|
| 0 | Boot | `sub_8214E190`, `sub_822915C0` |
| 2, 4, 7 | Entry code exists (game type and search defaults) | No caller found |
| 3 | No session | Event 7; the network screens on failure or leaving (`82260758`, `822614C0`, `82261600`, `82263B68`, `822651A0`, `822663E0`, `82266548`, `82266750`, `8226A500`, `8226A778`, `8226F470`, `8226FE68`); `sub_8214BA60` |
| 5 | Host creating: properties set, session created, TCP listening | `sub_82268A78` |
| 8 | Search with the chosen filters | `sub_82268928` |
| 9 | Quick search (any course, any rules) | `sub_82265930` |
| 0xA | Guest: packet 0 sent, waiting for packet 1 | Event 0 |
| 0xB | Leaderboard read | No caller with a literal found |
| 0x1000 | In the lobby. Heartbeats start | Events 0 (host), 8 (guest), 2 and 4 (failures) |
| 0x1001 | Guest accepted; XSessionModify running | Packet 1 |
| 0x1002, 0x1009 | Not used | |
| 0x1003 | Ranked: host asked for arbitration | `sub_8214B0A8`, direct; time in `826C6AD8` |
| 0x1004 | Registering for arbitration | Packet 5 (guest), the last packet 6 (host) |
| 0x1005 | Arbitration done | Event 1 |
| 0x1006 | Starting: race data cleared, XSessionStart | Packet 4 |
| 0x1007 | In the race | Event 3; event 6 (end failed) |
| 0x1008 | Race over. Unranked: XSessionEnd. Ranked: stats first | `sub_82264B90`; packet 7 |
| 0x100A | Ranked stats written: XSessionEnd | `sub_82265668` |
| 0x100B | Ended; back in the lobby | Event 5 |
| 0x100C | Leaving: TCP closed, peers cleared, XSessionDelete | `sub_82260800`; a refused join |
| 0x100D to 0x1011 | The leaderboard and time attack's own steps, outside the networking range | `0x82291760` to `0x82293288` |

Leaving a state: 8 frees the search results, 0xB the leaderboard, 0x100C closes TCP.

### Session object and events

`+0x8C` of `826C7820`: 0 none, 1 creating, 2 lobby, 4 arbitration running, 5 arbitrated, 6 starting, 7 started, 8 ending, 9 ended, 0xA modifying, 0xB deleting, 0xC never set. `sub_8214C320(event)`:

| Event | When | Does |
|---|---|---|
| 0 | Created | Host: XSessionJoinLocal, 0x1000. Guest: resolves the host's address, sends packet 0, time to `826C72EC`, 0xA. Can't resolve: "Could not resolve host's IP address." and 0x1000 |
| 1, 2 | Arbitration done, failed | 0x1005 (guest sends packet 6; host drops peers missing from the results, then sends packet 4); or 0x1000 |
| 3, 4 | Started, failed | 0x1007; or 0x1000 with "XSessionStart() failed." |
| 5, 6 | Ended, failed | 0x100B; or 0x1007 with "XSessionEnd() failed." |
| 7 | Deleted | 3 |
| 8 | Modified (guest) | Nonce kept, host and self joined to the session, TCP connect, 0x1000 |

A failed *create* has no failure branch: `sub_8214EEC0` polls it forever.

### The course of a game

1. **Host** creates (5), waits in the lobby (0x1000). **Guest** searches or takes an invite, then `sub_82148FD8`.
2. Guest: packet 0. Host: packet 1 with the result, and adds the guest. Guest: 0x1001, 0x1000, TCP connects.
3. Lobby (host `sub_8226F708`, guest `sub_8226FE68`): the host sends course (0x18), rules (0x19), headset flag (0x17) and its car (0xD, 0xE, 0xF); the guest its car and flag. When the guest has the host's car it can send ready (0x10) or not ready (0x11).
4. Host starts. Unranked: packet 4. Ranked: 5, then 6 back, then 4. Both sides reach 0x1006 and 0x1007.
5. Race: loaded barrier (0x15), car states (0xC), stage results (0x17). See [in-race.md](in-race.md).
6. After: 0x1008, ranked rating change (0x1A) and stats, 0x100B.
7. Leaving: packet 9, 0x100C, 3.

### Timers, drops and errors

| What | Time | Then |
|---|---|---|
| Heartbeat (`sub_8214ADC0`) | every 1,000 ms, `826C72F0` | packet 8 |
| Silence (`sub_8214AD50`) | over 20,000 ms since the last packet 8 | dropped. Only packet 8 counts, no other traffic |
| Join (`82260758`, `82266750`, `8226A778`, `8226A940`) | 10,000 ms from `826C72EC` | gives up. Packet 0 is sent only once |
| Barrier and result (0x15, 0x17) | 900 ticks | sign-in watch state 1, reason 6 |
| Voice | 200 ms, or over 70 bytes | packet 0xA |

`sub_82149DC0`: on the guest, sets the error "The host has left the session."; on the host, forgets the TCP socket (without closing it) and sends packet 2 with count 0 to the other peers and itself, whose handler removes the peer. The sign-in watch (`sub_8209ED58`) sees a loss as reason 5: the host has no peers, or the guest has an error text.

Other texts: "This game is full.", "This game is no longer available.", "Can't have an arbitrated session with only one player.", "Arbitration registration failed.".

## 3. Data

### Globals

| Address | Type | What |
|---|---|---|
| `826C6080` | overlapped, 28 bytes | Shared by profile, search and stats |
| `826C609C` | u32 | Peer's last race clock in ms (-1 none) |
| `826C61A4`, `826C62B4`, `826C62CC`, `826C659C` | f32 x 3, f32 x 4, 20 bytes, u32 | Peer's position, orientation, input, SP (packet 0xC) |
| `826C6630`, `826C6634` | s32 | Own and peer's rating change (-1 = not yet) |
| `826C6AA0`, `82618B5C`, `82618B60` | u32 | Sockets |
| `826C6AA4` | u32 | Guest's TCP is connected |
| `826C6AA8` | u32 | State |
| `826C6AAC` | u32 | Ranked stats writing step: 0 self, 1 host, 2 peers, 3 done |
| `826C6AB0` | ptr | Search results: +0 count, +4 entries of 0x5C bytes |
| `826C6AB4`, `826C6AB8` | u32 | Notification listeners |
| `826C6AD0`, `826C6AD4` | ptr | Profile and leaderboard results |
| `826C6AD8` | u32 | Time arbitration was asked |
| `826C6ADC` | u32 | TCP in use |
| `826C6AE8` | u32 | The guest is ready |
| `826C6AF0` | u64 | Session nonce from packet 1 |
| `826C6AF8`, `6AFC`, `6B00` | u32 | Peer asks for car part 1, 2, 3 again |
| `826C6B04` | u32 | Peer has loaded |
| `826C6B08` | u32 | Set by 0x16; nothing reads it |
| `826C6B0C`, `826C6B0E` | u8, 4 bytes | Packet 0x17's two values (0xFF = none yet) |
| `826C6B14` | u8 | Course |
| `826C6B18`, `6E18`, `6FF8` | 0x2FC, 0x1E0, 0x280 bytes | Peer's car, three parts |
| `826C6E14` | u32 | 1 player match, 0 ranked |
| `826C7278`, `727C`, `7280`, `7284` | u32 | Mode; course (6 = random or any); wins needed (races = 2n + 3); third rule (2 = any) |
| `826C72E8` | u32 | Slot layout asked at creation |
| `826C72EC`, `72F0` | u32 | Join time, last heartbeat |
| `826C72F8`, `7304` | u32 | Invited user, invite handled |
| `826C7308` | vector | Peers (host only): +4 begin, +8 end, +0xC capacity |
| `826C7318` | record | The host (guest only); its address is at `826C7320` |
| `826C7670` | record | Ourselves |
| `826C77F0` | 4 x 12 bytes | Sets of XUIDs that mute each local user |
| `826C7820` | object | Session |
| `826C7940` | u32 | Headset flag changed |

### Player record, 0x180 bytes

Used for ourselves, the host and each peer. Arrays of 4 are one per local player; only [0] is filled for the game's needs.

| Offset | Type | What |
|---|---|---|
| +0 | u64 | Machine id |
| +8 | u32 | IP address |
| +0xC | u8 | Player count (1) |
| +0xE | UTF-16, 4 x 16 | Names |
| +0x90 | u64 x 4 | XUIDs |
| +0xB0 | u32 x 4 | Has voice |
| +0xC0, +0xE0 | f64 x 4 each | Ranked skill, probably TrueSkill's mean and deviation |
| +0x100 | u32 x 4 | Score count (packet 7) |
| +0x110 | u32 | Time last heard |
| +0x114 | u32 x 4 | Set to now - 5000; use not found |
| +0x124 | u32 | Takes a private slot |
| +0x128 | u32 | Registered for arbitration |
| +0x12C | u32 x 4 | Controller |
| +0x13C | u32 x 4 | Region |
| +0x14C | u32 x 4 | Rating |
| +0x15C | u32 x 4 | Races, probably |
| +0x16C | u32 x 4 | Wins, probably |

### Session object `826C7820`

| Offset | Type | What |
|---|---|---|
| +0 | u32 | Handle (-1 none) |
| +4 | u32 | **Is host** (`826C7824`) |
| +8 | 60 bytes | XSESSION_INFO: id `7828`, XNADDR `7830`, key |
| +0x48 | u64 | Nonce |
| +0x50 | u32 | Flags |
| +0x54 | u32 | User |
| +0x58 | ptr | Error text, UTF-16 |
| +0x5C | 28 bytes | Overlapped |
| +0x78, +0x7C | u32 | Public and private slots: 1 + 1, or 0 + 2 |
| +0x80, +0x84 | u32 | Slots filled |
| +0x88 | ptr | Arbitration results: +0 count, +4 entries of 24 bytes, machine id first |
| +0x8C | u32 | State |

## 4. Messages

Every packet: +0 u16 size (without these two bytes), +2 u8 id, +3 payload, unaligned. "Size" below is the size field; the wire length is 2 more. H is the host, G the guest. Offsets are from the packet's start.

| Id | Size | Name | Way | By | Built in | Handled in |
|---|---|---|---|---|---|---|
| 0 | 258 | Join request | G to H | UDP | `8214C320` | `8214CFB8` |
| 1 | 282 | Join reply | H to G | UDP | `8214CFB8` | `8214B870` |
| 2 | 250 | Peer added or removed | H to peers and itself | UDP | `8214CFB8`, `82149DC0` | `8214D560` |
| 3 | 17 | (unused) | none | | none | none |
| 4 | 1 | Start | H to G; H to itself | TCP; UDP | `8214AFE8` | state 0x1006 |
| 5 | 1 | Register for arbitration | H to G | UDP | `8214B0A8` | state 0x1004 |
| 6 | 1 | Arbitration done | G to H | UDP | `8214C320` | `8214A618` |
| 7 | 17 | Score point | H relays | UDP | none found | `8214BAF8` |
| 8 | 1 | Heartbeat | both | UDP | `8214AD50` | `8214A280` |
| 9 | 1 | Leaving | both | UDP | `82260800` | `82149DC0` |
| 0xA | 9 + voice | Voice | both | UDP | `8214AEA8` | `8214A3B0` |
| 0xB | 302 | Mute list | both | UDP | `8214AC68` | `8214CE00` |
| 0xC | 73 | Car state | both | UDP | `821743A8` | `8214A488` |
| 0xD | 781 | Car part 1 | both | UDP | `822710C0` | `8214D7A0` |
| 0xE | 497 | Car part 2 | both | UDP | `822712B8` | `8214D7A0` |
| 0xF | 657 | Car part 3 | both | UDP | `82271460` | `8214D7A0` |
| 0x10 | 1 | Ready | G to H | TCP | `8226FE68` | `826C6AE8` = 1 |
| 0x11 | 1 | Not ready | G to H | TCP | `8226FE68` | `826C6AE8` = 0 |
| 0x12, 0x13, 0x14 | 1 | Send car part 1, 2, 3 again | both | TCP | `8226F708`, `8226FE68` | `82148F88` |
| 0x15 | 1 | Loaded | both | TCP once, then UDP | `821692C8` | `826C6B04` = 1 |
| 0x16 | 1 | (unused) | none | | none found | `826C6B08` = 1 |
| 0x17 | 7 | Headset flag, or stage result | both | see below | `822717D0`, `822651A0`, `822200E0` | `826C6B0C`, `6B0E` |
| 0x18 | 2 | Course | H to G | TCP | `82271630` | `826C6B14` |
| 0x19 | 4 | Rules | H to G | TCP | `82271718` | `826C727C`, `7280`, `7284` |
| 0x1A | 5 | Rating change | both | TCP | `82264B90` | `826C6634` |

### Layouts

**0, join request**

| Offset | Type | What |
|---|---|---|
| +3 | u64 | Machine id |
| +0xB | u8 | Players, 1 |
| +0xC | UTF-16, 4 x 16 | Names |
| +0x8C | u8 x 4 | [0] is the local user's slot |
| +0x90 | u64 x 4 | XUIDs |
| +0xB0 | u32 x 4 | Has voice |
| +0xC0 | u32 | Wants a private slot (invited) |
| +0xC4, +0xD4, +0xE4, +0xF4 | u32 x 4 each | Region, rating, races, wins |

The host answers 2 unless it is host and in 0x1000 to 0x1007 or 0x100B; 1 when no slot is free; else 0. On 0 it adds the record, joins it to the session, and sends packet 2 between the new and the existing peers.

**1, join reply**

| Offset | Type | What |
|---|---|---|
| +3 | u32 | 0 accepted, 1 full, 2 not available. For 1 and 2 the rest is garbage |
| +7 | u64 | Host's machine id |
| +0xF | u64 | Session nonce |
| +0x17, +0x1B, +0x1F | u32 | `826C7280`, `727C`, `7284` |
| +0x23 | u8 | Players, 1 |
| +0x24 | UTF-16, 4 x 16 | Names |
| +0xA4 | u64 x 4 | XUIDs |
| +0xC4 | u32 x 4 | Has voice |
| +0xD4 | u32 | Slots in all |
| +0xD8 | u32 | Session flags without the host bit |
| +0xDC, +0xEC, +0xFC, +0x10C | u32 x 4 each | Region, rating, races, wins |

Taken only in state 0xA. Accepted: fills `826C7318`, session object to 0xA with XSessionModify, state 0x1001. Refused: the error text, 0x100C.

**2, peer**: +3 u64 machine id; +0xB u8 players, **0 = remove**; +0xC names (128 bytes); +0x8C XUIDs; +0xAC has voice; +0xBC, +0xCC, +0xDC, +0xEC region, rating, races, wins. With two players it only matters as the host's message to itself that removes the guest.

**7**: +3 u64 machine id, +0xB u64 XUID. The named player's count goes up; at `826C7280` the state becomes 0x1008.

**0xA, voice**: +3 u64 machine id; then chunks of {u8 local player, u16 length, data}. The voice length is not on the wire: the receiver takes it from the received length less 11.

**0xB, mute list**: +3 8 bytes never written; +0xB u8 count; +0xC u64 x 4 own XUIDs; +0x2C u8 x 4 muted counts; +0x30 u64 [4][8] muted XUIDs. Sent on a mute list change and each time players join the session.

**0xC, car state**, once a race tick:

| Offset | Type | What |
|---|---|---|
| +3 | u64 | Machine id |
| +0xB | u64 | XUID |
| +0x13 | u32 | Race clock, ms |
| +0x17 | 20 bytes | The car's input record |
| +0x2B | u32 | SP (see [in-race.md](in-race.md)) |
| +0x2F | f32 x 4 | Orientation, a quaternion |
| +0x3F | f32 x 3 | Position |

Taken only in state 0x1007 and from a known machine id. The use of it (a 30-entry buffer, snap, no interpolation) is in [in-race.md](in-race.md).

**0xD, 0xE, 0xF, the car**: +3 u64 machine id, +0xB u64 XUID, then the data at +0x13. R is the car record, 0x75C bytes at `[82816180]` + 0x340. `sub_82260468` puts it together again.

| Packet | Data offset | Bytes | From |
|---|---|---|---|
| 0xD (0x2FC bytes) | +0, +2, +4 | u16 x 3 | R +0, +2, +4 |
| | +6, +8 | u16 x 2 | R +8, a u32, high half then low |
| | +0xC | u32 | R +0xC, the car model |
| | +0x10 | 80 | R +0x10 |
| | +0x60 | 192 | R +0x60 |
| | +0x120 | 20 | R +0x620 |
| | +0x134 | 60 | R +0x634 |
| | +0x170 | 236 | R +0x670 |
| | +0x25C | 160 | R +0x120 |
| 0xE (0x1E0 bytes) | +0, +0xA0, +0x140 | 160 each | R +0x1C0, +0x260, +0x300 |
| 0xF (0x280 bytes) | +0, +0xA0, +0x140, +0x1E0 | 160 each | R +0x3A0, +0x440, +0x4E0, +0x580 |

**0x17**: +3 u8, +4 unused, +5 4 bytes. Two uses share the id and the globals:

- *Lobby*: u8 1 = the sender has a headset; the 4 bytes are garbage. TCP, at ticks 0, 30, 60 and 90 and on a change.
- *Stage result* (`sub_822200E0`): TCP first, then UDP each tick until the peer's comes. u8 is the sender's result (0 lost, 1 won, else a draw), the 4 bytes are the course position of the next stage's start (`[826D82E8]` + 0x1C4C), not a time. Only the guest applies the peer's result: **the host decides**.

**0x18**: +3 u8 course, 0 to 5; the host picks it with random % 6 when `727C` is 6. **0x19**: +3 u8 `727C`, +4 u8 `7280`, +5 u8 `7284`. **0x1A**: +3 u32 the sender's rating change; needed before the ranked stats are written.

### The lobby's send queue

`sub_822606E8(job)` asks, `sub_822718C0` sends one a tick. `8281612C` is the current job: 1, 2, 3 car parts (each starts the next), 4 course, 5 rules, 6 headset. Waiting jobs: `82816130`, `134`, `138`, `13C`. On a new guest the host queues 4, 1, 6.

## 5. Services needed

What a port has to give the game, by Xbox call. Session calls run with an overlapped: the game reads only "still pending" and success or failure.

| Call | Wrapper | Inputs | Callers read | On failure |
|---|---|---|---|---|
| XSessionCreate | `82575E50` | flags, user, slots, info, nonce | handle, info (60 bytes), nonce | polled forever |
| XSessionDelete | `82576080` | handle | done | treated as done, probably |
| XSessionJoinLocal, JoinRemote | `82576130`, `825761D8` | user or XUID, private | nothing | ignored |
| XSessionLeaveLocal, LeaveRemote | `82576280`, `82576328` | same | nothing | ignored |
| XSessionStart, End | `825764A8`, `82576540` | handle | done | events 4, 6 |
| XSessionModify | `82575FE0` | flags (0x10 and 0x700 only), slots | done | event 8 only |
| XSessionArbitrationRegister | `825763D0` | nonce, 0xE08-byte buffer | count, each machine id | event 2 |
| XSessionSearch | `825765F0` | procedure, at most 10 results, 1 user, properties, contexts | result count; each entry's info, slots, properties | [live-services.md](live-services.md) |
| XSessionWriteStats | `825766E0` | view, XUID, values | done | not checked in detail |
| XUserReadStats | `822950C0`, by rank `822951A8`, by XUID `82295208` | view, columns or 100 rows | rows | defaults, probably |
| XInviteGetAcceptedInfo | `825767D0` | user | session info | invite ignored, probably |
| XNetXnAddrToInAddr | `82459D28` | XNADDR, session id | IP | error text |
| XNetGetTitleXnAddr, XnAddrToMachineId | `82459D50`, `82459D40` | | 36 bytes; u64 | boot loops while 0 |
| Sockets | `82459C20` to `82459D20` | | | see section 2 |

**What a host advertises** (`sub_82148B60`):

| Id | From | What |
|---|---|---|
| context 0x800A | `826C6E14` | Ranked or player match |
| context 0x800B | `826C7278` | Mode |
| context 2 | `826C727C` | Course |
| 0x1000000A | `826C7280` | Wins needed |
| 0x10000007 | `826C7284` | Third rule |
| 0x10000002 | `826C7288` | Region |
| 0x20000008, 5, 4 | `826C72A0`, `7290`, `7298` | Rating, races, wins |
| 0x20000010, 11 | `826C72A8`, `72B0` | Player name, 8 + 8 ASCII bytes: this is the name in the list |
| 0x20000012 | `826C72B8` | XUID |
| 0x2000000D | `826C72C0` | Ranked only: rating to match on |

**What a search filters by** (`sub_82148D00`): game type and mode always; course unless 6; wins unless 0; third rule unless 2; ranked also a rating range (0x2000000E, 0x2000000F). Query number: 0 unranked, 1 to 3 ranked by `826C728C`.

So the master server needs: register a game with these values, search by them (10 results), give the guest a way to reach the host, count slots, remove a game on leaving or silence. Arbitration, start, end, modify and join calls can be answered on the spot.

## 6. Functions

"Build" says what became of it. **Answered**: the lifted function's body now calls ours (`multiplayer/session_calls.h`, `live_answers.h`). **Lifted**: the translated original is in the build, mostly unreached, since nothing receives packets any more. **Not in the build**: the body is only in `generated/`, and nothing needs it. The set types: `XuidSet` is a `std::set<u64>`, `PeerList` a `std::vector` of player records.

| Address | Name | Read | Build | Notes |
|---|---|---|---|---|
| `sub_82148058` | (not network: billboards or scenery drawing) | not read | native or lifted | Outside this area; see `sprites.md` and `scenery-lists.md` |
| `sub_82148428` | (not network: course set) | not read | native or lifted | Model lists of a course set |
| `sub_82148528` | (not network: course set) | not read | native or lifted | As above |
| `sub_82148650` | (not network: billboards) | not read | native or lifted |  |
| `sub_82148658` | (not network: billboards) | not read | native |  |
| `sub_82148768` | `Packet::PayloadSize` | full | lifted | r3 = packet; size by the id at +2 (jump table `0x82008F08`), default 1. See the catalog |
| `sub_821487A0` | (case of `82148768`) | full | not in the build | Id 0's case, 258, split off by the recompiler |
| `sub_82148810` | `Packet::WriteSize` | full | not in the build | Writes the fixed size at +0 and returns the bytes to send: size + 2, plus the voice length (u16 at +0x4FB) for id 0xA |
| `sub_82148868` | `Network::StartUp` | full | native | `sub_82575B08` (WSAStartup, then probably XOnlineStartup), two notification listeners (areas 2 and 1), clears the user table |
| `sub_82148920` | `Network::CloseListeners` | full | lifted | At exit |
| `sub_82148958` | `Udp::Open` | full | override (stub) | `socket(AF_INET, SOCK_DGRAM, 254)`, bind port 1000, FIONBIO. Overridden: stores -1 |
| `sub_821489D8` | `Tcp::Close` | full | lifted | Host: closes the accepted and the listening socket; client: its one socket; clears `826C6AA4` |
| `sub_82148A80` | `Tcp::Open` | full | lifted | Closes the old socket, `socket(AF_INET, SOCK_STREAM, TCP)`, bind port 1006, FIONBIO |
| `sub_82148B18` | `Tcp::Connect` | full | not in the build | r3 = the host's address; `connect` to port 1006 |
| `sub_82148B60` | `Session::SetProperties` | full | answered | 9 or 10 properties and 3 contexts for matchmaking (see "Services") |
| `sub_82148D00` | `Session::StartSearch` | full | lifted | XSessionSearch twice: size, then the read into `[826C6AB0]` |
| `sub_82148F80` | `ShowFriendsUI` (probably) | full | lifted | Tail call of `sub_822952C8` |
| `sub_82148F88` | `Packet::OnCarRequest` | full | lifted | Ids 0x12, 0x13, 0x14: sets `826C6AF8`, `6AFC`, `6B00` |
| `sub_82148FD8` | `Session::BeginJoin` | full | answered | r3 = private slot (1 for an invite); role = client, creates the local session object |
| `sub_82149080` | `Network::PollInvite` | full | not in the build | Notification 0x02000002 (invite accepted; a pending one at launch comes through the object at `826C7300`). Stores the user at `826C72F8`; returns 1 once (`826C7304`) |
| `sub_82149178` | `Profile::Read` | outline | lifted | 26 settings; see `system-services.md` |
| `sub_821492B8` | `Stats::ReadSkill` | full | answered | r3 = a peer record; blocking XUserReadStats of view 0xFFFF0000 (columns 63, 64) for its XUIDs into +0xC0 and +0xE0. Ranked only |
| `sub_82149430` | `Stats::WritePlayer` | full | lifted | r3 = a peer record, r4 = its player; XSessionWriteStats |
| `sub_821495E8` | `Stats::StartRead` | full | answered | Leaderboard view 0x12 by rank (r3) or around an XUID (r4), 100 rows |
| `sub_821496F8` | `XuidSet::Prev` | full | lifted | Tree iterator (mute lists) |
| `sub_821497A8` | `XuidSet::Next` | full | lifted | Tree iterator |
| `sub_82149830` | `XuidSet::LowerBound` | full | lifted |  |
| `sub_82149888` | `XuidSet::RotateRight` | full | lifted |  |
| `sub_821498F0` | `XuidSet::RotateLeft` | full | lifted |  |
| `sub_82149960` | `XuidSet::UpperBound` | full | lifted |  |
| `sub_821499B8` | `PeerList::Allocate` | full | lifted | 384 bytes a record |
| `sub_82149A30` | `XuidSet::AllocNodes` | full | lifted | 32 bytes a node |
| `sub_82149AA8` | `XuidSet::FreeSubtree` | full | lifted | Recursive |
| `sub_82149B08` | `PeerList::CopyDown` | full | lifted | Moves 384-byte records down for an erase |
| `sub_82149B68` | `XuidSet::CountRange` | full | lifted |  |
| `sub_82149BF0` | `PeerList::Iterator::Back` | full | lifted | Iterator minus n records |
| `sub_82149C48` | `XuidSet::Clear` | full | lifted |  |
| `sub_82149CA0` | `XuidSet::UpperBoundIterator` | full | lifted |  |
| `sub_82149D00` | `XuidSet::AllocHead` | full | lifted |  |
| `sub_82149D60` | `PeerList::CopyUp` | full | lifted | Moves records up for an insert |
| `sub_82149DC0` | `Session::DropPeer` | full | lifted | r3 = an address. Client: error text "host has left". Host: forgets the TCP socket, tells everyone and itself with packet 2, count 0 |
| `sub_82149FC0` | `Session::DropUnregistered` | full | not in the build | Host: compares peers with the arbitration results, drops the missing |
| `sub_8214A198` | `Session::RecountSlots` | full | lifted | Used public and private slots from the peer list |
| `sub_8214A280` | `Packet::OnHeartbeat` | full | lifted | Id 8: stores the tick at the sender's +0x110 |
| `sub_8214A3B0` | `Packet::OnVoice` | full | lifted | Id 0xA: finds the sender by machine id, `sub_8214FC40` |
| `sub_8214A480` | (empty) | full | not in the build |  |
| `sub_8214A488` | `Packet::OnCarState` | full | lifted | Id 0xC, state 0x1007 only |
| `sub_8214A618` | `Packet::OnArbitrationDone` | full | lifted | Id 6: marks the sender; when all are marked the host registers itself, state 0x1004 |
| `sub_8214A728` | `Stats::WriteStep` | full | lifted | Writes the local player's row, then the host's or the peers', one write at a time; 0 when done |
| `sub_8214A8E0` | `PeerList::Back` | full | lifted |  |
| `sub_8214A950` | `XuidSet::LowerBoundIterator` | full | lifted |  |
| `sub_8214A9B0` | `XuidSet::EqualRange` | full | lifted |  |
| `sub_8214AA18` | `XuidSet::XuidSet` | full | lifted | Four at start-up, `826C77F0` |
| `sub_8214AA70` | `Udp::Send` | full | override, does nothing | r3 = packet, r4 = address; port 1000. A short send drops the peer |
| `sub_8214AB48` | `Tcp::Send` | full | override, does nothing | r3 = packet, r4 = address; TCP by role, or UDP to itself for address 0. A short send drops the peer |
| `sub_8214AC68` | `Voice::SendMuteList` | full | answered | Packet 0xB to everyone |
| `sub_8214AD50` | `Session::Heartbeat` | full | not in the build | Packet 8 to one peer; drops it after 20,000 ms of silence |
| `sub_8214ADC0` | `Session::HeartbeatTick` | full | not in the build | Every 1,000 ms, for each peer or for the host |
| `sub_8214AEA8` | `Voice::SendData` | full | not in the build | Packet 0xA |
| `sub_8214AFE8` | `Session::SendStart` | full | answered | Packet 4 by TCP to each peer and to itself |
| `sub_8214B0A8` | `Session::SendArbitrate` | full | lifted | Ranked: state 0x1003, clears the peers' marks, packet 5 to each |
| `sub_8214B188` | `PeerList::EraseRange` | full | lifted |  |
| `sub_8214B200` | (vector copy helper) | full | lifted |  |
| `sub_8214B260` | `Session::AddPlayers` | full | lifted | Ranked: reads the skill; XSessionJoinLocal for our own record, else JoinRemote; sends the mute list |
| `sub_8214B2C8` | `PeerList::Clear` | full | lifted |  |
| `sub_8214B330` | `Session::SetState` | full | answered | The state machine: exit work by the old state, entry work by the new, then stores it |
| `sub_8214B870` | `Packet::OnJoinReply` | full | lifted | Id 1, state 0xA only |
| `sub_8214BA60` | `Session::JoinInvited` | full | lifted | Accepts an invite: XInviteGetAcceptedInfo, unranked, private slot |
| `sub_8214BAF8` | `Packet::OnScorePoint` | full | lifted | Id 7, state 0x1007 only. Adds one to a player's count, 0x1008 at `826C7280`; the host relays. No sender found |
| `sub_8214BCE0` | `XuidSet::InsertNode` | not read in detail | lifted |  |
| `sub_8214BF20` | `XuidSet::EraseNode` | not read in detail | lifted |  |
| `sub_8214C320` | `Session::OnEvent` | full | not in the build | r3 = the finished session operation (0 to 8): moves the state on |
| `sub_8214C708` | `XuidSet::Insert` | full | lifted |  |
| `sub_8214C828` | `XuidSet::EraseRange` (probably) | not read in detail | lifted |  |
| `sub_8214C930` | `XuidSet::~XuidSet` | full | lifted |  |
| `sub_8214C9A0` | `PeerList::Insert` | not read in detail | lifted | Growing insert |
| `sub_8214CCB8` | `XuidSet::Erase` (probably) | not read in detail | lifted |  |
| `sub_8214CD20` | `PeerList::InsertAt` | not read in detail | lifted |  |
| `sub_8214CE00` | `Packet::OnMuteList` | full | lifted | Id 0xB |
| `sub_8214CEF0` | `PeerList::PushBack` | full | lifted |  |
| `sub_8214CFB8` | `Packet::OnJoinRequest` | full | lifted | Id 0, host only |
| `sub_8214D560` | `Packet::OnPeerInfo` | full | lifted | Id 2: adds or refreshes a peer; count 0 removes it |
| `sub_8214D7A0` | `Network::Receive` | full | answered | Accept, select, receive loops, the dispatch by id |
| `sub_8214E190` | `Network::SetUp` | full | native | Overridden |
| `sub_8214E240` | `Network::ShutDown` | full | lifted | Closes the listeners |
| `sub_8214E268` | `Network::Update` | full | native | `hooks/network.cpp`: signs the player in and runs ours once a tick |
| `sub_8214E608` | `SessionObject::SessionObject` | full | lifted | `826C7820` |
| `sub_8214E678` | `SessionObject::~SessionObject` | full | lifted | Delete without an overlapped, closes the handle |
| `sub_8214E6C8` | `SessionObject::Create` | full | lifted | XSessionCreate; slots 1+1, or 0+2 when r4 is not 0 |
| `sub_8214E778` | `SessionObject::Modify` | full | answered | XSessionModify; takes flag bits 0x10 and 0x700 from r4 |
| `sub_8214E818` | `SessionObject::IsOtherSession` | full | lifted | 1 when the XNKID differs |
| `sub_8214E850` | `SessionObject::JoinLocal` | full | answered |  |
| `sub_8214E908` | `SessionObject::JoinRemote` | full | answered |  |
| `sub_8214E9C8` | `SessionObject::LeaveLocal` | full | answered | In a ranked race writes a zero score first |
| `sub_8214EB28` | `SessionObject::LeaveRemote` | full | answered | As above |
| `sub_8214EC80` | `SessionObject::ArbitrationRegister` | full | lifted |  |
| `sub_8214ED30` | `SessionObject::SetState` | full | answered | r4 = the operation to start |
| `sub_8214EE60` | `SessionObject::PollModify` | full | not in the build | Then event 8 |
| `sub_8214EEC0` | `SessionObject::PollCreate` | full | not in the build | Then event 0. A failed create is polled forever (no failure branch) |
| `sub_8214EF20` | `SessionObject::PollArbitration` | full | not in the build | Events 1, 2 |
| `sub_8214EFA0` | `SessionObject::PollStart` | full | not in the build | Events 3, 4 |
| `sub_8214F020` | `SessionObject::PollEnd` | full | not in the build | Events 5, 6 |
| `sub_8214F0A0` | `SessionObject::PollDelete` | full | not in the build | Event 7 |
| `sub_8214F100` | `SessionObject::PollState12` | full | not in the build | Event 9, which `OnEvent` ignores. Nobody sets state 0xC |
| `sub_8214F160` | `SessionObject::Update` | full | not in the build | Picks the poll by +0x8C, every tick |
| `sub_8214F1B8` | (empty) | full | not in the build |  |
| `sub_8214F1C0` | `SignIn::SetUp` | full | native | Native |
| `sub_8214F240` | `SignIn::ShutDown` | full | lifted |  |
| `sub_8214F290` | `SignIn::Update` | outline | not in the build | Counts the signed-in and Live users |
| `sub_8214F620` | `User::HasPrivilege` | full | not in the build | XUserCheckPrivilege, 1 when allowed. Native code answers 1 |
| `sub_8214F660` | `NetworkManager::NetworkManager` | full | lifted | Voice object `826C74A0` |
| `sub_8214F690` | `NetworkManager::~NetworkManager` | full | lifted |  |
| `sub_8214F6E8` | `Network::SetUpVoice` | full | override (stub) | Overridden: no engine |
| `sub_8214F790` | `Voice::RemoveAllTalkers` | full | lifted |  |
| `sub_8214F810` | `Voice::RegisterLocals` | outline | not in the build |  |
| `sub_8214F910` | `Voice::CopyLocalFlags` | full | lifted | The four "has voice" words into a packet |
| `sub_8214F938` | `Voice::AddPeer` | outline | answered | Remote talkers of a peer record |
| `sub_8214FA20` | `Voice::RemovePeer` | full | answered |  |
| `sub_8214FA78` | `Voice::HasDataToSend` | full | not in the build | Over 70 bytes, or any after 200 ms |
| `sub_8214FB68` | `Voice::WriteChunks` | full | not in the build |  |
| `sub_8214FC40` | `Voice::SubmitChunks` | full | lifted |  |
| `sub_8214FCC8` | `XuidSet::Find` | full | lifted |  |
| `sub_8214FD68` | `Voice::IsMutedByPeer` | full | lifted |  |
| `sub_8214FDF8` | `Voice::BuildMuteList` | full | lifted | Body of packet 0xB |
| `sub_8214FF78` | `Voice::ApplyMute` | full | answered |  |
| `sub_8214FFF0` | (not network, probably) | not read | not checked | Called from `sub_82150098` |
| `sub_82459B10` | (not network: an object's virtual call) | full | not checked | From `sub_82455E60` |
| `sub_82459B68` | `WSAStartup` | full | override (stub) | Overridden |
| `sub_82459C10` | `WSAStartup` entry | full | merged | Merged |
| `sub_82459C20` | `socket` | full | not in the build | Each wrapper adds XNCALLER_TITLE (1) as the first argument |
| `sub_82459C38` | `closesocket` | full | not in the build |  |
| `sub_82459C48` | `ioctlsocket` | full | not in the build |  |
| `sub_82459C60` | `bind` | full | not in the build |  |
| `sub_82459C78` | `connect` | full | not in the build |  |
| `sub_82459C90` | `listen` | full | not in the build |  |
| `sub_82459CA0` | `accept` | full | not in the build |  |
| `sub_82459CB8` | `select` | full | not in the build |  |
| `sub_82459CD8` | `recvfrom` | full | not in the build |  |
| `sub_82459CF8` | `sendto` | full | not in the build |  |
| `sub_82459D18` | `WSAGetLastError` | full | not in the build | Its answer is never used |
| `sub_82459D20` | `__WSAFDIsSet` | full | not in the build |  |
| `sub_82459D28` | `XNetXnAddrToInAddr` | full | not in the build |  |
| `sub_82459D40` | `XNetXnAddrToMachineId` | full | override (stub) | Overridden |
| `sub_82459D50` | `XNetGetTitleXnAddr` | full | override (stub) | Overridden |
| `sub_82459D60` | (not network, probably) | not read | not checked | No direct caller |
| `sub_82459DB0` | (voice, probably) | not read | not checked | From the XHV code |
Functions outside the range that build, send or wait on packets (read for that only): `sub_82260758`, `sub_82266750`, `sub_8226A778` (join waits), `sub_82260800` (leave), `sub_82260468` (car rebuilt), `sub_822606E8`, `sub_822718C0` (send queue), `sub_822710C0`, `sub_822712B8`, `sub_82271460`, `sub_82271630`, `sub_82271718`, `sub_822717D0` (lobby packets), `sub_8226F708`, `sub_8226FE68` (lobbies), `sub_82264B90`, `sub_82265668` (after the race), `sub_821692C8`, `sub_822200E0`, `sub_821743A8` (race).

## 7. Corrections to the docs

- `docs/functions/system-services.md`: rows `82148958`, `82148A80`, `8214AA70`, `8214AB48`, `8214D7A0`, `8214F790`, `8214FDF8`, `8214E268`, `82260908` say "system link": it is the Live battle. `82148A80` is the TCP socket on port 1006, `8214AB48` the TCP send. The socket wrappers marked "never called" (connect, listen, accept, select, recvfrom, sendto, WSAGetLastError, __WSAFDIsSet, XNetXnAddrToInAddr) all have callers; they are unreachable only because of our stubs.
- "System link" also in `itc_recomp/src/hooks/network.cpp`, `itc_recomp/src/user/network.h` (and the setter `set_system_link_socket`), `docs/functions/app-start-up.md`, `race-states.md` ("sends over system link"), `race-world.md`, `race-screens-unseen.md`.
- `docs/known-data.md`: `826C7824` is "is host". `826C77DC`'s writer is `sub_822601F0`.
- `race-screens-unseen.md`: packet 23 (0x17) carries the next start's course position, not a time or id.
- `docs/functions/mode-tick.md`, `sub_8209ED58`: `82816118` = 1 is an accepted invite, not a lost connection. Reason 5 is the lost opponent.

## 8. Open questions and risks

**What a port of it would have run into.** Ours has none of these: it doesn't speak this protocol.

- **TCP framing.** Read by the size field; the original breaks if two messages arrive together.
- **Reliability.** Packets 0, 1, 5, 6 and the car parts go once by UDP. Send them reliably.
- **Car parts asked again.** 0x12 to 0x14 go out when a field inside the received part holds a certain value: the car model (`826C6B24`, part 1 +0xC) 0x48, `826C6F70` (part 2 +0x158) or `826C7010` (part 3 +0x18) -999. These look like "not received yet" marks, but no code that writes them was found by address, so a lost part may never be asked for.
- **A full send buffer drops the peer.** Don't copy that.
- **Peers are matched by IP** (heartbeats, drops). Two players behind one router, or two copies on one PC, break it. Match by a player id.
- **Source ports** are checked for 1000 and 1006. NAT changes them. Fixed ports also stop two copies on one PC.
- **Messages to itself.** The host's start (4) and the guest's removal (2) come back through UDP. Call the handlers directly.
- **No key.** Without XNet anyone can send packets. Use a token from the master server.
- **Garbage.** Bytes never written go out in 1 (refused), 0xB and 0x17. Clear them.
- **State 0xA** gets nothing unless its screen polls.

**Open**

- Who sets states 2, 4, 7, 0xB and 0x100E.
- What +0x114 of the player record is for.
- Whether a create that fails can really hang, or a screen's timeout ends it.
- `sub_82148058`, `sub_82148428` to `sub_82148658`, `sub_8214FFF0`, `sub_82459D60` and `sub_82459DB0` were not read for this: none of them seem to be network code.
