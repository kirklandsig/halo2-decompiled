/* Actors rate what they see and hear, weigh threats and choose a combat target.
   An actor's clump is a group of nearby teammates. The clump shares a record called a prop
   for each known object or swarm.
   prop_ref_index identifies an actor's reference, if any. prop_index identifies the shared prop.
   For props the actor follows closely, a tracking record holds its own observations and scores.
   actor_assess_combat_situation chooses the target from these scores.
   Actors also check for friendly fire, watch for delayed damage to destroyed vehicles
   and react to players staring at them.
   Friendly or neutral occupants of vehicles with differential drive, wheel drive or skating
   can watch a nearby player on foot. */

#ifndef ACTOR_THREAT_ASSESSMENT_H
#define ACTOR_THREAT_ASSESSMENT_H

#include "base_definitions.h"

/* How dangerous a prop is to the actor, in increasing order. Each level requests an alert state.
   actor_update_threat_and_friendly_fire turns the actor's greatest level into felt_threat, a number
   from the AI globals. It stays at zero below _threat_facing. For a recent hit, body damage takes
   precedence over shield damage. */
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
struct s_prop_ref;

/* Gets the object's sight point and world position, plus the location and velocity of its outermost
   parent. Units and creatures use the head marker for sight. If it is missing, units use the first
   model node and creatures use their bounds center. Other objects use their world position. */
void __fastcall prop_sample_object_motion(long object_index, s_prop_motion_sample *result);

/* Score enemies and enemy bodies by range, awareness and relative strength.
   Ignored, unnoticed or nonhostile props score zero. */
real __stdcall actor_score_target(long actor_index, long prop_ref_index);

/* Returns 0 for any inaudible sound, 2 for audible sound types 1 and 2, or 3 for higher audible types.
   Type zero is silent. The listener and sound need known level areas (clusters) with an open sound path.
   Both the direct distance and the distance through clusters weighted by 4/3 must be below hearing range.
   A blocked line of sight reduces that range to 70%. Full (0) and limited (1) sight leave it unchanged. */
short __fastcall actor_rate_audibility(
	long actor_index, s_actor_perception_origin const *origin, point3f const *point,
	s_location const *location, short sound_type, short perception_mode);

/* Rate sight as 0 (unseen), 1 (faint), 2 (clear) or 3 (clear at less than 6 units).
   Full sight (0) allows all ratings. Limited sight (1) caps the score at 1 and blocked sight (2 to 4) gives 0.
   Unless the character ignores posture, postures 0 and 1 use 30% and 70% of base range.
   Others use the full base range. Facing can still shorten the range for any posture.
   A non-swarm actor can test along the segment to endpoint. Clear the optional out_of_range
   before use. Only failure of the initial or posture-adjusted range test sets it. */
short __fastcall actor_rate_visual_detection(
	point3f const *origin, long actor_index, point3f const *point, point3f const *endpoint, char posture,
	short perception_mode, bool use_facing, bool *out_of_range);

/* Sets or clears the unreachable mark and recalculates the target score.
   Without a tracking record neither changes. */
void __fastcall prop_mark_unreachable(long prop_ref_index, long actor_index, bool active);

/* Set the target or clear it for NONE. Rescore the old and new targets if tracked. */
void __fastcall actor_change_combat_focus(long prop_ref_index, long actor_index);

/* Clears the recent attacker flag and its timer for every prop the actor tracks. */
void __fastcall actor_clear_recent_attacker_flags(long actor_index);

/* Return combat strength, or zero for NONE, a dead unit or a nonunit.
   An actor starts with its character's strength even if a player controls the unit.
   Other units start at zero unless a player controls them and the AI globals supply player strength.
   Add seat and weapon strengths and any aggressive pursuit bonus. */
real __fastcall unit_get_combat_strength(long object_index);

/* Rate position against a shot from point along direction. Return 2 in the line of fire,
   1 nearby or 0 outside. A position 30 degrees or more from the horizontal firing direction scores 0.
   The optional distance gives the horizontal distance from point even outside the cone.
   The optional offset_to_line points toward the line inside the cone and stays zero outside it.
   Both outputs stay zero if the firing direction has no appreciable horizontal component. */
short __fastcall ai_rate_firing_line_proximity(
	point3f const *point, vector3f const *direction, point3f const *position, real *distance,
	vector3f *offset_to_line);

/* Returns true with the direction of a possible shot so allies can avoid the line of fire.
   An AI actor needs combat behavior and a firing target. Its current target must have
   a tracked threat level above _threat_perceived. The combat direction must have positive squared length.
   For players with AI records, count observed recent fire, a shot less than 2.5 seconds
   ago or, when the observer counts hostiles, aim under 60 degrees from a noticed hostile.
   On false, players can still supply aim and AI actors can write zero.
   Swarms return false without writing a direction. */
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

/* Advances the event, death, attacker and sight timers. The timer clears the recent attacker
   flag at 1.5 seconds. actor_clear_recent_attacker_flags can clear it sooner. */
void __fastcall prop_ref_tick_timers(s_prop_ref *node);

/* Return true if a destroyed object has a body part waiting to enter its next damage stage.
   If supplied, remaining_ticks_out receives the ticks remaining for the first such part,
   or NONE if there is none. */
bool __fastcall object_has_pending_region_damage(long object_index, short *remaining_ticks_out);

/* Rate how directly the prop faces the actor. Supply two unit vectors. direction points
   from the actor to the prop and facing points where the prop looks.
   Measure the angle between facing and the direction back to the actor.
   Return 4 at 90 degrees or more. Otherwise take the first match: 0 within about
   7 degrees or a miss under 0.5 units, 1 within about 25 degrees or a miss under
   1.5 units, 2 under 60 degrees and 3 otherwise. */
long __fastcall prop_classify_facing(vector3f const *direction, vector3f const *facing, real distance);

/* Returns progress per tick toward noticing or reacquiring a prop for detection levels 0 to 3.
   The actor normally notices the prop at 1. Shared awareness can bypass this threshold. */
real __fastcall actor_get_prop_notice_increment(long actor_index, long prop_ref_index, short detection_level);

/* Count enemies and nearby allies and find the greatest threat among noticed, tracked living props.
   Independently choose the tracked target with the highest positive score or clear the target.
   The actor updates alertness and reacts to stares. In a vehicle it can choose a player on foot
   to watch. Beyond 3.5 units, scoring requires motion toward the actor relative to the ground
   or the vehicle until the actor's attention is established. */
void __fastcall actor_assess_combat_situation(long actor_index);

/* Requests an immediate prop update even without detection. Sleeping actors skip tracking.
   prop_ref_update_tracking makes that sleep check, after the observer is sampled.
   A swarm uses cached positions to choose the creature nearest the prop's last known position,
   then samples that creature. An empty swarm skips the update. */
void __fastcall actor_force_prop_update(long actor_index, long prop_ref_index);

#endif
