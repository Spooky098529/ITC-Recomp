# Data mods: how they load, and the plan

Mods made of files (cars, textures, text, the course), in the package format of SBX PC
(the Japanese release's port), so mods can be made the same way for both games. How to
make one: [file-mods.md](file-mods.md). Code mods: [logic-mods.md](logic-mods.md).

**Built (2026-12-26):** mods that replace the archives' files (step 1), single textures
(step 2), and code and files in one mod. Seen working in the game: textures, a car's
parts, text, and a whole track in the test course's place with a code mod setting its
start and finish. **Not started:** tables, new text, rivals and new content (steps 3 to 5).

SBX-Recomp was read for this at `18e6ddf` (2026-12-20;
[referencing-sbx-recomp.md](referencing-sbx-recomp.md)).

## The ids

ITC's BUILD has two entries SBX's doesn't, so most ids differ:

| SBX id | ITC id |
|---|---|
| 0-104 | the same |
| (none) | 105, a texture pack |
| 105-22821 | + 1 |
| (none) | 22823, the publisher's logo movie |
| 22822-24367 (BUILD_CRS from 23009) | + 2 (BUILD_CRS from 23011) |

**Decided (the user's call, 2026-12-26): ITC's packages use ITC's ids.** Our loader converts
nothing. A package says which game it's for, `Game="itc"` in `MOD.xml` (step 1 has what
happens without it).

## SBX's plan, and what we take

Theirs is mostly built (their `docs/modding.md` is the format, `docs/modding-plan.md` the
state): packages that replace files, table patches, new files and text by key, addon
cars, parts, wheels and courses. Their code to follow: `src/hooks/overlay.*` (serving
files), `src/launcher/mods.*` and `overlay_files.*` (reading packages),
`src/game/car_registry.*` (cars).

| SBX PC | ITC |
|---|---|
| `ADDON_DATA/<package>/MOD.xml` | The same package, in our `mods/` folder beside the code mods |
| `PATCH_DATA/` | Not needed: a package with only a `<Build>` folder does it |
| The launcher's Mods tab | Our Mods tab, which has the list and its order already |
| Archives unpacked into named folders | Not needed: our asset cache covers the faster loading |
| Addons name their content, the loader gives ids | Taken as it is |
| Addon state in a save of its own, the stock save untouched | Taken as it is |
| Languages, fonts, distance-field text, custom music, online ranking | Left out |

## A mod's folder

**Decided (the user's call, 2026-12-26): our folder layout, SBX PC's file formats.** A
mod is one folder in `mods/`, with files, code or both, and one entry in the Mods tab:

```
mods/drift_z33/
  MOD.xml          SBX PC's manifest, with Game="itc"
  BUILD/           replaced files, and BUILD.xml (SBX PC's formats)
  drift_z33.dll    the code, a logic mod (logic-mods.md): Windows
  drift_z33.so     Linux
mods/drift_z33.toml  its options, written by the game
```

- A mod is always a folder with a `MOD.xml`, one with only code too (the user's call,
  2026-12-26: no library alone in `mods/`, and no `.toml` to describe it).
- The Mods tab says which mods have code.
- `MOD.xml` names the code, by system: `<Code Windows="drift_z33.dll" Linux="drift_z33.so"/>`,
  our addition to SBX PC's format. A mod whose `<Code>` doesn't have this system is refused.
- The compat and 32-bit builds have no mods at all for now (`ITC_MODDING_ENABLED`).

## Steps

### 1. Packages that replace files

**Built (2026-12-26)**, in `src/mods/loader.cpp` ("File mods"), with the same steps as SBX
PC's overlay, written anew:

- **Reading:** `MOD.xml` (`src/mods/mod_xml.h`, which the Mods tab uses too): `Id`, `Name`,
  `Version`, `Author`, `Game`, `<Description>`, `<Requires>`, `<After>`, `<Conflicts>`,
  `<Build>`, `<BuildCrs>`, `<Code>`. Then `BUILD.xml` or `BUILD_CRS.xml` with its `<Toc>` and
  `<File Id Path Same>` lines, and files named by id (in `BUILD_CRS`, also by their number in it).
  What isn't supported is logged by name.
- **`Game`:** a mod for another game is refused. One that doesn't say loads, with a warning in
  the log and the Mods tab if it has files: SBX PC's mods from before the tag have none,
  and most of its file numbers differ.
- **Order:** the `mods` setting's, which is the Mods tab's; the last mod's file for an id is
  used. A mod moves after the ones it `Requires` or loads `After`. One whose requirement
  doesn't load, that conflicts with one that does, or whose code refuses to start is left
  out with its files, and the log says why.
- **Serving:** `mods::ApplyFiles`, in `Archive::Init` after the TOCs are read, gives each
  replaced id's TOC entry start sector 0, the file's size and unpacked size 0.
  `Archive::FindLooseFile` asks `mods::FindLooseFile` before the game's own list, so the
  file is read as the disc's loose files are, by the path `mods\<mod>\...`
  (`game_data::SetModsRoot`).
- **The asset cache** opens before that and sees the original TOCs. It serves only archive
  reads and unpacking, so a mod's file wins with it on.

Checked with attract races of one seed: the state digest is the same with no mods, and with
371 of the race's files served from a mod as exact copies (`--asset_cache` on and off);
changed car specs change it, and a course set with blank textures shows.

Limits:

- Files hold the unpacked bytes, at most 240 characters of ASCII path.
- Most car files load into one shared buffer, 12.5 MiB for the game's own, and some without a
  check that they fit: `ApplyFiles` makes it again for the mods' largest file.
- Only loads by id are replaced. The movies are opened by name, so probably not (not tried).
- Not tried yet: an edited model.

### 2. Single textures

**Built (2026-12-26)**, by number: `src/mods/loader.cpp` (the table) and
`src/mods/pictures.cpp` (a DDS put into a file). In `BUILD.xml` or `BUILD_CRS.xml`, or one
they name:

```xml
<TOC>
  <ById>
    <Xpr Id="24131" Pack="0">
      <Bitmap Index="5" File="textures/sign.dds"/>
    </Xpr>
  </ById>
</TOC>
```

- **How:** the game asks for files only, never for a texture in one. So when it asks for
  24131, our code reads the file (a mod's whole file, else the archive's, unpacked), puts
  each DDS the table has for it in as its texture, and gives the game the result. It's done
  in memory as the file is opened (`game_data::SetMakeFile`); nothing is written to disk.
  The game's code and the renderer know nothing of it.
- **In the file:** the DDS's pixels go at the end of its texture pack (XPR2) and the
  texture's entry is changed to their place, size, format and levels. What follows the pack
  in the 34 files that have something there (the courses, the fonts) is moved along, and
  the list of offsets the file starts with is changed to match. Every one of the game's
  files has one pack at most, so `Pack` is always 0.
- **DDS formats:** DXT1, DXT3, DXT5, BC5, and 32-bit RGBA or BGRA; up to 8192 x 8192, with
  the mip levels the DDS has; a compressed one's width and height must be multiples of 4
  (without mip levels, a texture seen from far shimmers). Not BC7: the
  game's texture format has none.
- **Order:** the last mod's DDS for a texture is used. Textures go over a whole file
  whatever the order.
- Differs from SBX PC, which changes textures in its renderer and has to hash each pack
  and texture to know them.

Checked with attract races of one seed: the course's 863 DXT textures, put back from loose
copies, give the same frame and state digest as no mods; 131 in 28 of the race's compressed
files give the same digest, and a frame that differs only as much as two runs' light trails
do; 4096 x 4096 ones show; broken lines are left out with the reason in the log.

Not loaded, or not known:

- `<ByHash>` lines (a texture by its contents, wherever it is). The log says so.
- Added textures (a number past the file's last), and distance fields.
- Menus and fonts with larger textures: the game reads their size, so they may be drawn
  larger or cut (not tried).
- A file grows by its new textures, as the old ones stay in it.

### 3. Tables in the executable

`TABLES/<Name>.xml` patches name a table and a field, not an address. `TABLES.xml` has
each table's place in ITC's executable, so the addresses are known; its corrections turn
ITC's values into SBX's, so we leave those out and keep our own. 42 of the game's tables
hold other values in ITC (their `docs/itc_differences.md`). Tables our native code has
copied into C++ need care: a patch to the image wouldn't reach them.

### 4. Text and rivals

`STRINGS/<LANG>.xml` and changes to existing rivals (`<Rival Number>`), field by
field, so two mods can change different rivals. Rival field offsets are SBX's up to
+2928; ITC has 4 more bytes from there.

### 5. New content

New files get ids past the end of the archives (from 24,370), in an index of their own
as SBX PC does it, and each kind of content a registry the game's code asks. In order of
cost:

1. **Parts and wheels** for existing cars.
2. **Rivals and teams.**
3. **Cars**, as in SBX PC (`docs/car_ids.md`): a car's id comes from its key, 1024 to
   32767. 72 to 1023 stay unused, as the save's bits past 71 are taken from 96 on and
   the name texts run on into other cars'. What a car doesn't give is its base car's:
   specs, aero, models, table rows, text, sound, wheels. The code to change: the race's
   check for ids 0 to 71, the three list builders, about 80 places that make a name's
   text id, and every table read by car id or model block.
4. **Courses.** The course table has to grow; the race setup and menus have to offer it.

Each needs its own research first, and the functions involved ported from lifted code.
Until then the four cut cars and the unused boss slots can be filled with steps 1 to 3.

**Saves:** the game's save stays one the original game can read. A mod's items go in a
file beside it, by key, with a stock car or part in their place in the save; an item
whose mod is gone waits there until it's back.

## Not known yet

- Which ids are the same on both discs.
- How much of SBX's list of places using a car's id holds here: the functions match, the
  addresses and some offsets don't.
