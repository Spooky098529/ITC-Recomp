# The original: car select, time attack menu, ranking and results screens (1, 3, 8, 9)

Part of [`../networking.md`](../networking.md), whose "Where the parts disagree" wins over this file.
Written 2026-12-29 from the original code alone. **It describes the original**, whose networking was never
seen running. What replaces it is in [`our-netcode.md`](our-netcode.md); the tables say where each
function's work is done now.

Everything here was read in `itc_recomp/generated/default/` only; nothing was run.
"Read in full" means the function's whole code was read, mostly through a scratch
pseudo-C decompiler, with the PowerPC text checked where a branch mattered.
Names in *italics* are ours. "Screen 7" and "screen 6" belong to the other area's
map and are described here only as far as these screens touch them.

## 1. Summary

- **The lobby proper is not in these machines.** The session menu (ranked, player match, quick, create, custom) is screen 6; the search list, rules, player list, ready and start are screen 7.
- Screen 1 is the **car select**, screen 3 the **network time attack's menu**, screen 8 the **TrueSkill ranking list**, screen 9 the **battle results**.
- Battle flow: mode select → screen 1 → screen 6 → screen 7 → race → screen 9 → screen 7 (rematch, player match only) or screen 6.
- Screens 1 and 3 make no session or network call. Screen 8 only reads leaderboards. Screen 9 exchanges rank points with the opponent, writes the stats, and moves the session back to the lobby or leaves it.
- The chosen car is 1,884 bytes at `[0x82816180]`+832. Screen 7's helpers send it as packets 13, 14 and 15; `0x82260468` puts it back together.
- For multiplayer battles only screens 1 and 9 are needed. Screen 3 (and the time attack) is ranking only, and screen 8 is a leaderboard.
- The own name comes from the user table (`0x826C7670`), the opponent's from `0x828160F0`: the config's player name has to reach the first, and the peer's name the second.
- No kick exists in these screens, and none of the strings read is about kicking.

## 2. How it works

### 2.1 The shape every screen shares

Machine states: 0 → 1 → 2 → 9 (closed), or 4 → 5 (running) → 8 (unload) → 9; 6, 7, 11, 14, 15 destroy.
In state 5, message 1 (Draw) runs the current page's function (page object +0) and
message 0 (Update) runs its transition (+12). While a transition runs, the page is −1.

Page object: +0 page, +4 page after the transition, +8 page before, +12 transition
(−1 none), +16 the transition queued next, +20, +24 "started".
Menu object: +0 item, +4 item before, +8 direction moved, +16 **last item's index**, +48 scroll row.

Buttons (`Menu::Pressed`): 159 accept (A), 158 back (B), 160 gamer card (X), 157 (Y),
161/162 LB/RB, 163/164 LT/RT.

Messages on the mode's ring that matter here:

| Message | Opens or means | | Message | Opens or means |
|---|---|---|---|---|
| 5 | mode select | | 16 | dialog 10 (progress) |
| 6 | screen 1 for a battle | | 17 | dialog 11 (join this session?) |
| 7 | screen 1 for time attack | | 18 | dialog 12 (message) |
| 9 | screen 3 | | 19 | dialog 13 (choice) |
| 10 | ranking, machine 4 | | 20 + index | that screen unloads (21, 23, 28, 29) |
| 11 | time attack course, machine 5 | | 34 / 36 | power graph open / closed |
| 12 | screen 6 (session menu) | | 37 / 38 | close the dialog / dialog closed |
| 13 | screen 7 (lobby) | | 39 / 40 / 41 | yes or success / no or failure / cancel |
| 14 | screen 8 | | 43 / 44 | interrupt / resume |
| 15 | screen 9 | | | |

### 2.2 Into and out of the mode

`FirstScreen` (hand ported, `itc_recomp/src/network_mode/mode.cpp`) picks the first machine:

| Condition | First machine |
|---|---|
| back from a race (`[0x826032E0]` = 1), time attack object `[0x82816E3C]`+244 set | 4 |
| back from a race, +240 set | 3 |
| back from a race, `[0x8281611C]` = 0 | **9** (battle results) |
| `[0x8281611C]` = 1, whatever the last mode | **7** (an accepted invite) |
| otherwise | 0 (mode select) |

`[0x8281611C]` is the **"arrived by an invite"** flag. It is written by two of the
sign-in watch's handlers, `0x8209E860` (accept pressed on the invite prompt: 1, then
the own stats read starts) and `0x8209E610`, and cleared by screen 7's set-up
`0x8226CB40`, which also clears the car at +832 and gives the player car model 0
(`Car::SetModelAndClass(car, 0)`) because an invited player skipped the car select.
The invite path, by sign-in watch state `[0x826BAB3C]`: 3 prompt → 4 (`0x8209E9A8`:
waits for the stats, `0x822601F0(1)`, stamps `[0x826C72EC]`, `0x8214BA60`
makes it a player match, reads the accepted invite's session info for the user
`[0x826C72F8]` with `0x825767D0`, probably `XInviteGetAcceptedInfo`, copies its 60
bytes to `0x826C7828` and connects with `0x82148FD8`, not read) → 5 (`0x8209E730`, polls `0x82260758`, **10,000 ms timeout**) → 8 on success,
6 on failure.

NextMode: screen 7 in state 11 → the race (mode 1); 5 in state 11 → the time attack
race; 13 garage; 14 and 6 title; 15 this mode again.

Interrupt (`0x822785E0`, read in full): closes an open dialog (43 or 37), then if the
shown screen is **7 or 9 calls `0x82260800`, leave the session**. Reasons 0, 1 and 4
then go to the title; others restart the mode.

The race has the same: `0x821511B8` calls `0x82260800` when a network battle
(`race data +670448` = 6) is interrupted.

### 2.3 Screen 1: car select

Opened by 6 (`0x82272490`, data +804 = 0) or 7 (`0x82272460`, +804 = 1).
Start `0x82275278` makes the garage stage and builds three lists (`0x82274DA8`):

| Type menu item | List | Source |
|---|---|---|
| 0 Normal Car | data +20, count +276 | cars 0-71 unlocked in the save's bits at save +104740, spec byte +771 = 0 |
| 1 Custom Car | +280, count +536 | the same with +771 = 1 (rivals' cars won) |
| 2 Player's Car | +540, count +796 | the save's own cars: linked list at save +6120 |

An empty list grays its item (+824, +828; string 584).

| Page (Draw `0x82276248`) | Function | What |
|---|---|---|
| 0 | `0x82272968` | the type menu |
| 1, 2, 9, 10 | empty | waiting (9, 10: dialog 13 is open) |
| 3 | `0x82272B80` | commit: build the car at data +832, post 21 |
| 4 | `0x82272D70` | the car list |
| 5 | `0x822752F8` | confirm: decide, or the power graph (34) |
| 6 | `0x82273080` | the power graph is up |
| 7 | `0x82272EE8` | color, stock cars only, up to 9 (data +820) |
| 8 | `0x82272CE8` | back out, post 21 |

Transitions 0-17 (`0x82276330`): `82275740`, `82273C70`, `822758D8`, `82273D80`,
empty, `82273E58`, `82274048`, `82274120`, `82274378`, `82274428`, `82275B88`,
`822745B8`, `82275E38`, `822746D8`, `82275F58`, `822748E8`, `822760C0`, `82274AF8`.
They are movie animation only.

Deciding, in a battle, opens dialog 13 index 3, "Turn Shift Assist on/off.": 39 (On)
sets data +2800 and save +129136 to 1, 40 (Off) to 0, both commit; 41 goes back to
page 5, or 7 for a stock car. In time attack it is index 4, "Select this car?".

Where it goes when unloaded (`0x822726C8`, read in full):

- battle, session state `[0x826C6AA8]` in 4096-4108 (changing car from inside a lobby) → 13, **the lobby**
- battle, no session → 12, the session menu
- time attack → the car copied to `0x82816688` (1,968 bytes), 9
- backed out to the mode select (+804 = 2) → 5

It waits for nothing on the network. While changing cars from a lobby the session
stays open; screen 7 sends the car again when it reopens (`0x8226CB40` asks for
request 1, section 4).

### 2.4 Screen 3: network time attack menu

Items: 0 Course In (→ 11), 1 Car Select (→ 7), 2 ranking (label 309, → 10), 3 Exit (dialog 13
index 0; Yes → `Session::Free` `0x82292710`, 5). Pages: 0 `0x8225EC70` the menu,
1-2 empty, 3 `0x8225E2F8` closes. Back only moves the cursor to Exit. No network call.
**Not needed for multiplayer battles.**

### 2.5 Screen 8: TrueSkill ranking

Opened from the session menu (14); returns to 12 (`0x822612E0`; to 13 when machine +9632 = 1).
Lists rank, name, points (shown up to 9,999,999), average, wins/battles (up to 9,999), the region's flag.

| Page | Function | What |
|---|---|---|
| 0 | `0x82262040` | the list; loads more past the 100 rows held |
| 1 | `0x822614C0` | waits for the own row's read, then stores it (`0x822601F0`) |
| 2 | `0x82261600` | waits for the page's read |
| 3 | `0x82260A30` + `0x821495E8` | starts the page's read, 100 rows from the wanted row |
| 4 | — | failure: dialog 12 index 8 |
| 5 | — | leaves (28) |

While reading: dialog 10 index 6, "Accessing TrueSkill ranking.". Failure also sets the
session state to 3. A or X opens the row's gamer card, Y jumps to the own rank.
There is no timeout of its own: it waits until the overlapped `0x826C6080` stops being 997.

### 2.6 Screen 9: battle results

Start `0x82264B90` (read in full):

1. Counts races won: `RacerRecords::At(race data+367336, i)`+3924 is 1 when racer 0 (the host) won, 2 when racer 1 (the client) did.
2. **Ranked** (`[0x826C6E14]` = 0): works out the points earned (below). If signed in to Live and the match isn't void, sends **packet 26** with them and opens page 5. If there is an error text (`[0x826C7878]`), doesn't send and takes the opponent's as 0. If not signed in to Live, or void, leaves the session and shows the menu.
3. **Player match** (= 1): session state 4103 or 4107 → `SetLiveState(4104)`, back to the lobby state; any other → the session is gone (machine +9680 = 0).
4. Copies the own car back from the race data to `[0x82816180]`+832.

| Page (Draw `0x822657D8`) | Function | Waits for | Then |
|---|---|---|---|
| 0 | `0x822651A0` | the player | the menu below |
| 1 | `0x82263D80` | — | player match lost its session: dialog 12 index 6, "Session was ended." |
| 2 | — | — | posts 29 (unload) |
| 5 | `0x82265668` | `[0x826C6634]` ≠ −1, the opponent's points (0 on an error or with no peer) | the stats writer `0x8214A728` until it returns 0, then `SetLiveState(4106)`, page 6, closes the dialog |
| 6 | in `0x822657D8` | session state 4107 | leaves (`0x82260800`); once the dialog has closed, the menu at item 2 |

Page 5 has **no timeout of its own**: if the opponent is connected but never sends
packet 26 it waits until the connection errors. The native version should have one.

Menu (`0x822651A0`):

- 0 **Go To Session Menu** (label 312; despite the name it goes to **13, the lobby, for a rematch**). Skipped in ranked; grayed when +9680 = 0.
- 1 Submit Player Review: `XShowPlayerReviewUI` on the opponent. Leave out.
- 2 Exit: dialog 13 index 5 for the host of a player match ("Leaving the game now will end this session…"), else 6. Yes → leaves the session, `SetLiveState(3)`, 12.
- X: the opponent's gamer card. Leave out.

Every tick page 0 looks at `[0x826C7878]`, the error text's pointer: set with the state
4103 or 4107 → leaves the session, `SetLiveState(3)`, +9680 = 0, and in a player match
shows page 1. **That is how the host leaving is noticed.**
Every 30 ticks (one second) with a session and a stream socket it sends **packet 23**.

**Points** (`0x821059D0`, read in full), all integer, stored at save +129104 (races at +8):

`points = (wins × 100 + (300 if more wins than the opponent)) × rank × sp / 10000`

| `rank`: own points − opponent's | % | | `sp`: average SP left | % |
|---|---|---|---|---|
| ≤ −10000 | 200 | | 100% | 150 |
| ≤ −5000 | 150 | | ≥ 80% | 130 |
| ≤ −3000 | 130 | | ≥ 60% | 110 |
| ≤ −1000 | 110 | | below | 100 |
| in between | 100 | | | |
| ≥ 1000 | 95 | | | |
| ≥ 3000 | 90 | | | |
| ≥ 5000 | 80 | | | |
| ≥ 10000 | 70 | | | |

It is 0 when the player isn't ahead and the race's +670412 is set.

### 2.7 Leaving a session: `0x82260800`

Read in full. In order: with no error so far, **packet 9** to every peer (host) or to the
host (client); the stream sockets are closed (`0x821489D8`); the 60 bytes at `0x826C7828`,
`[0x826C7878]`, `[0x826C6AE8]` and `[0x826C7320]` are cleared; `SetLiveState(4108)`.
Callers here: the mode's Interrupt, the race's Interrupt, screen 9.

### 2.8 Names

| Shown | Read from | By |
|---|---|---|
| own name, results | user table `0x826C767E` + 32 × slot, UTF-16, 16 characters, made ASCII | `0x82263E20`, node 32 |
| own name, ranking | the same | `0x82261A08` |
| opponent's name, results | `0x828160F0`, 16 ASCII bytes | `0x822606B8` in `0x82263E20`, node 36 |
| host's name in a search result | properties `0x20000010` + `0x20000011`, 8 ASCII bytes each | `0x8225FB88` |
| ranking rows | stats row +24, 16 characters | `0x82262040` |

The slot is `Players::SignedInSlot(0)` (`0x8209F658`). `Network::Update` (`0x8214E268`)
fills the user table: `XUserGetName` into a 16-byte buffer whose last byte is zeroed,
so **a name is at most 15 characters**. Fill that entry from the config name and all
the game's screens follow. The opponent's is set by `0x82260680(name, xuid, points)`,
called from screen 7 (`0x8226F708`, `0x8226FE68`).

## 3. Data

### Session globals these screens use

| Address | Type | What |
|---|---|---|
| `0x826C6AA8` | u32 | session state; 4096-4108 = in a session |
| `0x826C7824` | u32 | 1 = host |
| `0x826C7308` | vector | peers: begin at +4, end at +8, 384 bytes each (+8 address, +144 u64 XUID) |
| `0x826C7318` | 384 bytes | the client's entry for the host, same layout (`0x826C7320` its address) |
| `0x82618B60`, `0x82618B5C` | i32 | stream sockets, host's and client's, −1 none |
| `0x826C6E14` | u32 | 1 player match, 0 ranked |
| `0x82816110` | u32 | the same as the session menu's choice (0 ranked, 1 player) |
| `0x826C7878` | pointer | error text, 0 none |
| `0x826C6634` | i32 | opponent's points earned, −1 not yet |
| `0x826C6630` | i32 | own points earned |
| `0x826C62C4`, `0x826C62C8` | u32 | own win, opponent's win, for the stats |
| `0x826C6B0C` | 6 bytes | packet 23's last payload |
| `0x826C6B14` | u32 | the course, packet 24 |
| `0x826C727C`, `0x826C7280`, `0x826C7284` | u32 | the rules, packet 25: course (6 = random), wins needed, other cars |
| `0x826C7720` | u32 × 4 | per user: voice works (a headset, and the peer isn't muted) |
| `0x826C72EC` | u32 | join start, ms |
| `0x8281612C`, `0x82816130`-`0x8281613F` | u32 × 5 | what to send next, see section 4 |
| `0x82816140` | u32 | chosen search result |
| `0x828160F0` | 32 bytes | opponent: +0 name (16 ASCII), +16 u64 XUID, +24 u32 rank points |
| `0x82816120`, `..24`, `..28` | u32 | own rank, average, car |
| `0x826C77BC`, `..CC`, `..DC` | u32 × 4 each | own points, battles, wins, by slot |

### Screen 1's data, `[0x82816180]`, 2,820 bytes

+20, +280, +540 the lists (pointers; 8,448-byte specs, +8432 the car id), +276, +536, +796 counts;
+800 the current list; +804 0 battle, 1 time attack, 2 back to the mode select; +820 colors;
**+832 the chosen car, 1,968 bytes** (+844 the car id); +2800 shift assist; +2816 a car was picked.

### The car as sent

Of the 1,968 bytes the first **1,884** are the car, sent as three blocks. `0x82260468`
rebuilds it (read in full); `0x822710C0`, `0x822712B8` and `0x82271460` pack it.

| Block (received at) | Offset | Size | Car offset |
|---|---|---|---|
| A, 764 bytes (`0x826C6B18`) | 0, 2, 4 | u16 each | 0, 2, 4 |
| | 6 (high half), 8 (low half) | u16 each | 8, one u32 |
| | 12 | u32 (car id) | 12 |
| | 16 | 80 | 16 |
| | 96 | 192 | 96 |
| | 288 | 5 × u32 | 1568 |
| | 308 | 15 × u32 | 1588 |
| | 368 | 236 | 1648 |
| | 604 | 160 | 288 |
| B, 480 bytes (`0x826C6E18`) | 0, 160, 320 | 160 each | 448, 608, 768 |
| C, 640 bytes (`0x826C6FF8`) | 0, 160, 320, 480 | 160 each | 928, 1088, 1248, 1408 |

The split only exists because a packet holds up to 1,277 bytes. A new protocol can send
the 1,884 bytes as one message. They are big-endian structures.

### Search result, 92 bytes each, header `[0x826C6AB0]`

+0 XSESSION_INFO (60), +60/+64 open public/private slots, +68/+72 filled, +76 property count,
+80 context count, +84 properties (24 bytes: id, value at +16), +88 contexts (8 bytes: id, value).

| Accessor | Key | Meaning |
|---|---|---|
| `0x8225FB88` | `0x20000010`, `0x20000011` | host's name, two halves |
| `0x8225FCB8` | `0x20000012` | host's XUID |
| `0x8225FD18` | `0x10000002` | host's region |
| `0x8225FD78` | context 2 | course, 0-5, 6 random |
| `0x8225FDD0` | `0x1000000A` | wins needed |
| `0x8225FE30` | `0x20000008` | rank points |
| `0x8225FE98` | `0x20000004` | wins |
| `0x8225FF00` | `0x20000005` | battles |
| `0x8225FF68` | `0x10000007` | other cars; 0 shows "On", else "Off" |

So **a lobby listing needs exactly these nine values** plus how to reach the host.
None checks for a missing property: it reads past the end. Fill in all of them.

Match point menu to value: `0x82260170` 0→1, 1→2, 2→3, 3→0; `0x822601B0` the reverse.
What value 0 means wasn't found here (screen 7).

### Stats

The read's row, 48 bytes: +0 XUID, +8 rank, +16 i64 rating (the rank points), +24 name, +44 columns
(24 bytes each, value at +16): wins, battles, car id. The view is 18.
The write (`0x82149430`): view `0xFFFF0000` (skill: `0x1000800A`, `0x1000800B`) and view 18
(`0x20000005` = 1 battle, `0x20000004` win, `0x20000008` points, `0x1000000B` car), the own and
then the other player's.

## 4. Messages

Header: u16 length at +0, u8 type at +2, payload from +3, unaligned, big-endian. Size below is
`0x82148768`'s return (type byte + payload). "Stream" is `0x8214AB48` (port 1006), "datagram"
`0x8214AA70` (port 1000). Receive: `0x8214D7A0`.

| Type | Size | Payload | Sender and when | Path | Handler |
|---|---|---|---|---|---|
| 9 | 1 | none | whoever leaves (`0x82260800`), to all its peers | datagram | `0x82149DC0`, drop that peer |
| 13 | 781 | u64 machine id, u64 XUID, car block A (764) | both, in the lobby (`0x822710C0`) | datagram | copied to `0x826C6B18` |
| 14 | 497 | the same ids, block B (480) | both (`0x822712B8`) | datagram | `0x826C6E18` |
| 15 | 657 | the same ids, block C (640) | both (`0x82271460`) | datagram | `0x826C6FF8` |
| 23 | 7 | 6 bytes, below | both, every 30 ticks in the lobby and on results; also the race's end | stream (the race also as datagrams) | copied to `0x826C6B0C` |
| 24 | 2 | u8 course; a random one drawn as `rand() % 6` | host (`0x82271630`) | stream | `[0x826C6B14]` |
| 25 | 4 | u8 course, u8 wins needed, u8 other cars | host (`0x82271718`) | stream | `0x826C727C`, `7280`, `7284` |
| 26 | 5 | u32 points earned | both, ranked results (`0x82264B90`) | stream | `[0x826C6634]` |

**Packet 23 has two uses.** In the lobby and on the results byte 0 is 1 when the
sender's voice works (it draws the opponent's voice mark), the rest is unset. At a
race's end (`SplitResults::Draw`, `0x822200E0`) byte 0 is **who won** (0 or 1, else a
draw) and bytes 2-5 a u32 from `[0x826D82E8]`+7244 (not worked out); the client takes
the host's result, and the wait ends with the watch's reason 6 after 900 passes.
255 in `0x826C6B0C` means "nothing yet". Without voice only the race's use is needed:
**give it its own message**, so that a late voice packet can't be read as a result.

**What to send next** is one request at a time in `[0x8281612C]`, served by
`0x822718C0` in screen 7's update and asked for with `0x822606E8(n)`:

| n | Sends | If one is already pending |
|---|---|---|
| 1, 2, 3 | 13, 14, 15; 1 goes on to 2, then 3, then 0 | `[0x82816130]` |
| 4 | 24, the course | `[0x82816134]` |
| 5 | 25, the rules | `[0x82816138]` |
| 6 | 23, voice | `[0x8281613C]` |

The car's three datagrams can be lost: `[0x826C6AF8]`, `..AFC`, `..B00` ask for one of
them again. Over a reliable connection none of this is needed.

## 5. Services needed

| Call | Where | Input | What the game reads | On failure | For the new code |
|---|---|---|---|---|---|
| leave a session | `0x82260800` | — | nothing | — | tell the peer and the server; the host's leaving removes the listing |
| return to the lobby | `SetLiveState(4104)` | — | state | session gone, item 0 grayed | the session has to stay open on the server through a race |
| end a ranked match | `SetLiveState(4106)` → 4107 | — | state 4107 | error text | nothing to do but reach 4107 |
| write stats | `0x82149430`, `XSessionWriteStats` | win, battle, points, car | done or not | ignored | drop, or a server record later |
| read stats | `0x821495E8`, `XUserCreateStatsEnumerator…` + `XEnumerate` | view 18, a first rank or a XUID, 100 rows | rows above | dialog 12 index 8, state 3 | only for the ranking list; else answer 0 rows |
| own stats | `0x822603D8`, `0x822601F0` | own XUID | rank, points, wins, battles, average | zeros when no row | points at save +129104 exist locally |
| gamer card, player review | screens 8, 9 | XUID | nothing | ignored | drop |
| mute list (probably `XUserMuteListQuery`) | `0x82260908` | peer XUID | one word | 0 | drop with voice |

`0x822601F0(0)` or `(1)` with no rows stores zeros, so a server without rankings works.

### Dialogs

Dialog 13 (choice; index in `[0x828161A4]`): 0 end this mode, 1/5 leaving ends the session (host),
2/6 leaving (client), 3 shift assist, 4 this car, 7 needs Live, 9 see the dialogs' own map.
B answers 41 for 3 and 9, else 40.
Dialog 12 (message; `[0x828161B0]`, any button answers 39): 1/4 unable to connect, 3 failed to create,
5/6 "Session was ended.", 7 string 44, 8 no ranking.
Dialog 10 (progress; `[0x828161DC]`): 1/5 connecting, 2/6/7 accessing the ranking, 4 creating.
Helps worth keeping: 974 "Your opponent is not yet ready.", 975 "You already have an opponent",
952 private sessions, 981 no invites in ranked.

## 6. Functions

Lifted (`itc_recomp/src/lifted/batch_013`, `batch_037`-`batch_039`) unless Notes says otherwise. "Hand
ported" is `itc_recomp/src/network_mode/`; "native", "merged" and "dropped" are `src/multiplayer/`.

### Screen 3

| Address | Name | Read | Notes |
|---|---|---|---|
| `0x8225DF98` | *Screen3::Suspend* (probably) | full | keeps page 3 to come back to |
| `0x8225DFB8` | *Screen3::ResetReturn* | full | page 0 to come back to |
| `0x8225DFD8` | `Type12Screen3::OpenMovie` | outline | hand ported |
| `0x8225DFE8` | `Type12Screen3::Create` | outline | hand ported |
| `0x8225E100` | `Type12Screen3::Destroy` | outline | hand ported |
| `0x8225E1B0` | `Type12Screen3::WaitForMovie` | outline | hand ported |
| `0x8225E268` | *Screen3::Open* | full | |
| `0x8225E2F8` | *Screen3::PageClose* | full | page 3: machine state 8 |
| `0x8225E308` | *Screen3::OnDialogClosed* | full | |
| `0x8225E3B0` | *Screen3::Unload* | full | |
| `0x8225E418` | *Screen3::Unloaded* | full | posts 11, 7, 10 or 5 |
| `0x8225E518` | `Type12Screen3::Leave` | outline | hand ported |
| `0x8225E5C8` | *Screen3::SetUp* | full | labels and the car |
| `0x8225E790` | *Screen3::Intro* | full | transition 0 |
| `0x8225E8D8` | *Screen3::FadeOut* | full | transition 3 |
| `0x8225E998` | *Screen3::Transition1* | full | |
| `0x8225EA38` | *Screen3::SetMenuPosition* | full | |
| `0x8225EAA8` | *Screen3::ShowLoading* | full | |
| `0x8225EB40` | *Screen3::HideLoading* | full | |
| `0x8225EBC0` | *Screen3::Start* | full | |
| `0x8225EC70` | *Screen3::PageMenu* | full | page 0 |
| `0x8225EF18` | *Screen3::MoveCursor* | full | transition 2 |
| `0x8225F078` | *Screen3::Draw* | full | calls the Live poll `0x82293460` |
| `0x8225F100` | *Screen3::Update* | full | |
| `0x8225F330` | `Type12Screen3::InitStates` | outline | hand ported |

### Shared session helpers

| Address | Name | Read | Notes |
|---|---|---|---|
| `0x8225FB70` | *ResetMatchChoice* | full | clears `0x82816110`, `0x82816114`; hand ported (`src/app_start_up/`) |
| `0x8225FB88` | *Result::HostName* | full | section 3 |
| `0x8225FCB8` | *Result::HostXuid* | full | |
| `0x8225FD18` | *Result::Car* | full | it's the region |
| `0x8225FD78` | *Result::Course* | full | |
| `0x8225FDD0` | *Result::WinsNeeded* | full | |
| `0x8225FE30` | *Result::Points* | full | |
| `0x8225FE98` | *Result::Wins* | full | |
| `0x8225FF00` | *Result::Battles* | full | |
| `0x8225FF68` | *Result::OtherCars* | full | |
| `0x8225FFC8` | `Leaderboard::CarLogo` | full | hand ported (`src/race_screens/kind6_pages.cpp`) |
| `0x82260170` | *WinsNeededOfItem* | full | |
| `0x822601B0` | *ItemOfWinsNeeded* | full | |
| `0x822601F0` | *OwnStats::Store* | full | answered: `live::TakeOwnRow` |
| `0x822603D8` | *OwnStats::StartRead* | full | answered: `live::ReadOwnRow` |
| `0x82260468` | *PeerCar::Assemble* | full | caller `0x82269018`, the race's set-up |
| `0x82260680` | *Opponent::Set* | full | name, XUID, points |
| `0x822606B8` | *Opponent::Get* | full | 32 bytes |
| `0x822606E8` | *LobbySend::Request* | full | section 4 |
| `0x82260758` | *Join::Poll* | full | 10,000 ms; caller `0x8209E730` |
| `0x82260800` | *Session::Leave* | full | section 2.7; answered: `multiplayer::LeaveSession` |
| `0x82260908` | `Session::IsActive` | full | the name is wrong, see 7 |

### Screen 8

| Address | Name | Read | Notes |
|---|---|---|---|
| `0x822609C0` | `Type12Screen8::OpenMovie` | full | hand ported |
| `0x822609D0`, `0x822609E0` | `PanelScreen::OnNo`, `OnYes` | full | hand ported (`src/type67_screens/`); shared; see 7 |
| `0x822609F0` | *Screen8::Resume* | full | leaves; native, `screens/leaderboard.cpp` |
| `0x82260A30` | *Screen8::StartPageRead* | full | page 3; merged into `screens/leaderboard.cpp` |
| `0x82260AE8`, `0x82260BC0` | *Screen8::PageUp, PageDown* | full | 7 rows; merged into `screens/leaderboard.cpp` |
| `0x82260CB8`, `0x82260D38` | *Screen8::GoFirst, GoLast* | full | merged into `screens/leaderboard.cpp` |
| `0x82260DF0`, `0x82260E90` | *Screen8::GoTop, GoBottom* | full | of the rows held; merged into `screens/leaderboard.cpp` |
| `0x82260F58` | *Screen8::GoOwn* | full | Y; merged into `screens/leaderboard.cpp` |
| `0x82261030` | `Type12Screen8::Create` | outline | hand ported |
| `0x82261168` | `Type12Screen8::Destroy` | outline | hand ported |
| `0x822611F8` | `Type12Screen8::WaitForMovie` | outline | hand ported |
| `0x82261250` | *Screen8::Open* | full | native, `screens/leaderboard.cpp` |
| `0x822612A0` | *Screen8::Unload* | full | native, `screens/leaderboard.cpp` |
| `0x822612E0` | *Screen8::Unloaded* | full | posts 12 or 13; native, `screens/leaderboard.cpp` |
| `0x82261358` | `Type12Screen8::Leave` | outline | hand ported |
| `0x82261418` | *Screen8::SetFrame* | full | merged into `screens/leaderboard.cpp` |
| `0x822614C0` | *Screen8::PageOwnRow* | full | page 1; merged into `screens/leaderboard.cpp` |
| `0x82261600` | *Screen8::PageRows* | full | page 2; merged into `screens/leaderboard.cpp` |
| `0x82261710` | *Screen8::FadeOut* | full | transition 3; merged into `screens/leaderboard.cpp` |
| `0x822617C0` | *Screen8::DrawRows* (probably) | outline | merged into `screens/leaderboard.cpp` |
| `0x82261A08` | *Screen8::DrawOwnRow* | full | own name; merged into `screens/leaderboard.cpp` |
| `0x82261C20` | *Screen8::BeginLoad* | full | merged into `screens/leaderboard.cpp` |
| `0x82261CE8` | *Screen8::Start* | full | native, `screens/leaderboard.cpp` |
| `0x82261E38` | *Screen8::OnDialogClosed* | full | native, `screens/leaderboard.cpp` |
| `0x82262040` | *Screen8::PageList* | full | page 0; merged into `screens/leaderboard.cpp` |
| `0x822624C0`, `0x82262678`, `0x82262820` | *Screen8::Transition0-2* | full | merged into `screens/leaderboard.cpp` |
| `0x82262A88` | `Type12Screen8::InitStates` | outline | hand ported |
| `0x82262E10` | *Screen8::Draw* | full | native, `screens/leaderboard.cpp` |
| `0x82262F20` | *Screen8::Update* | full | native, `screens/leaderboard.cpp` |

### Screen 9

| Address | Name | Read | Notes |
|---|---|---|---|
| `0x82263048` | `Type12Screen9::OpenMovie` | full | hand ported |
| `0x82263058`, `0x82263068` | *Screen9::OnYes, OnNo* | full | +9644 = 1, 0 |
| `0x82263078` | *Screen9::Resume* | full | leaves to the session menu |
| `0x822630C0` | `Type12Screen9::Create` | outline | hand ported |
| `0x82263238` | `Type12Screen9::Destroy` | outline | hand ported |
| `0x822632C8` | `Type12Screen9::WaitForMovie` | outline | hand ported |
| `0x82263340` | *Screen9::Open* | full | |
| `0x82263390` | *Screen9::Unload* | full | |
| `0x822633D0` | *Screen9::Unloaded* | full | posts 12 or 13 |
| `0x82263448` | `Type12Screen9::Leave` | outline | hand ported |
| `0x82263508` | *Screen9::Transition1* | full | |
| `0x82263790` | *Screen9::FadeOut* | full | transition 5 |
| `0x82263840` | *Screen9::SetHelp* | full | 971, 972, 973, 976; edited for our results |
| `0x82263920`, `0x822639C8`, `0x82263A98` | *Screen9::SetFrame…* | full | three button layouts |
| `0x82263B68` | *Screen9::OnDialogClosed* | full | |
| `0x82263D80` | *Screen9::PageEnded* | full | page 1; merged into `race/results_screen.cpp` |
| `0x82263E20` | *Screen9::Intro* | full | transition 0; both names, points, marks; edited for our results |
| `0x822642B8` | *Screen9::MoveCursor* | full | transition 2 |
| `0x822643C0` | *Screen9::Transition3* | full | |
| `0x822645B0` | *Screen9::GrayRematch* | full | transition 4 |
| `0x822646B0` | `Type12Screen9::InitStates` | outline | hand ported |
| `0x82264A38` | *Screen9::Update* | full | |
| `0x82264B90` | *Screen9::Start* | full | native, `race/results_screen.cpp` |
| `0x822651A0` | *Screen9::PageMenu* | full | page 0; merged into `race/results_screen.cpp` |
| `0x82265668` | *Screen9::PageExchange* | full | page 5; dropped: nothing to exchange, the server knows |
| `0x822657D8` | *Screen9::Draw* | full | native, `race/results_screen.cpp` |

`0x82265920`-`0x82268400` are screen 6's (the other area). `0x822681D0` (read in full) is its
match type menu: it stores the choice in `0x82816110`.

### Screen 1

| Address | Name | Read | Notes |
|---|---|---|---|
| `0x82272460`, `0x82272490` | *Screen1::OpenTimeAttack, OpenBattle* | full | |
| `0x822724C0` | *Screen1::MakeCarData* | full | |
| `0x82272520` | *Screen1::SetFrame* | full | |
| `0x82272620` | *Screen1::Unload* | full | |
| `0x822726C8` | *Screen1::Unloaded* | full | posts 13, 12, 9 or 5; native, `screens/car_select.cpp` |
| `0x822727E0` | `Type12Screen1::Leave` | outline | hand ported |
| `0x82272968` | *Screen1::PageType* | full | page 0 |
| `0x82272B80` | *Screen1::PageCommit* | full | page 3; native, `screens/car_select.cpp` |
| `0x82272CE8` | *Screen1::PageBack* | full | page 8 |
| `0x82272D70` | *Screen1::PageCars* | full | page 4 |
| `0x82272EE8` | *Screen1::PageColor* | full | page 7 |
| `0x82273080` | *Screen1::PagePowerGraph* | full | page 6 |
| `0x82273128` | *Screen1::SetUp* | full | |
| `0x82273418` | *Screen1::ShowRows* | full | |
| `0x822735A8` | *Screen1::SetSpecTexts* | full | |
| `0x822738A0` | *Screen1::SetColors* | full | |
| `0x82273AC0` | *Screen1::SetLogo* | full | |
| `0x82273BF0`, `0x82274538` | *Screen1::SetOffset…* | full | movies 33, 34 |
| `0x82273C70`-`0x82274428` | *Screen1::Transition1, 3, 5-9* | full | `82273C70`, `82273D80`, `82273E58`, `82274048`, `82274120`, `82274378`, `82274428` |
| `0x822745B8`, `0x822746D8`, `0x822748E8`, `0x82274AF8` | *Screen1::Transition11, 13, 15, 17* | full | |
| `0x822749E0`, `0x82274A78` | *Screen1::ShowLoading, HideLoading* | full | |
| `0x82274B60` | *Screen1::MakePowerGraphCar* | full | |
| `0x82274C50`, `0x82274CC0`, `0x82274D30` | *Screen1::SetMenuPosition…* | full | |
| `0x82274DA8` | *Screen1::BuildLists* | full | |
| `0x82274FF0` | *Screen1::ShowCar* | full | |
| `0x822750A0` | *Screen1::UpdatePreview* | full | |
| `0x82275278` | *Screen1::Start* | full | |
| `0x822752F8` | *Screen1::PageConfirm* | full | page 5 |
| `0x822755D8` | *Screen1::SetUpDetail* | full | |
| `0x82275740`, `0x822758D8`, `0x82275B88`, `0x82275E38`, `0x82275F58`, `0x822760C0` | *Screen1::Transition0, 2, 10, 12, 14, 16* | full | |
| `0x82276248` | *Screen1::Draw* | full | |
| `0x82276330` | *Screen1::Update* | full | |
| `0x82276510` | `Type12Screen1::InitStates` | outline | hand ported |

### Outside the area, read for it

| Address | Name | Read | Notes |
|---|---|---|---|
| `0x821059D0` | *RankPoints::Earned* | full | section 2.6; its formula is in `net/ranking.h`, for the server |
| `0x82148768` | *Packet::Size* | full | sizes of types 0-26 |
| `0x822710C0`, `0x822712B8`, `0x82271460` | *LobbySend::CarA, CarB, CarC* | full | dropped |
| `0x82271630`, `0x82271718`, `0x822717D0` | *LobbySend::Course, Rules, Voice* | full | dropped |
| `0x822718C0` | *LobbySend::Update* | full | dropped |
| `0x8226CB40` | *Screen7::Start* | full | where screen 7 opens: invite, back in a session, or fresh |
| `0x8214D7A0` | *Network::Receive* | outline | the switch in full; answered: `calls::Receive` |
| `0x82149430`, `0x821495E8` | *Stats::Write, StartRead* | full, outline | |

## 7. Corrections

- `docs/functions/network-mode.md`: message 39 is **yes** and 40 **no** (41 cancel). `OnNo`/`OnYes` of `NetModeSelect` and `PanelScreen` are swapped.
- Menu +16 is the last item's index, not the count.
- Machines 1, 3, 8 and 9 can be named: car select, time attack menu, TrueSkill ranking, battle results.
- `[0x8281611C]` isn't a battle state: it is "arrived by an accepted invite" (section 2.2).
- `docs/functions/system-services.md`: `Session::IsActive` (`0x82260908`) isn't that. In a session it asks one yes/no about the peer's XUID, and `Network::Update` turns "no" into "voice works": probably the mute list.
- `docs/known-data.md`, the sign-in watch: handlers 3-8 are the invite's path as well as the sign-in prompts'; reason 6 is set by `SplitResults::Draw` when the opponent's result doesn't come in 900 passes.
- `0x8214AA70`, `0x8214AB48` and `0x8214D7A0` are the network battle's own peer-to-peer packets, not a separate system link mode.

## 8. Open questions

- Who sets race data +670412: `0x821512F0` does, but no direct caller was found (a table's, probably). Results show a third mark instead of a loss with it, and it blocks the points: probably "the match was cut short".
- The u32 at `[0x826D82E8]`+7244 in packet 23.
- What wins needed = 0 means.
