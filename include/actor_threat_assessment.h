/* How an actor judges its situation: how well it hears and sees, how threatening each prop is and which
   one it targets, how alert it is, and whether it stands in a friend's line of fire. */

#ifndef ACTOR_THREAT_ASSESSMENT_H
#define ACTOR_THREAT_ASSESSMENT_H

#include "base_definitions.h"

// In increasing order of danger. The same levels select the minimum alert state
// and the weights for felt threat in the AI globals.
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

struct s_object_motion_view;
struct s_perception_origin_view;
union point3f;
struct s_location;
union vector3f;
struct s_actor_view;
struct s_prop_datum;

/* Gets the sight point (the head of a unit or creature) and the center of an object, and the location and
   velocity of its outermost parent. */
void __fastcall prop_sample_object_motion(long object_index, s_object_motion_view *result);

/* Scores enemies and enemy bodies by distance, weapon range, awareness and strength
   advantage. */
real __stdcall actor_score_target(long actor_index, long prop_ref_index);

/* Returns 0 for an inaudible sound, 3 for an audible type of 3 or higher and 2 for other audible sounds. */
short __fastcall actor_rate_audibility(
	long actor_index, s_perception_origin_view const *origin, point3f const *point,
	s_location const *location, short type, short mode);

/* Rates sight from 0 (unseen) to 1 (barely visible), 2 (clear) or 3 (clear and closer than 6 units). */
short __fastcall actor_rate_visual_detection(
	point3f const *origin, long actor_index, point3f const *point, point3f const *endpoint, char posture,
	short mode, bool use_facing, bool *out_of_range);

/* Notes that the actor failed to reach the prop, or clears that note, and recalculates the target score. */
void __fastcall prop_mark_unreachable(long prop_ref_index, long actor_index, bool active);

/* Changes or clears the current target and recalculates the scores of both the old and new targets. */
void __fastcall actor_change_combat_focus(long prop_ref_index, long actor_index);

/* Clears the recent attacker flag and its timer for every prop the actor tracks. */
void __fastcall actor_clear_recent_attacker_flags(long actor_index);

/* The strength of a unit in combat, zero for a dead one: the base value of its character, or of a player
   from the globals, plus the values of its vehicle seat and its two weapons, plus a bonus from the
   globals while its actor pursues aggressively. */
real __fastcall unit_get_combat_strength(long object_index);

/* Within 30 horizontal degrees of the firing direction, rates the offset from the line. */
short __fastcall ai_rate_firing_line_proximity(
	point3f const *point, vector3f const *direction, point3f const *position, real *distance,
	vector3f *offset_to_line);

/* Gives the direction in which the unit behind a prop fires, and whether it does or may do so soon. */
bool __fastcall prop_get_firing_direction(long actor_index, long prop_ref_index, vector3f *direction);

/* Checks whether the base strength of the character meets the global actor threshold. */
bool __fastcall actor_has_high_base_strength(long actor_index);

short __fastcall actor_get_target_threat_level(s_actor_view *actor);

/* Updates felt and smoothed threat, activity and the risk of friendly fire. */
void __fastcall actor_update_threat_and_friendly_fire(long actor_index);

/* Checks whether the actor behind a prop meets the global threshold for base strength. */
bool __fastcall prop_has_strong_actor(long node_index);

bool __fastcall prop_has_powerful_weapon(long node_index);
bool __fastcall actor_has_powerful_weapon(long actor_index);

/* Advances the timers of a prop: the recent event, the time since death, the time since it hit the actor,
   which counts as recent for 1.5 seconds, and the time in sight. */
void __fastcall prop_ref_tick_timers(s_prop_datum *node);

/* Reports the first pending region response and optionally its remaining ticks. */
bool __fastcall object_has_pending_region_damage(long object_index, short *remaining_ticks_out);

/* Rates how directly a prop faces the actor: 0 within 7 degrees or with its line of aim passing within 0.5
   units, 1 within 25 degrees or 1.5 units, 2 within 60 degrees, 3 within 90, 4 facing away. direction
   points from the actor to the prop. */
long __fastcall prop_classify_facing(vector3f const *direction, vector3f const *facing, real distance);

/* Returns the increase in notice progress per tick. */
real __fastcall actor_get_prop_notice_increment(long actor_index, long node_index, short perception_level);

/* Counts enemies and nearby allies, records the greatest threat and picks the highest positive target
   score independently. */
void __fastcall actor_assess_combat_situation(long actor_index);

/* Updates one prop at once, as perceived from the place that suits its last known position. */
void __fastcall actor_force_prop_update(long actor_index, long prop_ref_index);

#endif
