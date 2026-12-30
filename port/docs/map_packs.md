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

## If a map is missing or a match will not start

Look for **`map packs: fault:`** in the log. On Windows the text window shows the
fault after the game. Linux and Android also show it after play. On a PC you can
run [the PC check](trouble.md) before starting the game.

Some packs with `patch_v3.lvl` also contain an old `patch.lvl` that names a disc map the pack never included.
If the log says `Left out: the disc has this map` and all the pack's maps are listed, you don't need to do anything.
The PC check says `Left out: its file is not in the pack.` for the same list.

Each fault suggests what to try. For a numbered pack, find its number in the
details to see which list or map failed. The local log gives the folder after
`The folder:`. A [report](trouble.md) leaves out the folder. For example,
`pack 7, patch.lvl` means the list in the seventh pack. `Map file 1` means the
first `.map` file in that folder in name order, ignoring case and skipping names
that start with a dot. `map 70014` is the number the game uses for that map.

| What happened | What to do |
| --- | --- |
| No maps appear and the menu says nothing | Check the location of `content` above. If the log says the pack is too deep, move the folder that holds the list directly into `content`. Unpack archives first. |
| The menu says downloaded content is damaged | Find the fault for each pack. Other maps may still work. Copy missing or damaged files from the same pack, keeping the original names. Either list can work on its own. |
| The game does not recognize the list or cannot read a menu entry | Send a [report](trouble.md) so testers can check the format. If only one entry failed, try another map. To set the pack aside, move its folder out of `content`. |
| A good map is missing | Check the details for a duplicate map number, a full menu or a hidden map. Keep one copy, move unused packs out of `content` or sign in a player who has finished the last campaign level, as appropriate. |
| A listed map will not start | Check the details for a missing file, a different game version or a shared file such as `shared.map`. Restore missing shared files from your disc. If the pack requires another version, choose another map. |
| A system link lobby says “You failed to load the map” | Check that everyone has the same pack and a build that reads packs. The folder names can differ. |

Please tell [the testers](https://github.com/kirklandsig/halo2-decompiled/issues/2316)
how it went. Attach `report.txt` and keep the local log private.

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
- **With `patch.lvl` alone**, or where `patch_v3.lvl` gives no map, the runtime reads only the first
  record's worth of bytes from `patch.lvl`, as the original game does. With `patch.lvl` alone, the menu
  can list a new map even if its file is missing. No match on that map can start.
- **For maps still without a record**, the runtime [tries to make one](#the-maps-that-patchlvl-does-not-name)
  if `patch_v3.lvl` is in another form or damaged. With `patch.lvl` alone it makes none.
- **A package's name for the game** is made of its map's number, as in `t:\content\0001117d`, whatever the folder is
  called. The game ends a map's path at the first dot, and in a system link match the host sends that path to the
  others, so the same map must have the same path on every machine. If two packs supply
  the same map number, the runtime keeps the first that has the map's file.
- **A refused pack** gives the game one extra, empty package. The main menu reports it and goes on reading the
  other packages. The runtime refuses a pack if it gives no record, if a damaged list leaves a map without a record,
  or if `patch_v3.lvl` lists a missing map that no earlier package supplies. Other faults, such as damage to a
  map file, can appear in the log alone.
- **The game's list** has 50 places. The disc's maps take 12, leaving 38 for new map
  numbers. A package with a disc map's number replaces that entry only if the pack has the
  map file. It needs no free place.
- **The flag that hides a map** in the list until a player has finished the campaign's last level is in the record, as
  for one of the disc's own maps. It does not say that a map was downloaded.
- **The log** has a line for all packs. Then comes a line with the word `fault` for each pack with
  something wrong in it, in words for the player: the text window on Windows, the message on
  Linux and both PC checks show these lines. The checks have them from the program's look at the
  player's files (`HALO2_PORT_DATA_CHECK`). Last come the details, a line for each pack, for each
  record and for whatever else is in the pack's file. The next searches write all this again only when
  something has changed. This report shows why a listed map cannot start.

  ```text
  port runtime: map packs: fault: pack 7: a map needs shared files that are missing, unreadable or from a different disc. Choose another map or restore the shared files from your disc.
  port runtime: map packs: pack 7: patch.lvl has 185340 bytes (space for 1 record and 0 extra bytes), there is no patch_v3.lvl; 1 map file.
  port runtime: map packs: pack 7, patch.lvl: valid record (byte 0, type 2, kind 1, map 70014). Map file 1. File size 4096 bytes. Map version 8. Game build matches. The required shared.map is 2 days newer than your copy. The menu lists it. You cannot start a match on this map.
  ```

  A valid record lets the menu list a map even when the map itself cannot load.
  The search checks the map's header and size. Damage elsewhere can still stop a
  match. If the game gives up reading the map, look for a
  [game data line](../link/docs/first_start.md#what-the-program-says-of-the-games-data).

  The `fault` lines and the details have 16,384 bytes of log space each. The first line says how many lines
  were left out. The Android app keeps the pack lines apart from its short log (`port_app_keep`).
- **The Android app** copies a pack only if it finds both a list and a `.map` file (`GameFiles.java`). Its first page
  [reports copying problems](../android/docs/playing.md#add-map-packs). The game's log covers only the packs it receives.
- **If neither search finds a `content` folder**, the runtime looks beside the program, in the folder
  of the saves and in `maps`. If it finds a `content` folder there with a pack or an archive in it,
  a `fault` line names the right place. Otherwise it writes no line on map packs.
- **A report** keeps the pack numbers and diagnostics. It drops the folder name from the
  end of each pack's line. The log itself gives neither the map's name nor the name of
  another build it was made for.
- Nobody has tried yet whether the packs that came with the game's later updates run on the disc's version.

### The maps that patch.lvl does not name

Players report a form of `patch_v3.lvl` with 8 bytes plus 185,344 bytes per map, four more per map
than a `patch.lvl` record. The first and third numbers are 3. When the old list names a missing file,
the game and the PC check use the length of this later list to tell if the folder has too few maps.
No complete `patch.lvl` record was found in these files. The runtime uses the checks below to make a
record for each map that lacks one. It tries the map's own file first.

1. **The map's own file** (`port_record_of_map`). A map's scenario leads to an entry with the map's number, its names and
   descriptions in nine languages, its place in the list, its flags, its limits of teams and its picture. A record has
   the same. The disc's twelve maps show it: each has the number, the words, the place, the flags and the limits that the
   main menu has for that map, and eleven have the menu's picture too. (The twelfth has another picture of its own.)
   Checked are the header, that each address lies in the map's data, that the scenario is a multiplayer map's and has one
   entry, that the number is there and each name and description has an end, the flags, the teams, and that the picture has
   220 by 207 points of four bytes. The picture may stand in one of the shared map files, if the map goes with it.
2. **The map's part of `patch_v3.lvl`** (`port_record_of_entry`). The runtime tries this only if the
   first scan of `patch_v3.lvl` found no records and reported an unknown format. It looks for the map's
   file name in a 256-byte path field. The next field must contain the map number.
   The distance to the nearest other path gives the entry length. With only one path the runtime
   measures to the end of the file. The length must be 185,328 to 185,392 bytes. All other paths
   found must lie a whole number of entries away. The file may have up to 64 bytes left over.
   The words, flags and team limits must pass the same checks as in a record.

The game gets the record in the place of `patch.lvl`'s bytes (`port_map_pack_made`), with the type, kind and checksum
that it wants. Nothing is written to the disk. A map that no match can begin on, or for which neither way
holds, is left out, and the log says which check failed.

Here the game can use both maps. The first gets its menu entry from `patch.lvl`
and the second from the map file. A failed checksum in the first scan of
`patch_v3.lvl` alone does not mean the pack failed.

```text
port runtime: map packs: pack 1, patch_v3.lvl: skipped data outside standard records (byte 0, 370696 bytes). No matching checksum (type 3, kind 3).
port runtime: map packs: pack 1: no usable map record in patch_v3.lvl. Checking the other list. patch.lvl has 185340 bytes (space for 1 record and 0 extra bytes).
port runtime: map packs: pack 1, patch.lvl: valid record (byte 0, type 2, kind 1, map 72000). Map file 1. File size 192640 bytes. Map version 8. Game build matches. Shared files match. The menu lists it.
port runtime: map packs: pack 1, patch_v3.lvl: first numbers: 3, 2217943569, 3, 3.
port runtime: map packs: pack 1, map file 1, patch_v3.lvl: file name and map number match (path at byte 24, map number at byte 280, offset 256).
port runtime: map packs: pack 1, map file 2, patch_v3.lvl: file name and map number match (path at byte 185368, map number at byte 185624, offset 256).
port runtime: map packs: pack 1, map file 2: no standard record lists this file. File size 192640 bytes. Map version 8. Game build matches. Shared files match. Used the map file for the menu entry (map 72001). Compared menu data with patch_v3.lvl (0 of 185064 bytes match from the start). The menu lists it.
```

- Byte positions start at zero in the named list. In the second entry above the
  path starts at byte 185368 and the map number at byte 185624. The offset is
  their difference. The log replaces four printable characters with `letters`.
- `space for` gives the number of standard records that could fit in the file.
  Count the `valid record` lines to see how many the search actually found.
- For an unrecognized block large enough for a record, the log gives the first
  length whose checksum matches. If none matches, the port tries the data
  without the eight-byte header. For example, `Checksum matches without the header
  (type 3, kind 3, start byte 8, length 926720 bytes).`
- The last line counts consecutive matching bytes starting with the first name.
  The comparison stops at the first difference. A zero here means even the
  first byte differs. The menu entry still came from the map file.

`python3 port/menus/packs.py` plays packs made from the player's own maps, good and bad ones, from the menu to a match
and back ([its cases](../menus/docs/paths.md#map-packs)).
