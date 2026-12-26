/* Actors dodge nearby targets and avoid hazards on foot or at the wheel. The rally group chooses when to
   return to combat. */

#ifndef ACTOR_BEHAVIOR_EVASION_H
#define ACTOR_BEHAVIOR_EVASION_H

#include "base_definitions.h"
#include "layout_checks.h"

#define k_hazard_reaction_margin 3.0f

/* The character tag controls sideways evasion and the chance of retreat after a dive. */
struct s_character_evade_settings
{
	real minimum_pressure; /* Smoothed threat must exceed this. A nonpositive value leaves only proximity. */
	real cooldown_time; /* Seconds after the last evade. */
	real evade_chance; /* Probability per second once pressure or proximity qualifies. */
	real proximity_threshold;
	real retreat_chance; /* Probability per successful dive. */
};
CHECK_OFFSET(s_character_evade_settings, retreat_chance, 0x10);

struct point2f;
struct s_slot_handler_1;
struct s_slot_handler_0;
struct s_slot_handler_2;

extern s_slot_handler_1 g_actor_behavior_rally_group;
extern s_slot_handler_0 g_actor_behavior_dive_trigger;
extern s_slot_handler_2 g_actor_behavior_avoid_threat;
extern s_slot_handler_2 g_actor_behavior_driver_evasion;
extern s_slot_handler_0 g_actor_behavior_evade_trigger;

/* Tests the hazard's next 1.5 seconds against the destination, actor and a segment three times the actor's
   path_direction. Outputs are optional. Only the actor gets extra clearance. Without a path, near_point
   follows near_actor. A crossing counts only while moving with the actor and destination clear.
   A hazard moving away faster than 0.1 units per second clears all three results. */
void __fastcall actor_check_threat_path(
	long actor_index, real extra_clearance, bool *near_point, bool *near_actor, bool *near_segment);

/* Tests a dive of the given distance relative to heading. The side values in actor_path_maneuvers.h select
   left, right, forward, back or either side. A positive vertical_distance allows a drop of that depth.
   Returns true if the unit accepts the animation. Flying actors and actors in vehicles cannot dive. */
bool __fastcall actor_try_dive_animation(
	long actor_index, point2f const *heading, short side, real distance, real vertical_distance);

#endif
