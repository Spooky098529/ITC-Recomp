# Plan: draws that name their GPU texture

**Status: planned 2026-12-22, nothing built.** Written from reading the code.
What isn't known is under "To check first".

## The aim

A draw names its texture by the address of the game's texture object, though the
pixels usually aren't in system memory any more (`--give_back_xpr_data` gives an
XPR's pages back once its textures are on the GPU). The address is translated
again for every texture of every draw, every frame. Instead, a texture gets an
entry of ours when its file loads, holding its GPU texture, and draws name the
entry.

The user's reason is the design: a PC renderer shouldn't translate addresses. The
time saved is a bonus, not yet measured.

## How it works today

On the game thread:

1. A material's texture is asked of the model's texture provider
   (`models::Provider::GetXprTexture(slot, index)`,
   `src/models/texture_provider.h`): the slot's XPR, then the record's texture
   object, from `XprEntries::headers` (`src/models/xpr.h`).
2. The object's address goes into `draws::Texture::value`, kind `kGameTexture`
   (`src/draws/draws.h`), by `src/draws/course_draws.cpp` and
   `src/draws/cars/cars.cpp`. Most scenery draws are kept between frames
   ([draws.md](draws.md), "Kept draws") and keep the address with them.

On the render thread, `SceneDraws::MakeTextureSet` (`src/native/scene_draws.cpp`)
for each texture of each draw:

3. `render::TextureFetchWords` (`src/render/state.cpp`) reads the object's six
   words from the game's memory, translates its two addresses and merges the
   stage's sampler fields.
4. `TextureCache::GetView` (`src/native/textures.cpp`) finds the view by those
   words: the stage's last answer, else a table (`view_answers`), else
   `LookUpView`, which looks for a resolve destination at the address, then for
   the texture by key, and loads it when needed.
5. `GetSampler` takes the level range from the same words.

Two weaknesses:

- **Every answer goes at once.** The answers for textures from memory hold while
  `memory_generation_` does. It moves when an XPR is released, when textures are
  marked written or are overwritten, when a texture moves into an array's layer
  and when a race ends. The next frame then looks all of them up again. The kept
  scenery draws had the same fault until 4467ccb5.
- **An address can come to mean another texture**, as the game reuses memory.

## Who owns what

Textures come from **XPR files**, each with a list of them:

| File | Its textures are used by | Released |
|---|---|---|
| The course set's | all the course's models (provider slots 0 and 1) | with the course (`CourseSetReset`) |
| An area model's own | that model (the next slot) | with the model (`AreaModelReset`) |
| A car's | that car's parts | with the car |

(`src/course_scenery/draw_area.cpp`, `draw.cpp` and `course_scenery.cpp`; the
car's row hasn't been read in detail.) Some area models have no textures of their
own. In three attract races they never used the slot another model had left set.

All of them go through `models::XprCreate`, which already gathers each texture's
words and, with the asset cache, its contents' hash, and `models::XprRelease`
(`src/models/xpr.cpp`). Those tell the renderer through `TextureCache_XprLoaded`
and `TextureCache_XprReleased`, applied at the render thread's frame start
(`ProcessXprs`).

## The design

```
XPR created:    an entry for each of its textures
draw:           kind kEntry, value = the entry's number
render thread:  entry -> view, with nothing read from the game's memory
XPR released:   its entries released with the frame's packet, after its draws
```

**An entry** holds:

- the texture's six words, translated once at load (its size, format, swizzle and
  level range, which samplers need too);
- on the render thread, its texture in the cache and its view;
- a serial, so that a number used again can't be taken for the texture it named
  before.

**The number** is kept beside the object's address in `XprEntries`, so
`Provider` can answer with either. Code not switched over still gets the address.

**Views.** The view depends on the swizzle, which is the texture's own, and on the
view type the program declares: normally one view for each entry. When the
texture's dimension isn't the declared one, the draw gets what it gets today
(transparent black).

**When an entry's view changes.** A texture's image can change while it's loaded:
its first upload, one put off because staging was full, a move into an array's
layer (`MoveIntoLayer`), a new `texture_quality` or `texture_filtering`, a
Direct3D 9 device reset. The cache then updates that entry only; there is no
number that makes them all stale.

**Releasing.** Two things may still need an entry:

1. *A packet already recorded*, whose draws hold its number. Meshes have this
   solved: `Packet::destroyed_meshes` (`src/draws/draws.h`) goes with the frame's
   packet and is applied after its draws. Entries should be released the same
   way. A release on a loading thread has to reach the game thread's open packet.
2. *The GPU*, with frames in flight. `DestroyRetired` already waits for as many
   frames as are in flight before it destroys an image.

Kept draws need nothing new: an area model's go with it (`Plan::dropped`) and all
of them go with the course set's textures (`SharedTexturesGeneration`).

## What keeps the old lookup

| What | Why |
|---|---|
| Shadow, projector, reflection and mirror textures | Render targets: the address stands for the latest resolve |
| License plates, decal sheets | Made by the game (`TextureCreate`), in no XPR. They could get entries when made, later |
| UI, sprites, movies, post effects | Not worth it at first |
| Anything whose provider isn't the game's | Answered through calls, with an address |

So `kGameTexture` stays, and a draw can mix the two kinds.

## Steps

Each is tested and committed by itself.

1. **Entries, not used yet.** Made in `XprCreate`, released as above. A
   diagnostic flag compares each course and car texture's entry with what the old
   lookup answers (the same view) and logs differences. Also count how many of a
   frame's textures have an entry.
2. **Scenery draws use them**: `course_draws.cpp`, and in `model_draws.cpp` the
   gathered materials and `PatchKept`'s animated textures.
3. **Car draws use them** (`cars.cpp`): only textures from the car's XPR.
4. **Clean up** what nothing needs any more, and update [textures.md](textures.md)
   and [draws.md](draws.md).

The texture arrays (`TextureLayers_Acquire`, `LayerArrays`) also go by object
address. They can take entries after step 2. Direct3D 9 has no arrays: every
scenery material there draws alone with its own textures, so it has the most to
gain.

## Testing

- The comparison flag over attract races with several `--attract_seed` values, on
  Vulkan, and on Direct3D 9 under wined3d: no differences.
- Frame dumps before and after at the same tick: identical.
- `--course_kept_draws_check`: no mismatches.
- One course and then another in one session, the garage, and leaving a race.
  Attract races don't cover those.
- A Direct3D 9 device reset (`--d3d9_test_reset_every_s=4`).
- `texture_quality` and `texture_filtering` changed.

## The gain

In the slow frames of one drive on the XP test PC (2026-12-22), "lists' textures
found" took 4.8 ms at the median and 9.3 at most. That covers all lists, samplers
and texture sets as well as the lookup, and `--log_slow_frames`' own clock reads,
so the lookup is only a part of it. Measure steps 3 and 4 above alone before
step 2, and the same drive after it.

## To check first

- Does anything change an XPR texture's words after load? If so, the copy in the
  entry goes stale. `RelocateTexture` does, but during the load.
- Is there a release or a rewrite of an XPR that doesn't go through `XprRelease`?
  `XprTableForget`'s callers (`src/hooks/`) mark where the original code can write
  one. The cache also handles memory written over with no release seen ("taken as
  released").
- Can a texture be asked for before `ProcessXprs` has taken its load? `LoadedReady`
  is there for that today.
- Do two XPRs ever hold the same texture memory? The cache keys textures by
  address, so they would share one.
- `RetireLoaded` lets go of every texture that isn't kept when a race ends: which
  entries would need a new upload then?

## Related

- [draws.md](draws.md), "Kept draws"; [textures.md](textures.md), "How a draw gets
  a texture"; [d3d9-backend.md](d3d9-backend.md), "Textures by their contents".
- [known-issues.md](known-issues.md): what still makes races hitch on slow PCs.
