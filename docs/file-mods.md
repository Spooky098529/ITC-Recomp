# File mods

A file mod replaces some of the game's own files: textures, car parts, text, the
course. It needs no code, though a mod can have both ([logic-mods.md](logic-mods.md)).

- [The mod's folder](#the-mods-folder)
- [Replacing a file](#replacing-a-file)
- [Replacing single textures](#replacing-single-textures)
- [MOD.xml](#modxml)
- [Finding problems](#finding-problems)
- [Learning more about the files](#learning-more-about-the-files)
- [What can't be done yet](#what-cant-be-done-yet)

To install and turn on a mod, see [Using mods](logic-mods.md#using-mods).

## The mod's folder

Each mod is a folder in the game's `mods` folder:

```
mods/my_mod/
  MOD.xml
  BUILD/        files that replace ones in BUILD.DAT
  BUILD_CRS/    files that replace ones in BUILD_CRS.DAT (the course)
```

`MOD.xml` describes it, and names the folders it has:

```xml
<Mod Id="my_mod" Name="My mod" Version="1.0" Author="You" Game="itc">
  <Description>What it changes.</Description>
  <Build Path="BUILD"/>
  <BuildCrs Path="BUILD_CRS"/>
</Mod>
```

Leave out the line for a folder you don't have.

## Replacing a file

The game's files have numbers, not names. `BUILD.DAT` has 0 to 23010, and `BUILD_CRS.DAT`
23011 to 24369. **They must be Import Tuner Challenge's numbers:** Shutokou Battle X, the
Japanese release, numbers most of its files differently.

[GUTArchiveTools](https://github.com/igorciz777/GUTArchiveTools) takes the files out,
unpacked and named by their numbers. `-2` is for this game:

```sh
gut-archive-tools -d BUILD.TOC BUILD.DAT BUILD_OUT -2
gut-archive-tools -d BUILD_CRS.TOC BUILD_CRS.DAT BUILD_CRS_OUT -2
```

It numbers `BUILD_CRS.DAT`'s files from 0. Those names work too in a mod's `BUILD_CRS`
folder. Leave out its `-expanddat` option, which splits files up: the game needs them
whole. You don't need to rebuild the archives, as a mod's files are used in their place.

Name your file by its number, with any extension, and put it in the right folder:

```
mods/my_mod/BUILD/00012617.dat
```

That's all it takes. Zeros in front of the number don't matter. The file must be unpacked, not compressed as it is in the archive.
Folders inside `BUILD` and `BUILD_CRS` are fine, to keep things tidy.

These files are the test course, which another track can take the place of:

| Files | What |
|---|---|
| 24134 | The road and walls cars drive on |
| 24135 | The route: the path along the road |
| 24136 | Where the scenery goes |
| 24137 | The street lamps |
| 24138 to 24165 | The scenery |
| 24166 | The sky and shared textures |

To move where a race on it starts and finishes, add code that replaces `CourseRoute`
([logic-mods.md](logic-mods.md#what-can-be-replaced)).

## Replacing single textures

**For now, mods can only replace textures a file already has.** They can't add new ones.

Many files hold several textures. `textures.py`, in the game's `mods/sdk` folder, lists
them and saves them as DDS files to edit. It needs Python 3, and one of the game's files
as GUTArchiveTools takes it out:

```sh
python3 textures.py 00024131.dat                  lists them
python3 textures.py 00024131.dat --save my_mod    saves them too
```

Each line starts with the texture's number in the file, then its size, format and name.

To change one without replacing the whole file, save yours as a DDS and list it in `BUILD.xml`, in the `BUILD` folder (`BUILD_CRS.xml` in
`BUILD_CRS`):

```xml
<TOC>
  <ById>
    <Xpr Id="24131" Pack="0">
      <Bitmap Index="5" File="textures/sign.dds"/>
    </Xpr>
  </ById>
</TOC>
```

- `Id` is the file's number, and `Index` the texture's number in it, as
  `textures.py` lists it.
- `Pack` is always 0.
- `File` is the DDS, from the folder `BUILD.xml` is in.

The DDS can be DXT1, DXT3, DXT5, BC5 or uncompressed 32-bit, up to 8192 x 8192. BC7
doesn't work. A compressed one's width and height must be multiples of 4. Save it with
mip levels (smaller copies inside the same DDS, for seeing it from far away), or it looks
grainy in the distance. The ones `textures.py` saves have them.

It can be larger than the original.

## MOD.xml

| In `<Mod ...>` | What |
|---|---|
| `Id` | The mod's own name for other mods to use: letters, digits, `_`, `-` and `.`, 64 at most |
| `Name`, `Version`, `Author` | Shown in the Mods tab |
| `Game` | `itc`. Without it the mod loads with a warning; with another game's it doesn't |

| Inside it | What |
|---|---|
| `<Description>` | Shown in the Mods tab |
| `<Build Path="..."/>`, `<BuildCrs Path="..."/>` | The folders with its files |
| `<Code Windows="..." Linux="..."/>` | Its code, if it has any |
| `<Requires Id="..."/>` | A mod it can't load without. It loads after that one |
| `<After Id="..."/>` | A mod it loads after, if both are on |
| `<Conflicts Id="..."/>` | A mod it can't be on with |

Where two mods replace the same file or texture, the lower one in the Mods tab is used.
A single texture goes into whichever file is used, whatever the order.

## Finding problems

Set `log_level = "info"` in `itc.toml`. The newest file in the `logs` folder then says how
many files and textures each mod gave, and why any were left out:

| The log says | What it means |
|---|---|
| `my_mod: 1 files, 0 textures` | What the mod gave the game |
| `not named by a number of the archive` | The file's name doesn't start with its number, or it's in the wrong folder |
| `names ... textures that aren't there` | `BUILD.xml` lists DDS files that are missing |
| `it has no folder ...` | `MOD.xml` names a folder that isn't there. The mod isn't loaded |
| `doesn't say which game it's for` | Add `Game="itc"` to `MOD.xml`, once you're sure of the numbers |

## Learning more about the files

[Jake's TXR Resources and Research](https://github.com/JakeMR2/Jake-s-TXR-Resources-and-Research)
collects what people have worked out about the series' files. It has a list of this game's
car ids. Most of the rest is about the PlayStation 2 games, whose files can differ.

## What can't be done yet

- New textures, cars, parts, tracks or text. A mod can only replace what's there.
- Changes to the tables in the game's program.
- Movies haven't been tried, and probably can't be replaced.
