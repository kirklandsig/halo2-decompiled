/* Actors rate what they see and hear and react to objects and swarms.
   A prop is a record of an object or swarm shared by a group of actors (a clump).
   Each actor with a reference can track it, remember its last position and search for it.
   Start with actor_notice_prop. The prop_observation functions deal with an observation, a snapshot
   of the object. Others deal with the tracking view, which holds one actor's
   detection and search progress.
   This file also declares how an actor gives up a vehicle seat to a player. */

#ifndef ACTOR_PROPS_H
#define ACTOR_PROPS_H

#include "base_definitions.h"

union vector3f;
union point3f;
struct s_actor_perception_origin;
struct s_actor_object_observation;
struct s_prop_tracking_view;
struct s_prop_ref;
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

/* Request a spoken line about a living prop whose allegiance has changed, for better or worse.
   The prop must have been friendly at some time. A request clears the pending announcement even if it fails.
   The actor needs a unit. The prop must be less than 15 units away if hostile,
   otherwise less than 10 if its tracking view shows it facing the actor or 3 in all other cases.
   A hostile prop tracked as a recent attacker qualifies at any distance. */
void __fastcall prop_announce_allegiance_change(long prop_ref_index, long actor_index);

/* A look at a prop can replace another look of this priority or lower. */
enum { k_default_override_priority = 0 };

/* Handle surprise, movement and gaze after a hit. A known hostile attacker disables close approach,
   the behavior that closes in on a target and adjusts the distance at close range.
   Use the tracked direction if available. Otherwise reverse the damage vector only if it is
   longer than half a unit. Hostile or unknown hits can surprise an actor below alert activity.
   Request a two-second look at a known attacker unless a higher priority override is active. */
void __fastcall actor_react_to_attacker(
	long actor_index, long prop_ref_index, vector3f const *damage_direction);

/* Requests a look at the contacted prop for 1.5 seconds unless a higher priority override is active. */
void __fastcall actor_look_at_contact(long actor_index, long prop_ref_index);

/* Requests a look at the event object for four seconds unless a higher priority override is active. */
void __fastcall actor_look_at_event_source(long actor_index, long object_index);

/* Disable close approach and try to record the explosion as a sound.
   A current or just-lost sighting takes precedence over the sound. */
void __fastcall actor_on_projectile_detonation(long actor_index, long projectile_object_index);

/* Try to queue reactions to an ally's death. Ignore enemy deaths. Losing a leader or another actor
   of the same class less than eight units away can prompt retreat. At any distance, losing one of
   the same class makes the actor try to queue a check for aggressive pursuit. The check enables
   pursuit if the actor is the last of its class in the clump. */
void __fastcall actor_on_ally_death(long actor_index, long dead_actor_index, long prop_ref_index);

/* Creates the pools for 256 shared props, 1024 references of single actors and 100 tracking records. */
void __fastcall prop_pools_initialize(void);

/* Start an observation without a sample time, vehicle or valid path location. */
void __fastcall prop_observation_initialize(s_actor_object_observation *observation);

/* Reset sighting times, remembered position and search progress for one observer.
   Preserve the last detection time and recent attacker flag. */
void __fastcall prop_view_initialize(s_prop_tracking_view *view);

/* Restart the search if the actor tracks the prop.
   Always allow the clump to repeat its search callouts. */
void __fastcall prop_search_reset(long prop_ref_index);

/* Frees the tracking record and its slot in the actor. An enemy becomes unknown again.
   Other props return to the perceived state if the actor has just lost them,
   remembers them or is regaining contact with them. */
void __fastcall prop_tracking_release(long actor_index, long prop_ref_index);

/* Releases any tracking record and clears both the perception state and accumulated notice level. */
void __fastcall actor_forget_prop(long prop_ref_index, long actor_index);

/* Returns _detection_high for a recent scripted event and _detection_none for any other event (see props.h). */
short __fastcall prop_ref_get_event_detection_level(long prop_ref_index);

/* The reasons why a search ends. */
enum
{
	_search_finish_silently = 0,
	_search_timeout = 1,
	_search_exhausted = 2, /* The area search finds no position or selects a dynamic one. */
	_search_unreachable = 3
};

/* Mark the search complete if the prop has a tracking record.
   _search_finish_silently ends it without a word. The other reasons can prompt a callout about it.
   Only _search_unreachable marks failure. */
void __fastcall prop_search_finish(long prop_ref_index, short reason, long actor_index);

/* Mark the search complete for each tracked prop the actor remembers or is regaining contact with. */
void __fastcall actor_end_prop_searches(long actor_index);

/* Forget props the actor remembers or is regaining contact with. */
void __fastcall actor_forget_remembered_props(long actor_index);

/* Return the observation for this actor's reference. Allies, projectiles and untracked props
   use the shared observation. Other tracked props use the actor's private copy. */
s_actor_object_observation *__fastcall prop_observation_get_by_index(long prop_ref_index);

/* Return the tracking view for the actor's prop reference or NULL if untracked. */
s_prop_tracking_view *__fastcall prop_view_get_by_index(long prop_ref_index);

/* Returns the tracking view of a prop reference or NULL if the actor does not track the prop. */
s_prop_tracking_view *__fastcall prop_view_get_from_ref(s_prop_ref *prop_ref);

/* Return true if a tracked prop is remembered or being reacquired
   and its last known position remains unchecked. */
bool __fastcall prop_has_unchecked_position(s_prop_ref *prop_ref);

/* Checks whether the tracking view still records a failed attempt to reach the target. */
bool __fastcall prop_is_marked_unreachable(long prop_ref_index);

/* Return true if the actor has checked the last known position of a tracked prop
   that it remembers or is regaining contact with. node is a prop reference in the behaviors' view. */
bool __fastcall prop_is_last_position_checked(s_prop_node_view *node);

/* Return true if the actor can remember this prop.
   A tracked prop qualifies unless its actor is a mounted weapon or a passenger
   who is not a gunner. An untracked prop must be a nonhostile player. */
bool __fastcall prop_ref_can_be_remembered(s_prop_ref *prop_ref);

/* Makes sleeping actors forget the props they track and returns true if any tracking records are freed.
   Nothing happens until the current tick exceeds the next reclaim time.
   First try actors asleep for over 15 seconds and outside the loaded part of the level.
   While the total is below five, try sleepers meeting either condition, then all sleepers. */
bool __fastcall prop_tracking_reclaim_inactive();

/* Request a line about a sound if the clump has yet to spot an enemy.
   The line for a first notice differs from the line for a prop the actor already knew about. */
void __fastcall actor_announce_heard_prop(long prop_ref_index, long actor_index, bool is_first_notice);

/* Mark the prop as remembered. On first remembering a tracked prop, save its last
   position and give it 30 seconds' worth of ticks. Repeated calls preserve the count.
   While the prop is remembered and unseen, the target loses 0 ticks per update before search
   completion and 2 afterward. Other tracked props lose 1 and 3. Reacquisition pauses the count. */
void __fastcall actor_remember_prop(long prop_ref_index);

/* Returns true if the actor can test its own perception of the prop.
   Any type qualifies unless the clump currently perceives the prop. In that case enemies
   qualify, and allies and projectiles need the player control flag. The clump clears
   that flag when it creates a prop for a projectile. */
bool __fastcall prop_ref_can_test_perception(s_prop_ref *prop_ref);

/* Return the actor's reference to an object or its swarm if the actor has noticed it,
   or NONE otherwise. Pass a valid object index. */
long __fastcall actor_find_known_prop(long actor_index, long object_index);

/* Return the actor's reference to an object or swarm, even if unnoticed, or NONE
   for NONE, the actor's own objects or failure. With create set, supply a biped,
   vehicle, projectile or creature. An awake actor can add a missing prop to its
   clump even if it gets no reference. Existing props get no new references. */
long __fastcall actor_resolve_object_prop(long object_index, long actor_index, bool create);

/* Try to track a prop and return its tracking index or NONE. Supply an untracked reference.
   The actor notices an unknown prop first and tries to track it only if it is an enemy.
   For a known prop, use the requested priority. */
long __fastcall prop_tracking_ensure(long actor_index, long prop_ref_index, short priority);

/* Ask the actor to yield its seat to a player. On acceptance, bar reentry for 15 seconds.
   A player with an AI record gets a five-second seat reservation.
   The reservation timer pauses within three units of the vehicle's bounding sphere. */
void __fastcall actor_yield_vehicle_seat(long player_index, long actor_index);

/* Rates how well the listener hears an object, as a detection level from props.h: _detection_none for silence
   or a deaf squad, otherwise _detection_clear or _detection_high. Gunfire and
   _prop_event_also_audible score _detection_high unless the squad is deaf.
   Other sounds require a unit outside the mounted weapon class. Use its volume
   or its parent vehicle's. The same-noise campaign modifier sets either to 2.
   Use the listener's sight point, facing and location. A blocked view reduces range.
   Pass the result of ai_rate_line_of_sight as perception_mode. */
short __fastcall prop_rate_audibility(
	long listener_index, long object_index, short event_type,
	s_actor_perception_origin const *listener_sample, point3f const *sound_point,
	s_location const *location, short perception_mode);

/* Rates visibility as a detection level, from _detection_none (0) to _detection_high (3), using the prop's
   sight point and position. Limited sight caps the score at 1. A blocked view, blindness or low activity gives 0.
   Use only the sight point of observer_sample. Pass the result of ai_rate_line_of_sight
   as perception_mode and an s_prop_motion_sample as prop_motion_bytes.
   To detect a failed forward range test, pass the address of a cleared bool in out_of_range. */
short __fastcall prop_rate_visibility(
	long actor_index, long prop_ref_index, bool is_player, short perception_mode,
	s_actor_perception_origin const *observer_sample, byte *prop_motion_bytes, long out_of_range);

/* Decide whether the actor can dive away from its current hazard.
   Leave the decision unchanged unless the prop reference matches the current hazard.
   A unit hazard has no matching reference.
   An attached hazard prevents a dive and prompts a callout (_dialogue_projectile_attached)
   if the actor has a unit.
   For a matching unattached hazard, use the character's dive chance if the hazard
   is hostile or unassigned and is neither a unit nor a damaged vehicle.
   Otherwise allow the dive. */
void __fastcall actor_set_dive_eligibility(long actor_index, long prop_ref_index);

/* Refreshes an observation from its object, at most once per tick, and reports whether it did.
   event_type _prop_event_fired (props.h) means that the object has fired. */
bool __fastcall prop_observation_update_from_object(
	s_actor_object_observation *observation, long object_index, short event_type, s_prop_motion_sample *motion);

/* Mark the prop as perceived and return true even if the actor cannot allocate a tracking record.
   Use the highest of the old, shared and supplied tracking priorities. Try to track enemies.
   The actor samples the prop and reacts on first notice or on finding a remembered prop again.
   Regaining contact while the prop is just lost skips both steps. */
bool __stdcall actor_notice_prop(long actor_index, long prop_ref_index, short priority);

/* Disable close approach and try to learn about the shooter if its prop is hostile.
   Otherwise a player can reveal a hostile unit shot at in the last three seconds,
   or an AI shooter at k_alert_for_recent_sighting (actor_datum.h) or higher can reveal its current target.
   source_actor_index is the firing actor or NONE. */
void __fastcall actor_on_hearing_gunfire(long listener_index, long prop_ref_index, long source_actor_index);

#endif
