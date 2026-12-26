/* How an actor gets out of the way of a hazard or of its target: avoiding a hazard on foot (behavior 0x2d)
   or as a driver (0x58), the triggers for a dive (0x2f) and for an evade to the side (0x2e), and the
   choice of the dive animation. */

#ifndef ACTOR_BEHAVIOR_EVASION_H
#define ACTOR_BEHAVIOR_EVASION_H

#include "base_definitions.h"
#include "layout_checks.h"

#define k_hazard_reaction_margin 3.0f

// The first four fields govern a sideways evade. A dive can lead directly into retreat.
struct s_character_evade_settings
{
	real minimum_pressure;
	real cooldown_time;
	real evade_chance;
	real proximity_threshold;
	real retreat_chance;
};
CHECK_OFFSET(s_character_evade_settings, retreat_chance, 0x10);

struct point2f;
struct s_slot_handler_1;
struct s_slot_handler_0;
struct s_slot_handler_2;

/* Tests the hazard's next 1.5 seconds against the actor and its destination. */
void __fastcall actor_check_threat_path(
	long actor_index, real extra_clearance, bool *near_point, bool *near_actor, bool *near_segment);

// Test clearance in the requested direction and choose a playable dive or evade.
bool __fastcall actor_try_dive_animation(
	long actor_index, point2f const *heading, short side, real distance, real vertical_distance);

extern s_slot_handler_1 g_actor_behavior_rally_group;
extern s_slot_handler_0 g_actor_behavior_dive_trigger;
extern s_slot_handler_2 g_actor_behavior_avoid_threat;
extern s_slot_handler_2 g_actor_behavior_driver_evasion;
extern s_slot_handler_0 g_actor_behavior_evade_trigger;

#endif
