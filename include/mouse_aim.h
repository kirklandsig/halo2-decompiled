/* Aiming with the mouse itself, which a player on a PC can ask for: what the game's source asks the port for it.
   Nothing here is in the original game or in its matching build. port/window/mouse_look.cpp answers; in a program
   without the port nobody aims so. */

#ifndef MOUSE_AIM_H
#define MOUSE_AIM_H

#if GAME_BUILD

#include "base_definitions.h"

#ifdef PORT_MOUSE_LOOK
/* whether a player aims with the mouse of this PC. The game gives such a player no help with the aim */
bool port_mouse_aims(long player_index);
/* adds what the mouse turns the view by to the turn of this frame's input, in radians */
void port_mouse_look(long player_index, real *yaw_delta, real *pitch_delta);
#else
inline bool port_mouse_aims(long player_index) { return false; }
inline void port_mouse_look(long player_index, real *yaw_delta, real *pitch_delta) {}
#endif

/* Whether the other machines of a network game are told the target of a player's shot from this barrel. They work
   the shot out again and bend it towards the target, so for a player who aims with the mouse they get one only if
   the projectiles track it (bit 0 of the barrel's flags). */
inline bool shot_target_is_sent(long player_index, void const *barrel_definition)
{
	return !port_mouse_aims(player_index) || (*(byte const *)barrel_definition & 1) != 0;
}

#endif

#endif
