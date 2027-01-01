# Aiming with the mouse itself

By default the mouse moves the right stick. The game decides how fast the view turns,
how it speeds up and how much help the player gets with the aim.

To turn the view directly, set `HALO2_PORT_WINDOW_MOUSE_AIM=1` in
[`settings.txt`](../../README.md#settings) on Linux or Windows, or in
[`options.txt`](../../macos/README.md) in the Mac app. Save the file and restart
the game. Moving the mouse the same distance slowly or quickly should turn the
view by the same angle.

Each unit of motion the window accepts adds 0.05 degrees times `HALO2_PORT_WINDOW_MOUSE` to the turn,
whatever the frame rate. Windows reports relative motion in raw counts. At sensitivity 1,
a full turn takes 7,200 units before zoom or stun slows it down.

**How the motion reaches the game.** `window_player.c` adds up the mouse motion
between reads of the keyboard's gamepad port. In `player_control_build_action`
the game first works out the turn from the sticks. It then calls `port_mouse_look`
in `mouse_look.cpp` to add the mouse's turn once for that picture. The next read
discards any unused turn, so the view does not jump after a menu or a load.

Only motion assigned to the right stick in the [key map](controls.md#your-own-keys)
turns the view directly. Use `righty:mousey~` to reverse the up and down motion.

**The game's own rules stay.** The game still limits how far you can look up and
down and how far you can turn in a vehicle seat. The mouse cannot turn the view
while the game is paused, while a menu or scene blocks input or while the player
has no unit to control. A script can block a direction or wait for the player to
look that way with the mouse. At twice the magnification the same motion turns the view
half as far by default. `HALO2_PORT_WINDOW_MOUSE_ZOOM` multiplies that turn.
In a vehicle the view turns and the vehicle follows, as with the stick. The look inversion in
the game's menu counts, its look sensitivity does not. Being stunned slows the
mouse's turn as it does the stick's.

**A tilted phone** turns the view through the same place
([the phone's turn](../../android/docs/app_calls.md#the-phones-turn)). It has a speed and
an inversion of its own, and its player keeps the help with the aim.

**No help with the aim.** The game finds a target near the crosshair and does three things
with it for a player with a stick: the view slows down on it, the view turns along with
it, and a shot bends toward it. A player who aims with the mouse gets none of the three:
`player_find_aim_target` and `player_adjust_shot_direction` ask the port
(`include/players/mouse_aim.h`). The target itself stays: the crosshair turns red on it, a tracking
projectile follows it, a launcher locks on to it and a sword's leap ends at it. The other
players on the same screen keep their help. A gamepad that
[shares the keyboard's port](controls.md) loses the same three kinds of help,
even when the player uses the stick.

**In a game with other PCs** a receiving PC can fire a shot locally from a
control packet or receive a separate shot event. In either case it needs to
know whether to correct the shot toward the target.

For a player aiming with the mouse, the sender includes the aim target only
when a shot can track it. Both hands share one target in a control packet.
The sender sets both aim strengths to zero. The receiver takes that to mean
that a projectile may track the target but neither hand gets help with the shot.
A weapon's stored lock travels separately.
Use the same version on all PCs so they agree on what the two zeros mean.
