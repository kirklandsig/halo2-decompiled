# Aiming with the mouse itself

By default the mouse moves the right stick. The game decides how fast the view turns,
how it speeds up and how much help the player gets with the aim.

Set `HALO2_PORT_WINDOW_MOUSE_AIM=1` in `settings.txt` to turn the view directly. Each
pixel of motion turns it 0.05 degrees times `HALO2_PORT_WINDOW_MOUSE`, whatever the
mouse's speed or the frame rate. At the default sensitivity of 1, a full turn takes
7,200 pixels before zoom or stun slows it down.

**The way of the motion.** `window_player.c` adds the motion up. The keyboard and mouse
stand in one of the game's four gamepad ports. Each time the game reads that port,
it takes what came since the read before, and `mouse_look.cpp` adds that,
once, to the turn the game has made of the sticks for that picture
(`player_control_build_action`). What no picture took, in a menu or behind a loading
screen, is gone at the next read, so the view does not jump. Only motion assigned to the
right stick in the [key map](controls.md#your-own-keys) turns the view. `mousey~`
reverses the mouse's up and down motion.

**The game's own rules stay.** The limits up and down and those of a seat hold. In a
pause, a scene or a menu, and for a dead player, the mouse turns nothing. A script that
blocks a direction blocks it for the mouse, and a lesson that waits for a look sees the
mouse's. Zoomed in, the angle is as much smaller as the picture is magnified. In a
vehicle the view turns and the vehicle follows, as with the stick. The look inversion in
the game's menu counts, its look sensitivity does not. Being stunned slows the
mouse's turn as it does the stick's.

**A tilted phone** turns the view through the same place
([the phone's turn](../../android/docs/app_calls.md#the-phones-turn)). It has a speed and
an inversion of its own, and its player keeps the help with the aim.

**No help with the aim.** The game finds a target near the crosshair and does three things
with it for a player with a stick: the view slows down on it, the view turns along with
it, and a shot bends towards it. A player who aims with the mouse gets none of the three:
`player_find_aim_target` and `player_adjust_shot_direction` ask the port
(`include/players/mouse_aim.h`). The target itself stays: the crosshair turns red on it, a tracking
projectile follows it, a launcher locks on to it and a sword's leap ends at it. The other
players on the same screen keep their help; a gamepad that is one player with the keyboard
(`HALO2_PORT_WINDOW_PLAYER=first`) has none either.

**In a game with other PCs** each PC draws every shot, and the host decides what it hits, so
both would bend it anew towards the target that is sent along. For a player who aims with the
mouse only a tracking weapon needs the target. Both hands share one target in a control
packet. The sender sets both aim strengths to zero. The receiver takes that to mean
that a projectile may track the target but neither hand gets help with the shot.
Use the same version on all PCs so they agree on what the two zeros mean.
