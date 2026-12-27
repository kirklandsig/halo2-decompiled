/* Actors rate what they see and hear, weigh threats and choose a combat target.
   The group shares a record called a prop for each known object or swarm.
   Each actor has its own reference to the prop. prop_ref_index identifies
   that reference, and prop_index identifies the shared prop.
   Actors also check for friendly fire and react to players staring at them.
   Friendly vehicle occupants watch for players approaching on foot. */

#ifndef ACTOR_THREAT_ASSESSMENT_H
#define ACTOR_THREAT_ASSESSMENT_H

#include "base_definitions.h"

/* In increasing order of danger. Each level requests an alert state. Felt threat stays at zero
   below _threat_facing. For a recent hit, the weight also depends on body and shield damage. */
enum e_prop_threat_level
{
	_threat_none = 0,
	_threat_dead,
	_threat_search_complete,
	_threat_position_checked,
	_threat_remembered,
	_threat_recently_seen,
	_threat_perceived,
	_threat_nearby,
	_threat_facing,
	_threat_off_axis_fire,
	_threat_aimed_fire,
	_threat_point_blank,
	_threat_recent_hit,
	k_prop_threat_level_count
};

struct s_prop_motion_sample;
struct s_actor_perception_origin;
union point3f;
struct s_location;
union vector3f;
struct s_actor_view;
struct s_prop_datum;

/* Gets the object's sight point and world position, plus the location and velocity of its outermost
   parent. Units and creatures use the head marker for sight. If it is missing, units use the first
   model node and creatures use their bounds center. Other objects use their world position. */
void __fastcall prop_sample_object_motion(long object_index, s_prop_motion_sample *result);

/* Score enemies and enemy bodies by range, awareness and relative strength.
   Ignored, unnoticed or nonhostile props score zero. */
real __stdcall actor_score_target(long actor_index, long prop_ref_index);

/* Return 0 for silence, 2 for audible sounds of types 1 and 2, or 3 for higher audible types.
   Type zero is silent. Both clusters must be known. Perception modes other than 0 and 1
   reduce hearing range to 70% of what it would otherwise be. */
short __fastcall actor_rate_audibility(
	long actor_index, s_actor_perception_origin const *origin, point3f const *point,
	s_location const *location, short sound_type, short perception_mode);

/* Rate sight from 0 (unseen) to 1 (faint), 2 (clear) or 3 (clear within 6 units).
   Mode 1 caps the result at 1 and modes other than 0 and 1 give 0. Unless the character ignores
   posture, postures 0 and 1 use 30% and 70% of sight range. Other values use the full range.
   A non-swarm actor can test along the segment to endpoint. Clear the optional out_of_range
   before use. Only failure of the initial or posture-adjusted range test sets it. */
short __fastcall actor_rate_visual_detection(
	point3f const *origin, long actor_index, point3f const *point, point3f const *endpoint, char posture,
	short perception_mode, bool use_facing, bool *out_of_range);

/* Notes that the actor failed to reach the prop, or clears that note, and recalculates the target score. */
void __fastcall prop_mark_unreachable(long prop_ref_index, long actor_index, bool active);

/* Set the target or clear it for NONE. Recalculate the scores of the old and new targets. */
void __fastcall actor_change_combat_focus(long prop_ref_index, long actor_index);

/* Clears the recent attacker flag and its timer for every prop the actor tracks. */
void __fastcall actor_clear_recent_attacker_flags(long actor_index);

/* Return the unit's combat strength. A dead unit gives zero.
   Add the seat and weapon strengths and any aggressive pursuit bonus to the character's
   base strength or the player strength from the AI globals. */
real __fastcall unit_get_combat_strength(long object_index);

/* Rate position against a shot from point along direction. Return 2 in the line of fire,
   1 nearby or 0 outside. A position 30 degrees or more from the horizontal firing direction scores 0.
   The optional distance gives the horizontal distance from point even outside the cone.
   The optional offset_to_line points toward the line inside the cone and stays zero outside it.
   Both outputs stay zero if the firing direction has no appreciable horizontal component. */
short __fastcall ai_rate_firing_line_proximity(
	point3f const *point, vector3f const *direction, point3f const *position, real *distance,
	vector3f *offset_to_line);

/* Return true with the firing direction if the unit is firing or may fire soon. For a player,
   count a recent shot or aim within 60 degrees of an enemy the observer knows about.
   A player can supply a direction even on false. Swarms return false without writing one. */
bool __fastcall prop_get_firing_direction(long actor_index, long prop_ref_index, vector3f *direction);

/* Checks whether the base strength of the character meets the global actor threshold. */
bool __fastcall actor_has_high_base_strength(long actor_index);

/* Return the current target's threat level, or zero for a missing or untracked target. */
short __fastcall actor_get_target_threat_level(s_actor_view *actor);

/* Updates felt and smoothed threat, activity and the risk of friendly fire. */
void __fastcall actor_update_threat_and_friendly_fire(long actor_index);

/* Checks whether the actor behind a prop meets the global threshold for base strength. */
bool __fastcall prop_has_strong_actor(long prop_ref_index);

/* Return true if the prop is a unit whose selected weapon meets or exceeds the global weapon strength threshold. */
bool __fastcall prop_has_powerful_weapon(long prop_ref_index);

/* Return true if the actor's unit has a selected weapon that meets or exceeds the global weapon
   strength threshold. Return false without a unit. */
bool __fastcall actor_has_powerful_weapon(long actor_index);

/* Advance the event, death, attacker and sight timers. A hit counts as recent for 1.5 seconds. */
void __fastcall prop_ref_tick_timers(s_prop_datum *node);

/* Return true if a destroyed object has a body part waiting to enter its next damage stage.
   If supplied, remaining_ticks_out receives the ticks remaining for the first such part,
   or NONE if there is none. */
bool __fastcall object_has_pending_region_damage(long object_index, short *remaining_ticks_out);

/* Rate how directly the prop faces the actor. Supply two unit vectors. direction points
   from the actor to the prop and facing points where the prop looks.
   Measure the angle between facing and the direction back to the actor.
   Return 4 for an angle of 90 degrees or more. Otherwise return 0 for aim within
   about 7 degrees or passing within 0.5 units of the actor, 1 within about 25 degrees
   or 1.5 units, 2 for an angle under 60 degrees and 3 for the remaining angles. */
long __fastcall prop_classify_facing(vector3f const *direction, vector3f const *facing, real distance);

/* Return the increase in notice per tick for detection levels 0 to 3. The actor notices
   the prop when progress reaches one. */
real __fastcall actor_get_prop_notice_increment(long actor_index, long prop_ref_index, short detection_level);

/* Count enemies and nearby allies, record the greatest threat and independently choose the prop
   with the highest positive target score. Update alertness, react to players staring and check
   whether a player on foot approaches the actor's vehicle. */
void __fastcall actor_assess_combat_situation(long actor_index);

/* Update one prop immediately even without detection. A sleeping actor does nothing.
   An actor with a swarm observes from the creature nearest the prop's last known position.
   If the swarm has no creature, the actor skips the update. */
void __fastcall actor_force_prop_update(long actor_index, long prop_ref_index);

#endif
