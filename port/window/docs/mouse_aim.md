# Aiming with the mouse itself

As a stick the mouse gives the game a speed, and the game's own turning speed, its ramp
and its help with the aim lie between the hand and the view. With
`HALO2_PORT_WINDOW_MOUSE_AIM=1` the view turns by an angle for each pixel of motion,
the same for a slow and a quick hand and at any number of pictures a second: a twentieth
of a degree times `HALO2_PORT_WINDOW_MOUSE`, so a full turn is 7,200 pixels. It is off by
itself, and then nothing of this section happens.

**The way of the motion.** `window_player.c` adds the motion up. Each of the game's reads of the
window's port takes what came since the read before, and `mouse_look.cpp` adds that,
once, to the turn the game has made of the sticks for that picture
(`player_control_build_action`). What no picture took, in a menu or behind a loading
screen, is gone at the next read, so the view does not jump. Only motion that the map
puts on the right stick turns the view, and `mousey~` turns it round there.

**The game's own rules stay.** The limits up and down and those of a seat hold. In a
pause, a scene or a menu, and for a dead player, the mouse turns nothing. A script that
blocks a direction blocks it for the mouse, and a lesson that waits for a look sees the
mouse's. Zoomed in, the angle is as much smaller as the picture is magnified. In a
vehicle the view turns and the vehicle follows, as with the stick. The look inversion in
the game's menu counts, its look sensitivity does not. Being stunned slows the
mouse's turn as it does the stick's.

**No help with the aim.** The game finds a target near the crosshair and does three things
with it for a player with a stick: the view slows down on it, the view turns along with
it, and a shot bends towards it. A player who aims with the mouse gets none of the three:
`player_find_aim_target` and `player_adjust_shot_direction` ask the port
(`include/mouse_aim.h`). The target itself stays: the crosshair turns red on it, a tracking
projectile follows it, a launcher locks on to it and a sword's leap ends at it. The other
players on the same screen keep their help; a gamepad that is one player with the keyboard
(`HALO2_PORT_WINDOW_PLAYER=first`) has none either.

**In a game with other PCs** each PC draws every shot, and the host decides what it hits, so
both would bend it anew towards the target that is sent along. For a player who aims with the
mouse the target is sent only with a shot whose projectiles track it. Every other shot goes
without one, and flies on all PCs where the player aimed. Both hands share a target in a
control packet. A target with two zero strengths lets a tracking weapon follow it without
helping the other hand. Older versions can read the packet but ignore such a target, so
use the same version on all PCs for tracking shots.
