# The shapes: shaders made before they are needed

Making a pipeline takes tens of milliseconds and more, and the draw that needs
it stands still for it; most of a player's longest stops are this. So they are
made ahead, on threads of their own, from three sources:

1. **the file** (`graphics_shapes.c`, `HALO2_PORT_SHAPES`): the shapes earlier
   runs drew with, up to 512. As many as fit are made at the start; the rest
   when a level comes that may draw with them. It holds the backend's own
   numbers, nothing of the game's data, and survives being cut off or damaged;
2. **the game's own passes** (`graphics_own.c`): the menus' and films' pictures,
   the glow, the fog, the sprites, the motion sensor, the marks shots leave, the weather.
   They are the game's code, so all 137 are known before anything is loaded; 38
   of them meet nearly every run (`HALO2_PORT_OWN_SHAPES`). They are made before
   the file's, and their places are kept free of it;
3. **a level's materials** (`graphics_level.c`, `HALO2_PORT_LEVEL_SHAPES`): when
   the game has loaded a level, everything its materials draw with is in its
   memory, and so are the trails that shots and sparks leave. At the level's
   first clear, behind the loading screen, the file walks them, sets the device's
   states as the game would for each pass (with the stipple too, as an object
   fades), asks the backend for the shape's key and puts the states back. Nothing
   of the data is kept. Every address is looked at before it is read, so a
   damaged table ends the walk and not the game. The game waits up to four
   seconds while a thread for each processor but one makes them, eight at most;
   what is not done then goes on beside it, on fewer threads.

**Which first.** What the file knows of the level and what this run drew in it
before, then the passes drawn in another level, then the likeliest
(`port_level_chance`), and last the open forms of what the file has settled,
which would take a second place each from shapes never drawn yet.

**How many.** On a card all of a level's, while the program has 512 MB of
addresses to spare, which the driver's data take too. Where the processor draws
the 120 likeliest, as each pipeline takes 2.5 MB of them and more, and beside
them what was drawn before. The menus always draw the same few pictures: once
they were there for 20 seconds they get what they drew and 30 more.

**Given back.** With more than the room full the pipelines longest unused go,
but none used in the last 20 seconds; where the processor draws, after ten
minutes in any case, except what was made for the level that is played. Never
one a command still uses, or one a draw has asked for and not yet had. All that
a level may draw with counts as used when it comes; of those the ones never
drawn go first, the least likely before the rest. When a level goes, what was
made ahead for it is handed to the next one's list.

**A refused pipeline** is asked for again after 30 seconds, four times at most,
and at each level's coming. Until then its draws take the open shape's, which
draws the same, and only without that go to the software path.

## The driver's finished code, kept from start to start

A shape made ahead still has to be compiled by the driver, and the first time
on a computer that is most of the work. `graphics_code.c` keeps what the driver
made of them, in the port's own folder where that is there already.
`HALO2_PORT_DRIVER_CODE=0` turns all of it off. A driver uses one of two places:

- **`driver-code.bin`**: the bytes of the interface's cache object, which every
  pipeline is made with. They are written on a thread of their own, 20 seconds
  after a pipeline was made and when the device goes. The file holds 32 MB at
  most; an object that has outgrown it is begun anew at the next start.
- **`driver-code/`**: the drivers of the Mesa project (on Linux nearly every one
  but Nvidia's, and `llvmpipe`) give that object nothing and keep their code in a
  folder, by default one for all programs together, where other programs' code
  pushes the game's out. The device names them a folder of the game's own, of
  256 MB at most, and only when the player has set nothing about that store. Not
  on Windows, where no such driver is met.

A driver handed bytes that are not its own may end the program. So the file's
go only to the card, the driver and the driver's version that made them, whole
and unchanged by a hash over all of them; a file that fails any of this is
deleted. A new one is written beside the old one and then takes its name.
