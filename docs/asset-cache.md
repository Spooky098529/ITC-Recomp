# The asset cache

`--asset_cache` (default `false`): the loader thread takes the archives'
assets (`BUILD.DAT`, `BUILD_CRS.DAT`) from a cache made ahead of time in
`cache/assets/` next to the executable, so it neither unpacks them
(`Ucl::Unpack`) nor untiles and byte swaps their textures, and the game thread doesn't convert
the cars' meshes. During play the
cache is only read.

## Making it

With `asset_cache = true` ("Cache assets" in itcconfig's Game options) and
no usable cache, `itc` makes it as it starts, before the game does: a small
window, "Building asset cache...", shows the progress, and the regular
start-up follows in the same process. The same happens when an update or
other game files make a cache unusable.

"Skip", or closing the window, starts the game without it; the next
launch goes on from where it stopped (`partial.bin` lists the assets done, so
ending the process loses at most the last 32 MB). A failure (no room, say) is
shown in a message box, what was made is deleted, and the game starts
without it.

The window (`src/app/progress_window.h`) is drawn by `itc` itself:

- Windows: plain Win32 (`progress_window_win.cpp`), with the themed controls
  taken from shell32's manifest, as `itc.exe` has none. It opens after SDL's
  video starts, which sets the process's dpi awareness.
- Linux: Qt 6 (`progress_window_qt.cpp`), in `itcprogress.so` next to `itc`,
  loaded only for this, so `itc` runs without Qt. Without either the cache
  isn't made, and a message box says so.

With `--asset_cache` on the renderer also makes every shader program at its
first frame (`SceneDraws::MakeAllPrograms`), and Direct3D 9 draws nothing once
with each (`Backend::WarmShaders`), so none is made in a race: on the XP test
PC making 10 shaders took 103 ms of one frame.

`itc --build_asset_cache=true` (add `--game_data_root` as for playing) makes
it with no window and exits; a finished one is made anew. Making it takes
7-14 s on a fast PC with an SSD, and the cache about 7.5 GB. Turning the
setting off leaves the files: delete `cache/assets/`.

Code: `itc_recomp/src/archive/asset_cache.cpp` (the files, making and
reading them), `src/hooks/archive_streaming.cpp` (the loader's lookup),
`ConvertXprFile` in `src/native/textures.cpp`.

## What's kept

| Data | In the cache |
|---|---|
| Textures in XPR files | Untiled, in the PC's byte order, every mip level |
| Car meshes (`BUILD.DAT`'s part files) | Unpacked, and beside them converted to our layout ("Converted car meshes") |
| Other vertices and indices | Unpacked only, big-endian as the archive has them |
| Headers, tables, everything else | Unpacked only |

Assets stored as they are in the archives are kept only if they hold an XPR
or a mesh that was converted. Of 24,370 table entries, 9,244 are kept.

## The files

`build.bin` and `build_crs.bin` hold the assets one after the other,
`meshes.bin` the converted car meshes, each asset's together;
`index.bin` has a header, then an offset, size and hash for each asset and the same
for its meshes, by asset id.
The index is written last, so an unfinished cache is never used. Every build
writes the same bytes, so one cache serves them all.

The whole cache is refused (logged, "asset cache: ... not used") when the
version (`kVersion`: raise it when the contents change), the index's hash, the
data files' sizes, or the archives it was made from (their tables and sizes)
don't match, or without `--native_memcpy` or `--give_back_xpr_data`. A single
asset that can't be read or whose hash is wrong comes from its archive, with
an error in the log.

## Loading from it

The game's request states are unchanged. A compressed request's archive read
is left out, and the asset is read from the cache straight into the
destination where `Ucl::Unpack` would have run. One stored as is is read from
the cache in place of the archive.

## Converted XPR files

`ConvertXprFile` converts an XPR's textures in place: each one's base level at
its base address, its mips one after the other from its mip address, with no
padding. 4444 stays 16-bit and is widened at upload. The magic word becomes
`XPRC`, which `XPR::Create` accepts and passes on, and `Upload` copies the
data as it is. The game's own texture layout can't be read from such a file.

A hash of each texture's contents replaces two words of its header (+20, 8
bytes; 0xFFFF0000 twice in all 33,703 of them, of which 4,457 are different):
equal textures share one on Direct3D 9 ([d3d9-backend.md](d3d9-backend.md), "Textures by their contents"). `XPR::Create` takes
it out and puts the words back.

Left as they are (converted at load, as without the cache): XPRs that aren't
textures only, have a format we don't draw, or have textures sharing memory;
56 of 1,484.

## Converted car meshes

`meshes.bin` (1.5 GB, 18,362 shapes) has the cars' shapes as `PartMeshFor`
(`draws/cars/cars.cpp`) would make them: vertices in `car.h`'s layout, strips
made triangle lists, 16-bit indices where they fit, and each material's index
count. Code: `draws/cars/cached_meshes.{h,cpp}`.

- A hash of each mesh is in its shape's first two vertex buffer headers (+20 of
  each; 0xFFFF0000 in all the files, and nothing reads it).
- The loader thread reads an asset's meshes after the asset, into memory: the
  last `--asset_cache_meshes_mb` (32) of them. The game thread finds one by the
  hash and hands it to the renderer without converting or copying it
  (`draws::MakeHeldMesh`). One that isn't in memory is converted as before.
- The hash goes on to the backend (`gpu::BufferDesc::contents`): Direct3D 9
  gives equal meshes the same buffers ([d3d9-backend.md](d3d9-backend.md),
  "Meshes by their contents"); the others ignore it.
- The file's stream types stand for the declaration (`ElementsByTypes`); a shape
  whose declaration in the game isn't that one is converted as before.
- Left out: the three skinned shapes, and the wheels (stream 1 of type 5, 1,222
  shapes): the game blends them in place to fit each car after they load, so
  the file's vertices aren't the ones drawn (they're
  converted as they load, as before).

`--scene_cars_check_cached` converts each mesh taken as well and logs whether it
differs.

## Measured (2026-12-21)

An attract race on a fast PC, 23 MB of assets loaded while racing, the loader
thread's time to read and unpack them:

| | Without | With |
|---|---|---|
| Linux, files in memory | 60 ms | 2 ms |
| Compat under Wine, files in memory | 68 ms | 2 ms |
| Linux, files from an SSD | 59 ms | 18 ms |

The cached files are about 2.5 times the size of the compressed ones, so a slow hard
drive takes longer to read them. Not measured on a slow PC or a hard drive.

Checked: every texture upload the same with and without it (9,800 distinct in
one race; `--xpr_convert_check` logs a hash an upload), the state digest the
same, and the frame at tick 1000 identical. Earlier frames can differ in the
wall's blinking lamps, whose phase varies from run to run. Menus, the garage
and a player's race haven't been checked.
