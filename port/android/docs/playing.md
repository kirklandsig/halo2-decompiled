# Playing on a phone

You need Android 11 or later on a 64-bit ARM device, a Vulkan driver and your own copy of the game.
Install the APK from [Play it](../../../README.md#play-it). Then give it your copy of the game: the image of your
disc, or the disc's files.

## Play from a disc image

1. Put the image on the phone, for example into **Download**. It is one file whose name mostly ends in `.iso`, up
   to 8 GB.
2. Open the app, tap **Choose disc image** and choose the file.
3. The page says whether the image is whole and whether it has the films. Then tap **Play**.

The game plays straight from the image. Nothing is copied, so leave the image on the phone where it is. Working maps
and saves need 2 GiB beside it. If you move or delete the image, the app says so and you choose it again.

An image in a cloud cannot be played from: copy it into the phone's own storage first. The app also says when a file is
no image of this game, is packed (ZIP, 7z, CSO, CHD) or is not whole.

The menu shows a film when nobody touches it for 75 seconds. If a small black square stands there for a moment instead,
the image probably has a short black film in that film's place, as some that were made smaller do. The report
([Share a report](#share-a-report)) says how long each film is that the game opened.

**Copy the files out of the disc image** makes a copy instead, for example when the image is on a slow card. It takes
about 4.5 GB and some minutes, and can be stopped and carried on like the copy of a folder. After it you can delete the
image.

## Put the files on the phone

Without an image, choose one way to put the disc's files on the phone.

* **With Android's picker**, open the app and tap **Choose game folder**. Choose
  the folder containing `default.xbe`, the whole `maps` folder including
  `fonts`, and optionally `bink` for the films. Use unpacked local files.
  The picker has to provide file sizes and allow continued read access.
  Allow about 4 GB for the copy and another 2 GiB for working maps and saves.
  The app checks names and sizes, then shows how much is left to copy.
  The screen stays on. **Stop copying** or leaving the app keeps the work
  so far. Keep the source files in place and unchanged. Tap **Continue copying**
  to carry on.
* **By cable**, open the app once, then put the same files straight into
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
  copies the packs with the game's files. They take the place of all packs
  that the app had.
* To add packs later, tap **Add map packs** and choose `content`, the
  folder containing it, or one pack's own folder. The app replaces each
  folder of the same name directly under `content`. If that folder holds
  several packs, include all the ones you want to keep.
* **Add map packs** works the same when you play from a disc image.
* By cable, put the folder `content` into
  `Android/data/io.github.kirklandsig.halo2port/files/game/`, beside `maps`.

A pack may lie up to four folders deep, as in the game on a PC. The app
copies each pack's own files and nothing else. The first page shows how
many packs it found, and names each folder that it left out with the reason:

| The first page says | What to do |
| --- | --- |
| a file in this folder is still packed | unpack the ZIP file into a folder of its own. The app opens no ZIP file |
| the pack lies too many folders deep | move its folder straight into `content` |
| the folder has maps but no `patch.lvl`, or a pack has no map | copy the pack again, with all its files |

Start a custom game to see the maps. Some stay hidden until your profile has
reached the last campaign level. A map made for a later version may appear
but fail to start. After the game the first page says which packs the game
could not use, and why. See [Map packs](../../docs/map_packs.md) for other
causes.

If a map is still missing or does not start, tap **Share report**. The
report identifies packs by number and leaves out folder and map names.

## Play

Tap **Play** and hold the phone either way in landscape. A gamepad takes
over from touch for player one. Unplug it to bring the buttons back.
Up to four gamepads can play. There are no keyboard controls or network play.

With the decoder included, the game plays music and the films in `bink`.
To skip a film, tap anywhere or press **A** on a gamepad. The opening film
can only be skipped once the menu has loaded.

* Press **Start** at the title or to pause in a level. Use the arrows in
  menus, **A** to choose and **B** to go back. For a profile name, use
  the arrows and **A** on the game's keyboard. **X** erases, **Light**
  inserts a space and **Start** finishes. To take the suggested name,
  press **Start** straight away. Choose **Don't Sign In** to reach the main
  menu.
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

Home pauses the game. Returning resumes it if Android has kept it running.
If Android has stopped it, you start again from the game's own saves.

To quit, use the phone's Back action and choose **End game**. You return
to the last save. The **Back** button on the picture belongs to the gamepad.
If another app takes over the sound or you unplug headphones, check the
volume and tap **Resume** when asked.

The app's first page has a button **Settings** with six choices: the wide picture, the picture stretched over the whole
screen, how the game draws, the buttons of a controller, the controller that the game shows in its pictures, and aiming
by tilting the phone. All are off or as usual until you change them, and a change counts from the next start of the game.

### The wide picture

The console could be set to a wide television, and the game then drew for 16:9 in place of 4:3. Tick **Wide picture**
and tap **OK** for the same on your phone. A level shows more to the sides, its scenes have no black bars above and
below, and two players on one screen sit side by side. The menus, the letters and the films become a third wider, as on
the console.

The picture is always whole. On a phone that is longer than 16:9 narrow bars stay at the sides, since the game never
drew anything wider, unless you also stretch the picture (below). The touch buttons lie over the edges of the wide
picture and leave its middle free.

### Stretch over the whole screen

Tick **Stretch over the whole screen** and tap **OK** when you would rather have no black bars around the picture. The
finished picture is then drawn as wide and as high as your screen. The bars that the game itself draws above and below a
story scene stay in the normal picture. **Wide picture** has none. The game shows no more than before, so on a long phone everything looks
wider than it is. On a screen of 20:9 a level is two thirds wider with the normal picture and only a quarter with **Wide
picture**, so the two go well together. On a tablet of 4:3 the wide picture looks taller instead.

The touch buttons stay where they are, over the edges of the picture. Beside the phone's camera a narrow strip stays
black, so that nothing of the game is hidden behind it.

### How the game draws

The game can work out its colors in two ways. Under **How the game draws** on the page Settings you choose one.

| Choice | What it does |
| --- | --- |
| Automatic | the game chooses by the phone's graphics chip: the exact way if the chip works on 64 or more pixels at once, else the faster one |
| Faster | the graphics chip mixes the colors itself. Some may be a hair lighter or darker than on the console, which is hard to see |
| Exact | every dot is worked out as the console did it. That is many times the work for the chip. A small one needs half a second for a picture, and even a strong one gets slow in places |

**If the game is jerky everywhere, choose Faster.** The game cannot find out how fast a chip is. Some slow chips work on
64 pixels at once as a strong one does, so **Automatic** takes the exact way on them too.

After a change the first start takes longer again, because the phone prepares the graphics anew for the other way.

### The controller's buttons

**Controller buttons** on the page Settings lists the buttons of the console's controller, each with the button of yours
that stands for it.

1. Tap a line, or go there with the controller and press **A**.
2. Press the button that you want for it, or pull the trigger at least half way. A trigger that you hold already has to
   be let go first.

If that button stood for another one, the two change places, so every line always has a button. Each change is kept at
once. **Restore default buttons** puts all of them back, and your phone's own Back leaves the page at any time. The choice holds for
every controller. The directions, the way the sticks move and the touch buttons stay as they are.

The console's controller had a white and a black button, and today's controllers have neither. The left shoulder button
(L1 or LB) stands for white, which is the light, and the right one (R1 or RB) for black, the next kind of grenade. A
controller whose buttons Android does not know shows them as Button 1, Button 2 and so on, and you can give it all
twelve here.

### The controller in the game's pictures

The console came with a big controller first and with a slimmer one later. The sign-in screen and two pages of the
game's settings show the big one. Tick **Show the slim controller** and tap **OK** to see the slim one there. Nothing
else changes.

### Aim by tilting the phone

You can turn the view by turning the phone, beside your thumb or a gamepad. It is off until you ask for it:

1. On the app's first page, tap **Settings**.
2. Choose **Always** or **Only while zoomed in**, and tap **OK**.
3. Start the game. A change counts from the next start.

| Setting | What it does |
| --- | --- |
| Speed | At 1.0 the view turns as far as the phone. At 2.0 it turns twice as far. Zoomed in, it turns less by as much as the picture is magnified |
| Swap left and right, Swap up and down | turn one direction around, each by itself. The look inversion in the game's own menu is for the stick alone |

Turn the phone as if it were a window into the game: to the right to look right, its upper edge towards you to look up.
Tilting it like a steering wheel does nothing. It moves the view of the first player, and only while you can look
around in a level. The gyroscope is off everywhere else, and always while the setting is off. On a phone without a
gyroscope the page says so.

## Share a report

On the first page, tap **Share report** before starting another game.
The app opens Android's share sheet with the build, phone model, Android
version, page size, graphics details and filtered diagnostics from the
last run. It says what lay on the two places in memory that the game
needs, which way of shading the game used and why, where the sound goes,
and of each film that the game opened its size, its length, its sound and
how far it was played, or why it did not open. "Lighter" there is the
way that the page Settings calls faster.
After a start without room for the game it lists the ranges in use below
4 GB. File names of yours are left out. Please send the whole text: some
programs cut a long one. Nothing is sent automatically.

The app asks for no network access and collects no analytics. Its only
declared permission is vibration for gamepads. The picker gives it read
access to the selected folder for copying. It gives up that access when
the copy finishes or you delete it. It keeps the access to a disc image
as long as the game plays from it.

The app keeps one report in its private folder. A separate thread saves
the filtered lines at launch, then every ten seconds. A final save says
whether the player or the game ended the run. If Android stops the process,
the last complete snapshot says the run was cut off. The report includes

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

