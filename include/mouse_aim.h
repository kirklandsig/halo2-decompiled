/* Aiming with the mouse itself, which a player on a PC can ask for: what the game's source asks the port for it.
   Nothing here is in the original game or in its matching build. port/window/mouse_look.cpp answers; in a program
   without the port nobody aims so. */

#ifndef MOUSE_AIM_H
#define MOUSE_AIM_H

#if GAME_BUILD

#include "base_definitions.h"
#include "simulation_aim_target.h"

#ifdef PORT_MOUSE_LOOK
/* whether a player aims with the mouse of this PC. The game gives such a player no help with the aim */
bool port_mouse_aims(long player_index);
/* adds what the mouse turns the view by to the turn of this frame's input, in radians */
void port_mouse_look(long player_index, real *yaw_delta, real *pitch_delta);
#else
inline bool port_mouse_aims(long player_index) { return false; }
inline void port_mouse_look(long player_index, real *yaw_delta, real *pitch_delta) {}
#endif

// Either hand needs a positive primary score to track. Mark a received
// lock so neither hand bends a shot towards it.
enum { k_aim_tracking_only = 4 };

inline bool shot_tracks_only(long player_index, word flags)
{
	return player_index != NONE && ((flags & k_aim_tracking_only) || port_mouse_aims(player_index));
}

inline bool shot_target_is_sent(long player_index, void const *barrel, s_object_relevance_source const *target)
{
	return !shot_tracks_only(player_index, target->flags) || ((*(byte const *)barrel & 1) && target->first > 0.0f);
}

void simulation_aim_target_to_entity(s_object_relevance_source *source, s_aim_target_result *result);

inline void send_shot_target(long player_index, s_object_relevance_source *source, s_aim_target_result *result)
{
	simulation_aim_target_to_entity(source, result);
	if (shot_tracks_only(player_index, source->flags))
		result->primary_strength = result->secondary_strength = 0.0f;
}

#endif

#endif
