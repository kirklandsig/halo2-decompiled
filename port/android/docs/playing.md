# Playing on a phone

You need Android 11 or later on a 64-bit ARM device, a Vulkan driver and your own copy of the game.
Allow 2 GiB for working maps and saves, plus about 4.5 GB if you copy the files.
Install the APK from [Play it](../../../README.md#play-it). Then give it your copy of the game: the image of your
disc, or the disc's files. After that come [map packs](#add-map-packs), [playing](#play), [settings](#settings) and
[the report](#share-a-report) that you can send when something goes wrong.

## Play from a disc image

1. Put the image on the phone, for example into **Download**. It is one file whose name mostly ends in `.iso`, up
   to 8 GB.
2. Open the app, tap **Choose disc image** and choose the file.
3. The page says whether the image is whole and whether it has the films. Then tap **Play**.

The game plays straight from the image, even if you copied the disc's files into the app earlier. Leave the image
where it is. If you move or delete the image, the app says so and uses
the earlier copy if it is still there. Otherwise choose the image again.

The app needs to keep access to the image and read its parts in any order. If your cloud service won't allow this,
copy the image to the phone. The app warns if it's incomplete, packed (ZIP, 7z, CSO, CHD) or for another game.

After 75 seconds without a press, the title screen or the main menu can show a film. If a small black square appears instead,
the image probably has a short black film in that film's place, as some that were made smaller do. The report
([Share a report](#share-a-report)) says how long each film is that the game opened.

**Copy the files out of the disc image** makes a copy instead, for example when the image is on a slow card. It takes
a few minutes. You can tap **Stop copying** and later **Continue copying**. Once the app says
your copy is ready, you can delete the image.

## Put the files on the phone

Without an image, choose one way to put the disc's files on the phone.

* **With Android's picker**, open the app and tap **Choose game folder**. Choose
  the folder containing `default.xbe`, the whole `maps` folder including
  `fonts`, and optionally `bink` for the films. Use unpacked local files.
  The picker has to provide file sizes and allow continued read access.
  The app checks names and sizes, then shows how much is left to copy.
  The screen stays on. **Stop copying** or leaving the app keeps every file
  that is finished. Keep the source files in place and unchanged. Tap
  **Continue copying** to carry on. The file that was only half copied starts
  again, so that no damaged file stays if the phone lost its power meanwhile.
* **By cable**, open the app once, then put the same files straight into
  `Android/data/io.github.kirklandsig.halo2port/files/game/` on the
  phone's shared storage. For example, the file at the top is
  `game/default.xbe`. Return to the app to have it check the folder.
  If the computer cannot see that folder, use the picker. A device without
  a picker, such as some television boxes, can only be filled this way.

When the app says your copy is ready, tap **Play**.

Two buttons on the first page change the copy that the app has:

* **Replace game files** puts another copy in its place, also in the place
  of a cable install. It needs space for both until it finishes.
  Your map packs stay unless the new copy brings packs of its own.
* **Delete the app's copy of the game** deletes the app's own copy alone,
  with its map packs and what you put there by cable. Your disc image, the
  folder you copied from, your saves and your settings stay. Uninstalling
  the app removes all its files, including saves.

## Add map packs

Put [your own packs](../../docs/map_packs.md#map-packs) in a folder called `content`, each in a folder of its own.

* If `content` lies beside `maps` when you choose the game folder, the app
  copies the packs with the game's files. They take the place of all packs
  that the app had.
* To add packs later, tap **Add map packs** and choose `content`, the
  folder containing it, or one pack's own folder. The app replaces each
  folder of the same name directly under `content`. If that folder holds
  several packs, include all the ones you want to keep.
* **Add map packs** works the same when you play from a disc image.
* By cable, put the folder `content` into
  `Android/data/io.github.kirklandsig.halo2port/files/game/`.
  If you play from an image, there need be no `maps` folder there.

The app copies each pack's own files. The first page shows how many it found and any problems.

| The first page says | What to do |
| --- | --- |
| a file in this folder is still packed | unpack the ZIP file into a folder of its own. The app opens no ZIP file |
| the pack lies too many folders deep | move its folder straight into `content` |
| the folder has maps but no `patch.lvl`, or a pack has no map | copy the whole pack. It needs a `.map` file and either `patch.lvl` or `patch_v3.lvl` |

Start a custom game to see the maps. After play the first page says which packs failed and whether
copying them again can help. Check for [hidden maps and different versions](../../docs/map_packs.md#if-a-map-is-missing-or-a-match-will-not-start).

If a map is still missing or does not start, tap **Share report**. The
report identifies packs by number and leaves out folder and map names.

## Play

Tap **Play** and hold the phone either way in landscape. The buttons are
on the screen from the start. To play with a gamepad, press one of its buttons,
or push a stick or trigger at least half way. The first gamepad used this way
plays for player one, and the touch buttons disappear. In play, touch the
screen once to bring them back without pressing a button. They also come
back when that gamepad is gone.

Up to four gamepads can play: the second one used plays for player two, and so
on. There are no keyboard controls. To play on two devices, turn on
[System Link in your Wi-Fi](#system-link-in-your-wi-fi).

The game plays music and the films in `bink`, unless your build of the app
leaves out the decoder for both.
To skip a film, tap anywhere or press **A** on a gamepad. The opening film
can only be skipped once the menu has loaded, and the credits not at all.

* Press **Start** at the title or to pause in a level. Use the arrows in
  menus, **A** to choose and **B** to go back. On the first start, press
  **A** to make a profile. For a profile name, use
  the arrows and **A** on the game's keyboard. **X** erases, **Light**
  inserts a space and **Start** finishes. To take the suggested name,
  press **Start** straight away.
* Drag on the left to move. Lift and start anywhere free to center the
  stick there. Drag on the right to look. You can also drag while holding
  **Fire** or **Grenade** with the same finger. **Next grenade** changes
  the type. With two weapons, **Grenade** fires the left one.
  To fire both with **Fire**, turn on **Fire both weapons with one button** in **Settings**.
  You can still drag to aim or use **Tap to hold**. If you lose one weapon, **Fire** keeps
  firing the other without throwing a grenade.
  In a level the labels **Drag to move** and **Drag to look** show the two
  places. Both disappear when you first touch either place. You see them only
  while you can look around, and never in a menu.
* **A** jumps, **B** strikes and **Y** switches weapons. Tap **X** to reload
  or hold it to use something or get in a vehicle. Hold **Crouch** unless
  you chose [Tap to crouch](#tap-to-crouch). Tap **Zoom** to zoom in.
  Labels assume the game's default controls.

At the first menu and when a level opens, the driver may spend several
seconds making drawing programs. The previous picture can stay on screen
or the screen can be black. After two seconds the app says “Preparing
the graphics. This takes longer the first time.” The message stays until
the first visible picture reaches the screen. Films have no such message.
The app saves the work the driver makes available, including on pause,
so the next start can reuse it.

Home pauses your game. In System Link the other players go on. Returning resumes it if Android has kept it running.
If Android has stopped it, you start again from the game's own saves.

To quit, use the phone's Back action and choose **End game**. A campaign
level that you play alone saves your last checkpoint first, as the game's own
**Save and Quit** does. The game shows its menus for a moment, without sound,
and ends after some seconds. If Android ends the app itself, only the
last save is left. The touch button **Back** does
something else: it stands for Back on the console's controller, which shows
the scores.
If another app takes over the sound or you unplug headphones, check the
volume and tap **Resume** when asked.

## Settings

On the app's first page, tap **Settings**. This is where you choose a wide picture and other options
that use [`settings.txt` on a PC](../../docs/settings.md#the-players-file). Tap **OK** to keep your changes.
**Controller buttons** and **Arrange the touch buttons** save their own changes. All changes take effect
the next time you start the game. A controller here means a gamepad.

| Touch setting | At first | What it does |
| --- | --- | --- |
| Fire both weapons with one button | Off | With a weapon in each hand, **Fire** fires both and **Grenade** fires just the left one. Only the touch buttons change. A guest who joins a game keeps separate triggers. |

### System Link in your Wi-Fi

**Everyone needs the same build** and a copy of the map you want to play.
Use a local network you trust. Anyone on it can see the game and try to join.
You need neither an internet connection nor an online account.

**Two phones** (Android build 26 or later). A match between two real phones is still untested.

1. Join the same Wi-Fi on both phones. Or turn on one phone's hotspot and
   join it from the other phone.
2. On each phone open the app's **Settings**, tick **System Link in your Wi-Fi**,
   tap **OK**, then **Play**. The switch starts off and stays as you leave it.
3. On both devices choose **System Link** on the main menu and press **A**
   at sign-in. One player chooses **Create New Game**. Within a few seconds
   the game should appear on the other phone. Select it there to join the lobby.
4. The host chooses the map and game type in **Game Setup**, returns to the
   first tab and presses **A** to start the countdown.

**A phone and a PC**

Nobody has tried this yet. Windows and Android number builds separately. Match the source
revision. Connect the PC to the same Wi-Fi or by cable to
the same router. Follow step 2 on the phone. On the PC allow the game on
your private network and check [the firewall](../../online/docs/playing_together.md#3-check-the-firewall).
Then follow steps 3 and 4 on both. **Enter** on the PC acts as **A**.

**If the list stays empty**, check that both devices have a Wi-Fi or home
network IPv4 address. Mobile data alone won't work. Some guest networks
and hotspots keep players apart or block the search. Try another network
and open **System Link** again.

Keep the game in front during a match. If you switch apps, lose Wi-Fi
or get another address, a short interruption can pass without losing
your place. The other players may carry on without you after a longer
break. Return to the same network, go back to **System Link** and join
again. If the host has gone and there is no game left, create another.

### The wide picture

The console could be set to a wide television, and the game then drew for 16:9 in place of 4:3. Tick **Wide picture, 16:9**
and tap **OK** for the same on your phone. A level shows more to the sides, its scenes have no black bars above and
below, and two players on one screen sit side by side. The menus, the letters and the films become a third wider, as on
the console.

The picture is always whole. On a phone that is longer than 16:9 narrow bars stay at the sides, since the game never
drew anything wider, unless you also stretch the picture (below). The touch buttons lie over the edges of the wide
picture. The usual layout leaves the middle free and keeps the buttons clear of the ammunition and grenade counters
in the upper corners. You can [move the buttons](#arrange-the-touch-buttons).

### Stretch over the whole screen

Tick **Stretch over the whole screen** and tap **OK** when you would rather have no black bars around the picture. The
finished picture is then drawn as wide and as high as your screen. The bars that the game itself draws above and below a
story scene stay in the normal picture. **Wide picture, 16:9** has none. The game shows no more than before, so on a long phone everything looks
wider than it is. On a screen of 20:9 a level is two thirds wider with the normal picture and only a quarter with **Wide
picture, 16:9**, so the two go well together. On a tablet of 4:3 the wide picture looks taller instead.

The touch buttons stay where you put them. Beside the phone's camera a narrow strip stays black, so that nothing of
the game is hidden behind it.

### The game's language

In **Settings**, tap **The game's language**, choose a language and tap **OK**. The change takes effect the next
time you start the game. If you had **Play in English** ticked, English stays selected.

The first choice, **The phone's language**, is the default. The game knows English, 日本語, Deutsch, Français,
Español, Italiano, 한국어 and 中文. It uses English for any other phone language.

If your disc has no text in the language you choose, some menu items may be blank. The voices come from your
copy of the game.

### How the game draws

The game can work out its colors in two ways. Under **How the game draws** on the page Settings you choose one.

| Choice | What it does |
| --- | --- |
| Automatic | the game chooses **Faster** on Qualcomm's chips (Adreno) and on any chip that works on fewer than 64 pixels at once or does not say. Otherwise it chooses **Exact** |
| Faster | the graphics chip mixes the colors itself. Some may be a hair lighter or darker than on the console, which is hard to see |
| Exact | every dot is worked out as the console did it. That is many times the work for the chip. Even a fast phone can slow down in places |

**If the game is jerky everywhere, choose Faster.** The game cannot tell how fast a chip is.
Choose **Exact** for the console's colors to the last step if your phone is strong enough.

After a change the first start takes longer again, because the phone prepares the graphics anew for the other way.

### What to try on a slow phone

A tester finished the campaign on a moto g13. With **Second processor core for drawing** and **Simpler models**
it comes close to 30 pictures a second. A Pixel 11 Pro and a Retroid Pocket 6 hold 30.
Replay the same stretch alone. Tap [Share report](#share-a-report) after **each run**.

1. Choose **Faster** under **How the game draws**. Play once with all five boxes below clear.
2. Tick **Second processor core for drawing** first. Try just one box per run.
3. Clear that box and try **Simpler models**. Look for changes in scenery and shadows.
4. Clear **Simpler models** and try **Let the graphics chip finish the triangles**.
   Check the ends of text and the edges of menu panels too.
5. Clear that box and try **Let the graphics chip show the picture**.
6. Clear that box and try **Keep the game on the fast processor cores**, then try it with **Second processor core for drawing**.
7. Tick all the boxes that helped and play once more.
8. Compare the `levels` mean on the `Pictures` line with the first run. A lower time per picture is better.
9. Send the settings and what changed for each run. Include `Pictures`, `Fast cores`, `Time in ms`, `Of showing in ms`,
   `Waiting in ms` and all lines starting with `graphics: fast cores`, `graphics: corners:` or `window: showing pictures`.

### Simpler models

**Simpler models** starts off.
With one player on the phone, you get the look of the original game when
four players shared one screen. The game draws simpler objects and leaves
out shadows and some small scenery. Your arms and weapons keep their usual detail.

### A second processor core for the drawing

Usually one processor core runs the game and prepares each picture for the graphics chip.
Tick **Second processor core for drawing (a try-out)** and tap **OK** to let the game
start its next step while another core finishes the picture. The game waits if it needs
the picture before it's ready. The setting starts off.

**Keep the game on the fast processor cores (a try-out)** starts off. If the app can tell at least two fast cores
from slower ones, it asks Android to use the fast ones for the game and any second drawing thread. It checks the kind
of core first; this detection has not yet been tried on a phone.

### Finishing triangles on the graphics chip

**Let the graphics chip finish the triangles (a try-out)** starts off.
With **Faster** shading it can save the processor some work.
**Exact** shading ignores this choice.

### Showing the picture on the graphics chip

**Let the graphics chip show the picture (a try-out)** starts off.
It can show a picture sooner by leaving it on the chip. Try the same view
with the box ticked and clear. Check the brightness, edges and black bars
after turning the phone and after returning to the game.

The report names this setting when it's on. `window: showing pictures` counts uploads and pictures shown
directly. The game uploads films, loading screens, software pictures and everything through the first visible
menu or level picture. Compare the same "showing" rows in both runs.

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

### Arrange the touch buttons

**Arrange the touch buttons** on the page Settings shows the buttons and the stick on the whole screen, where they are in
play. Behind them you see the shape of your picture, with its black bars if it has any, and the places of its two counters.

1. Drag a button or the stick to another place. The one you touched last has a white ring.
2. Tap **−** or **+** in the first row to make the marked button or stick smaller or larger.
   For example, select **LT Grenade** and go to **200%** to double its width. Drag it clear of
   the other buttons. The second row changes the size of all the controls together.
3. To leave a button out of play, tap it and then **Hide button**. It stays faint on this page.
   For the flashlight, select **Light**. Tap the faint button and then **Show button** to bring it back.
   The stick and **Start** always stay on.
4. To keep a button down, tap it and turn on **Tap to hold**. In play, tap once to hold and again to let go.
   The button stays lit. Try **LT Grenade** to keep firing the left weapon while you steer. You can still drag
   from either trigger to aim. **Start**, **Back** and the arrows have no such choice.
5. Tap **Done** to keep the layout. **All as at first** restores the buttons and clears **Tap to hold** except for
   **Crouch**, which keeps its setting.

Tap beside the buttons to hide the keys, for example when a button lies under them, and once more to show them.

| What | How far it goes |
| --- | --- |
| Size | one control from 50 to 200 percent, all together from 80 to 130. A button stops shrinking at about 7 mm across, or at its usual size if that is smaller. Enlarging all controls can move a button inward to fit |
| Place | drag a button to either edge, even onto a black bar or the strip where Android shows its navigation buttons or takes a swipe. The button stays clear of the camera and any rounded corners Android reports |
| Changing the picture or turning the phone around | **Wide picture, 16:9** and **Stretch over the whole screen** leave your buttons in place. When you turn the phone, the buttons follow the safe edges on either side |
| Two buttons over each other | they may touch or overlap a little. A larger overlap gives both a red ring and the page names them. A finger presses the one whose middle is nearer. The app stops you from moving their centers too close together |
| The stick | it stays in the left half. The larger its circle, the farther your thumb goes for a full run. Start a drag to move on the left or to look on the right, clear of the strip where Android takes swipes |
| Another screen | on the other screen of a folding phone each button that you moved keeps its distance from the edge, or comes closer to it where there is less room |

If you leave the page with the phone's own Back, it asks whether to keep your changes.

### Tap to crouch

Usually you hold **Crouch** and lift your finger to stand. To use one tap, tick **Tap to crouch** in **Settings**
and tap **OK**. This is the same choice as **Tap to hold** for **Crouch**. Tap once to crouch and again to stand.
You can crouch at a full run. When you press **Crouch** or double tap for it, the app briefly reduces your
movement, then restores the full push of the stick.

All buttons held by a tap let go in menus and scenes, when you pause or leave the game, switch apps or take over with player one's gamepad.
They also let go when the game goes half a second without letting you look around, as when a level loads.

### Double tap

In **Settings**, use **Double tap on the left** and **Double tap on the right** to choose a button for each half
of the screen. Both start at **Nothing**. You can choose **A Jump**, **B Melee**, **X Use/reload**, **Y Weapon**,
**LT Grenade**, **Zoom**, **Crouch** or **Light**, even if you hid that button. Tap **OK** to keep your choices.

Tap twice quickly with one finger in the same free spot. Keep the first tap short and still.
The second touch presses the button as soon as it lands. You can drag from there to move or look around.
You can also steer on the other half, hold **Fire** or double tap on both halves at once.

Usually the button gets a short press. With **Tap to hold** on, double tap once to hold and again to let go.
You can also tap the lit button to let go. A hidden button always gets a short press.

### Look around by touch

On the app's first page, tap **Settings** and find **Look around by touch**.
Choose **How a drag turns the view**, set the sliders and tap **OK**. The changes take effect the next time you play.
Drag on the right side of the screen or start on **Fire** or **Grenade**. You can tilt the phone at the same time.

| What you want | What to try |
| --- | --- |
| The usual feel | **Like a thumbstick**, both sliders at **1.0** |
| Faster up and down on foot | **Like a thumbstick** with **Up and down** at **2.0** |
| The same turn on foot, in a vehicle and at a turret | **Directly**, both sliders at **1.0** |
| A big turn with weak hands or small movements | **Directly** with **Speed** at **2.0** or more. At **2.0** a 10 mm drag turns you 30 degrees |

**Speed** goes from 0.2 to 6.0 and counts both ways. **Up and down** goes from 0.5 to 4.0 and multiplies
that speed for vertical drags alone. The app measures your drag in millimeters. If the phone reports the wrong
screen size, adjust **Speed** to suit your hand.

**Like a thumbstick** pushes the game's right stick. On foot the game turns half as fast up and down as
sideways. Try **Up and down** at 2.0 to even them out. Once the stick is all the way over, a faster drag
cannot push it farther. Your profile's look sensitivity sets the base turn rates, but a vehicle seat or
turret can set its own rates for either direction.

Above 1.0 a quick flick can keep turning the view after you lift your finger. The most it can carry on is
a fifth of a second for each 1.0 above that. For example, at **Speed** 2.0 and **Up and down** 1.5,
that is 0.2 seconds sideways and 0.4 seconds up or down. Touch a free spot on the right to stop it.

**Directly** turns by distance. With both sliders at 1.0, each millimeter turns the view 1.5 degrees in
either direction. A quick drag and a slow one turn you just as far. There is no top speed or extra turn
after you stop. The game's look sensitivity has no effect here. Zoom, stun, help with your aim and the
limits on how far you can look up or turn in a seat still apply.

### Aim by tilting the phone

You can turn the view by turning the phone, beside your thumb or a gamepad. It is off until you ask for it:

1. On the app's first page, tap **Settings**.
2. Choose **Always** or **Only while zoomed in**, and tap **OK**.
3. Start the game. A change counts from the next start.

| Setting | What it does |
| --- | --- |
| Speed | At 1.0 the view turns as far as the phone. At 2.0 it turns twice as far. Zoomed in, it turns less by as much as the picture is magnified |
| Swap left and right, Swap up and down | turn one direction around, each by itself. The game's look inversion applies to sticks and drags. Tilt has its own switches |

Turn the phone as if it were a window into the game: to the right to look right, its upper edge toward you to look up.
Tilting it like a steering wheel does nothing. It moves the view of the first player, and only while you can look
around in a level. With **Only while zoomed in**, the gyroscope stays ready between zooms. It stays off when
the setting is off. If the phone has no gyroscope, the page says so.

## Share a report

On the first page, tap **Share report** before changing any settings or starting another game.
The app adds your current settings to the report of the last run.
The app opens Android's share sheet with the build, phone model, Android
version, page size, graphics details and filtered diagnostics from the
last run. It says what occupied the two places in memory that the game
needs, how the game drew the picture and why, and where the sound went.
"Lighter" in the report means **Faster** in **Settings**. For each film that
the game opened it gives the size, length, sound and how far it played,
or why it did not open. One line names the gamepads that
Android lists, by their names and the numbers of maker and product, and says
which of them were used. Some phones list a part of the phone itself as a
gamepad, so the line can name one that you do not have. The app leaves out
names containing an apostrophe or `@`. Check the other names before sharing.
After a start without room for the game it lists the ranges in use below
4 GB. File names of yours are left out. Please send the whole text. Some programs cut a long one.

The app collects no analytics and sends no report on its own. Alongside
vibration for gamepads, it declares Android's Internet and Wi-Fi multicast
permissions for [System Link](#system-link-in-your-wi-fi). With the switch
off the game opens no sockets. With it on, the game exchanges search and
play messages only on local Wi-Fi or a hotspot. It releases the Wi-Fi
multicast lock when you leave the game.

The picker gives it read
access to the selected folder for copying. It gives up that access when
the copy finishes or you delete it. It keeps the access to a disc image
as long as the game plays from it.

The app saves one report in its private folder at launch and every ten seconds. Snapshots say `Run cut off` during play
and `Run ended by itself` during shutdown. The final report says whether you or the game ended the run. It includes

* total pictures and the mean time per picture in menus and levels.
  Loading and films are outside those two averages.
* which cores count as fast. `graphics: fast cores by` gives the method and,
  where measured, how often each thread finished its part of a picture on a fast core.
* time spent on the game, vertex programs, other drawing,
  making programs ("driver" in the report), waiting for the chip, showing
  pictures and pacing, which is the wait until the next picture is due.
  With a second core the game and drawing can run at the same time, so
  the parts can add up to more than the time the pictures took.
* four times included in "showing". The window waits to reuse an upload
  ("window fence", skipped for direct pictures), asks Android for an image
  ("acquire"), submits the commands ("submit") and asks Android to display the image
  ("present"). These measure time inside the calls, including waits.
  The rest of "showing" includes preparing the pixels and handing them to
  the window. A report taken during play can catch a picture partway through.
* what the game waited for, as part of its time: its checkpoint, a level's
  data, a map's copy on its way to storage, saves and other files. "Memory"
  counts every wait without file work, also one for another thread.
  "Processor" estimates time off the processor during game and drawing work.
  It can include waits the game does not count separately. "Pictures held" counts pictures the game makes
  without showing them. After a return to a checkpoint, a cut or a change of scene it can hold two back
  while textures and geometry load.
* active time from launch to the first visible menu or level picture and
  the number of drawing programs made by then. Pauses stop the clock.

