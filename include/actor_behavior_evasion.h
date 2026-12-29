/* Actors dodge nearby targets, dive, and avoid hazards on foot or at the wheel. */

#ifndef ACTOR_BEHAVIOR_EVASION_H
#define ACTOR_BEHAVIOR_EVASION_H

#include "base_definitions.h"
#include "layout_checks.h"

/* An actor reacts to a hazard within the hazard's bounds radius plus this margin, in world units. */
#define k_hazard_reaction_margin 3.0f

/* The character tag controls sideways evasion and the chance of retreat after a dive. */
struct s_character_evade_settings
{
	real minimum_pressure; /* Smoothed threat must exceed this. A nonpositive value leaves only proximity. */
	real cooldown_time; /* Seconds after the last evade. */
	real evade_chance; /* Probability per second once pressure or proximity qualifies. */
	real proximity_threshold; /* World units. A target closer than this qualifies even without pressure. */
	real retreat_chance; /* Probability per successful dive. */
};
CHECK_OFFSET(s_character_evade_settings, retreat_chance, 0x10);

struct point2f;
struct s_slot_trigger_handler;
struct s_slot_action_handler;

extern s_slot_trigger_handler g_actor_behavior_dive_trigger;
extern s_slot_action_handler g_actor_behavior_avoid_threat;
extern s_slot_action_handler g_actor_behavior_driver_evasion;
extern s_slot_trigger_handler g_actor_behavior_evade_trigger;

/* Tests whether the hazard's predicted path over the next 1.5 seconds comes closer than hazard_radius to the
   actor's destination, the actor itself or a segment ahead of the actor. The segment is three times the actor's
   path_direction. Only the actor's test adds extra_clearance to the radius. Writes one answer for each.
   Any output can be NULL. Without a path, the destination's answer is the actor's. crosses_route_out can be
   true only while the actor moves and neither the actor nor its destination is threatened.
   A hazard moving away faster than 0.1 units per second clears all three results. */
void __fastcall actor_check_threat_path(
	long actor_index, real extra_clearance, bool *threatens_destination_out, bool *threatens_actor_out,
	bool *crosses_route_out);

/* Choose a dive or sideways evade and return true if the unit accepts the animation.
   Test clearance for the given distance relative to heading.
   The side values in actor_path_maneuvers.h select left, right, forward, back or either side.
   A positive vertical_distance allows a drop of that depth.
   Flying actors and actors in vehicles cannot dive. */
bool __fastcall actor_try_dive_animation(
	long actor_index, point2f const *heading, short side, real distance, real vertical_distance);

#endif
