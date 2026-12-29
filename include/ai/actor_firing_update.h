/* Decides what an actor fires each tick. It aims each burst, blends firing patterns by difficulty
   and operates both weapons. s_actor_combat_view names the actor fields used for this.
   Games outside campaign use Normal. Grenade attempts override ordinary fire
   but can leave the primary trigger down for a special attack. */

#ifndef ACTOR_FIRING_UPDATE_H
#define ACTOR_FIRING_UPDATE_H

#include "base_definitions.h"
#include "path_point_positions.h"
#include "layout_checks.h"

/* The difficulty groups of a weapon's firing patterns. See s_combat_ramp. */
enum
{
	_firing_ramp_easy_or_normal = 0,
	_firing_ramp_heroic,
	_firing_ramp_legendary,
	k_firing_ramp_count
};

/* The firing update and burst aim read this view of the actor in g_actors. The two halves
   of s_actor_view::weapon_status_flags appear here as weapon_status_flags and firing_state. */
struct s_actor_combat_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x24 - 0x1c];
	short team;
	byte unknown026[0x7c - 0x26];
	long clump_index; /* Group of nearby teammates. */
	byte unknown080[0x86 - 0x80];
	short alert_state; /* k_alert_inactive and up, in actor_datum.h. */
	byte unknown088[0x223 - 0x88];
	bool is_close_approach_enabled;
	byte unknown224[0x229 - 0x224];
	bool is_flying;
	byte unknown22a[0x22c - 0x22a];
	point3f head_position;
	byte unknown238[0x264 - 0x238];
	bool is_airborne;
	bool is_submerged;
	byte is_driver;
	bool is_passenger;
	byte unknown268[0x26c - 0x268];
	long vehicle_index;
	byte unknown270[0x338 - 0x270];
	long current_target_prop_ref_index; /* Actor's reference to the target's prop, the shared record of an object or swarm. */
	byte unknown33c[0x488 - 0x33c];
	bool wants_to_fire;
	bool allows_scatter_fire; /* Only takes effect with a positive scatter distance in the weapon settings. */
	byte ignores_firing_direction;
	bool is_fire_forced;
	bool has_point_target;
	byte unknown48d[0x490 - 0x48d];
	s_path_node_position requested_target_point;
	bool ignores_visibility;
	bool wants_weapon_lowered;
	bool wants_weapon_raised;
	byte unknown4a3[0x5d0 - 0x4a3];
	bool is_moving;
	byte unknown5d1[3];
	bool is_crouching;
	byte unknown5d5[0x620 - 0x5d5];
	short fire_inhibit_ticks;
	byte unknown622[0x6d0 - 0x622];
	bool is_weapon_lowered;
	byte unknown6d1[0x6f8 - 0x6d1];
	bool aiming;
	byte unknown6f9[0x6fc - 0x6f9];
	/* Rebuilt each tick. k_actor_weapon_overheated_flag (actor_datum.h) means that the active weapon is overheated. */
	word weapon_status_flags;
	short firing_state; /* _actor_firing_idle through _actor_firing_primary_only in actor_datum.h. */
	short firing_state_ticks;
	short firing_delay_ticks;
	short shot_delay; /* This counts down to the next primary shot. A held trigger can bypass the delay. */
	short blocked_ticks; /* Capped at 60 seconds. A clear firing line resets the count. */
	short special_cooldown_ticks;
	/* Vehicle charge attempts with a gunner special weapon still needed before another special attack.
	   Starting a charge counts even if the driver has no target. */
	short remaining_vehicle_charge_attempts;
	bool special_pending; /* Hold the primary trigger until the firing tick. */
	bool second_barrel; /* Barrel selected for this burst. */
	bool special_second_barrel; /* Request for the next burst. */
	byte unknown70f;
	real firing_pattern_blend_fraction;
	bool has_moved_during_burst;
	byte unknown715[3];
	long burst_start_time; /* Start tick of the latest burst. NONE initially and during timed primary fire. */
	real burst_distance; /* Head to initial aim point in world units, including scatter. */
	/* Counts shots that fall short of the target, so actor_has_obstructed_fire can detect an obstacle.
	   Movement resets this count across bursts and stops counting for the current burst. Only shots fired since
	   the latest burst began with aims_with_gravity clear count. The biped must target a prop at impact.
	   Add one if travel before
	   the impact step falls at least 0.5 units short of burst_distance, unless the hit object and target share the same
	   outermost parent. Otherwise subtract two, down to zero. */
	word short_impact_count;
	short target_type; /* _actor_target_none, k_actor_target_prop or k_actor_target_point in actor_datum.h. */
	union
	{
		long target_prop_ref_index;
		s_path_node_position point;
	} target;
	long target_ticks; /* Target selection resets this timer if the type or prop changes or the point moves
	                      more than 0.5 units. */
	bool was_visible_at_fire_check; /* Clear or partial sight at the last check between bursts. */
	bool is_target_submerged;
	bool uses_high_arc;
	bool uses_scatter_fire; /* Allows blind fire and skips burst tracking. The actor can still lead the target.
	                           Burst preparation decides whether to scatter the aim point. */
	bool is_target_cluster_inactive;
	byte unknown73d;
	short visibility; /* A _sight_ rating from ai_visibility_probes.h. It can change during a burst. */
	bool has_valid_fire_target; /* Passed this tick's sight and range checks. A continuing burst skips both
	                               and leaves this false. Aim and blast safety may still block fire. */
	byte unknown741[3];
	s_path_node_position aim_position;
	real target_distance;
	vector3f combat_direction;
	real aim_distance;
	s_path_node_position aim_base; /* Aim position before scatter, saved at the start of the burst. */
	point3f aim_point_base; /* World position before the burst sweep. */
	vector3f aim_offset;
	vector3f aim_offset_step; /* Change in aim_offset per tick. */
	point3f aim_point;
	bool uses_ballistic_arc;
	byte unknown7a9[3];
	real projectile_speed; /* World units per second. Updated only for a ballistic arc. */
	vector3f launch_direction;
	real projectile_error; /* Maximum spread angle in radians. Zero leaves spread to the weapon. */
	real outgoing_damage_scale;
	short grenade_attempt_ticks; /* Ticks left to request a throw. Acceptance clears the timer. */
	byte unknown7c6[0x810 - 0x7c6];
	/* The buttons sent to the unit. Bits 16, 17, 21 and 22 are the triggers (_unit_input_ in unit_object_type.h). */
	dword unit_action_requests;
	byte unknown814[0x820 - 0x814];
	real primary_weapon_trigger; /* Pressure, zero or one. */
	real offhand_weapon_trigger;
	byte unknown828[0x888 - 0x828];
};
CHECK_SIZE(s_actor_combat_view, 0x888);

CHECK_OFFSET(s_actor_combat_view, firing_state, 0x6fe);
CHECK_OFFSET(s_actor_combat_view, firing_state_ticks, 0x700);
CHECK_OFFSET(s_actor_combat_view, special_cooldown_ticks, 0x708);
CHECK_OFFSET(s_actor_combat_view, remaining_vehicle_charge_attempts, 0x70a);
CHECK_OFFSET(s_actor_combat_view, burst_distance, 0x71c);
CHECK_OFFSET(s_actor_combat_view, target, 0x724);
CHECK_OFFSET(s_actor_combat_view, aim_position, 0x744);
CHECK_OFFSET(s_actor_combat_view, combat_direction, 0x758);
CHECK_OFFSET(s_actor_combat_view, aim_base, 0x768);
CHECK_OFFSET(s_actor_combat_view, projectile_error, 0x7bc);
CHECK_OFFSET(s_actor_combat_view, outgoing_damage_scale, 0x7c0);
CHECK_OFFSET(s_actor_combat_view, unit_action_requests, 0x810);
CHECK_OFFSET(s_actor_combat_view, primary_weapon_trigger, 0x820);
CHECK_OFFSET(s_actor_combat_view, offhand_weapon_trigger, 0x824);

/* Each difficulty group sets how the actor mixes the weapon's first two firing patterns.
   A fraction of zero selects the first pattern and one selects the second.
   The weapon settings give the starting and ending fractions and the time between them.
   A weapon with only one pattern always uses it. */
struct s_combat_ramp
{
	real initial_blend;
	real final_blend;
	real seconds;
};

CHECK_SIZE(s_combat_ramp, 0xc);
CHECK_OFFSET(s_combat_ramp, final_blend, 4);

/* Update aim and fire each tick. An offhand weapon gets the same triggers as the main one.
   If the character has no settings for the weapon, the triggers are left alone.
   Bursts skip target selection, but two things can clear the target: a jolt in a seat that
   interrupts fire on acceleration, and a failed aim check with the first barrel.
   A blocked firing line extends the burst one tick. Even a failed grenade attempt cancels ordinary fire. */
void __stdcall actor_update_weapon_fire(long actor_index);

#endif
