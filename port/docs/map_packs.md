# Map packs

The game reads downloaded map packs by itself, and so does the port. The packs are never a part of
this project: they have to be your own, from your own console.

On the console each pack is a folder. It holds:

| Files | What they are |
| --- | --- |
| one or more that end in `.map` | the maps, some 50 MB each |
| `patch.lvl` | what the game's menu shows of a map: its name, its words and its picture |
| `patch_v3.lvl`, in a pack with several maps | the same for each of its maps, as far as its size tells |
| `ContentImage.xbx`, `contentmeta.xbx` | for the console's own pages. The game does not need them |

On Android follow [Add map packs](../android/docs/playing.md#add-map-packs). On a PC follow these steps.

1. Make a folder named `content` beside your copy's `maps` folder. If you gave the game a disc image,
   make it inside `d` in [the folder of your saves](saves.md), and make `d` too if there is none.
   `HALO2_PORT_CONTENT` in `settings.txt` can name another folder for them. You can also use
   `t/content` beside your saves.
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
- **The menu says that downloaded content is damaged** when something in one of the folders cannot be used. The
  other maps can still be played. After the game the text window on Windows and a message on Linux
  say which pack it is, what is wrong with it and what to do. [The PC check](trouble.md) says the
  same before the first game.
- **A map is missing from the list** though the log calls it good. Check whether the log says
  the menu has no place left or hides the map until one of the players signed in has reached
  the campaign's last level. A second copy of the same map is also left out.
- **The match does not begin, or ends at once:** the map may be made for another version of the game. This is the
  disc's version, and it loads only maps made for it. The same words say so. Please tell [the testers'
  issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316) how it went, with
  [`report.txt`](trouble.md). The report leaves out the names of your packs and maps.

## How the port reads them

Each time the main menu loads, the game asks for the packages on `t:` and reads `patch.lvl`
from each. `port/runtime/map_packs.c` answers the search with the player's own files, and
`map_pack_records.c` beside it reads what each pack holds.
The search downloads nothing and leaves the packs untouched.

- **A package**, for the game, is one map: a folder with a `patch.lvl` and the map's file. `patch.lvl` has 185,340
  bytes (0x2d3fc): its type (2), its sum, its kind (1), the map's path and number, its words, its flags and a picture.
- **A pack** is a folder with `patch.lvl`, `patch_v3.lvl` or both. The runtime searches
  `d:\content` first, then `t:\content`, in name order in each. The files of a single
  pack may lie in `content` itself. In a folder with neither file it looks deeper, down
  to four folders. Where it finds no pack there, it looks for one up to four folders further
  down and for a ZIP, RAR or 7z file, to tell the player what to do. A packed file beside good
  packs has a line in the log and is no fault.
- **With `patch_v3.lvl`**, the runtime ignores any `patch.lvl` beside it. This version of the
  game cannot read `patch_v3.lvl` itself. The runtime searches the first 64 records' worth
  of bytes for records of 185,340 bytes with the right type, kind and checksum. A record
  can begin at any byte. For each record with a matching map file the game gets a package.
  Its `patch.lvl` is that part of the file (`port_map_pack_start`).
- **With `patch.lvl` alone**, the runtime reads only the first record's worth of bytes.
  A valid record goes to the game even if its map file is missing. The menu can list
  the map, but no match on it can start.
- **A package's name for the game** is made of its map's number, as in `t:\content\0001117d`, whatever the folder is
  called. The game ends a map's path at the first dot, and in a system link match the host sends that path to the
  others, so the same map must have the same path on every machine. If two packs supply
  the same map number, the runtime keeps the first that has the map's file.
- **A faulty pack** gives the game one extra, empty package. The main menu reports the
  fault and goes on reading the other packages.
- **The game's list** has 50 places. The disc's maps take 12, leaving 38 for new map
  numbers. A package with a disc map's number replaces that entry and needs no free place.
- **The flag that hides a map** in the list until a player has reached the campaign's last level is in the record, as
  for one of the disc's own maps. It does not say that a map was downloaded.
- **The log** has a line for all packs. Then comes a line with the word `fault` for each pack with a
  map that cannot be played, in words for the player: the text window on Windows, the message on
  Linux and both PC checks show these lines. The checks have them from the program's look at the
  player's files (`HALO2_PORT_DATA_CHECK`). Last come the details, a line for each pack, for each
  record and for whatever else is in the pack's file, again only when something has changed:

      port runtime: map packs: 1 found with 2 maps, 1 of them good.
      port runtime: map packs: fault: pack 1: one of its maps goes with other shared map files than the ones in your maps folder, and no match on it can begin. Take the pack out, or play its other maps. The folder: ...
      port runtime: map packs: pack 1: patch_v3.lvl has 370680 bytes (2 records and 0 bytes), patch.lvl has 185340 and is passed over; 2 map files. The folder: ...
      port runtime: map packs: pack 1, byte 0: type 2, kind 1, sum right, map 70001. Its file has 52428800 bytes, version 8, this game's build, goes with the shared files here. The menu lists it.
      port runtime: map packs: pack 1, byte 185340: type 2, kind 1, sum right, map 70002. Its file has 44040192 bytes, version 8, this game's build, needs a shared.map 204 days newer than the one here. The menu lists it. No match on it can begin.

  A file that holds something else says so: `byte 0: 371320 bytes are no record: type 2, kind 1, sum right for 185660
  bytes` would be one with longer records. The menu lists a map with a fault of its own all the same, as on the console.
  Its lobby then says that the map could not be loaded, or the match ends as it begins.
  The search checks the map's header and file size. It does not check the whole map's
  checksum, so a map called good can still be damaged. Such a map [has its own line in the
  log](../link/docs/first_start.md#what-the-program-says-of-the-games-data) once the game has given it up.

  The details have 16,384 bytes of log space. The first line says how many lines were
  left out. The Android app keeps the pack lines apart from its short log (`port_app_keep`).
- **The Android app** copies packs by the same rules (`GameFiles.java`), so what it leaves out has no line in the log.
  Its first page [names those folders](../android/docs/playing.md#add-map-packs). After a game it also shows the
  lines with the word `fault`.
- **No line on map packs** in a log means that there was no folder `content` in either place. The game then also
  looks beside the program, in the folder of the saves and in `maps`. A folder `content` there with packs in it has
  a line with the word `fault`, which names the right place.
- **A report** keeps the pack numbers and diagnostics. It drops the folder name from the
  end of each pack's line. The log itself gives neither the map's name nor the name of
  another build it was made for.
- Nobody has tried yet whether the packs that came with the game's later updates run on the disc's version.

`python3 port/menus/packs.py` plays packs made from the player's own maps, good and bad ones, from the menu to a match
and back ([its cases](../menus/docs/paths.md#map-packs)).
