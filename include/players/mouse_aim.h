/* A direct drag on a phone keeps aim assist. A mouse on a PC turns it off.
   For the mouse the aim target serves tracking alone. A shot can follow it but is not corrected toward it.
   Start with shot_tracks_only, which tests for this. The functions after it send the target to other
   machines and restore it there. Two zero aim strengths tell them to use the target for tracking
   alone. A stored weapon lock travels separately. */

#ifndef MOUSE_AIM_H
#define MOUSE_AIM_H

#if GAME_BUILD

#include "base_definitions.h"
#include "float_rounding.h"
#include "simulation_aim_target.h"
#include "weapon_definition.h"

/* A flag of s_object_aim_target::aim_flags: the target serves only shots that track it. */
enum { k_aim_tracking_only = 4 };

#ifdef PORT_MOUSE_LOOK
/* Add a phone drag to the yaw and pitch rates before aim assist. */
void __fastcall port_touch_look(long controller, real seconds, real *rates, real *uninverted_pitch);

/* True for a local player using the mouse. */
bool __fastcall port_mouse_aims(long player_index);

/* Add the mouse turn in radians unless the game is paused or a script holds the view still. */
void __fastcall port_mouse_look(long player_index, real *yaw_delta, real *pitch_delta);
#else
inline void port_touch_look(long controller, real seconds, real *rates, real *uninverted_pitch) {}
inline bool port_mouse_aims(long player_index) { return false; }
inline void port_mouse_look(long player_index, real *yaw_delta, real *pitch_delta) {}
#endif

/* Returns true if the shot uses its target for tracking alone and skips aim correction.
   The player either uses the mouse here or has k_aim_tracking_only in the target's aim_flags
   from another machine. Receiving a target with two zero strengths sets that flag and restores
   the primary strength to 1. A shot without a player (NONE) never uses tracking alone.
   shot_target_is_sent checks separately whether the barrel can track the target. */
inline bool shot_tracks_only(long player_index, word flags)
{
	return player_index != NONE && ((flags & k_aim_tracking_only) || port_mouse_aims(player_index));
}

/* Returns true if the shot may include its aim target in the data sent to other machines.
   Ordinary shots always pass this test. A shot that only tracks needs a barrel that tracks the
   aim target and a positive primary aim strength, even if the weapon is in the secondary hand. */
inline bool shot_target_is_sent(long player_index, s_weapon_barrel_definition const *barrel, s_object_aim_target const *target)
{
	return !shot_tracks_only(player_index, target->aim_flags) ||
		(barrel->tracks_aim_target && target->primary_aim_strength > 0.0f);
}

/* Prepares the shot's aim target for sending. The conversion copies the target only if
   an aim strength is positive and the object has a simulation entity. Otherwise it leaves
   the result alone. A tracking-only shot then clears both strengths even if the conversion
   copied nothing. This suppresses aim correction for both hands. */
inline void send_shot_target(long player_index, s_object_aim_target *source, s_entity_aim_target *result)
{
	simulation_aim_target_to_entity(source, result);
	if (shot_tracks_only(player_index, source->aim_flags))
		result->primary_strength = result->secondary_strength = 0.0f;
}

/* Returns true if an aim target goes to the other machines. Two zero strengths say that it is only tracked. Weak help
   from a gamepad would round to the same signal, so it is not sent. Each strength is multiplied by steps for sending. */
inline bool aim_target_is_sent(s_entity_aim_target const *target, real steps)
{
	bool is_tracked = target->primary_strength == 0.0f && target->secondary_strength == 0.0f;
	real half_step = 0.5f;

	return target->entity_identifier != NONE && (is_tracked ||
		PORT_ROUNDED(target->primary_strength * steps) > half_step ||
		PORT_ROUNDED(target->secondary_strength * steps) > half_step);
}

/* Marks a target with two zero strengths for tracking alone and restores its primary strength to 1. */
inline void restore_tracking_target(s_object_aim_target *target)
{
	if (!target->primary_aim_strength && !target->secondary_aim_strength)
	{
		target->primary_aim_strength = 1.0f;
		target->aim_flags |= k_aim_tracking_only;
	}
}

/* Prepares a shot's aim target for sending. With GAME_BUILD the macro calls send_shot_target.
   The checker leaves GAME_BUILD undefined to compare functions with the original. It uses the
   console's plain conversion below. */
#define SEND_SHOT_TARGET(player_index, source, result) send_shot_target(player_index, source, result)

#else

#define SEND_SHOT_TARGET(player_index, source, result) simulation_aim_target_to_entity(source, result)

#endif

#endif
