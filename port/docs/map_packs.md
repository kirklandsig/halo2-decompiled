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

1. Make a folder named `content` beside your copy's `maps` folder. If you gave the game a disc image,
   both lie in the folder `d` in [the folder of your saves](saves.md).
2. Put each pack into `content` as a folder of its own, with all its files. Rename no file in it. The
   folders may have any names, also the letters and digits that a console gives them. A folder that
   holds several packs is good too:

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

3. Start the game. The maps are in the list of a custom game, on one screen and in system link. A pack
   with several maps shows them all.

- **In a system link match everybody needs the same pack,** and a version of the port that has this page. The
  folders' names may differ. While one PC lacks the pack, no match on its maps starts, and that PC's lobby
  says "You failed to load the map".
- **The menu says that downloaded content is damaged** when something in one of the folders cannot be used. The
  other maps can be played all the same. The log says which pack it is and why, in the lines that begin with
  "port runtime: map packs:". Take that folder out, or copy the pack again.
- **A map is missing in the list** though the log calls it good: some maps stay hidden until your profile
  has reached the campaign's last level, as one of the disc's own does.
- **The match does not begin, or ends at once:** the map may be made for another version of the game. This is the
  disc's version, and it loads only maps made for it. The log says so. Please tell [the testers'
  issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316) how it went, with `report.txt`. Of your
  packs it has numbers alone, no names.

## How the port reads them

The game reads downloaded map packs by itself: at each start of its menu it asks for the packages on `t:`, reads
`patch.lvl` from each, and puts the package's map into a free place of the menu's list. `map_packs.c` answers that
search with what a player already has. Nothing is downloaded, and nothing is written.

- **A package**, for the game, is one map: a folder with a `patch.lvl` and the map's file. `patch.lvl` has 185,340
  bytes (0x2d3fc): its type (2), its sum, its kind (1), the map's path and number, its words, its flags and a picture.
- **A pack**, for a player, is a folder with a `patch.lvl` or a `patch_v3.lvl` in it, or both. It lies in a folder
  `content`, beside the player's `maps` folder or in the folder of `t:`, or one folder deeper.
- **A pack with several maps** has a `patch_v3.lvl`, which this version of the game does not know. In the four such
  packs that a player told us of, its size, as a phone rounds it, is that of a `patch.lvl` for each map of the pack, and
  the `patch.lvl` beside it names one and the same map, which is in none of them. Nobody here has seen inside one. So
  the runtime takes nothing for granted: it looks for records, 185,340 bytes with the type, the kind and the sum that
  the game asks for, wherever in the file they begin. For each one whose map file is in the folder the game gets a
  package. Its `patch.lvl` is that part of the file (`port_map_pack_start`). The `patch.lvl` beside such a file is
  passed over.
- **A package's name for the game** is made of its map's number, as in `t:\content\0001117d`, whatever the folder is
  called. The game ends a map's path at the first dot, and in a system link match the host sends that path to the
  others, so the same map must have the same path on every machine. Two packs with one map: the first counts.
- **What cannot be used** is told in the game's own way: for a pack with such a fault the game gets one more package,
  with nothing in it, and its main menu says that something is wrong.
- **The game's list** has 50 places, of which the disc's maps take 12. A map beyond the 38 left is refused. One with the
  number of a map that is there takes that one's place.
- **The flag that hides a map** in the list until a player has reached the campaign's last level is in the record, as
  for one of the disc's own maps. It does not say that a map was downloaded.
- **The log** has a line for all, one for each pack, and one for each record and for whatever else is in the pack's
  file, again only when something has changed:

      port runtime: map packs: 1 found with 2 maps, 1 of them good.
      port runtime: map packs: pack 1: patch_v3.lvl has 370680 bytes (2 records and 0 bytes), patch.lvl has 185340 and is passed over; 2 map files. The folder: ...
      port runtime: map packs: pack 1, byte 0: type 2, kind 1, sum right, map 70001. Its file has 52428800 bytes, version 8, this game's build, goes with the shared files here. The menu lists it.
      port runtime: map packs: pack 1, byte 185340: type 2, kind 1, sum right, map 70002. Its file has 44040192 bytes, version 8, this game's build, needs a shared.map 204 days newer than the one here. The menu lists it. No match on it can begin.

  A file that holds something else says so: `byte 0: 371320 bytes are no record: type 2, kind 1, sum right for 185660
  bytes` would be one with longer records. The menu lists a map with a fault of its own all the same, as on the console.
  Its lobby then says that the map could not be loaded, or the match ends as it begins. A sum of the whole map takes
  long, so a damaged one is named only once the game has given it up (`port/link/data_folder.c`). There is room for some
  70 lines; the first says how many are left out. The Android app keeps them apart from its short log (`port_app_keep`).
- **A report** has all of these lines without the folders' names, which stand at the ends of their lines for that. It
  has numbers of a pack and none of its words: neither a map's name nor which other build a map is of.
- Nobody has tried yet whether the packs that came with the game's later updates run on the disc's version.

`python3 port/menus/packs.py` plays packs made from the player's own maps, good and bad ones, from the menu to a match
and back ([its cases](../menus/docs/paths.md#map-packs)).
