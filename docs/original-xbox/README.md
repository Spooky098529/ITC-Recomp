# Import Tuner Challenge for the original Xbox

A version of the port for the first Xbox (2001), separate from the
[PC version](../../README.md): its own program, graphics, sound and converted game files, and its own
limitations and bugs. **Experimental:** it has been played on one console.

Very early WIP, first release [here](https://github.com/Spooky098529/ITC-Recomp/releases/tag/xbox-poc)

## What you need

- An Xbox that can run homebrew. The standard 64 MB of memory is enough.
- Your own copy of the American release of the game (Xbox 360), extracted from a backup: a folder with
  `DATA` in it.
- A Windows or Linux PC to convert it. The result is about 2 GB, and the original's files don't run on
  the Xbox as they are.

## Install

1. Extract everything in the release's zip, `itc-xbox-<version>.zip`, beside the game's `DATA` folder.
2. Run `build_itc_xbox.exe` on Windows, or `./build_itc_xbox` in a terminal on Linux. It takes a few
   minutes at most on a recent PC.
3. The result is in the folder `xboxresult`: `itc.iso`, a disc image. For the files themselves, to copy to
   the Xbox's hard disk, run it with `--loose` and copy `xboxresult/loose`.

The first time it runs, the game copies files to the Xbox's hard disk. Let it finish: if it's
interrupted, it starts over.

`build_itc_xbox --help` lists every option. The most useful ones:

| Option | What |
|---|---|
| `--hud-scale`, `--ui-scale`, `--logo-scale` | The size of the race HUD's, the menus' and the rivals' logos' pictures: smaller takes less memory |
| `--traffic-level`, `--opponent-level`, `--opponent-body-level`, `--garage-level` | How simplified the cars are |
| `--screen-16` | A 16-bit screen, which takes less memory |
| `--720p` | 1280x720, for consoles with more memory and development kits. Slower, and not tried on a console |

## Picture

- 640x480 at 30 frames a second. It drops, to about 25 at worst in the last drives, when many cars
  are close.
- Widescreen or 4:3, as set in the Xbox's dashboard. In widescreen the TV has to stretch the picture.

## Saves

The career and replays are saved on the Xbox's hard disk, and are listed in the dashboard's memory screen.
Saves from the Xbox 360 or the PC version haven't been tried.

## Limitations

**Missing effects:**

- Skid marks, sparks and tire smoke. The tires' physics are the same.
- The rear-view mirror.
- The color filter and the glow over the picture.
- Street lamps' light on the road and walls: they light only the cars.
- The movies, and the roadworks (cones and barriers).

**Simpler than the original's:** the red trails and the exhaust's smoke (neither in split screen), the
motion blur, the cars' shadows and reflections (traffic has no reflections), most textures, and all cars
but the one you race in. Less of the course is loaded at once, so buildings can appear in the distance.

There are no mods, and none of the PC version's settings.

## Known bugs

- **Crashes.** No crash that's known is left, but it has been tested on one console only, and mostly in
  races, so expect some. Save often. In xemu 0.8.141 some builds crash by a fault of xemu's own.
- **A frozen picture**, with no message, when a file can't be read.
- Cars can look doubled in the motion blur, and some parts of a few cars aren't drawn.

If the game stops, holding both triggers, Back and Start for half a second usually restarts the Xbox.

**Little or not tested on a console:** split screen, more than one controller, loading a saved replay,
720p and PAL consoles.

A release writes no log. To report a bug, say what you were doing, which car and course, and what
you saw.
