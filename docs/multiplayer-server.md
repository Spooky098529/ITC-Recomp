# Hosting a multiplayer server

`itc-server` is the program players connect to for multiplayer: it lists the open matches, runs
the lobby, passes the race between the two players and keeps the leaderboard of ranked matches. Anyone
can run one. It needs none of the game's files, and there's no account and no database to set up.

The server runs on Linux only. Players on Windows can join it like any others. To host on
Windows, run it in WSL.

## What it needs

- A PC or a rented server that stays on, with Linux (x86-64 or ARM64). Any will do: it uses
  almost no CPU when nobody plays, and little when they do.
- About 80 kbit/s each way for each match being raced.
- One UDP port that players can reach: **21006**, unless you choose another.

At home, forward that UDP port on your router to the PC, and allow it in the PC's firewall. On a
rented server, allow it in the provider's firewall too. Only the server needs this: players don't
open anything. It uses IPv4 only.

## Running it

```sh
./itc-server
```

It says that it's listening, then logs who comes, plays and goes. Ctrl+C stops it; so
does closing its terminal. Races being driven when it stops end without a result.

Players put your address in the game's settings, `multiplayer_server` in `itc.toml`: a name or an
IPv4 address, with `:port` after it if you changed the port. Two players meet only if they use the
same server.

| Option | Usual | What |
|---|---|---|
| `--port=` | `21006` | The UDP port |
| `--data=` | `itc-server-data` | The folder for what it keeps: `names.txt`, `bans.txt`, `ranks.db`. Made if it's missing |
| `--players=` | `1000` | The most players at once |
| `--log=` | `info` | `error` for trouble only, `debug` for everything, players' IP addresses included |
| `--fake_delay=`, `--fake_jitter=`, `--fake_loss=` | `0` | Makes the connection bad on purpose, for testing: milliseconds late, up to this many more, percent lost. Each way |

`--help` lists them, `--version` says which version it is. The server and the game must speak the
same version of the protocol: after an update that changes it, update both.

## Commands

Type them where the server runs:

| Command | What |
|---|---|
| `list` | Who's online: name, player number, for how long, and what they're doing |
| `ban NAME` | Puts a player out at once and keeps them out |
| `unban NAME` | Lets them in again |
| `bans` | Who's banned |
| `top` | The leaderboard's first 20: rank, name, player number, points, and matches won of those played |
| `matches` | The last 20 ranked matches: number, time (UTC), the points each player earned, and who won |
| `matches NAME` | The same, for one player: by the name used at the time |
| `undo NUMBER` | Takes a ranked match back: both players' points, win and battle. The number is the one `matches` shows. Can't be undone itself |

From another login, or when it runs as a service, give the command to a second `itc-server` with
the same data folder, as the user the server runs as (or with `sudo`):

```sh
./itc-server list --data=itc-server-data
```

A ban is on the player's key and on their IP address, so neither a new name, a new key nor a new
address alone gets them back in. They aren't told: to them the server doesn't answer.

- Everyone else at that address is kept out too, and home addresses change now and then.
- Someone offline can be banned by any name they own here, but only by key: the server doesn't
  know their address. Someone playing from the server's own PC is banned by key only too.
- A banned player isn't on the leaderboard. Unbanned, they're back with their points.
- Banned during a ranked race, they lose it.

## With many players

Let the system hold more waiting packets, or some are lost whenever the server is held up for a moment:

```sh
sudo sysctl -w net.core.rmem_max=4194304
echo 'net.core.rmem_max = 4194304' | sudo tee /etc/sysctl.d/itc-server.conf   # keeps it after a restart
```

The server says at its start when it got much less than it asked for. A few matches don't need it.

## What it keeps

Three files in the data folder. Each server needs a folder of its own: a second one with the same
folder doesn't start.

| File | What |
|---|---|
| `names.txt` | Each player name used here, with the public half of the key of the player who used it first |
| `bans.txt` | Who's banned: the key, the IP address and the name |
| `ranks.db` | The leaderboard, and the ranked matches played |

None of them holds a password or anything secret. If one is damaged the server doesn't start, says so,
and leaves the file alone. Put a backup in its place, or move it away to start without it.

**Names.** Nobody else can use a name that's in the file.

- Back it up if you care who owns which name. Without it, names are free again.
- To free a name, stop the server, delete that name's line, and start it again.
- A player keeps the last 3 names they took. Taking a fourth frees the oldest for anyone.
- It holds 50,000 names. After that, new names are refused.

**The leaderboard.** An SQLite file. SQLite is built into the server: there's nothing to install, and
the commands above are all you need.

- It has each ranked player's key, name, points, wins and battles, and the last 100,000 matches.
- It holds 100,000 players. After that, the lowest one makes room for someone new, banned ones first.
- **To back it up**, stop the server and copy `ranks.db`. While the server runs, the newest matches can
  still be in `ranks.db-wal` beside it.
- **To start with an empty one**, stop the server and move `ranks.db` away, with `ranks.db-wal` and
  `ranks.db-shm` if they're there.
- If the server is killed, the last seconds' matches can be lost, nothing more. The same should go for a
  power cut, which wasn't tested.
- With a full disk it goes on, and keeps trying to write.
- A file from a newer server isn't opened: the server doesn't start, and leaves it alone.

## Privacy

Players see each other's names and cars, never each other's addresses. The server saves
no IP addresses but those of banned players, and its log has them only with `--log=debug`. The log goes to
the terminal: it's in a file only if you put it there. The leaderboard, with names, is there for every
player to see.

## As a service on Linux

To start it with the PC, put this in `/etc/systemd/system/itc-server.service`, with the program in
`/opt/itc-server`:

```ini
[Unit]
Description=Import Tuner Challenge multiplayer server
After=network.target

[Service]
ExecStart=/opt/itc-server/itc-server --data=/var/lib/itc-server
DynamicUser=yes
StateDirectory=itc-server
Restart=on-failure

[Install]
WantedBy=multi-user.target
```

Then `sudo systemctl enable --now itc-server`. `journalctl -u itc-server` shows its log.

## Building it

It's built apart from the game, with CMake, Ninja and clang. The only submodule it needs is
Monocypher. SQLite (public domain) is downloaded from sqlite.org at the first build and checked by its
hash. From the repo's root:

```sh
git submodule update --init itc_recomp/thirdparty/Monocypher
B=itc_recomp/out/build/server
cmake -S itc_recomp/server -B $B -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
cmake --build $B --target itc-server
```

Its tests: `itc_recomp/tools/server_tests.sh`. How it all works: [networking.md](networking.md), and
[ranked matches](networking/ranked.md).
