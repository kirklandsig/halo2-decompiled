/* What actors know of the objects around them. */

#ifndef ACTOR_PROPS_H
#define ACTOR_PROPS_H

#include "base_definitions.h"

union vector3f;
struct s_actor_object_observation;
struct s_prop_tracking_view;
struct s_prop_node;
struct s_prop_datum;
struct s_prop_node_view;
struct s_location;
struct s_prop_motion_sample;

// Nearby loss of an actor of leader_type can prompt retreat. NONE means no such leader.
struct s_actor_kind_definition
{
	char const *name;
	short unknown4;
	short leader_type;
};

/* Requests a line (0xc2) about an alliance change. The unit has to be within 15 units if it is hostile
   now, 10 if it faces the actor, else 3. A hostile unit that has just attacked the actor counts at any
   distance. */
void __fastcall prop_announce_allegiance_change(long prop_ref_index, long actor_index);

void __fastcall actor_react_to_attacker(
	long actor_index, long prop_ref_index, vector3f const *damage_direction);

/* Requests a look at the contacted prop for 1.5 seconds unless a higher priority override is active. */
void __fastcall actor_look_at_contact(long actor_index, long prop_ref_index);

/* Requests a look at the event object for four seconds unless a higher priority override is active. */
void __fastcall actor_look_at_event_source(long actor_index, long object_index);

/* Updates what the actor knows about an exploding projectile and ends its close approach. */
void __fastcall actor_on_projectile_detonation(long actor_index, long projectile_object_index);

/* Reacts to the death of another actor unless it was an enemy. */
void __fastcall actor_on_ally_death(long actor_index, long dead_actor_index, long prop_ref_index);

/* Creates the pools for 256 shared props, 1024 references of single actors and 100 tracking records. */
void __fastcall prop_pools_initialize(void);

void __fastcall prop_state_initialize(s_actor_object_observation *state);
void __fastcall prop_view_initialize(s_prop_tracking_view *view);

/* Starts the search for a prop over and allows its search callouts to be made again. */
void __fastcall prop_search_reset(long prop_ref_index);

/* Frees the tracking record and its slot in the actor. An enemy becomes unknown again. Other props in
   state 2 or higher return to perception state 1. */
void __fastcall prop_tracking_release(long actor_index, long prop_ref_index);

/* Releases any tracking record and clears both the perception state and accumulated notice level. */
void __fastcall actor_forget_prop(long prop_ref_index, long actor_index);

/* Returns a detection level of three for a recent event of type 3 and zero for any other. */
short __fastcall prop_ref_get_event_priority(long prop_ref_index);

/* Ends the search. */
void __fastcall prop_search_finish(long prop_ref_index, short type, long actor_index);

/* Marks the search complete for each remembered prop with a tracking view. */
void __fastcall actor_end_prop_searches(long actor_index);

/* Forgets all props the actor remembers without disturbing those it still perceives. */
void __fastcall actor_forget_remembered_props(long actor_index);

s_actor_object_observation *__fastcall prop_state_get_by_index(long prop_ref_index);

/* Returns the tracking view for a prop reference index or null when there is no tracking record. */
s_prop_tracking_view *__fastcall prop_view_get_by_index(long index);

/* Returns the tracking view linked from a prop node or null when the node is untracked. */
s_prop_tracking_view *__fastcall prop_view_get_from_node(s_prop_node *node);

/* Checks whether a tracked prop is remembered and its last known position remains unchecked. */
bool __fastcall prop_has_unchecked_position(s_prop_datum *datum);

/* Checks whether the tracking view still records a failed attempt to reach the target. */
bool __fastcall prop_is_marked_unreachable(long prop_ref_index);

/* Checks whether the actor has already examined the remembered position of a lost prop. */
bool __fastcall prop_is_last_position_checked(s_prop_node_view *node);

/* A tracked prop can be remembered unless its actor is a mounted weapon (class 15) or a passenger who is
   not a gunner. An untracked prop must be a nonhostile player. */
bool __fastcall prop_ref_can_be_remembered(s_prop_datum *datum);

/* Frees tracking records of actors inactive for over 15 seconds and outside the loaded structure BSP. */
bool __fastcall prop_tracking_reclaim_inactive();

/* Has the actor call out something it heard while its clump has not spotted an enemy yet: line 0xd if it
   did not know of the prop before, 0xf if it did. */
void __fastcall actor_announce_heard_prop(long prop_ref_index, long actor_index, bool is_first_notice);

/* On entering memory, a tracked prop saves its last known position and starts a 30-second timer. */
void __fastcall actor_remember_prop(long prop_ref_index);

bool __fastcall prop_ref_can_test_perception(s_prop_datum *datum);

/* Returns the actor's reference to a prop it has noticed, for an object or for the swarm the object
   belongs to, or NONE. */
long __fastcall actor_find_known_prop(long actor_index, long object_index);

/* Looks up an object or its swarm even if unnoticed. */
long __fastcall actor_resolve_object_prop(long object_index, long actor_index, bool create);

/* Notices an unknown prop or allocates tracking for a known one and returns the tracking index. The last
   parameter is the priority. */
long __fastcall prop_tracking_ensure(long actor_index, long prop_ref_index, short priority);

/* Requests a vehicle exit with line 0x6a for a driver, 0x6b for a gunner or 0x6c for a passenger. */
void __fastcall actor_yield_vehicle_seat(long player_index, long actor_index);

/* Deaf squads hear nothing. */
short __fastcall prop_rate_audibility(
	long listener_index, long object_index, short event_type, void *origin, void *point,
	s_location const *location, short sight_result);

/* Rates how well the actor sees a prop, from 0 (not at all) to 3. */
short __fastcall prop_rate_visibility(
	long actor_index, long prop_ref_index, bool is_player, short sight_result, void *origin, byte *motion,
	long out_of_range);

/* An attached hazard prevents a dive and prompts line 0xae. */
void __fastcall actor_set_dive_eligibility(long actor_index, long prop_ref_index);

/* Refreshes the state of a prop from its object, at most once per tick, and reports whether it did.
   event_type 1 means that the object has fired. */
bool __fastcall prop_state_update_from_object(
	s_actor_object_observation *state, long object_index, short event_type, s_prop_motion_sample *motion);

/* Marks the prop as perceived and uses the highest of the old, shared and supplied tracking priorities.
   Tries to track enemies. On first notice or renewed contact the actor samples the prop and reacts.
   Always returns true. */
bool __stdcall actor_notice_prop(long actor_index, long prop_ref_index, short priority);

/* Hearing gunfire ends close approach. */
void __fastcall actor_on_hearing_gunfire(long listener_index, long prop_ref_index, long source_index);

extern char const g_actor_kind_prophet_name[];
extern s_actor_kind_definition *g_actor_types_table[];

#endif
