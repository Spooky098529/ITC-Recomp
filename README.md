# Import Tuner Challenge Porting Project

Native ports of *Import Tuner Challenge* (Xbox 360, 2006) to other systems. The project began as a static recompilation
made with [ReXGlue](https://github.com/rexglue/rexglue-sdk).

Uses AI assistance (Claude Code).

Platforms:

- Linux
- Windows
- [Original Xbox](docs/original-xbox/README.md)

## PC Features

- **Native renderers:** Vulkan, or Direct3D on Windows
- **Vulkan Enhanced:** an optional renderer with the game's own graphics plus
  FSR upscaling, ambient occlusion, dynamic lighting and per-object motion blur
- **Vulkan RT:** an optional ray tracing renderer
- **VR Support:** races from the cockpit in a VR headset via OpenXR
  (SteamVR, Monado), played with a gamepad (experimental)
- **Multiplayer:** online battles against another player, with ranked matches and a leaderboard, on
  servers anyone can run ([guide](docs/multiplayer.md))
- **Unlocked FPS:** races can run above 30 fps
- **Mods:** Game logic can be modified using a small SDK ([guide](docs/logic-mods.md)), and the game's files and textures replaced ([guide](docs/file-mods.md))
- **Broad hardware support:** PCs from around 2004 and up, and ARM Linux

## Requirements

You need your own copy of the game, extracted from a backup, and the zip for
your PC:

| Zip | System | CPU | Graphics |
|---|---|---|---|
| `linux-amd64` | Linux | 64-bit with SSE4.2 (most from 2009 on) | Vulkan 1.3 |
| `linux-arm64` | Linux on ARM | 64-bit ARM | Vulkan 1.3 |
| `win-amd64` | Windows 7 or newer | 64-bit with SSE4.2 | Vulkan 1.3 or Direct3D 11 |
| `win-amd64-compat` | Windows Vista or newer | 64-bit with SSE3 (Athlon II, Phenom II, Core 2) | Vulkan 1.3 or Direct3D 11 |
| `win-x86-xp` | Windows XP SP3 | SSE3 (Pentium 4 Prescott or newer) | Direct3D 9, shader model 3 (experimental) |

- **Vulkan 1.3** is recommended, with up-to-date drivers: GeForce GTX 750 Ti
  or GTX 900 series and newer, Radeon RX 400 series and newer, Intel Iris Xe
  or Arc, Steam Deck.
- **Direct3D 11** is for older GPUs on Windows, down to the GeForce 8 and
  Radeon HD 2000 series. Set `renderer = "d3d11"`. Vista needs SP2 with the
  Platform Update.
- **Vulkan RT** needs a fast GPU with ray tracing. It and Vulkan Enhanced
  aren't in the `compat` and `xp` zips.

## Install

1. Extract the game's files from your backup into a folder.
2. Download the latest zip for your system from
   [Releases](https://github.com/Spooky098529/ITC-Recomp/releases) (the table
   above) and extract its files into that folder, next to its `DATA` folder.
3. Run `./itc` on Linux, or `itc.exe` on Windows. The first time, the
   settings window opens; **Save config and launch** starts the game.

## Settings

The settings window opens the first time you start the game; run `itcconfig`
(`itcconfig.exe` on Windows) to open it again. Everything in it is also in
`itc.toml`, next to `itc`. [docs/config.md](docs/config.md) lists every
setting and the keyboard's keys.

In the Vulkan RT, Vulkan Enhanced and Vulkan VR renderers, F1 opens a renderer
settings window in-game.

## Known limitations

- Possible HFR bugs
- I have not extensively playtested the entire game

## Reporting problems

Set `log_level = "info"` in `itc.toml`, play, then open an
[issue](https://github.com/Spooky098529/ITC-Recomp/issues) describing what
you saw, and attach the newest file from the `logs` folder.

## Building and documentation

- [docs/building.md](docs/building.md): building from source.
- [docs/](docs/): how the port works, a page for each part; start with
  [docs/code-layout.md](docs/code-layout.md).
- [docs/known-issues.md](docs/known-issues.md): known issues.

## Credits

- [ReXGlue](https://github.com/rexglue/rexglue-sdk): the static recompilation
  this port began as
- [SBX-PC](https://github.com/ludusregard/SBX-PC): a companion project
  based on the Japanese version, used as a reference for file formats
  
Libraries:

- [FFmpeg](https://github.com/FFmpeg/FFmpeg): music and movies
- [SDL](https://github.com/libsdl-org/SDL): windows, input and sound
- [AMD FidelityFX](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK):
  FSR and other effects
- [Dear ImGui](https://github.com/ocornut/imgui): the in-game settings windows
- [OpenXR](https://github.com/KhronosGroup/OpenXR-SDK): VR
- [stb](https://github.com/nothings/stb),
  [xxHash](https://github.com/Cyan4973/xxHash),
  [SIMDe](https://github.com/simd-everywhere/simde) and
  [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers)
- [Monocypher](https://github.com/LoupVaillant/Monocypher): multiplayer's keys
- [SQLite](https://sqlite.org): the multiplayer server's leaderboard

*Import Tuner Challenge* was made by Genki. This is an unofficial fan project,
with no connection to its makers or publisher.
