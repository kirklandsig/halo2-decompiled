/* On the PC a mouse can turn the view without aim assist. A tracking weapon can still send its lock
   to the other machines with both aim strengths set to zero. */

#ifndef MOUSE_AIM_H
#define MOUSE_AIM_H

#if GAME_BUILD

#include "base_definitions.h"
#include "simulation_aim_target.h"
#include "weapon_definition.h"

enum { k_aim_tracking_only = 4 };

#ifdef PORT_MOUSE_LOOK
/* True for a local player using the mouse. */
bool port_mouse_aims(long player_index);

/* Add the mouse turn in radians unless the game is paused or a script holds the view still. */
void port_mouse_look(long player_index, real *yaw_delta, real *pitch_delta);
#else
inline bool port_mouse_aims(long player_index) { return false; }
inline void port_mouse_look(long player_index, real *yaw_delta, real *pitch_delta) {}
#endif

/* On receipt, two zero strengths for a target set k_aim_tracking_only and restore the primary
   strength to 1. A shot without a player (NONE) never uses tracking alone. */
inline bool shot_tracks_only(long player_index, word flags)
{
	return player_index != NONE && ((flags & k_aim_tracking_only) || port_mouse_aims(player_index));
}

/* Ordinary shots pass this test. For tracking alone, either hand needs a positive primary score
   and a barrel that tracks the aim target. */
inline bool shot_target_is_sent(long player_index, void const *barrel, s_object_relevance_source const *target)
{
	return !shot_tracks_only(player_index, target->aim_flags) || ((*(byte const *)barrel & (int)k_barrel_track_aim) && target->primary_aim_strength > 0.0f);
}

/* Send the target entity but suppress both hands' aim correction for a tracking-only shot. */
inline void send_shot_target(long player_index, s_object_relevance_source *source, s_aim_target_result *result)
{
	simulation_aim_target_to_entity(source, result);
	if (shot_tracks_only(player_index, source->aim_flags))
		result->primary_strength = result->secondary_strength = 0.0f;
}

#endif

#endif
