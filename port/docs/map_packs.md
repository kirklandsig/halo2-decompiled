# Map packs

The game reads downloaded map packs by itself, and so does the port. The packs are never a part of
this project: they have to be your own, from your own console.

On the console each pack is a folder. Look for the map files and at least one
of the two lists below, `patch.lvl` or `patch_v3.lvl`.

| Files | What they are |
| --- | --- |
| one or more that end in `.map` | the maps, some 50 MB each |
| `patch.lvl` | what the game's menu shows of one map: its name, its words and its picture |
| `patch_v3.lvl`, in a pack with several maps | a later list that the game does not read. The port looks for records like `patch.lvl` in it and can also [make records from the maps' own files](#the-maps-that-patchlvl-does-not-name) |
| `ContentImage.xbx`, `contentmeta.xbx` | for the console's own pages. The game does not need them |

On Android follow [Add map packs](../android/docs/playing.md#add-map-packs). On a PC follow these steps.

1. Choose one place for the `content` folder.
   - With a game folder, make `content` beside `maps`.
   - If you play straight from a disc image, make `d/content` in [the folder of your saves](saves.md).
     Make `d` too if it is missing. To use another folder, set `HALO2_PORT_CONTENT` to its path
     in [settings.txt](../README.md#settings).
   - With either kind of copy you can also use `t/content` in the folder of your saves.
2. Put each pack into `content` as a folder of its own, with all its files, and not packed
   into one file. Rename no file in it. You can keep the console's folder names or choose
   your own. Names beginning with a dot are skipped. A pack may lie up to four folders deep,
   as in this example. If it came as a ZIP file, unpack it: the game opens none.

       maps/
       content/
         first pack/
           patch.lvl
           (its map file)
         more packs/
           4d2f01/
             patch.lvl
             patch_v3.lvl
             (its map files)

3. Start the game and open the map list of a custom game. Look for each map in the pack.
   If one is missing, see below.

- **In a system link match everybody needs the same pack** and a build that reads map packs.
  The folders' names may differ. While one PC lacks the pack, no match on its maps starts, and that PC's lobby
  says "You failed to load the map".
- **No map of your packs is in the list, and the menu says nothing:** the folder `content` is probably in a
  place where the game does not look. After the game the text window on Windows and a message on Linux
  name the right place if you put it beside the program, inside `maps`, or beside `d` in the folder of
  your saves. The PC check does so before the game.
- **The menu says that downloaded content is damaged** when one of the folders gives no map at all, when a damaged
  list (`patch.lvl` or `patch_v3.lvl`) costs it one, or when `patch_v3.lvl` names a map whose file is missing. The
  other maps can still be played. After the game the text window on Windows and a message on Linux
  say which pack it is, what is wrong with it and what to do. [The PC check](trouble.md) says the
  same before the first game.
- **You read that one of a pack's maps is not in the menu:** the port could not read the map's
  menu entry from any file in the pack. Copying the pack again will hardly help. The pack's other maps can be played. Please send
  [a report](trouble.md): it has the numbers that can help the port to learn the form.
- **A map is missing from the list** though the log calls it good. Check whether the log says
  the menu has no place left or hides the map until one of the players signed in has finished
  the campaign's last level. A second copy of the same map is also left out.
- **The match does not begin, or ends at once:** the map may be made for another version of the game. This is the
  disc's version, and it loads only maps made for it. The lines after a game and the PC check say so too. Please tell [the testers'
  issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316) how it went, with
  [`report.txt`](trouble.md). The report leaves out the names of your packs and maps.

## How the port reads them

Each time the main menu loads, the game asks for the packages on `t:` and reads `patch.lvl`
from each. `port/runtime/map_packs.c` answers the search with the player's own files. Beside it
`map_pack_records.c` reads a pack's two lists, `map_pack_maps.c` a map's own file and `map_pack_entries.c` a
`patch_v3.lvl` in a form that the game does not know. The places in these files are in `map_pack_layout.h`.
The search downloads nothing and leaves the packs untouched.

- **A package**, for the game, is one map: a folder with a `patch.lvl` and the map's file. `patch.lvl` has 185,340
  bytes (0x2d3fc): its type (2), its sum, its kind (1), the map's path and number, its words, its flags and a picture.
- **A pack** is a folder with `patch.lvl`, `patch_v3.lvl` or both. The runtime searches
  `d:\content` first, then `t:\content`, in name order in each. When playing from an image,
  it uses `HALO2_PORT_CONTENT` or `d/content` in the saves folder for the first search. The files of a single
  pack may lie in `content` itself. In a folder with neither file it looks deeper, down
  to four folders. Where it finds no pack there, it looks for one up to four folders further
  down and for a ZIP, RAR or 7z file, to tell the player what to do. A packed file beside good
  packs has a line in the log and is no fault.
- **With `patch_v3.lvl`**, which this version of the game does not know, the runtime first searches the first 64
  records' worth of bytes for records as `patch.lvl` has them: 185,340 bytes with the right type, kind and
  checksum. A record can begin at any byte. For each record with a matching map file the game gets a package.
  Its `patch.lvl` is that part of the file (`port_map_pack_start`). If one such map is found, `patch.lvl` is
  passed over.
- **With `patch.lvl` alone**, or where `patch_v3.lvl` gives no map, the runtime reads `patch.lvl` as the original
  game does: only the first record's worth of bytes. A valid record goes to the game even if its map file is
  missing. The menu can list the map, but no match on it can start.
- **For maps still without a record**, the runtime [tries to make one](#the-maps-that-patchlvl-does-not-name)
  if `patch_v3.lvl` is in another form or damaged. With `patch.lvl` alone it makes none.
- **A package's name for the game** is made of its map's number, as in `t:\content\0001117d`, whatever the folder is
  called. The game ends a map's path at the first dot, and in a system link match the host sends that path to the
  others, so the same map must have the same path on every machine. If two packs supply
  the same map number, the runtime keeps the first that has the map's file.
- **A faulty pack** gives the game one extra, empty package. The main menu reports it and goes on reading the
  other packages. A pack is faulty if it gives no map, if a record in `patch_v3.lvl` names a map file that is
  missing, or if a damaged list leaves a map without a record. A list in another form is no fault as long as the
  pack gives something. A fault in a map's own file has its line in the log and no word in the menu.
- **The game's list** has 50 places. The disc's maps take 12, leaving 38 for new map
  numbers. A package with a disc map's number replaces that entry and needs no free place.
- **The flag that hides a map** in the list until a player has finished the campaign's last level is in the record, as
  for one of the disc's own maps. It does not say that a map was downloaded.
- **The log** has a line for all packs. Then comes a line with the word `fault` for each pack with
  something wrong in it, in words for the player: the text window on Windows, the message on
  Linux and both PC checks show these lines. The checks have them from the program's look at the
  player's files (`HALO2_PORT_DATA_CHECK`). Last come the details, a line for each pack, for each
  record and for whatever else is in the pack's file. The next searches write all this again only when
  something has changed:

      port runtime: map packs: 1 found with 2 maps, 1 of them good.
      port runtime: map packs: fault: pack 1: one of its maps goes with other shared map files than the ones in your maps folder, and no match on it can begin. Take the pack out, or play its other maps. The folder: ...
      port runtime: map packs: pack 1: patch_v3.lvl has 370680 bytes (2 records and 0 bytes), patch.lvl has 185340; 2 map files. The folder: ...
      port runtime: map packs: pack 1, byte 0: type 2, kind 1, sum right, map 70001. Its file has 52428800 bytes, version 8, this game's build, goes with the shared files here. The menu lists it.
      port runtime: map packs: pack 1, byte 185340: type 2, kind 1, sum right, map 70002. Its file has 44040192 bytes, version 8, this game's build, needs a shared.map 204 days newer than the one here. The menu lists it. No match on it can begin.

  A file that holds something else says so: `byte 0: 371320 bytes are no record: type 2, kind 1, sum right for 185660
  bytes` would be one with longer records. The menu lists a map with a fault of its own all the same, as on the console, if a
  record of the pack names it. Its lobby then says that the map could not be loaded, or the match ends as it begins.
  The search checks the map's header and file size. It does not check the whole map's
  checksum, so a map called good can still be damaged. Such a map [has its own line in the
  log](../link/docs/first_start.md#what-the-program-says-of-the-games-data) once the game has given it up.

  The `fault` lines and the details have 16,384 bytes of log space each. The first line says how many lines
  were left out. The Android app keeps the pack lines apart from its short log (`port_app_keep`).
- **The Android app** copies packs by the same rules (`GameFiles.java`), so what it leaves out has no line in the log.
  Its first page [names those folders](../android/docs/playing.md#add-map-packs). After a game it also shows the
  lines with the word `fault`.
- **If neither search finds a `content` folder**, the runtime looks beside the program, in the folder
  of the saves and in `maps`. If it finds a `content` folder there with a pack or an archive in it,
  a `fault` line names the right place. Otherwise it writes no line on map packs.
- **A report** keeps the pack numbers and diagnostics. It drops the folder name from the
  end of each pack's line. The log itself gives neither the map's name nor the name of
  another build it was made for.
- Nobody has tried yet whether the packs that came with the game's later updates run on the disc's version.

### The maps that patch.lvl does not name

Players report a form of `patch_v3.lvl` with 8 bytes plus 185,344 bytes per map, four more per map
than a `patch.lvl` record. The first and third numbers are 3. No complete `patch.lvl` record was found
in these files. The runtime uses the checks below to make a record for each map that lacks one.
It tries the map's own file first.

1. **The map's own file** (`port_record_of_map`). A map's scenario leads to an entry with the map's number, its names and
   descriptions in nine languages, its place in the list, its flags, its limits of teams and its picture. A record has
   the same. The disc's twelve maps show it: each has the number, the words, the place, the flags and the limits that the
   main menu has for that map, and eleven have the menu's picture too. (The twelfth has another picture of its own.)
   Checked are the header, that each address lies in the map's data, that the scenario is a multiplayer map's and has one
   entry, that the number is there and each name and description has an end, the flags, the teams, and that the picture has
   220 by 207 points of four bytes. The picture may stand in one of the shared map files, if the map goes with it.
2. **The map's part of `patch_v3.lvl`** (`port_record_of_entry`). The runtime tries this only if the
   first scan of `patch_v3.lvl` found no records and reported an unknown format. It looks for the map's
   file name and checks that the map's number lies 256 bytes after the start of its path.
   The distance to the nearest other path gives the entry length. With only one path the runtime
   measures to the end of the file. The length must be 185,328 to 185,392 bytes. All other paths
   found must lie a whole number of entries away. The file may have up to 64 bytes left over.
   The words, flags and team limits must pass the same checks as in a record.

The game gets the record in the place of `patch.lvl`'s bytes (`port_map_pack_made`), with the type, kind and checksum
that it wants. Nothing is written to the disk. A map that no match can begin on, or for which neither way
holds, is left out, and the log says which check failed.

The log also has the numbers that can settle the form of `patch_v3.lvl`:

    port runtime: map packs: pack 1, byte 0: 370696 bytes are no record: type 3, kind 3, sum wrong.
    port runtime: map packs: pack 1: patch_v3.lvl gives no map that can be used: patch.lvl has 185340 bytes (1 records and 0 bytes).
    port runtime: map packs: pack 1, patch.lvl, byte 0: type 2, kind 1, sum right, map 70001. Its file has ...
    port runtime: map packs: pack 1, patch_v3.lvl: its first numbers are 3, 2217943569, 3, letters.
    port runtime: map packs: pack 1, map file 1: its path begins at byte 12 of patch_v3.lvl, its number stands 256 bytes behind that.
    port runtime: map packs: pack 1, map file 2: its path begins at byte 185356 of patch_v3.lvl, its number stands 256 bytes behind that.
    port runtime: map packs: pack 1, map file 2: no record names it. Its file has ... What it says of itself makes the record of map 70002. From its name on, 185064 of 185064 bytes are the same in patch_v3.lvl. The menu lists it.

- `sum right for N bytes` gives the first length for which the checksum agrees. If none agrees
  from the start of the block, the runtime tries again after the first 8 bytes and reports
  a match as `for N bytes behind the first 8`.
- The map files have numbers in the order of their names. Four bytes that are letters are called so, and neither a
  word of the file nor a map's name is in the log.
- The last line tells up to which byte the map's part of `patch_v3.lvl` is what the map says of itself. The number is less than 185064
  where a later file has something else in between, or where its words or its picture are others.

`python3 port/menus/packs.py` plays packs made from the player's own maps, good and bad ones, from the menu to a match
and back ([its cases](../menus/docs/paths.md#map-packs)).
