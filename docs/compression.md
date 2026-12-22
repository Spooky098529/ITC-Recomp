# Texture compression: where stb_dxt could be used

`thirdparty/stb/stb_dxt.h` compresses RGBA pixels to BC1/BC3 (DXT1/DXT5), BC4
and BC5 on the CPU. It's used for one thing: a car's 1024x1024 decal sheet
(`src/car_models/sheet_compress.cpp`), 4 ms a sheet on the development PC where
the game's own encoder took 98.

This is a survey of 2026-12-22 of what else could use it. **Nothing else is
likely to reduce mid-race hitches noticeably.** It comes from reading the code
and from the textures in the asset cache's files; nothing was measured or tried.
Sizes are what goes to the GPU. Paths are under `itc_recomp/src/`.

## Candidates

| What | Size now → compressed | When | Verdict |
|---|---|---|---|
| License plates | about 352 → 89 KB a pair (BC3) | Mid-race, as cars load | Marginal |
| Menu portraits | 1.10 → 0.28 MB each (BC3) | Menus only | Memory only |
| Course skies | 5.3 → 0.7 MB (BC1) or 1.3 MB (BC3) a course | Race start | Probably bands |
| 4444 textures | 3.4 MB → about 0.9 MB in all (BC3) | Once | Small, soft alpha at risk |

### License plates

- Two 300x150 A8R8G8B8 textures a car, rivals and traffic: `MakePlate`
  (`car_models/plate.cpp`), called from `car_models/file_loaded.cpp` and
  `scene_loaders/file_loaded.cpp`. Composed on the loader thread, uploaded on
  the render thread. A log of the XP build under Wine had 14 in about 33 s.
- Compressing one would take about 0.2 ms on the development PC (scaled from
  the sheet's time).
- On the XP test PC most of the cost is probably making the texture (about
  0.7 ms), not its bytes, and compression doesn't change that.
- 150 isn't a multiple of 4: the D3D9 backend would decode it back to 8888
  (`gpu/d3d9/backend.cpp`, `small_bc`), so it would have to be padded to 152 and
  its texture coordinates adjusted.
- The characters' sharp edges may show artifacts.

### Menu portraits

- 90 images of 440x656, 8888 with alpha, one level (assets 22696 to 22785,
  `people000` and on). Shown by the location screen
  (`location_screen/pictures.cpp`), the hub's notices
  (`type2_screens/hub_images.cpp`) and today's event; the location screen queues
  several at once.
- They could be compressed ahead of time as the asset cache is built
  (`ConvertXprFile`, `native/textures.cpp`), so it would help only with
  `--asset_cache` (off by default). The fetch words' format, `Layout` and
  `TextureKey` must change with the pixels, and the cache's version be raised.
- They may show blocks.

### Course skies

- `gt_sky0` to `gt_sky3`: four 512x512 8888 with mips in each course file. The
  largest saving in a race, but they load at its start, and they're smooth, dark
  gradients (one set's channels reach only 58 of 255), which would probably band.
  Only with a comparison of the picture.

### 4444 textures

- 42 of them, all in asset 71, widened to 8888.

## Not worth it

- **The game's old encoder** (`texture_compression/`): not reached in normal
  play since the sheet uses stb_dxt. The one call to `XGCompressSurface` found is
  the lifted original of `Vinyl::Compress`, a fallback.
- **Blank decal sheets**: 16x16 already (`MakeSheet`, `car_models/car_model.cpp`).
- **Other UI images**: one of 576x928 (2 MB), the rest small; sharp edges suit
  block compression poorly.
- **The tuning screens' decal thumbnails** (`TextureFromTga`,
  `tuning_pages/decals.cpp`): garage only, and compressing would add work to the
  thread that updates the screen.
- **Movies**: change every frame.
- **Render targets**: written by the GPU.
- **Re-encoding at runtime**: none found. BC1 to BC3 stay compressed except where
  the size isn't a multiple of 4 (below). D3D9 always decodes BC5, but no texture
  in the cache's files uses it.

## Related, without an encoder

Six 1279x720 DXT1 images are decoded to 8888 on D3D9 and D3D11 because their
width isn't a multiple of 4: 3.5 MB each, not 0.44. Their blocks are whole, so
calling them 1280 wide would keep them compressed, with a tiny correction to the
texture coordinates. Where they're used isn't known.

## Not known

| Question | What would settle it |
|---|---|
| Portraits held at once, and their memory | `--log_gpu_memory=true` on the location screen |
| Plates' cost on the XP test PC now the sheet is small | `--log_slow_frames=true` there (the 2 to 9 ms in `d3d9-backend.md` included the 4 MB sheet) |
| Banding and artifacts on skies, portraits, plates | Compress samples offline and compare |
| Thumbnails' sizes and count | The log's "texture at" lines while browsing decals |

Not covered: loose files, assets the cache leaves out, and the fonts and the
minimap one by one.
