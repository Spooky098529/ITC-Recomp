# Multiplayer

Online 1v1 races, ranked or just for fun.

## For players

1. Run `itcconfig` and open the **Multiplayer** tab.
2. Enter the server's address and a player name. The flag is optional.
3. Turn mods off.
4. Press **Save config and launch**, then pick **Multiplayer** in the main menu.

You and your opponent need to be on the same server.

Quitting a ranked race counts as a loss.

Your name and points are tied to `multiplayer.key`, a file the game makes in its folder. Back it up and
don't share it.

## For hosts

The server is a single Linux program, `itc-server` (x86-64 or ARM64). On Windows, use WSL.

1. Open UDP port 21006 in your firewall, and forward it if you're behind a router.
2. Run `./itc-server`.
3. Give players your IP address or domain name.

If the server and the game are different versions, they may refuse to connect. Update both.

### Commands

Type these in the server's window:

| Command | What it does |
|---|---|
| `list` | Shows who's online |
| `ban NAME`, `unban NAME` | Bans a player by key and IP address, or lets them back in |
| `bans` | Shows who's banned |
| `top` | Shows the top 20 |
| `matches`, `matches NAME` | Shows the last 20 ranked matches, or one player's |
| `undo NUMBER` | Cancels a ranked match and takes its points back |

If the server runs in the background, use `./itc-server list --data=FOLDER` with its data folder.

### Options

| Option | Default | What it does |
|---|---|---|
| `--port=` | `21006` | UDP port. Players add it to the address: `example.com:5000` |
| `--data=` | `itc-server-data` | Where names, bans and the leaderboard are saved |
| `--players=` | `1000` | Most players at once |
| `--log=` | `info` | `error`, `info` or `debug`. `debug` logs IP addresses |

To back up the server, stop it and copy the data folder.

### Running it as a service

Put the program in `/opt/itc-server` and save this as `/etc/systemd/system/itc-server.service`:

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

Start it with `sudo systemctl enable --now itc-server`. For commands, use `sudo` and
`--data=/var/lib/itc-server`.

### Building it

Needs CMake, Ninja and clang.

```sh
git submodule update --init itc_recomp/thirdparty/Monocypher
B=itc_recomp/out/build/server
cmake -S itc_recomp/server -B $B -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
cmake --build $B --target itc-server
```
