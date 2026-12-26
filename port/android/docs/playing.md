# Playing on a phone

For a player: the files the app needs, the controls, and the report to send when something goes wrong.

## Put the files on the phone

* Open the app and tap **Choose game folder**. In Android's picker choose
  the folder containing `default.xbe`, the whole `maps` folder including
  `fonts`, and optionally `bink` for the films. Use unpacked local files.
  The picker has to provide file sizes and allow continued read access.
* The game needs files it can seek in. The app checks for the executable,
  the three shared and menu maps, a level and the font table, then copies
  the files. It checks names and sizes only. Allow about 4 GB for the
  copy and another 2 GiB for working maps and saves. **Stop copying**
  keeps the work so far. The screen stays on while it copies. After
  leaving the app, use **Continue copying**.
  Keep the source in place until it finishes.
* By cable, open the app once, then put the same files straight into
  `Android/data/io.github.kirklandsig.halo2port/files/game/` on the
  phone's shared storage. For example, the file at the top is
  `game/default.xbe`. Return to the app to have it check the folder.
  If the computer cannot see that folder, use the picker.
* The first page also replaces or deletes this copy, including a cable
  install. A replacement needs space for both copies until it finishes.
  Deleting the copy leaves private saves alone. Uninstalling the app
  removes its files, including saves.

## Add map packs

The game reads downloaded map packs by itself. They have to be your own and
are never part of this project. Put each pack into a folder of its own, with
all its files, and all of them into one folder `content`. [What a pack
holds](../../docs/map_packs.md).

* If `content` lies beside `maps` when you choose the game folder, the app
  copies the packs with the game's files.
* Later, tap **Add map packs** and choose the folder that holds the packs.
  The app copies only them, every file of each. A pack in a folder of the same
  name is replaced. Packs that you added with an earlier version of the app
  are whole, so there is no need to add them again.
* By cable, put the folder `content` into
  `Android/data/io.github.kirklandsig.halo2port/files/game/`, beside `maps`.

The first page says how many packs are there. All their maps are in the list
of a custom game. Nobody knows yet whether the packs that came with the
game's later updates run on the disc's version. If a map is missing or does
not start, use **Share report**. It says what is wrong with which pack, in
numbers alone, and leaves out the names of your folders and of the maps.

## Play

Tap **Play** and hold the phone either way in landscape. A gamepad takes
over from touch for player one. Unplug it to bring the buttons back.
Up to four gamepads can play.

* Press **Start** at the title or to pause in a level. Use the arrows in
  menus, **A** to choose and **B** to go back. For a profile name, use
  the arrows and **A** on the game's keyboard. **X** erases, **Light**
  inserts a space and **Start** finishes.
* Drag on the left to move. Lift and start anywhere free to centre the
  stick there. Drag on the right to look. You can also drag while holding
  **Fire** or **Grenade** with the same finger. **Next grenade** changes
  the type. With two weapons, **Grenade** fires the left one.
* **A** jumps, **B** strikes and **Y** switches weapons. Tap **X** to reload
  or hold it to use something or get in a vehicle. Hold **Crouch** or tap
  **Zoom**. Labels assume the game's default controls.

At the first menu and when a level opens, the driver may spend several
seconds making drawing programs. The previous picture can stay on screen
or the screen can be black. After two seconds the app says “Preparing
the graphics. This takes longer the first time.” The message stays until
the first visible picture reaches the screen. Films have no such message.
The app saves the work the driver makes available, including on pause,
so the next start can reuse it.

Home pauses and returning resumes. The phone's Back action pauses too
and asks before it ends the game.
The **Back** button on the picture belongs to the gamepad. After losing
sound to another app for good or unplugging headphones, check the volume
and tap **Resume**.

The only manifest permission is vibration for gamepads. There is no
runtime permission prompt. The picker gives read access to the selected
tree for the copy, released on completion or deletion. There is no
network permission or analytics. **Share report** opens Android's share
sheet with the build, phone model, Android version, page size, graphics
details and filtered diagnostics from the last run. A memory placement
failure can include low address ranges without file names. Nothing is
sent automatically.

The app keeps one report in its private folder. A separate thread saves
the filtered lines at launch, then every ten seconds. A final save says
whether the player or the game ended the run. If Android stops the process,
the last complete snapshot says the run was cut off. Share it before
starting another game. The report includes

* total pictures and the mean time per picture in menus and levels.
  Loading and films are outside those two averages.
* time on the drawing thread for the game, vertex programs, other drawing,
  making programs, waiting for the chip, showing pictures and pacing.
  Work done in parallel appears only where this thread waits for it.
* what the game waited for, as part of its time: its checkpoint, a level's
  data, a map's copy on its way to storage, saves, other files, memory.
  "Processor" is the time in which the game, vertex and drawing parts had
  none. "Pictures held" counts those the game makes and does not show at a
  return to a checkpoint, a cut or a new place, three for one as on the
  console.
* active time from launch to the first visible menu or level picture and
  the number of drawing programs made by then. Pauses stop the clock.

With the decoder included, the game plays music and
any films in `bink`. Tap anywhere or press a gamepad button to skip a film.
There are no keyboard controls, network play or disc image import.
The app can pause a live game. If Android kills its process, play starts
again from the game's own saves.
