# The original: battle menu, search, lobby, dialogs and time attack screens (4 to 7, 10 to 13)

Part of [`../networking.md`](../networking.md), whose "Where the parts disagree" wins over this file.
Written 2026-12-29 from the original code alone. **It describes the original**, whose networking was never
seen running. What replaces it is in [`our-netcode.md`](our-netcode.md); the tables say where each
function's work is done now.

Everything is from `itc_recomp/generated/default/` unless noted. "Read in full"
means read through a small decompiler whose output loses some branch-merged
register values; places where that matters are marked. Addresses without a
prefix (`C6E14`) are short for `0x826C6E14`. Page and state names are ours.

## 1. Summary

- **Screen 6** is the battle's menu: ranked or player match, then quick match, custom match, create session, car select, TrueSkill ranking.
- **Screen 7** is search criteria, create settings, result list, the session lobby (host and guest) and the hand-over to the race.
- **Screens 4 and 5** (ranking with replays, course pick) are the time attack's only.
- **Dialogs 10 to 13** are shared: wait box, join confirmation, message with OK, two-choice question.
- **Machine 14** (the power graph) is for looking at a car; no networking.
- A session is always two players. The lobby exchanges cars (3 datagrams), course, rules, headset and a ready flag. There is no countdown and no kick, chat or lobby list refresh.
- Joining, creating and searching all run through one overlapped (`0x826C6080`) and the session state `0x826C6AA8`; joining and creating time out after 10 seconds.
- An accepted invite can interrupt any mode; it joins first, then enters this mode at the guest lobby.

### Which screens each side needs

| Screen | Battle | Time attack |
|---|---|---|
| 0 mode select, 1 car select (other areas) | yes | yes |
| 3 time attack menu (other area) | no | yes |
| 4 ranking and replays | no | yes |
| 5 course pick | no | yes |
| 6 battle menu | yes | no |
| 7 search, create, lobby | yes | no |
| 8 TrueSkill ranking (other area) | only for menu item "TrueSkill Ranking" | no |
| 9 battle result (other area) | yes | no |
| 10 wait box, 12 message | yes | yes (texts 7, 8 and 8, 11, 12, 14) |
| 11 join confirmation | yes | no |
| 13 two-choice | yes | yes (texts 3, 9) |
| 14 power graph | no | no |

## 2. How it works

### The shared shape

Machine words: +9604 state (0 create, 1 open movie, 2 wait, 4 start, 5 running,
8 unloading, 9 idle and ready to open, 7 then 6 destroy, 10 leaving, 11 race,
14 title, 15 mode again), +9608 movie loaded, +9624 back to title, +9628 race
(screen 7), +9632 enter the mode again, +9636 interrupted.

Messages on the mode's dispatcher (ring of 50 at +204, start +808, count +804):

| Id | Meaning |
|---|---|
| 0, 1 | update (runs a transition), draw (runs a page) |
| 3, 4 | unloaded tick, leave |
| 5 | open the mode select |
| 6, 7 | open screen 1 for the battle, for the time attack |
| 9, 10, 11 | open screen 3, 4 (ranking), 5 (course pick) |
| 12, 13, 14, 15 | open screen 6, 7, 8, 9 |
| 16, 17, 18, 19 | open dialog 10, 11, 12, 13 |
| 20 + n | unload; 24 screen 4, 25 screen 5, 26 to 29 screens 6 to 9, 30 to 33 dialogs 10 to 13 |
| 34 | open the power graph |
| 37 | dismiss the open dialog |
| 38 | a dialog finished closing |
| 39 | Yes, OK or the first item; also "the wait succeeded" |
| 40 | No or the second item; also "the wait failed" |
| 41 | canceled |
| 42 | dismiss dialog 12 as if OK was pressed |
| 43, 44 | interrupted, resumed |

A wait page posts 37 and then 39 or 40. The dialog plays its closing animation
and posts 38; the screen's 38 handler picks the next page from the page it was
on and the answer.

Buttons (`Menu::Pressed` ids): 159 A, 158 B, 160 X (gamer card), 157 Y,
161/162 LB/RB, 163/164 LT/RT, 155/169 left, 156/170 right.

### Battle menu (screen 6; read in full)

Globals: `[0x82816110]` 0 ranked, 1 player match. `[0x82816114]` the chosen mode
item. `[0x8281615C]` 1 opens the screen at page 1 instead of 0.

| Page | Function | What | Goes to |
|---|---|---|---|
| 0 | `822681D0` | Ranked Match, Player Match, Exit. Sets `82816110` | 1; Exit or B: dialog 13 text 0, Yes: 13 and out to the mode select |
| 1 | `82266028` | 0 Quick Match, 1 Custom Match, 2 Create Session, 3 Car Select, 4 TrueSkill Ranking (ranked only) | item 0: own stats read `822603D8(0)`, dialog 10 text 0, page 2. Items 1 to 3: 13. Item 4: own stats read, dialog 10 text 2, page 2. B: 0 |
| 2 | `822663E0` | waits for the own stats read. OK: `822601F0(0)` stores them | item 0: 7; item 4: 6; failed: 10 |
| 7 | `82265930` | starts the quick search: `C6E14` = match type, `C7870` bit 16 set for ranked, state 9 (any course, any rules, `C7284` = 2) | 4 |
| 4 | `82266658` | waits for the search; OK needs a result count above 0 | 8; else 11 |
| 8 | (in `82268720`) | always result 0: dialog 11 asks "Would you like to join this session?" | Yes: 9; No: 1 |
| 9 | `822662F0` | copies result 0's 60-byte XSESSION_INFO to `0x826C7828`, `82148FD8(0)` joins; dialog 10 text 1 | 5 |
| 5 | `82266750` | runs the receive pump `8214D7A0` every frame. State 4096: OK. 10,000 ms after `C72EC`: state 3, failed | 13 (then screen 7's lobby); failed: 12 |
| 6 | `822659F0` | leaderboard view 1 (TrueSkill), `821495E8(1, 0)` | 3 |
| 3 | `82266548` | waits for it | 13 (then screen 8); failed: 10 |
| 10, 11 | | dialog 12 text 0 "Unable to find a session." | 1 |
| 12 | | dialog 12 text 1 "Unable to connect to session." | 1 |
| 13 | | posts 26, unload | `82265CE8`: items 0 to 2 screen 7, item 3 screen 1, item 4 screen 8 |

A quick match offers one session only. Declining it doesn't try the next.

### Search, create and lobby (screen 7; read in full)

`8226CB40` picks the first page:

1. `[0x8281611C]` = 1 (arrived by an invite): the car is reset to the garage's, guest lobby (5), car and headset queued to be sent, `8281611C` = 0.
2. Session state `C6AA8` between 4096 and 4108: host lobby (4) when `C7824` = 1, guest lobby (5) when 0. The car is sent again. The cursor is on Car Select when coming back from there (+9720).
3. `[0x82816114]` 1: page 0 (defaults: rank any, course any, match points any). 2: page 1 (defaults: course random, match points option 1, public).

| Page | Function | What | Goes to |
|---|---|---|---|
| 0 | `82269988` | search criteria: rank (ranked only), course, match points, Search | Search: own stats read, dialog 10 text 3, page 7. B: out to screen 6 |
| 1 | `82269DD0` | create settings: course, match points, private session (player match only), Create | dialog 10 text 4, page 7 |
| 7 | `8226A500` | waits for the own stats | 12 when creating, else 11 |
| 11 | `82268928` | starts the search (state 8) | 8 |
| 8 | `8226A660` | waits | 3; none or failed: 15 |
| 3 | `8226A210` | result list: A join (dialog 11), Y search again, X the host's gamer card, B back to 0 | Yes: 13 |
| 13 | `8226AA48` | joins the picked result, dialog 10 text 5 | 10 |
| 10 | `8226A778` | receive pump; state 4096 OK, 10,000 ms fails | 5 (car queued, headset counter 0); 17 |
| 12 | `82268A78` | creates the session (state 5) | 9 |
| 9 | `8226A940` | state 4096 OK; `C7878` not 0 or 10,000 ms fails | 4; 16 |
| 4 | `8226F708` | host lobby | below |
| 2 | `822692D8` | change rules (host): course, match points, confirm | 4 |
| 5 | `8226F470` | guest lobby | below |
| 6 | `8226FE68` | guest, ready and waiting | below |
| 14 to 17 | | dialog 12: text 5 session ended, 2 none found, 3 create failed, 4 connect failed | 14: 19; 15: 0; 16: 1; 17: 0 |
| 18 | `8226AB48` | race: posts 27, +9628 = 1, `C6634` = -1, `82269018` sets up the race | race |
| 19 | | posts 27 | screen 1 when +9720, else screen 6 at its mode page |

**Host lobby.** Items: Battle, Change Rules, Car Select, Game Invite, Exit.

- The peer list `0x826C7308` becoming non-empty means the opponent joined: +9708 = 1, and course (24), car (13 to 15) and headset (23) are queued.
- `C6AE8` = 1 means the guest is ready. The host then checks the guest's car blocks and asks for any that is missing, one a frame (18, 19, 20). When all are there, +9716 = 1 and Battle works.
- Battle: remembers the opponent's name, XUID and peer word +332 (`82260680`, to `0x828160F0`, used after the race). Player match: `8214AFE8` (packet 4 to all). Ranked: `8214B0A8` (state 4099, packet 5, arbitration). Then page 18.
- The peer list becoming empty: +9708, +9716 and `C6AE8` cleared; the host stays in the lobby.
- Game Invite (`82148F80`, the friends UI) works only in a player match with no opponent yet.
- Exit: dialog 13 text 1; Yes calls `82260800`. X: the opponent's gamer card.
- Change Rules writes `C727C`, `C7280`, `C7284` = 0, publishes them (`82148B60`, `8214E778`: XSessionModify) and queues packets 25 and 24.

**Guest lobby.** Items: Ready, Car Select, Exit (dialog 13 text 2). Page 6 asks
for missing host car blocks (18, 19, 20), then sends 16 once and sets its own
`C6AE8`; B sends 17 and returns to page 5. State 4102 (the host started) →
remembers the host and goes to page 18. In both pages `C7878` not 0 (host gone)
→ `82260800`, "Session was ended.", back to screen 6.

**Car Select** from the lobby keeps the session alive: message 6 opens screen 1,
which returns to screen 7, where start case 2 sends the new car.

**Race set-up** (`82269018`, called by page 18): route from `C6B14` (1 to 5,
else 0) with 48; race data +670448 = 6, +670452 = 8; two racers, always the host
first and the guest second on both machines; `2 * C7280 + 3` stages, each with
racers 0 and 1; `Race::PlaceRacers`. The opponent's car is rebuilt from the
received blocks by `82260468`. Each player keeps their own shift assist
(save +129136); it isn't sent.

**Send queue** (`822606E8` queues, `822718C0` sends, once a frame from screen
7's Draw): `[0x8281612C]` the kind in flight, pending words `[0x82816130]` car,
`34` course, `38` rules, `3C` headset. Kind 1 sends 13, then 14, then 15 on
successive frames; 4 sends 24; 5 sends 25; 6 sends 23. Headset is resent every
30 frames until the counter +9728 reaches 92, and whenever `C7940` is 1. With
the queue empty, requests from the other side (`C6AF8`, `C6AFC`, `C6B00`)
resend 13, 14, 15.

### Dialogs (read in full)

**10, wait box** (no buttons), text by `[0x828161DC]`: 0 and 3 "Searching for a
session."; 1 and 5 "Connecting to session."; 2, 6, 7 "Accessing TrueSkill
ranking."; 4 "Creating session."; 8 "Downloading replay." Closes on 37. Texts
0 to 6 stay at least 30 ticks; 7 and 8 close at once.

**11, join confirmation** for search result `[0x82816140]`: host name, car
region's picture, rank points, average, wins and battles, course, match points,
other car. Yes 39; No or B 40; X the host's gamer card.

**12, message with OK**, text by `[0x828161B0]`:

| Id | Text | Opened by |
|---|---|---|
| 0, 2 | Unable to find a session. | screen 6; screen 7 |
| 1, 4 | Unable to connect to session. | screen 6; screen 7 |
| 3 | Failed to create session. | screen 7 |
| 5, 6 | Session was ended. | screen 7; screen 9 |
| 8 | TrueSkill Ranking access failed. | screens 8 and 4 |
| 10 | You can not join an Xbox Live battle with your current membership. | mode select |
| 11 | Failed to load replay data. | screen 4 |
| 12 | Replay download failed. | screen 4 |
| 14 | Unable to find replay data. | screen 4 |
| 7, 9, 13 | no button (44, 47, 53) | no opener found |

A or B: 39. Message 37: 41. Message 42: 39.

**13, two-choice**, text by `[0x828161A4]`:

| Id | Text | Opened by | First item / second item |
|---|---|---|---|
| 0 | Would you like to end this mode? | screens 3, 6 | leave to the mode select / stay |
| 1 | Leaving the game now will end this session... | host lobby | end the session / stay |
| 2 | Would you like to leave this session? | guest lobby | leave / stay |
| 3 | Turn Shift Assist on/off. | screens 1, 5 | on / off, saved to save +129136 |
| 4 | Select this car? | screen 1 | (other area) |
| 5, 6 | as 1, 2 | screen 9 (probably) | (other area) |
| 7 | You must connect to Xbox Live... | mode select | sign-in UI / back |
| 9 | Would you like to see this player's replay? | screen 4 | download / back |

First item 39, second 40; B 40, or 41 for texts 3 and 9. The cursor starts on No
for 0, 1, 2, 5, 6. Dismissed by message 37: 40 for text 0, else 41 (`8227E1D8`).

### Interrupt, exit, resume, sign-out and invites

The sign-in watch (`8209EEC8`, reads this mode's +32 interface) has the reason
at `0x826BAB5C` and the state at `0x826BAB3C`. Handlers read in full:

| State | Handler | What |
|---|---|---|
| 1 | `8209E4F0` | waits for system UI to close (reasons below 4 only) |
| 2 | `8209E540` | calls Interrupt(reason) every pass until it answers 1, then shows a prompt; to 3 for reasons 2 and 3, else 4 |
| 3 | `8209E860` | A: `82816118` = 0, `8281611C` = 1, own stats read `822603D8(1)`; to 4 |
| 4 | `8209E9A8` | reasons 0, 1, 4 to 6: A fades out, to 9. Reasons 2, 3: when the stats read ends, `8214BA60` joins the invite's session, to 5; failed: 6 |
| 5 | `8209E730` | `82260758`, the 10-second join wait; to 8, or 6 on failure |
| 6, 7 | `8209ECC8`, `8209E610` | the failure prompt; A, then Resume(reason), `8281611C` = 0, back to 0 |
| 8 | `8209E698` | the invited controller becomes player 1, player match (`82816110` = 1), fades out, to 9 |
| 9 | `8209E790` | when faded, ForceExit(reason) |

Reasons (`8209ED58`): 0 another user signed in, 1 the player signed out or
changed, 2 `[0x82816118]` = 1 (an accepted invite: state 3 clears it and joins),
4 not connected to Live, 5 the session is gone. 3 and 6 have handlers but no
setter in `8209ED58`.

This mode's side:

- **Interrupt** `822785E0`: answers 0 while loading, while the wait box (10) is up, and for the ranking until it has parked itself (message 43). An open dialog 11, 12 or 13 is dismissed and waited for. Then, on screen 7 or 9, `82260800` ends the session. Reasons 0, 1 and 4: +9624 = 1 and block +135204 = 1 (title). Others: +9632 = 1 (this mode again).
- **ForceExit** `822788D8`: stops the cues, `Session::Free`, unloads the shown screen, state 10.
- **Resume** `82278B98`: +9632 = 0, posts 44. Screen 7 leaves to screen 6 (the session was ended), screen 6 returns to page 1 from its session pages, the ranking rereads its list.

A lost peer during the lobby doesn't use this: guests see `C7878`, hosts an
empty peer list.

### Time attack: course pick to upload

1. **Course pick** (screen 5, page 0 `822802C8`): 8 courses (0 C1 Inside, 1 C1 Outside, 2 Left Shinkanjo, 3 Right Shinkanjo, 4 #3 Shibuya, 5 #4 Shinjuku, 6 All courses Left, 7 All courses Right), Other Car on or off (left/right), time zone 0 to 2 (LB/RB). A asks for shift assist (dialog 13 text 3), then unloads. No service is called here except the per-frame pump `82293460`.
2. `822800C0` stores `[0x82816684]` zone, `[0x82816E38]` assist, `[0x82816680]` other car, `[0x82816660]` course, and the leaderboard view in session +188 (`8227F9D8`), then the race.
3. **After the race** (`Kind6Menu`, already hand ported in `src/race_screens/`): `RankingPage` reads 100 rows around the player. The best time found goes to session +208. A better new time (+200 below +208), or no row at all, starts state 4111.
4. **State 4111** (`82292FB0`, `82292E98`; step at session +1297720): 0 XSessionCreate (`822917B8`), 1 join local (`82291858`), 2 start (`82291920`), 3 read stats (`82292A48`), 5 running; +160 = 1 then writes the stats (4, `82292B28`), one call per player in `0x826C62E0`.
5. **State 4109** (`82293288`, `82293190`): 6 session end, 9 reread around the player (`82292DB8`), wait for the screen's +236 (0 → 1 "tell me the rank"; the screen answers 2 upload or 3 don't), 10 replay upload (`82293028`), 7 leave, 8 delete, 11 idle.
6. The replay is offered only for ranks 1 to 20 (0-based up to 19). With the privilege word +228 set the player is asked ("A new personal record! Would you like to upload your replay to a server?", string 48); Yes sends it (strings 50 to 52: uploading, finished, failed). Without the privilege, string 49 says the player can't upload; `8221E5E8` still sets +236 = 2, which `82293028` treats as "upload", so the original may upload anyway.
7. The screen then shows five rows around the player.

On any error the steps up go to 4109 without a retry and the session is deleted.
The one special case is error 0x80159002 (`82292E98`), which carries on at step 5.

### Ranking and replays (screen 4; read in full)

| Page | Function | What |
|---|---|---|
| 0 | `822859E8` | course pick, Other Car; A reads the ranking |
| 2 | `82282138` | idle under a dialog |
| 3 | `82282B78` | posts 24, unload (then screen 3) |
| 4 | `822860D8` | the list |
| 6 | `822828F8` | read wait on session +180: 1 busy, 2 rows, 3 no rows, 4 failed. No rows around the player: 13 |
| 7 | `82282CF8` | download wait |
| 8 | `82285C90` | asks whether the row's player has a replay (`822923D8`) |
| 9 | `82285DC8` | the answer: dialog 13 text 9, or dialog 12 text 14 |
| 10 | `82285F58` | starts the download (`82292518`), dialog 10 text 8 |
| 11 | `82287220` | plays it: session +1088 copied to `[0x826C5B50]`, `Replay::SetUpRace`, +244 = 1 |
| 12 | `82286640` | reopens the list after the replay |
| 13 | `82285B98` | after 30 ticks, reads again from the top instead |

(1 and 5 are empty.) In the list: LB/RB jump 50 or 100 rows, LT/RT top and
bottom, Y the player's own rank, X the gamer card, A the replay, only for list
index below 20.

## 3. Data

Screen globals: screen 6 page `[0x82816154]`, menu `58`, `5C` start page. Screen
7 page `[0x82816160]`, menu `64`, data `68`. Screen 5 `[0x828161B4]` to `C0`.
Screen 4 `[0x828161C4]` to `D0`. The page object is 28 bytes and the menu 68, as
in `docs/functions/network-mode.md`.

**Screen 7's machine from +9640** (words): +9640 list top saved, +9644 input
active, +9648 wait done, +9652 answer (1 yes, 0 no), +9684 rank choice (0 any,
1 close to me, 2 higher, 3 lower), +9688 course (0 to 5, 6 random or any),
+9692 match points option (0 to 2 shown as 1 to 3; 3 any, search only), +9696
private, +9700 rules confirm, +9704 result count, +9708 opponent present, +9712
repeated search, +9716 opponent ready, +9720 left for car select, +9724 intro
done, +9728 headset counter.

**Screen 6's machine**: +9640 input active, +9644 answer, +9648 exit to the
mode select, +9652 wait done, +9656 car model to reload.

**Session words these screens use** (all u32 unless noted)

| Address | What |
|---|---|
| `0x826C6E14` | match type: 0 ranked, 1 player |
| `0x826C7824` | 1 host, 0 guest |
| `0x826C7828` | 60 bytes, the XSESSION_INFO to join |
| `0x826C7870` | session flags; 46 player, 62 ranked |
| `0x826C7874` | the controller |
| `0x826C7878` | not a flag: the address of an error text (0 none), such as "The host has left the session" (`0x82008F94`). Only tested for 0 |
| `0x826C72EC` | tick count when the join or create began |
| `0x826C727C`, `7280`, `7284` | course (6 random), match rule, other-car flag (2 any) |
| `0x826C728C` | rank choice |
| `0x826C7290`, `7298`, `72A0` | own battles, wins, rank points (published) |
| `0x826C72A8`, `72B0` | own name, 16 ANSI characters |
| `0x826C72B8` | own XUID (u64) |
| `0x826C72C0`, `72C8`, `72D0` | own average; × 0.8; × 1.2 (search bounds) |
| `0x826C72E8` | private |
| `0x826C6AE8` | the guest is ready |
| `0x826C6AF8`, `6AFC`, `6B00` | the other side asked for packet 13, 14, 15 |
| `0x826C6B0C` | the other side's packet 23 (6 bytes) |
| `0x826C6B14` | the course of the race, from packet 24 |
| `0x826C6B18`, `6E18`, `6FF8` | received car blocks: 764, 480, 640 bytes |
| `0x826C7308` | peer vector: +4 begin, +8 end, 384 bytes a peer; peer +8 address, +14 name (UTF-16), +144 XUID, +332 word |
| `0x826C7318` | the host as a peer, for the guest: +8 address (`C7320`), +14 name, +144 XUID (`C73A8`), +332 (`C7464`) |
| `0x82816120`, `24`, `28` | own rank, average, third column |

"Missing" markers: car block 1 has car id 72 (`C6B24`), block 2 word +344 is -999
(`C6F70`), block 3 word +24 is -999 (`C7010`).

Match rule: option 0, 1, 2 → `C7280` 1, 2, 3; any → 0 (`82260170`). A race has
`2 * C7280 + 3` stages.

**Live session object** `[0x82816E3C]` (1,297,744 bytes), time attack only:

| Offset | Type | What |
|---|---|---|
| +32 | 16 + | the XSESSION_VIEW_PROPERTIES written: +32 view, +36 count 4, +40 pointer to +48 |
| +48 | 4 × 24 | properties, see part 5 |
| +144 | u32 | a read is in flight |
| +160 | u32 | the chosen next step |
| +168 | u64 | own XUID |
| +180 | u32 | read state: 1 busy, 2 rows, 3 none, 4 failed |
| +184 | u32 | index of the found row |
| +188 | u32 | leaderboard view |
| +192 | u32 | first rank to read |
| +200, +208 | u64 | new time, best time (ms; 3,600,000 at the start) |
| +216, +220 | u32 | written as properties 0x1000000C and 0x1000000B (probably car model and maker) |
| +224, +232 | u32 | stats written, write failed |
| +228 | u32 | the privilege check's answer |
| +236 | u32 | replay upload: 0, 1 ask, 2 upload, 3 don't |
| +244 | u32 | back from a replay |
| +248 | 256 | own name, ANSI |
| +504 | 52 | first bytes of a replay (existence check) |
| +556 | 20 | download result: +0 total bytes |
| +1088 | 1,296,624 | the downloaded replay |
| +1297712 | u32 | read around the player (1) or from a rank (0) |
| +1297716 | ptr | server path |
| +1297720 | u32 | step |

**Leaderboard views** (`8227F9D8`), by course 0 to 7: Other Car on: 1, 2, 16,
3, 4, 5, 7, 6; off: 8, 9, 10, 11, 12, 13, 15, 14. The TrueSkill screens also use
view 1, through their own code (`821495E8`; other area).

**Screen 5's data** (48 bytes): +4 back, +8 other car, +12 time zone, +20 shift
assist, +24 start the race, +28 scroll, +32 cursor, +36 previous, +40/+44 page
and transition after the dialog.

**Screen 4's data** (108 bytes): +4 back, +8 other car, +12 interrupted, +16
page then, +32 how to place the list, +36 tick counter, +48 own rank, +52/+56
first and last rank, +76 rows read, +80 total rows, +92 scroll, +104 dialog
purpose (0 replay question, 1 error, 2 downloaded, 3 download failed).

## 4. Messages

Every packet: +0 u16 size, +2 u8 id, then the fields, unaligned, big-endian. The
size counts the id and the fields, so size + 2 bytes go on the wire
(`82148768`, `82148810`). "Datagram" is `8214AA70` (UDP port 1000), "stream" is
`8214AB48` (port 1006). Handler for all: `8214D7A0`.

| Id | Size | Sender | Transport | When | Fields | Effect |
|---|---|---|---|---|---|---|
| 9 | 1 | both | datagram | leaving (`82260800`), unless the session is already lost | none | the peer is dropped (`82149DC0`) |
| 13 | 781 | both | datagram | car, first part | +3 u64 machine id, +11 u64 XUID, +19 764 bytes | copied to `C6B18` |
| 14 | 497 | both | datagram | the next frame | same head, +19 480 bytes | to `C6E18` |
| 15 | 657 | both | datagram | the next frame | same head, +19 640 bytes | to `C6FF8` |
| 16 | 1 | guest | stream | Ready | none | `C6AE8` = 1 |
| 17 | 1 | guest | stream | B while ready | none | `C6AE8` = 0 |
| 18, 19, 20 | 1 | both | stream | block 1, 2, 3 of the other's car is missing | none | `C6AF8`, `C6AFC`, `C6B00` = 1; answered with 13, 14, 15 |
| 23 | 7 | both | stream | headset state | +3 u8 headset, rest not set | 6 bytes to `C6B0C` |
| 24 | 2 | host | stream | opponent joined, rules changed | +3 u8 course; random picks `rand() % 6` | `C6B14` |
| 25 | 4 | host | stream | rules changed | +3 u8 course setting, +4 u8 match rule, +5 u8 other car | `C727C`, `C7280`, `C7284` |

Sizes of the others, for the session's area: 0: 258, 1: 282, 2: 250, 3: 17,
7: 17, 10: 9 + the u16 at +1275, 11: 302, 12: 73, 26: 5, all others 1. Start is
4 (player match) or 5 (ranked); both are sent from this screen's Battle item.

Because 13 to 15 are datagrams, a lost one is repaired only by 18 to 20, which
are only sent once the guest has pressed Ready.

**The car on the wire** (from the 1,884-byte car at `[0x82816180]` + 832):

| Packet, payload offset | Bytes | Car offset |
|---|---|---|
| 13, +0 / +2 / +4 | u16 each | +0 / +2 / +4 |
| 13, +6 | u32 (unaligned) | +8 |
| 13, +10 | u16 | unused |
| 13, +12 | u32 | +12, car id (72 none) |
| 13, +16 | 80 | +16 |
| 13, +96 | 192 | +96 |
| 13, +288 | 20 | +1568 |
| 13, +308 | 60 | +1588 |
| 13, +368 | 236 | +1648 |
| 13, +604 | 160 | +288 |
| 14, +0 / +160 | 5 × 32 each | +448 / +608 |
| 14, +320 | 160 | +768 |
| 15, +0 / +160 | 160 each | +928 / +1088 |
| 15, +320 / +480 | 5 × 32 each | +1248 / +1408 |

`822710C0`, `822712B8` and `82271460` build them; `82260468` rebuilds the car.
All of the car but its alignment is sent, so a port can send the 1,884 bytes in
one reliable message.

## 5. Services needed

### Battle

| Service | Reached from | Inputs | What is really read | On failure |
|---|---|---|---|---|
| Own stats read | `822603D8`, stored by `822601F0` | own XUID, view by match type | rank (+8), rating/points (+16), columns 0 wins, 1 battles, 2 | quick match: "Unable to find a session."; no row: zeros |
| Session search (XSessionSearch) | `82148D00` | see below | count, and per result the fields below | "Unable to find a session." |
| Create and advertise | `8214ED30(…, 1, private)`, `82148B60` | see below | state 4096 within 10 s | "Failed to create session." |
| Change the advertisement (XSessionModify) | `8214E778` | the changed course and rule | nothing | not checked by the screen |
| Join | `82148FD8` | the 60-byte session info | state 4096 within 10 s | "Unable to connect to session." |
| Leave or end | `82260800` | none | nothing | none |
| Friends UI for invites | `82148F80` | controller | nothing | can be left out |
| Gamer card (XShowGamerCardUI) | lobby, list, dialog 11 | XUID | nothing | can be left out |

**A session's advertisement** (published by `82148B60`, read by `8225FB88` to
`8225FF68`). Results are 92 bytes: +0 session info (60), +76 property count, +80
context count, +84 properties (24 bytes: +0 id, +16 value), +88 contexts (8
bytes: id, value).

| Id | Type | What |
|---|---|---|
| 0x20000010, 0x20000011 | 8 bytes each | host name, 16 ANSI characters |
| 0x20000012 | u64 | host XUID |
| 0x20000008 | u64 | rank points |
| 0x20000004 | u64 | wins |
| 0x20000005 | u64 | battles |
| 0x10000002 | u32 | the player's region, shown as a picture (probably a flag) |
| 0x1000000A | u32 | match rule |
| 0x10000007 | u32 | other-car flag |
| 0x2000000D | 8 bytes | average, published for ranked only |
| context 2 | u32 | course (6 random) |
| context 0x800A | u32 | 0 ranked, 1 player |
| context 0x800B | u32 | game mode, 0 |

**A search** gives: match type; course (6 any); match rule (0 any); other car (0,
or 2 for quick match); for ranked, the rank choice and the average with its 0.8
and 1.2 bounds. How the query maps them is in `82148D00` (session area). Quick
match uses only result 0, so the server's order decides who meets whom.

So a master server needs: register, update and remove a session with those
fields; search; hand a joiner the host's address; hide private and full (two
players) sessions; and, if the "TrueSkill" screens are kept, one row a player of
points, wins and battles.

### Time attack

| Call | Function | Inputs | Read | On failure |
|---|---|---|---|---|
| XUserGetSigninState | `82292CC0` | controller | must be 2 | +180 = 4 |
| Stats enumerator by rank | `822951A8` | view, first rank, 100 rows, columns 1, 2, 3 | below | +180 = 4 |
| Stats enumerator by XUID | `82295208` | view, own XUID, 100 rows | below | +180 = 4 |
| XSessionCreate, join, start, end, leave, delete | `82291858` to `82291AD0`, `822917B8` | flags 4, 1 public slot | only success | state 4109 |
| Write stats | `825766E0` in `82292B28` | view and 4 properties | success | +232 = 1, "record failed" page |
| Replay path (game clip facility 1) | `82576FE8`, `82576F30` | XUID (own for upload), 4 bytes of info: the leaderboard view `0x826C72F4`, `REPLAY_DATA.DAT` | the path | treated as no replay |
| Download | `82576900` | path, 4 or 1,296,624 bytes | total size must be 1,296,624 | dialog 12 text 14, 11 or 12 |
| Upload | `82576BE0` | path, 1,296,624 bytes | success | step 7, session closed |

Stats rows are 48 bytes: +0 u64 XUID, +8 u32 rank, +24 name, +44 columns of 24
bytes; values at +16 time in ms (u64), +40 maker (u32), +64 car model (u32). The
view: +4 total rows, +8 rows read, +12 rows.

Written properties: 0x20000006 u64 time in ms; 0x20000009 u64 `3,600,000 - time`
(probably the rating it's sorted by); 0x1000000B session +220; 0x1000000C
session +216.

The XSession calls exist only because Live demands a session around a stats
write. A server needs one "submit time" call, one "read rows" call and,
if replays are kept, put and get of one 1.3 MB file per player and view.

## 6. Functions

"Ported": hand ported in `itc_recomp/src/network_mode/` or `src/race_screens/`. "Native", "merged" and
"dropped": the work is in `itc_recomp/src/multiplayer/` (`screens/`). "Lifted": the translated original
runs, around ours. "Read" is about this pass.

| Address | Name | Read | Notes |
|---|---|---|---|
| `82263058` | Screen6::OnYes | In full | message 39, +9644 = 1; lifted |
| `82263068` | Screen6::OnNo | In full | message 40, +9644 = 0; lifted |
| `82265920` | Screen6::OpenMovie | In full | movie 38; ported |
| `82265930` | BattleMenu page 7 | In full | starts the quick search; merged into `screens/battle_menu.cpp` |
| `822659F0` | BattleMenu page 6 | In full | starts the TrueSkill read; dropped: screen 8 reads the leaderboard itself |
| `82265A88` | Screen6::Create | In full | page and menu objects; ported |
| `82265B70` | Screen6::Destroy | In full | 14 title, 15 mode again; ported |
| `82265C00` | Type12Screen6::WaitForMovie | In outline | set-up or take-down; ported |
| `82265C58` | Screen6::Open | In full | message 12; native, `screens/battle_menu.cpp` |
| `82265CA8` | Screen6::Unload | In full | message 26; native, `screens/battle_menu.cpp` |
| `82265CE8` | Screen6::Unloaded | In full | picks the next screen; native, `screens/battle_menu.cpp` |
| `82265DC0` | Type12Screen6::Leave | In outline | set-up or take-down; ported |
| `82265E80` | Screen6 stand and background | In outline | UI; merged into `screens/battle_menu.cpp` |
| `82266028` | BattleMenu page 1 | In full | mode menu; merged into `screens/battle_menu.cpp` |
| `822662F0` | BattleMenu page 9 | In full | join result 0; merged into `screens/battle_menu.cpp` |
| `822663E0` | BattleMenu page 2 | In full | own stats wait; dropped: screen 8 reads the leaderboard itself |
| `82266548` | BattleMenu page 3 | In full | TrueSkill wait; dropped: screen 8 reads the leaderboard itself |
| `82266658` | BattleMenu page 4 | In full | search wait; merged into `screens/battle_menu.cpp` |
| `82266750` | BattleMenu page 5 | In full | join wait, 10 s; merged into `screens/battle_menu.cpp` |
| `82266908` | BattleMenu transition or UI | In outline | UI only; merged into `screens/battle_menu.cpp` |
| `82266AC0` | BattleMenu transition or UI | In outline | UI only; merged into `screens/battle_menu.cpp` |
| `82266C80` | BattleMenu transition or UI | In outline | UI only; merged into `screens/battle_menu.cpp` |
| `82266E68` | BattleMenu transition or UI | In outline | UI only; merged into `screens/battle_menu.cpp` |
| `822670D0` | BattleMenu transition or UI | In outline | UI only; merged into `screens/battle_menu.cpp` |
| `82267210` | BattleMenu transition or UI | In outline | UI only; merged into `screens/battle_menu.cpp` |
| `82267470` | BattleMenu transition or UI | In outline | UI only; merged into `screens/battle_menu.cpp` |
| `82267540` | BattleMenu transition or UI | In outline | UI only; merged into `screens/battle_menu.cpp` |
| `82267738` | BattleMenu transition or UI | In outline | UI only; removed: never queued |
| `822677C0` | BattleMenu transition or UI | In outline | UI only; merged into `screens/battle_menu.cpp` |
| `82267820` | BattleMenu transition or UI | In outline | UI only; merged into `screens/battle_menu.cpp` |
| `822678D0` | BattleMenu transition or UI | In outline | UI only; merged into `screens/battle_menu.cpp` |
| `822679A0` | BattleMenu transition or UI | In outline | UI only; merged into `screens/battle_menu.cpp` |
| `82267A48` | Screen6::Update | In full | transitions; native, `screens/battle_menu.cpp` |
| `82267ADC` | Screen6::Update chunk | In full | chunk of the function above, split by the recompiler |
| `82267CD0` | Screen6::Start | In full | first page by 8281615C; native, `screens/battle_menu.cpp` |
| `82267EA0` | Screen6::DialogClosed | In full | message 38; native, `screens/battle_menu.cpp` |
| `822681D0` | BattleMenu page 0 | In full | match type; merged into `screens/battle_menu.cpp` |
| `82268410` | Type12Screen6::InitStates | In outline | set-up or take-down; ported |
| `82268720` | Screen6::Draw | In full | pages; dialogs of 8, 10 to 12; native, `screens/battle_menu.cpp` |
| `822688A8` | Type12Screen7::OpenMovie | In outline | set-up or take-down; ported |
| `822688B8` | Screen7::OnYes | In full | message 39; lifted |
| `822688C8` | Screen7::OnNo | In full | message 40; lifted |
| `822688D8` | Screen7::Resumed | In full | message 44; lifted |
| `82268928` | Lobby page 11 | In full | starts the search; merged into `screens/search.cpp` |
| `82268A78` | Lobby page 12 | In full | creates the session; merged into `screens/search.cpp` |
| `82268D18` | Type12Screen7::Create | In outline | set-up or take-down; ported |
| `82268EC8` | Type12Screen7::Destroy | In outline | set-up or take-down; ported |
| `82268F70` | Type12Screen7::WaitForMovie | In outline | set-up or take-down; ported |
| `82268FC8` | Screen7::Open | In full | message 13; lifted |
| `82269018` | Battle::SetUpRace | In full | two racers, 2n+3 stages; native, `multiplayer/race/start.cpp` |
| `822692D8` | Lobby page 2 | In full | change rules; merged into `screens/lobby.cpp` |
| `82269710` | Screen7::Unload | In full | message 27; lifted |
| `82269750` | Screen7::Unloaded | In full | screen 1 or 6; lifted |
| `822697D8` | Type12Screen7::Leave | In outline | set-up or take-down; ported |
| `82269898` | Screen7 movie and data reset | In outline | UI; lifted |
| `82269988` | Lobby page 0 | In full | search criteria; merged into `screens/search.cpp` |
| `82269DD0` | Lobby page 1 | In full | create settings; merged into `screens/search.cpp` |
| `8226A210` | Lobby page 3 | In full | result list; merged into `screens/search.cpp` |
| `8226A500` | Lobby page 7 | In full | own stats wait; merged into `screens/search.cpp` |
| `8226A660` | Lobby page 8 | In full | search wait; merged into `screens/search.cpp` |
| `8226A778` | Lobby page 10 | In full | join wait, 10 s; merged into `screens/search.cpp` |
| `8226A940` | Lobby page 9 | In full | create wait, 10 s; merged into `screens/search.cpp` |
| `8226AA48` | Lobby page 13 | In full | joins the picked result; merged into `screens/search.cpp` |
| `8226AB48` | Lobby page 18 | In full | starts the race; calls 82269018; merged into `screens/lobby.cpp` |
| `8226ABE0` | Lobby transition | In outline | UI only; lifted |
| `8226ACB0` | Lobby transition | In outline | UI only; lifted |
| `8226ADB0` | Lobby transition | In outline | UI only; lifted |
| `8226AE88` | Lobby transition | In outline | UI only; lifted |
| `8226AF50` | Lobby transition | In outline | UI only; lifted |
| `8226AFD8` | Lobby transition | In outline | UI only; lifted |
| `8226B120` | Lobby transition | In outline | UI only; lifted |
| `8226B1A8` | Lobby transition | In outline | UI only; lifted |
| `8226B2F0` | Lobby transition | In outline | UI only; lifted |
| `8226B4D0` | Lobby transition | In outline | UI only; lifted |
| `8226B620` | Lobby transition | In outline | UI only; lifted |
| `8226B780` | Lobby transition | In outline | UI only; lifted |
| `8226B830` | Lobby list rows | In outline | UI; lifted |
| `8226B940` | Lobby result detail | In outline | UI, reads the result's fields; lifted |
| `8226BBB8` | Lobby rules shown | In outline | UI; lifted |
| `8226BCB8` | Lobby player panel, own side | In outline | UI; lifted |
| `8226C230` | Lobby option texts | In outline | UI; lifted |
| `8226C3B0` | Lobby option texts | In outline | UI; lifted |
| `8226C500` | Lobby help, host | In outline | UI; lifted |
| `8226C618` | Lobby help, guest | In outline | UI; lifted |
| `8226C6E0` | Lobby help | In outline | UI; lifted |
| `8226C798` | Lobby help | In outline | UI; lifted |
| `8226C898` | Lobby transition | In outline | UI only; lifted |
| `8226C9E0` | Lobby transition | In outline | UI only; lifted |
| `8226CB40` | Screen7::Start | In full | picks the first page; lifted |
| `8226D0A0` | Screen7::DialogClosed | In full | message 38; lifted |
| `8226D134` | Screen7::DialogClosed chunk | In full | to the result list; chunk of the function above, split by the recompiler |
| `8226D64C` | Screen7::DialogClosed chunk | In outline | not decompiled apart; chunk of the function above, split by the recompiler |
| `8226D7B0` | Lobby transition | In outline | UI only; lifted |
| `8226DAD8` | Lobby transition | In outline | UI only; lifted |
| `8226DC18` | Lobby transition | In outline | UI only; lifted |
| `8226DDA0` | Lobby transition | In outline | UI only; lifted |
| `8226E000` | Lobby transition | In outline | UI only; lifted |
| `8226E1C8` | Lobby transition | In outline | UI only; lifted |
| `8226E3C0` | Lobby transition | In outline | UI only; lifted |
| `8226E4D8` | Lobby transition | In outline | UI only; lifted |
| `8226E620` | Lobby transition | In outline | UI only; lifted |
| `8226E8B8` | Lobby transition | In outline | UI only; lifted |
| `8226EA88` | Lobby transition | In outline | UI only; lifted |
| `8226EB40` | Type12Screen7::InitStates | In outline | set-up or take-down; ported |
| `8226EEC8` | Lobby player panel, other side | In outline | UI; lifted |
| `8226F470` | Lobby page 5 | In full | guest lobby; merged into `screens/lobby.cpp` |
| `8226F708` | Lobby page 4 | In full | host lobby; merged into `screens/lobby.cpp` |
| `8226FE68` | Lobby page 6 | In full | guest ready and waiting; merged into `screens/lobby.cpp` |
| `82270118` | Lobby transition 23 | In full | opponent joined; lifted |
| `82270200` | Lobby transition 24 | In full | opponent left; lifted |
| `822702C0` | Screen7::Draw | In full | send queue, then the page; native, `screens/lobby.cpp` |
| `82270328` | Screen7::Draw chunk | In full | dialogs 14 to 17, 19; chunk of the function above, split by the recompiler |
| `82270528` | Screen7::Update | In full | transitions 0 to 28; lifted |
| `822705C4` | Screen7::Update chunk | In full | transition 0; chunk of the function above, split by the recompiler |
| `82270790` | Option next | In full | no wrap; merged into `screens/lobby.cpp` |
| `822707A8` | Option previous | In full | no wrap; merged into `screens/lobby.cpp` |
| `822707C0` | Match points string | In full | 416 + n; lifted |
| `822707C8` | Course string | In full | 6: random or undefined; lifted |
| `82270828` | Private string | In full | Lifted |
| `82270848` | Lobby cursor | In outline | UI; lifted |
| `822708C0` | Lobby cursor | In outline | UI; lifted |
| `82270A20` | Lobby node | In outline | UI; lifted |
| `82270A80` | Lobby panel hide | In outline | UI; lifted |
| `82270B28` | Lobby panel | In outline | UI; lifted |
| `82270BF8` | Lobby panel | In outline | UI; lifted |
| `82270CC8` | Lobby panel | In outline | UI; lifted |
| `82270DC0` | Host menu texts | In outline | UI; lifted |
| `82270F40` | Guest menu texts | In outline | UI; lifted |
| `822710C0` | SendCar1 | In full | packet 13; dropped: ours sends through `session.h` |
| `822712B8` | SendCar2 | In full | packet 14; dropped: ours sends through `session.h` |
| `82271460` | SendCar3 | In full | packet 15; dropped: ours sends through `session.h` |
| `82271630` | SendCourse | In full | packet 24; dropped: ours sends through `session.h` |
| `82271718` | SendRules | In full | packet 25; dropped: ours sends through `session.h` |
| `822717D0` | SendHeadset | In full | packet 23; dropped: ours sends through `session.h` |
| `822718C0` | SendQueue::Tick | In full | dropped: ours sends through `session.h` |
| `82276E40` | Dialog11::OpenMovie | In full | movie 41; ported |
| `82276E50` | Dialog10::Dismiss | In full | message 37; lifted |
| `82276E60` | Type12Dialog11::Create | In outline | set-up or take-down; ported |
| `82276F40` | Type12Dialog11::Destroy | In outline | set-up or take-down; ported |
| `82276FC0` | Type12Dialog11::WaitForMovie | In outline | set-up or take-down; ported |
| `82277018` | Dialog11::Open | In full | message 17; lifted |
| `82277068` | Dialog11 chunk | In full | Ported |
| `82277078` | Dialog11::Unload | In full | Lifted |
| `822770B8` | Type12Dialog11::Leave | In outline | set-up or take-down; ported |
| `82277178` | Dialog11 page | In full | the question; merged into `screens/dialogs.cpp` |
| `82277340` | Dialog11 closed page | In full | posts 38; merged into `screens/dialogs.cpp` |
| `822773E8` | Dialog11 opening | In full | fills in the result's fields; lifted |
| `82277780` | Dialog11 transition | In outline | UI; lifted |
| `82277830` | Dialog11 transition | In outline | UI; lifted |
| `822778C0` | Dialog11::Closing | In full | for Interrupt; lifted |
| `82277928` | Dialog11::Draw | In full | native, `screens/dialogs.cpp` |
| `82277948` | Dialog11 chunk | In full | chunk of the function above, split by the recompiler |
| `82277950` | Dialog11::Update | In full | Lifted |
| `82277A58` | Dialog11::Start | In full | Lifted |
| `82277B18` | Type12Dialog11::InitStates | In outline | set-up or take-down; ported |
| `822785E0` | ModeType12::Interrupt | In full | +32 slot 0; native, `network_mode/` |
| `822788D8` | ModeType12::ForceExit | In full | +32 slot 1; ported |
| `82278B98` | ModeType12::Resume | In full | +32 slot 2; ported |
| `8227DEC0` | Dialog13::OpenMovie | In full | movie 16; ported |
| `8227DED0` | Dialog13::Create | In full | Ported |
| `8227DFB0` | Type12Dialog13::Destroy | In outline | set-up or take-down; ported |
| `8227E030` | Type12Dialog13::WaitForMovie | In outline | set-up or take-down; ported |
| `8227E088` | Dialog13::Open | In full | message 19; lifted |
| `8227E0D8` | Dialog13::Unload | In full | Lifted |
| `8227E118` | Type12Dialog13::Leave | In outline | set-up or take-down; ported |
| `8227E1D8` | Dialog13::Dismiss | In full | 40 for text 0, else 41; lifted |
| `8227E248` | Dialog13 page | In full | the choice; lifted |
| `8227E448` | Dialog13 closed page | In full | posts 38; lifted |
| `8227E4F0` | Dialog13 opening | In full | texts by id; lifted |
| `8227E688` | Dialog13 transition | In outline | UI; lifted |
| `8227E738` | Dialog13 transition | In outline | UI; lifted |
| `8227E7C8` | Dialog13::Closing | In full | for Interrupt; lifted |
| `8227E830` | Dialog13::Draw | In full | Lifted |
| `8227E850` | Dialog13 chunk | In full | chunk of the function above, split by the recompiler |
| `8227E858` | Dialog13::Update | In full | Lifted |
| `8227E970` | Dialog13::Start | In full | Lifted |
| `8227EA50` | Type12Dialog13::InitStates | In outline | set-up or take-down; ported |
| `8227ECE8` | Type12Dialog12::OpenMovie | In outline | set-up or take-down; ported |
| `8227ECF8` | Dialog12 page 3 | In full | dismissed: closes; lifted |
| `8227ED58` | Type12Dialog12::Create | In outline | set-up or take-down; ported |
| `8227EE40` | Type12Dialog12::Destroy | In outline | set-up or take-down; ported |
| `8227EEC0` | Type12Dialog12::WaitForMovie | In outline | set-up or take-down; ported |
| `8227EF18` | Dialog12::Open | In full | message 18; lifted |
| `8227EF68` | Dialog12::Unload | In full | Lifted |
| `8227EFA8` | Dialog12::DismissOk | In full | message 42, posts 39; lifted |
| `8227F038` | Type12Dialog12::Leave | In outline | set-up or take-down; ported |
| `8227F0F8` | Dialog12::Dismiss | In full | message 37, posts 41; lifted |
| `8227F150` | Dialog12 page | In full | OK button; lifted |
| `8227F238` | Dialog12 closed page | In full | posts 38; lifted |
| `8227F2E0` | Dialog12 opening | In full | texts by id; lifted |
| `8227F354` | Dialog12 opening chunk | In full | chunk of the function above, split by the recompiler |
| `8227F400` | Dialog12 transition | In outline | UI; lifted |
| `8227F480` | Dialog12::Closing | In full | for Interrupt; lifted |
| `8227F4E8` | Dialog12::Draw | In full | Lifted |
| `8227F514` | Dialog12 chunk | In full | chunk of the function above, split by the recompiler |
| `8227F518` | Dialog12::Update | In full | Lifted |
| `8227F618` | Dialog12::Start | In full | Lifted |
| `8227F6C8` | Type12Dialog12::InitStates | In outline | set-up or take-down; ported |
| `8227F9D8` | Leaderboard::SetView | In full | course and other car to view; lifted |
| `8227FA08` | Leaderboard::SetView chunk | In full | the switch; chunk of the function above, split by the recompiler |
| `8227FB08` | NetTaCourse::OnYes | In full | assist on; lifted |
| `8227FB78` | NetTaCourse::OnNo | In full | assist off; lifted |
| `8227FBE8` | NetTaCourse::OnCancel | In full | page 0; lifted |
| `8227FC08` | NetTaCourse::DialogClosed | In full | Lifted |
| `8227FC70` | NetTaCourse::OpenMovie | In outline | set-up or take-down; ported |
| `8227FC80` | NetTaCourse time zone step | In full | LB, RB; lifted |
| `8227FD40` | NetTaCourse::Create | In outline | set-up or take-down; ported |
| `8227FE70` | NetTaCourse::Destroy | In outline | set-up or take-down; ported |
| `8227FF10` | NetTaCourse::WaitForMovie | In outline | set-up or take-down; ported |
| `8227FFC8` | NetTaCourse::Open | In full | message 11; lifted |
| `82280058` | NetTaCourse::Unload | In full | message 25; lifted |
| `822800C0` | NetTaCourse::Unloaded | In full | stores the choices; race or screen 3; lifted |
| `82280154` | NetTaCourse::Unloaded chunk | In full | course 0; chunk of the function above, split by the recompiler |
| `82280218` | NetTaCourse::Leave | In outline | set-up or take-down; ported |
| `822802C8` | NetTaCourse page 0 | In full | the pick; lifted |
| `82280518` | NetTaCourse page 3 | In full | posts 25; lifted |
| `82280568` | NetTaCourse fade out | In outline | UI; lifted |
| `82280618` | NetTaCourse transition | In outline | UI; lifted |
| `822806B8` | NetTaCourse list | In outline | UI; lifted |
| `82280798` | NetTaCourse list | In outline | UI; lifted |
| `82280840` | NetTaCourse course detail | In outline | UI; lifted |
| `82280AD8` | NetTaCourse other car text | In outline | UI; lifted |
| `82280B48` | NetTaCourse time zone text | In outline | UI; lifted |
| `82280BC8` | NetTaCourse cursor | In outline | UI; lifted |
| `82280C68` | NetTaCourse::Draw | In full | also the Live pump 82293460; lifted |
| `82280CF0` | NetTaCourse set-up | In outline | UI; lifted |
| `82281068` | NetTaCourse intro | In outline | UI; lifted |
| `822812E0` | NetTaCourse other car change | In outline | UI; lifted |
| `82281358` | NetTaCourse time zone change | In outline | UI; lifted |
| `822813D0` | NetTaCourse cursor move | In outline | UI; lifted |
| `82281648` | NetTaCourse::Update | In full | transitions; lifted |
| `82281800` | NetTaCourse::Start | In full | Lifted |
| `82281858` | NetTaCourse::InitStates | In outline | set-up or take-down; ported |
| `82282098` | NetRanking::OpenMovie | In outline | set-up or take-down; ported |
| `822820A8` | NetRanking::OnYes | In full | message 39; lifted |
| `822820F8` | NetRanking::OnNo | In full | message 40; lifted |
| `82282138` | NetRanking page 2 | In full | idle; lifted |
| `82282150` | Ranking time split | In full | cap 59'59"999; lifted |
| `822821D8` | NetRanking counts | In full | rows, total, own rank; lifted |
| `822822C0` | NetRanking list window | In full | Lifted |
| `82282358` | NetRanking::Create | In outline | set-up or take-down; ported |
| `82282508` | NetRanking::Destroy | In outline | set-up or take-down; ported |
| `822825C0` | NetRanking::WaitForMovie | In outline | set-up or take-down; ported |
| `82282630` | NetRanking::Open | In full | message 10; own XUID (82291520); lifted |
| `822826E8` | NetRanking::Interrupted | In full | message 43; lifted |
| `82282788` | NetRanking::Unload | In full | message 24; lifted |
| `822827F0` | NetRanking::Unloaded | In full | screen 3; lifted |
| `82282848` | NetRanking::Leave | In outline | set-up or take-down; ported |
| `822828F8` | NetRanking page 6 | In full | read wait; lifted |
| `82282B78` | NetRanking page 3 | In full | posts 24; lifted |
| `82282BC8` | NetRanking read start | In full | rank or around the player; lifted |
| `82282CF8` | NetRanking page 7 | In full | download wait; lifted |
| `82282DE8` | NetRanking transition or UI | In outline | UI only; lifted |
| `82282F10` | NetRanking transition or UI | In outline | UI only; lifted |
| `82282F98` | NetRanking transition or UI | In outline | UI only; lifted |
| `82283048` | NetRanking transition or UI | In outline | UI only; lifted |
| `822830D8` | NetRanking set-up | In outline | UI; lifted |
| `82283468` | NetRanking transition or UI | In outline | UI only; lifted |
| `82283630` | NetRanking rows | In outline | UI; lifted |
| `822838B8` | NetRanking own row | In outline | UI; lifted |
| `82283B08` | NetRanking transition or UI | In outline | UI only; lifted |
| `82283BB0` | NetRanking transition or UI | In outline | UI only; chunk of the function above, split by the recompiler |
| `82284108` | NetRanking transition or UI | In outline | UI only; lifted |
| `822841B8` | NetRanking transition or UI | In outline | UI only; lifted |
| `82284258` | NetRanking transition or UI | In outline | UI only; lifted |
| `822843B8` | NetRanking transition or UI | In outline | UI only; lifted |
| `82284668` | NetRanking transition or UI | In outline | UI only; lifted |
| `82284700` | NetRanking transition or UI | In outline | UI only; lifted |
| `82284790` | NetRanking transition or UI | In outline | UI only; lifted |
| `822849A0` | NetRanking transition or UI | In outline | UI only; lifted |
| `82284CB8` | NetRanking transition or UI | In outline | UI only; lifted |
| `82284E10` | NetRanking transition or UI | In outline | UI only; lifted |
| `82284F18` | NetRanking transition or UI | In outline | UI only; lifted |
| `822850B0` | NetRanking transition or UI | In outline | UI only; lifted |
| `822851A8` | NetRanking transition or UI | In outline | UI only; lifted |
| `822852D8` | NetRanking transition or UI | In outline | UI only; lifted |
| `82285348` | NetRanking transition or UI | In outline | UI only; lifted |
| `822853E8` | NetRanking transition or UI | In outline | UI only; lifted |
| `82285490` | NetRanking::Start | In full | rereads after a replay; lifted |
| `82285630` | NetRanking::DialogClosed | In full | Lifted |
| `822858D8` | NetRanking::Resumed | In full | message 44; lifted |
| `822859E8` | NetRanking page 0 | In full | course pick; lifted |
| `82285B98` | NetRanking page 13 | In full | retry from the top, 30 ticks; lifted |
| `82285C90` | NetRanking page 8 | In full | is there a replay; lifted |
| `82285DC8` | NetRanking page 9 | In full | the answer; lifted |
| `82285F58` | NetRanking page 10 | In full | download; lifted |
| `822860D8` | NetRanking page 4 | In full | the list; lifted |
| `82286640` | NetRanking page 12 | In full | reopen after a replay; lifted |
| `822866C8` | NetRanking transition or UI | In outline | UI only; lifted |
| `822868B0` | NetRanking transition or UI | In outline | UI only; lifted |
| `82286A88` | NetRanking transition or UI | In outline | UI only; lifted |
| `82286D00` | NetRanking transition or UI | In outline | UI only; lifted |
| `82286E08` | NetRanking transition or UI | In outline | UI only; lifted |
| `82286FF0` | NetRanking::Update | In full | transitions 0 to 15; lifted |
| `82287220` | NetRanking page 11 | In full | plays the replay; lifted |
| `822872A8` | NetRanking::Draw | In full | 14 pages; the Live pump; lifted |
| `822873A0` | NetRanking::InitStates | In outline | set-up or take-down; ported |
| `82287CD0` | Type12Dialog10::OpenMovie | In outline | set-up or take-down; ported |
| `82287CE0` | Dialog10 page 0 | In full | waits for the dismissal; lifted |
| `82287D70` | Dialog10 page 2 | In full | closing; lifted |
| `82287DD8` | Type12Dialog10::Create | In outline | set-up or take-down; ported |
| `82287EC0` | Type12Dialog10::Destroy | In outline | set-up or take-down; ported |
| `82287F40` | Type12Dialog10::WaitForMovie | In outline | set-up or take-down; ported |
| `82287F98` | Dialog10::Open | In full | message 16; lifted |
| `82287FE8` | Dialog10::Unload | In full | Lifted |
| `82288028` | Type12Dialog10::Leave | In outline | set-up or take-down; ported |
| `822880E8` | Dialog10 helper | In full | Lifted |
| `82288138` | Dialog10 closed page | In full | posts 38; lifted |
| `822881E0` | Dialog10 opening | In full | text by id; lifted |
| `82288258` | Dialog10 opening chunk | In full | chunk of the function above, split by the recompiler |
| `822882E0` | Dialog10 transition | In outline | UI; lifted |
| `82288378` | Dialog10 transition | In outline | UI; lifted |
| `82288408` | Dialog10::Draw | In full | Lifted |
| `82288434` | Dialog10 chunk | In full | chunk of the function above, split by the recompiler |
| `82288438` | Dialog10::Update | In full | Lifted |
| `82288550` | Dialog10::Start | In full | Lifted |
| `82288600` | Type12Dialog10::InitStates | In outline | set-up or take-down; ported |
| `82291060` | SystemPrompt::Show | In full | Lifted |
| `822910B0` | SystemPrompt::Next | In full | -1 closes; lifted |
| `822910F0` | SystemPrompt::Update | In full | Lifted |
| `82291478` | Session own car word | In full | +220, from C7288 once; lifted |
| `822914A8` | Leaderboard::Rank | In full | 0-based; ported |
| `82291520` | Session own XUID and name | In full | Lifted |
| `822915C0` | Session::Init | In full | Ported |
| `82291670` | Session::Release | In full | Ported |
| `82291760` | TaSession after car select | In full | Lifted |
| `822917B8` | TaSession step 0 | In full | XSessionCreate; lifted |
| `82291858` | TaSession step 1 | In full | join; lifted |
| `82291920` | TaSession step 2 | In full | start; lifted |
| `822919A0` | TaSession step 6 | In full | end; lifted |
| `82291A40` | TaSession step 7 | In full | leave; lifted |
| `82291AD0` | TaSession step 8 | In full | delete; lifted |
| `82291B50` | TaSession read wait | In full | state 4112; own row index at +184; lifted |
| `82292020` | TaSession read result | In full | sets +180 and +208; prints debug text; lifted |
| `82292338` | Replay::Downloaded | In full | total size check; lifted |
| `822923B8` | Overlapped::Done | In full | Lifted |
| `822923D8` | Replay::Find | In full | 4-byte download; lifted |
| `82292518` | Replay::Download | In full | Lifted |
| `82292648` | Leaderboard::SetUpSpec | In full | Ported |
| `822926B8` | Session::Make | In full | Ported |
| `82292710` | Session::Free | In full | Ported |
| `82292768` | Leaderboard::ShowCard | In full | Lifted |
| `822927B0` | Network::SetLiveState | In full | 4109, 4111, 4112; ported |
| `82292828` | TaSession debug text | In full | also runs 82292020 in 4112; lifted |
| `82292938` | TaSession state 0 | In full | Lifted |
| `822929E8` | TaSession state 4110 | In full | Lifted |
| `82292A48` | TaSession step 3 | In full | XUserReadStats; lifted |
| `82292B28` | TaSession step 4 | In full | stats write; lifted |
| `82292CC0` | Leaderboard::Read | In full | Ported |
| `82292DB8` | TaSession step 9 | In full | reread; lifted |
| `82292E98` | TaSession steps up | In full | 0 to 5; lifted |
| `82292FB0` | TaSession state 4111 | In full | Lifted |
| `82293028` | Replay::Upload | In full | step 10; lifted |
| `82293190` | TaSession steps down | In full | 6 to 11; lifted |
| `82293288` | TaSession state 4109 | In full | Lifted |
| `82293358` | TaSession::Tick | In full | Lifted |
| `82293460` | TaSession pump | In full | every frame, screens 1, 3, 4, 5 and the race; ported |

## 7. Corrections to existing docs

- `docs/functions/network-mode.md`: message 39 is Yes, OK or the first item and 40 is No or the second. Rows naming handlers `OnNo` for 39 and `OnYes` for 40 have it reversed (`NetModeSelect::`, `PanelScreen::`).
- `docs/functions/mode-tick.md`, `SignInWatch::CheckIdle`: reason 2 (`[0x82816118]` = 1) is an accepted invite, not a lost Live connection: handler `8209E860` clears it, sets `[0x8281611C]` = 1 and the next state joins the invite's session.
- `[0x8281611C]` = 1 therefore means "arrived by invite". Coming back from the race it is 0, and the mode opens the result screen 9.
- `docs/functions/system-services.md` and `lifted.md`: `8214AA70`, `8214AB48`, `8214D7A0` are not System Link; they are the Live battle's peer-to-peer sends and receives. `8214AA70` is the datagram send, `8214AB48` the stream send.
- `[0x826C7878]` is a pointer to an error text, tested for 0.
- `docs/functions/race-loading.md`, `82293358`: not a system request; it is the time attack's Live state machine (`C6AA8` 4109 to 4113), and `82292828` only prints its debug text.
- The dialogs' purposes: 10 wait box, 11 join confirmation, 12 message, 13 two-choice (unnamed today).
- `NetTaCourse`'s data +20 is shift assist.

## 8. Open questions and risks

- `82148D00` and `8214ED30` (how search terms become a query, how a join gets to 4096) are the session area's; not read here beyond their callers.
- The meaning of error 0x80159002 in `82292E98` (treated as "carry on") wasn't looked up.
- Who sets sign-in reasons 3 and 6 wasn't found. How the next mode is chosen after ForceExit for an invite wasn't read.
- Session +216 and +220: +220 goes out with property 0x1000000B, called the maker here from the ranking's columns. The battle's 0x10000002 turned out to be the region, so this may be one too. Not checked.
- Time zone order (probably night, midnight, daybreak) wasn't checked.
- Openers for dialog 12 texts 7, 9 and 13 and dialog 13 text 8 weren't found.
- Packets 23's bytes +4 to +8 are uninitialized stack in the original. Send zeros.
- The 10-second limits cover the whole join, including hole punching or a relay if the port adds one.
- The 13 to 15 blocks are copied straight into a car. A native receiver must check sizes, the car id and part indexes before use; the original checks nothing here.
- `rand() % 6` for a random course is picked by the host each time 24 is sent, so a rules change re-rolls it.
- The race's stage count and racer order depend on both sides having the same `C7280`; packet 25 goes out only on a rules change. On a join the guest gets rule and course from the handshake that `8214B870` handles (seen writing both words; the packet is the session area's).
