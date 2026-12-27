/* Actors rate what they see and hear and react to objects and swarms.
   A prop is an object or swarm known to a group of actors (a clump). Each actor has its own
   reference to the prop and can track it, remember its last position and search for it.
   This file also declares how an actor gives up a vehicle seat to a player. */

#ifndef ACTOR_PROPS_H
#define ACTOR_PROPS_H

#include "base_definitions.h"

union vector3f;
union point3f;
struct s_actor_perception_origin;
struct s_actor_object_observation;
struct s_prop_tracking_view;
struct s_prop_datum;
struct s_prop_node_view;
struct s_location;
struct s_prop_motion_sample;

/* One entry in g_actor_types_table for each behavior class. A nearby leader's death can prompt retreat. */
struct s_actor_kind_definition
{
	char const *name;
	short infection_flag; /* One for infection, zero for the other classes. */
	short leader_type; /* Behavior class to follow, or NONE. */
};

extern char const g_actor_kind_prophet_name[];
extern s_actor_kind_definition *g_actor_types_table[];

/* Requests a line (0xc2) about an alliance change. The unit has to be within 15 units if it is hostile
   now, 10 if it faces the actor, else 3. A hostile unit that has just attacked the actor counts at any
   distance. */
void __fastcall prop_announce_allegiance_change(long prop_ref_index, long actor_index);

/* A look at a prop can replace another look of this priority or lower. */
enum { k_default_override_priority = 0 };

/* Handle the actor's surprise, movement and gaze after a hit.
   A hostile hit ends close approach, the behavior that closes in on a target
   and adjusts the distance between them at close range.
   An unidentified hit can still surprise the actor.
   Without a tracking direction, reverse a damage vector longer than half a unit to locate the source.
   A known attacker gets a two-second look unless a higher priority override is active. */
void __fastcall actor_react_to_attacker(
	long actor_index, long prop_ref_index, vector3f const *damage_direction);

/* Requests a look at the contacted prop for 1.5 seconds unless a higher priority override is active. */
void __fastcall actor_look_at_contact(long actor_index, long prop_ref_index);

/* Requests a look at the event object for four seconds unless a higher priority override is active. */
void __fastcall actor_look_at_event_source(long actor_index, long object_index);

/* Updates what the actor knows about an exploding projectile and ends its close approach. */
void __fastcall actor_on_projectile_detonation(long actor_index, long projectile_object_index);

/* Queue the actor's reactions to an ally's death. Ignore enemy deaths.
   Losing a leader or another actor of the same class within eight units can prompt retreat.
   At any distance, losing one of the same class also queues a check for aggressive pursuit.
   The check enables pursuit if the actor is the last of its class in the clump. */
void __fastcall actor_on_ally_death(long actor_index, long dead_actor_index, long prop_ref_index);

/* Creates the pools for 256 shared props, 1024 references of single actors and 100 tracking records. */
void __fastcall prop_pools_initialize(void);

/* Start an observation without a sample time, vehicle or valid path location. */
void __fastcall prop_state_initialize(s_actor_object_observation *state);

/* Clear the tracking history, remembered position and search progress for one observer. */
void __fastcall prop_view_initialize(s_prop_tracking_view *view);

/* Starts the search for a prop over and allows its search callouts to be made again. */
void __fastcall prop_search_reset(long prop_ref_index);

/* Frees the tracking record and its slot in the actor. An enemy becomes unknown again.
   Other props return to the perceived state if the actor has just lost them,
   remembers them or is regaining contact with them. */
void __fastcall prop_tracking_release(long actor_index, long prop_ref_index);

/* Releases any tracking record and clears both the perception state and accumulated notice level. */
void __fastcall actor_forget_prop(long prop_ref_index, long actor_index);

/* Returns detection level 3 for a recent scripted event (type 3) and zero for any other event. */
short __fastcall prop_ref_get_event_priority(long prop_ref_index);

/* The area search reports this reason when no more points qualify. */
enum { _search_exhausted = 2 };

/* Mark the search complete if the prop has a tracking record.
   Reason 0 ends the search silently. Reasons 1, 2 and 3 can prompt callouts for a timeout,
   no more places to search or an unreachable position. Only the last marks failure. */
void __fastcall prop_search_finish(long prop_ref_index, short reason, long actor_index);

/* Marks the search complete for each remembered prop with a tracking view. */
void __fastcall actor_end_prop_searches(long actor_index);

/* Forgets all props the actor remembers without disturbing those it still perceives. */
void __fastcall actor_forget_remembered_props(long actor_index);

/* Return the observation for this actor's reference. Allies, projectiles and untracked props
   use the shared observation. Other tracked props use the actor's private copy. */
s_actor_object_observation *__fastcall prop_state_get_by_index(long prop_ref_index);

/* Return the tracking view for the actor's prop reference or NULL if untracked. */
s_prop_tracking_view *__fastcall prop_view_get_by_index(long prop_ref_index);

/* Returns the tracking view linked from a prop node or NULL when the node is untracked. */
s_prop_tracking_view *__fastcall prop_view_get_from_node(s_prop_datum *node);

/* Checks whether a tracked prop is remembered and its last known position remains unchecked. */
bool __fastcall prop_has_unchecked_position(s_prop_datum *datum);

/* Checks whether the tracking view still records a failed attempt to reach the target. */
bool __fastcall prop_is_marked_unreachable(long prop_ref_index);

/* Checks whether the actor has already examined the remembered position of a lost prop. */
bool __fastcall prop_is_last_position_checked(s_prop_node_view *node);

/* Return true if the actor can remember this prop.
   A tracked prop qualifies unless its actor is a mounted weapon (class 15) or a passenger
   who is not a gunner. An untracked prop must be a nonhostile player. */
bool __fastcall prop_ref_can_be_remembered(s_prop_datum *datum);

/* Return true if any tracking records were freed. First try actors asleep for over 15 seconds
   and outside the loaded part of the level. If fewer than five records are freed, accept either condition,
   then any sleeping actor. Do nothing until the next reclaim time passes. */
bool __fastcall prop_tracking_reclaim_inactive();

/* Request a line about a sound if the clump has yet to spot an enemy.
   Use line 0xd for a first notice or 0xf for a prop the actor already knew about. */
void __fastcall actor_announce_heard_prop(long prop_ref_index, long actor_index, bool is_first_notice);

/* Mark the prop as remembered. When a tracked prop first enters memory, save its last
   position and start a 30-second timer. Repeated calls leave the timer running. */
void __fastcall actor_remember_prop(long prop_ref_index);

/* Returns true if the actor can test its own perception of the prop.
   Any type qualifies unless the clump currently perceives the prop. In that case enemies
   qualify, and allies and projectiles need the player control flag. The clump clears
   that flag when it creates a prop for a projectile. */
bool __fastcall prop_ref_can_test_perception(s_prop_datum *datum);

/* Returns the actor's reference to a prop it has noticed, for an object or for the swarm the object
   belongs to, or NONE. */
long __fastcall actor_find_known_prop(long actor_index, long object_index);

/* Return the actor's reference to an object or swarm even if the actor has yet to notice it.
   With create set, an awake actor that belongs to a clump can add a missing prop.
   Return NONE for the actor's own objects or on failure. */
long __fastcall actor_resolve_object_prop(long object_index, long actor_index, bool create);

/* Try to start tracking a prop and return its tracking index or NONE.
   Supply a reference without a tracking record. This function makes the actor notice
   an unknown prop first. For a known prop, it tries to allocate tracking at the requested priority. */
long __fastcall prop_tracking_ensure(long actor_index, long prop_ref_index, short priority);

/* Request an exit. If accepted, wait 15 seconds before reentry and reserve the seat
   for five seconds if the player has an AI record. */
void __fastcall actor_yield_vehicle_seat(long player_index, long actor_index);

/* Returns 0 for silence, including a deaf squad, or 2 or 3 for an audible sound.
   Gunfire and _prop_event_also_audible (2) score 3 unless the squad is deaf. Other sounds
   use the listener's sight point, facing and location. Mounted weapons make none of
   these other sounds. Other riders use the vehicle's volume. The same-noise campaign
   modifier sets the volume to 2 for all such sources.
   Pass the result of ai_rate_line_of_sight as perception_mode.
   A blocked view reduces hearing range for these other sounds. */
short __fastcall prop_rate_audibility(
	long listener_index, long object_index, short event_type,
	s_actor_perception_origin const *listener_sample, point3f const *sound_point,
	s_location const *location, short perception_mode);

/* Rates the prop from 0 (unseen) to 3 using its sight point and position.
   Pass the result of ai_rate_line_of_sight as perception_mode. Full sight allows all
   scores. Limited sight caps the score at 1. A blocked view gives 0.
   Blindness and low activity suppress sight. Only the sight point of observer_sample
   is used. Pass an s_prop_motion_sample as prop_motion_bytes. If you need to know
   whether the range test failed, clear a bool and pass its address in out_of_range. */
short __fastcall prop_rate_visibility(
	long actor_index, long prop_ref_index, bool is_player, short perception_mode,
	s_actor_perception_origin const *observer_sample, byte *prop_motion_bytes, long out_of_range);

/* Decide whether the actor can dive away from its current hazard.
   Leave the decision unchanged unless the prop reference matches the current hazard.
   A unit hazard has no matching reference.
   An attached hazard prevents a dive and prompts line 0xae if the actor has a unit.
   For a matching unattached hazard, use the character's dive chance if the hazard
   is hostile or unassigned and is neither a unit nor a damaged vehicle.
   Otherwise allow the dive. */
void __fastcall actor_set_dive_eligibility(long actor_index, long prop_ref_index);

/* Refreshes the state of a prop from its object, at most once per tick, and reports whether it did.
   event_type 1 means that the object has fired. */
bool __fastcall prop_state_update_from_object(
	s_actor_object_observation *state, long object_index, short event_type, s_prop_motion_sample *motion);

/* Mark the prop as perceived and return true even if the actor cannot allocate a tracking record.
   Use the highest of the old, shared and supplied tracking priorities. Try to track enemies.
   The actor samples the prop and reacts on first notice or on finding a remembered prop again.
   Regaining contact while the prop is just lost skips both steps. */
bool __stdcall actor_notice_prop(long actor_index, long prop_ref_index, short priority);

/* Update what the listener knows about the shooter or the shooter's target and end close approach.
   A hostile prop identifies the shooter. Otherwise the listener can learn about the shooter's target.
   source_index is the firing actor or NONE. */
void __fastcall actor_on_hearing_gunfire(long listener_index, long prop_ref_index, long source_index);

#endif
