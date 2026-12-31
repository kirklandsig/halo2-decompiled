/* The settings in a character tag and how actors and squads look them up. Start at s_character_definition for the
   layout of the tag that s_actor_datum::character_index selects. The lookups start at character_definition_get.
   slot_handler.h declares the one for a vehicle definition, actor_get_character_vehicle_entry, and its settings.
   A character can inherit settings from a parent. The accessors in src/ai/character_tag_accessors.cpp check the parent
   when a block is empty or when a weapon, grenade or vehicle has no matching entry in the child. */

#ifndef CHARACTER_TAG_ACCESSORS_H
#define CHARACTER_TAG_ACCESSORS_H

#include "base_definitions.h"
#include "actor_firing_update.h"
#include "slot_handler.h"
#include <stddef.h>
#include "layout_checks.h"

/* Flags in s_actor_creation_definition, the general settings block of a character tag.
   The general settings can mark a character as flying regardless of its current physics mode. */
enum
{
	k_character_swarm_flag = 1,
	_character_flying_bit = 1,
	k_character_flying_flag = 1 << _character_flying_bit,
	k_character_try_offhand_flag = 4
};

/* From this jump_height_class on, path searches skip the jump height mask test for actors other than drivers.
   A jump can still fail the trajectory test. Only class 7 gives unlimited jump speed for judging falls. */
enum { k_first_unrestricted_jump_class = 7 };

/* s_character_weapon_settings::flags: this weapon requests a crouch at rest in combat. On foot the actor must
   crouch fully to fire a burst. Timed primary fire skips this check. */
enum { k_weapon_crouch_at_rest_flag = 2 };

/* Tables in the character tag. */
enum
{
	k_character_style_block_count = 10,
	k_character_situation_entry_size = 0x34,
	k_character_notice_duration_count = 3
};

/* A character tag block. An empty block lets the actor inherit the settings. */
struct s_character_block
{
	long count;
	byte *address;
};
CHECK_SIZE(s_character_block, 8);

/* The character's movement settings. The path search uses radius for clearance and arrival_radius to stop at the goal.
   The priority limits are compared with the priority of an obstacle, which comes from
   s_object_ai_properties::obstacle_priority or its physics body. The enabled tests apply to positive priorities.
   The actor first ignores obstacles up to max_ignore_priority. It can smash others up to max_smash_priority
   if its approach allows it. Otherwise it can jump over nonbipeds from min_jump_priority through max_jump_priority. */
struct s_character_movement_view
{
	byte flags; /* See k_movement_perch_flag and the other movement flags in actor_path_movement.h. */
	byte unknown01[3];
	real radius;
	real arrival_radius;
	real dive_chance;
	short min_jump_priority;
	short max_jump_priority;
	short max_ignore_priority;
	short max_smash_priority;
	byte unknown18[2];
	short jump_height_class; /* In path searches, drivers use the lowest jump class. For other actors, zero or less
	                            allows no jump height. Classes 1 through 6 allow heights up to that class.
	                            Higher values allow all six and skip the check for a height in common with the link. */
	union
	{
		dword marker_flags; /* Allowed vault, leap and climb markers. See path_transitions.cpp for the bits. */
		long signed_marker_flags; /* Copied to the path settings. */
	};
	real maximum_throttle_scale;
};
CHECK_SIZE(s_character_movement_view, 0x24);
CHECK_OFFSET(s_character_movement_view, radius, 4);
CHECK_OFFSET(s_character_movement_view, arrival_radius, 8);
CHECK_OFFSET(s_character_movement_view, dive_chance, 0xc);
CHECK_OFFSET(s_character_movement_view, min_jump_priority, 0x10);
CHECK_OFFSET(s_character_movement_view, max_smash_priority, 0x16);
CHECK_OFFSET(s_character_movement_view, jump_height_class, 0x1a);
CHECK_OFFSET(s_character_movement_view, marker_flags, 0x1c);
CHECK_OFFSET(s_character_movement_view, maximum_throttle_scale, 0x20);

/* Legendary uses the high difficulty vitality limits and Heroic averages them with the base limits.
   If both high difficulty limits are nonpositive, both difficulties use the base limits. Times are in seconds. */
struct s_character_vitality_settings
{
	byte unknown00[4];
	real body_vitality;
	real shield_vitality;
	real high_difficulty_body_vitality;
	real high_difficulty_shield_vitality;
	real body_recharge_limit;
	real soft_shield_flinch_threshold;
	real soft_body_flinch_threshold;
	byte unknown20[4];
	real hard_shield_flinch_threshold;
	real hard_body_flinch_threshold;
	byte unknown2c[4];
	real recent_damage_delay;
	real recent_damage_fade_time;
	real lingering_damage_delay;
	real lingering_damage_fade_time;
	real body_stun_time;
	byte unknown44[4];
	real shield_stun_time;
	byte unknown4c[4];
	real impulse_threshold; /* A stronger impulse can put the actor in a reaction pose.
	                           The two times below set its duration. A nonpositive upper time disables the pose. */
	real impulse_time_lower;
	real impulse_time_upper;
	real heavy_shield_damage_threshold;
	real heavy_body_damage_threshold;
	real unit_hazard_radius; /* The danger radius around a unit that has just died or strikes in melee
	                            (actor_consider_unit_hazard). Without a positive value such a unit is no hazard.
	                            Firing position searches prefer to stay at least this far from the target. */
	real body_recharge_rate;
	real shield_recharge_rate;
};
CHECK_SIZE(s_character_vitality_settings, 0x70);
CHECK_OFFSET(s_character_vitality_settings, body_vitality, 0x4);
CHECK_OFFSET(s_character_vitality_settings, shield_vitality, 0x8);
CHECK_OFFSET(s_character_vitality_settings, high_difficulty_body_vitality, 0xc);
CHECK_OFFSET(s_character_vitality_settings, high_difficulty_shield_vitality, 0x10);
CHECK_OFFSET(s_character_vitality_settings, body_recharge_limit, 0x14);
CHECK_OFFSET(s_character_vitality_settings, soft_shield_flinch_threshold, 0x18);
CHECK_OFFSET(s_character_vitality_settings, soft_body_flinch_threshold, 0x1c);
CHECK_OFFSET(s_character_vitality_settings, hard_shield_flinch_threshold, 0x24);
CHECK_OFFSET(s_character_vitality_settings, hard_body_flinch_threshold, 0x28);
CHECK_OFFSET(s_character_vitality_settings, recent_damage_delay, 0x30);
CHECK_OFFSET(s_character_vitality_settings, recent_damage_fade_time, 0x34);
CHECK_OFFSET(s_character_vitality_settings, lingering_damage_delay, 0x38);
CHECK_OFFSET(s_character_vitality_settings, lingering_damage_fade_time, 0x3c);
CHECK_OFFSET(s_character_vitality_settings, body_stun_time, 0x40);
CHECK_OFFSET(s_character_vitality_settings, shield_stun_time, 0x48);
CHECK_OFFSET(s_character_vitality_settings, impulse_threshold, 0x50);
CHECK_OFFSET(s_character_vitality_settings, impulse_time_lower, 0x54);
CHECK_OFFSET(s_character_vitality_settings, impulse_time_upper, 0x58);
CHECK_OFFSET(s_character_vitality_settings, heavy_shield_damage_threshold, 0x5c);
CHECK_OFFSET(s_character_vitality_settings, heavy_body_damage_threshold, 0x60);
CHECK_OFFSET(s_character_vitality_settings, unit_hazard_radius, 0x64);
CHECK_OFFSET(s_character_vitality_settings, body_recharge_rate, 0x68);
CHECK_OFFSET(s_character_vitality_settings, shield_recharge_rate, 0x6c);

/* The character tag sets melee ranges in world units and times in seconds.
   The attack and leap probabilities are chances over one second. */
struct s_character_melee_settings
{
	union
	{
		long unknown00;
		byte flags; /* See k_allow_restricted_strike_flag and k_aggressive_pursuit_flag in actor_behavior_melee.cpp. */
	};
	real initiation_range;
	real attack_probability;
	real strike_range;
	real pursuit_range;
	real maximum_pursuit_time;
	real cooldown_time;
	real minimum_leap_distance;
	real maximum_leap_distance;
	real leap_probability; /* A negative value rules out a leap even against a flying target. */
	real launch_speed; /* World units per second. */
	real maximum_retry_launch_speed;
	byte unknown30[4];
	real leap_cooldown_time;
	byte unknown38[4];
	long flinch_weapon_index; /* Weapon tag to replace a non-melee primary after a flinch, or NONE. */
};
CHECK_OFFSET(s_character_melee_settings, initiation_range, 4);
CHECK_OFFSET(s_character_melee_settings, strike_range, 0xc);
CHECK_OFFSET(s_character_melee_settings, maximum_pursuit_time, 0x14);
CHECK_OFFSET(s_character_melee_settings, launch_speed, 0x28);
CHECK_OFFSET(s_character_melee_settings, leap_cooldown_time, 0x34);
CHECK_OFFSET(s_character_melee_settings, flinch_weapon_index, 0x3c);
CHECK_SIZE(s_character_melee_settings, 0x40);

/* Both delays run from the start of the player's stare. */
struct s_player_stare_delays
{
	real first_line_seconds;
	real second_line_seconds;
};
CHECK_SIZE(s_player_stare_delays, 8);

/* s_character_weapon_settings::special_mode: how the actor makes a special attack between bursts */
enum
{
	_special_trigger_none = 0,
	_special_trigger_hold_primary = 1,   /* holds the primary trigger until the next burst */
	_special_trigger_second_barrel = 2   /* requests the second barrel for the next burst, subject to a final check */
};

/* The character's ranges, aim and ammunition for one weapon. Distances are in world units. */
struct s_character_weapon_settings
{
	union
	{
		dword flags;
		byte flags_low;
		struct
		{
			byte requires_stationary_fire : 1;
		};
	};
	byte unknown04[4];
	long weapon_tag_index;
	real maximum_firing_range;
	real minimum_range;
	/* The style selects a minimum and maximum range. Stored choices 2 and 3 select the first and second
	   override pairs. A nonpositive choice uses the style's default index. A result of 1 or 2 from
	   ai_style_weapon_range_index selects the corresponding override. Other results or no style use the weapon
	   default. */
	real default_minimum_range;
	real default_maximum_range;
	real scatter_distance; /* Maximum horizontal shift of the aim point when the actor cannot see its target. */
	real target_marker_range; /* Range for choosing an aim marker on the target's root object.
	                             The actor skips player bipeds. */
	real first_override_minimum_range;
	real first_override_maximum_range;
	real second_override_minimum_range;
	real second_override_maximum_range;
	byte unknown34[4];
	/* For a falling projectile, the requested flight time is the time at minimum speed times one minus the
	   fraction. The actor clamps both fractions to [0, 1] and interpolates between them over the distance range.
	   Beyond either end it uses the nearer fraction. A fraction of one leaves the launch speed unchanged. */
	real aim_minimum_distance;
	real aim_maximum_distance;
	real aim_minimum_fraction;
	real aim_maximum_fraction;
	/* Seconds before the first burst, before the difficulty adjustment. */
	real initial_fire_delay_lower;
	real initial_fire_delay_upper;
	byte unknown50[0x58 - 0x50];
	real death_fire_chance; /* clamped to 0.1 through 0.6 before the bonus for pursuit or a nearby target */
	real death_fire_duration; /* seconds, clamped to 0.8 through 1.3 or drawn from that range if zero */
	vector3f weapon_aim_offset; /* firing position search ignores a near-zero offset */
	byte unknown6c[0x78 - 0x6c];
	short special_mode; /* _special_trigger_none and the rest above */
	short special_type; /* _special_fire_at_prop and the rest in actor_firing_patterns.h. Selects the tests in
	                       actor_can_attempt_special_fire and actor_can_commit_special_fire. */
	real special_chance;
	real special_delay; /* seconds before random variation */
	real special_damage_scale; /* Only positive values multiply the burst damage scale. */
	real special_projectile_error; /* Added to the pattern's spread angle in radians. */
	/* Ammunition left when the actor dies. A positive bound enables each range.
	   The round count, drawn inclusively, overrides the fraction for the first magazine. */
	real minimum_ammunition_fraction;
	real maximum_ammunition_fraction;
	short minimum_rounds;
	short maximum_rounds;
	s_combat_ramp difficulty[k_firing_ramp_count]; /* Easy and Normal share the first firing pattern ramp */
	byte unknownbc[0xc8 - 0xbc];
	long melee_damage_index; /* NONE keeps the unit's melee damage */
};
CHECK_OFFSET(s_character_weapon_settings, flags_low, 0x0);
CHECK_OFFSET(s_character_weapon_settings, maximum_firing_range, 0xc);
CHECK_OFFSET(s_character_weapon_settings, minimum_range, 0x10);
CHECK_OFFSET(s_character_weapon_settings, default_minimum_range, 0x14);
CHECK_OFFSET(s_character_weapon_settings, default_maximum_range, 0x18);
CHECK_OFFSET(s_character_weapon_settings, scatter_distance, 0x1c);
CHECK_OFFSET(s_character_weapon_settings, target_marker_range, 0x20);
CHECK_OFFSET(s_character_weapon_settings, first_override_minimum_range, 0x24);
CHECK_OFFSET(s_character_weapon_settings, first_override_maximum_range, 0x28);
CHECK_OFFSET(s_character_weapon_settings, second_override_minimum_range, 0x2c);
CHECK_OFFSET(s_character_weapon_settings, second_override_maximum_range, 0x30);
CHECK_OFFSET(s_character_weapon_settings, aim_minimum_distance, 0x38);
CHECK_OFFSET(s_character_weapon_settings, aim_maximum_distance, 0x3c);
CHECK_OFFSET(s_character_weapon_settings, aim_minimum_fraction, 0x40);
CHECK_OFFSET(s_character_weapon_settings, aim_maximum_fraction, 0x44);
CHECK_OFFSET(s_character_weapon_settings, initial_fire_delay_lower, 0x48);
CHECK_OFFSET(s_character_weapon_settings, initial_fire_delay_upper, 0x4c);
CHECK_OFFSET(s_character_weapon_settings, death_fire_chance, 0x58);
CHECK_OFFSET(s_character_weapon_settings, death_fire_duration, 0x5c);
CHECK_OFFSET(s_character_weapon_settings, weapon_aim_offset, 0x60);
CHECK_OFFSET(s_character_weapon_settings, special_mode, 0x78);
CHECK_OFFSET(s_character_weapon_settings, special_type, 0x7a);
CHECK_OFFSET(s_character_weapon_settings, special_chance, 0x7c);
CHECK_OFFSET(s_character_weapon_settings, special_delay, 0x80);
CHECK_OFFSET(s_character_weapon_settings, special_damage_scale, 0x84);
CHECK_OFFSET(s_character_weapon_settings, special_projectile_error, 0x88);
CHECK_OFFSET(s_character_weapon_settings, minimum_ammunition_fraction, 0x8c);
CHECK_OFFSET(s_character_weapon_settings, maximum_ammunition_fraction, 0x90);
CHECK_OFFSET(s_character_weapon_settings, minimum_rounds, 0x94);
CHECK_OFFSET(s_character_weapon_settings, maximum_rounds, 0x96);
CHECK_OFFSET(s_character_weapon_settings, difficulty, 0x98);
CHECK_OFFSET(s_character_weapon_settings, melee_damage_index, 0xc8);
CHECK_SIZE(s_character_weapon_settings, 0xcc);

struct s_firing_pattern;

/* An entry of the weapon_firing_patterns block: the firing patterns that the character uses with one weapon. */
struct s_character_weapon_firing_patterns
{
	long unknown00;
	long weapon_tag_index;
	struct
	{
		long count;
		s_firing_pattern *values;
	} firing_patterns; /* actor_blend_firing_patterns blends the first two */
};
CHECK_SIZE(s_character_weapon_firing_patterns, 0x10);
CHECK_OFFSET(s_character_weapon_firing_patterns, firing_patterns, 8);

/* The grenades block sets the ranges and chances of a throw for each grenade type. */
struct s_character_grenade_settings
{
	byte unknown00[4];
	short grenade_type;
	short throw_setting; /* NONE rules out a throw at a target, during retreat or at a last sighting */
	byte unknown08[0xc - 0x8];
	real enemy_radius;
	byte unknown10[0x14 - 0x10];
	real throw_speed; /* world units per second */
	real minimum_distance;
	real maximum_distance;
	real friend_radius;
	real infantry_throw_chance; /* chance over one second for a target outside a vehicle */
	real throw_cooldown_time; /* seconds between throws */
	real probe_throw_chance; /* chance per try to throw at the last known position of a hidden target */
	real vehicle_throw_chance; /* chance over one second for a target in a vehicle */
	short minimum_count;
	short maximum_count;
	real discard_chance;
};
CHECK_OFFSET(s_character_grenade_settings, throw_setting, 6);
CHECK_OFFSET(s_character_grenade_settings, enemy_radius, 0xc);
CHECK_OFFSET(s_character_grenade_settings, throw_speed, 0x14);
CHECK_OFFSET(s_character_grenade_settings, minimum_distance, 0x18);
CHECK_OFFSET(s_character_grenade_settings, maximum_distance, 0x1c);
CHECK_OFFSET(s_character_grenade_settings, friend_radius, 0x20);
CHECK_OFFSET(s_character_grenade_settings, infantry_throw_chance, 0x24);
CHECK_OFFSET(s_character_grenade_settings, throw_cooldown_time, 0x28);
CHECK_OFFSET(s_character_grenade_settings, probe_throw_chance, 0x2c);
CHECK_OFFSET(s_character_grenade_settings, vehicle_throw_chance, 0x30);
CHECK_OFFSET(s_character_grenade_settings, minimum_count, 0x34);
CHECK_OFFSET(s_character_grenade_settings, maximum_count, 0x36);
CHECK_OFFSET(s_character_grenade_settings, discard_chance, 0x38);
CHECK_SIZE(s_character_grenade_settings, 0x3c);

/* The general settings block supplies the actor type and its strength in a fight. */
struct s_actor_creation_definition
{
	dword flags;
	short type;
	byte unknown06[2];
	real combat_strength;
};
CHECK_SIZE(s_actor_creation_definition, 0xc);
CHECK_OFFSET(s_actor_creation_definition, type, 4);
CHECK_OFFSET(s_actor_creation_definition, combat_strength, 8);

/* One entry in the character's perception block. Sight falls from forward_range at near_angle
   to peripheral_range at far_angle. Beyond maximum_angle the sight range for that viewing direction is zero.
   Swarms and checks that ignore facing skip this limit. A seated player's gaze can extend an actor's sight.
   Angles are in radians and distances in world units. */
struct s_sight_range_settings
{
	byte flags;
	byte unknown01[3];
	real forward_range;
	real near_angle;
	real far_angle;
	real maximum_angle;
	real peripheral_range;
	real hearing_range;
	byte unknown1c[8];
	real notice_durations[k_character_notice_duration_count]; /* seconds, nonpositive means immediate. g_actor_prop_notice_rate_table picks one. */
	real surprise_distance;
};
CHECK_SIZE(s_sight_range_settings, k_character_situation_entry_size);
CHECK_OFFSET(s_sight_range_settings, forward_range, 4);
CHECK_OFFSET(s_sight_range_settings, hearing_range, 0x18);
CHECK_OFFSET(s_sight_range_settings, notice_durations, 0x24);
CHECK_OFFSET(s_sight_range_settings, surprise_distance, 0x30);

/* One model variant the character can appear in, with the name of its dialogue. A placement can specify a variant.
   At spawn, when choosing among several entries, actor_choose_character_variant picks a least used nonzero
   override with a model variant index from 0 through 63, or returns zero if none qualifies.
   Scenes match a variant to a speaking role by dialogue_name. */
struct s_actor_variant_entry
{
	long model_variant_override;
	short model_variant_index;
	short unknown06;
	long dialogue_name;
};
CHECK_SIZE(s_actor_variant_entry, 0xc);
CHECK_OFFSET(s_actor_variant_entry, dialogue_name, 8);

/* The actor's character_index selects this tag. Each block can come from a different parent. */
struct s_character_definition
{
	byte unknown00[8];
	long parent_index;                       /* the character it inherits from, or NONE */
	byte unknown0c[0x10 - 0xc];
	long unit_definition_index;
	byte unknown14[0x18 - 0x14];
	long creature_definition_index;
	byte unknown1c[4];
	long style_tag_index; /* The first style mask selects path links. NONE uses the default mask.
	                         This style can also limit the actor's behaviors (actor_behavior_get_allowed_types).
	                         It does not pick from style_blocks. The style from actor_find_style does. */
	byte unknown24[4];
	long substitute_character_index;
	long variant_count;
	s_actor_variant_entry *variants;
	s_character_block general_settings;      /* s_actor_creation_definition, starts with flags */
	s_character_block vitality_settings;     /* s_character_vitality_settings */
	s_character_block substitution_chances;  /* chances of spawning the substitute instead, per difficulty,
	                                            s_character_substitution_chances in squad_management.cpp */
	s_character_block situation_entries;     /* perception, s_sight_range_settings, see actor_get_character_perception_settings */
	s_character_block looking_settings;      /* s_actor_looking_properties in actor_aim_and_gaze.cpp */
	s_character_block movement_settings;     /* s_character_movement_view */
	/* The blocks from which the actor's style picks an element. Each line gives the index in this array, the record,
	   the size of an element and the index in s_ai_style::block_indices that picks it.
	   0 swarm: s_character_swarm_settings in swarm.h, 0x28 bytes, style index 10.
	   1 wait: s_character_wait_range in actor_behavior.h, 0x8 bytes, style index 7.
	   2 crouch: 0x10 bytes, style index 0. s_character_crouch_thresholds in actor_behavior_rally.cpp has the first 0xc.
	   3 melee: s_character_melee_settings, 0x40 bytes, style index 6.
	   4 evasion: s_character_evade_settings in actor_behavior_evasion.h, 0x14 bytes, style index 1.
	   5 cover: s_character_cover_thresholds in actor_behavior_cover_triggers.h, 0x40 bytes, style index 2.
	   6 retreat: s_character_retreat_settings, 0x4c bytes, style index 5.
	   7 tracking: s_character_tracking_settings, 0x14 bytes, style index 3.
	   8 search: s_character_search_settings, 0x24 bytes, style index 4.
	   9 idle animations: s_character_idle_animation_settings in actor_path_following.cpp, 0xc bytes, style index 8. */
	s_character_block style_blocks[k_character_style_block_count];
	s_character_block player_stare_delays;   /* s_player_stare_delays, two durations in seconds */
	s_character_block vehicle_settings;      /* boarding distances and speed limit, shared across vehicles,
	                                            s_character_boarding_settings in actor_behavior_vehicle_board.cpp */
	s_character_block taunt_settings;        /* s_character_taunt_settings in actor_behavior_taunt.cpp */
	s_character_block weapons;               /* s_character_weapon_settings */
	s_character_block weapon_firing_patterns; /* s_character_weapon_firing_patterns */
	s_character_block grenades;              /* s_character_grenade_settings */
	s_character_block vehicle_entries;        /* s_character_vehicle_entry, keyed by a vehicle's definition */
};
CHECK_OFFSET(s_character_definition, unit_definition_index, 0x10);
CHECK_OFFSET(s_character_definition, creature_definition_index, 0x18);
CHECK_OFFSET(s_character_definition, style_tag_index, 0x20);
CHECK_OFFSET(s_character_definition, substitute_character_index, 0x28);
CHECK_OFFSET(s_character_definition, variants, 0x30);
CHECK_OFFSET(s_character_definition, style_blocks, 0x64);
CHECK_OFFSET(s_character_definition, weapons, 0xcc);
CHECK_SIZE(s_character_definition, 0xec);

/* s_character_tracking_settings::flags */
enum
{
	k_tracking_crouch_flag = 1, /* The actor crouches while it tracks a target. */
	k_tracking_half_throttle_flag = 2 /* It moves at half throttle up to k_alert_fast_notice, unless it crouches for the first flag. */
};

/* Settings for tracking and searching for a target. The search draws its timeout in seconds from minimum_time
   to maximum_time. Tracking uses that range for its aim counters at an investigation point and three seconds
   at a last known position. These counters do not end tracking. Inspection uses the same block to score
   distances. The joint search has its own record, s_character_search_settings. */
struct s_character_tracking_settings
{
	union
	{
		dword flags;
		byte low_flags;
	};
	real minimum_time;
	real maximum_time;
	real minimum_inspection_distance;
	real full_score_distance;
};
CHECK_SIZE(s_character_tracking_settings, 0x14);
CHECK_OFFSET(s_character_tracking_settings, minimum_time, 4);
CHECK_OFFSET(s_character_tracking_settings, maximum_time, 8);
CHECK_OFFSET(s_character_tracking_settings, minimum_inspection_distance, 0xc);

// Limits how long a joint search lasts and how far the target can move from its recorded position before it ends.
// The grace period postpones the distance check. Suppressive fire uses the same distance with its own grace period.
// All durations are in seconds.
struct s_character_search_settings
{
	byte unknown00[4];
	real minimum_grace_time;
	real maximum_grace_time;
	real minimum_search_time;
	real maximum_search_time;
	real maximum_target_displacement;
	byte unknown18[4];
	real minimum_suppression_grace_time;
	real maximum_suppression_grace_time;
};
CHECK_SIZE(s_character_search_settings, 0x24);
CHECK_OFFSET(s_character_search_settings, maximum_target_displacement, 0x14);
CHECK_OFFSET(s_character_search_settings, minimum_suppression_grace_time, 0x1c);
CHECK_OFFSET(s_character_search_settings, maximum_suppression_grace_time, 0x20);

/* Retreat triggers use the threat thresholds and loss chances. On foot the actor
   can weave as it withdraws and switch weapons for the retreat animation. */
struct s_character_retreat_settings
{
	byte unknown00[4];
	real shield_threshold;
	real strength_gap_threshold;
	real threat_threshold;
	real proximity_threshold;
	/* The rally behavior draws the delay and wait in seconds. */
	real minimum_delay_time;
	real maximum_delay_time;
	real minimum_wait_time;
	real maximum_wait_time;
	real rally_distance; /* world units */
	real attention_threshold;
	real leader_loss_chance;
	real peer_loss_chance;
	real repeated_loss_chance;
	real weave_angle; /* radians */
	real weave_period_seconds;
	real grenade_throw_chance;
	byte unknown44[4];
	long weapon_tag_index;
};
CHECK_SIZE(s_character_retreat_settings, 0x4c);
CHECK_OFFSET(s_character_retreat_settings, minimum_delay_time, 0x14);
CHECK_OFFSET(s_character_retreat_settings, rally_distance, 0x24);
CHECK_OFFSET(s_character_retreat_settings, attention_threshold, 0x28);
CHECK_OFFSET(s_character_retreat_settings, leader_loss_chance, 0x2c);
CHECK_OFFSET(s_character_retreat_settings, weave_angle, 0x38);
CHECK_OFFSET(s_character_retreat_settings, weave_period_seconds, 0x3c);
CHECK_OFFSET(s_character_retreat_settings, grenade_throw_chance, 0x40);
CHECK_OFFSET(s_character_retreat_settings, weapon_tag_index, 0x48);

struct s_actor_looking_properties;

/* Direct lookup of a valid character tag. Only the low word selects the tag slot. */
inline s_character_definition *character_definition_get(long character_index)
{
	return (s_character_definition *)g_tag_instances[character_index & k_tag_index_mask].bytes;
}

/* These seven lookups return the first nonempty block, or zero for NONE or a missing block. The last six give its
   address as a long. Each search starts with the character and continues up its parents.
   The comments in s_character_definition name the record in each block. */
s_actor_creation_definition *__fastcall character_general_settings_get(long character_index);
long __fastcall character_get_substitution_chances(long character_index);
long __fastcall character_vitality_settings_get(long character_index);
long __fastcall character_movement_settings_get(long character_index);
long __fastcall character_get_player_stare_delays(long character_index);
long __fastcall character_vehicle_settings_get(long character_index);
long __fastcall character_taunt_settings_get(long character_index);

/* Each of these ten lookups returns a pointer to the entry selected by the actor's style.
   It uses the first nonempty block in the inheritance chain and returns NULL if none exists.
   A style choice counts from one. Zero selects the style's zero-based default. A missing style
   or an index past the block selects its first entry. The comment on style_blocks names the records. */
void *__fastcall actor_get_character_swarm_settings(long actor_index);
void *__fastcall actor_get_character_crouch_settings(long actor_index);
void *__fastcall actor_get_character_evasion_settings(long actor_index);
void *__fastcall actor_get_character_cover_settings(long actor_index);
void *__fastcall actor_get_character_tracking_settings(long actor_index);
void *__fastcall actor_get_character_search_settings(long actor_index);
void *__fastcall actor_get_character_retreat_settings(long actor_index);
void *__fastcall actor_get_character_melee_settings(long actor_index);
void *__fastcall actor_get_character_wait_range(long actor_index);
void *__fastcall actor_get_idle_animation_settings(long actor_index);

/* Returns the entry with the firing patterns for a weapon tag from the actor's character or its parents, or NULL.
   It searches weapon_firing_patterns and not weapons, so the two can come from different parents. */
void *__fastcall actor_get_character_firing_pattern_settings(long actor_index, long weapon_tag_index);

/* Returns settings for the active weapon or NULL. For a gunner, actor_find_active_weapon checks the weapon
   holder before the actor's own unit. */
void *__fastcall actor_get_current_weapon_settings(long actor_index);

/* Looks up the weapon tag in the actor's character and its parents. Returns the matching settings or null. */
void *__fastcall actor_get_character_weapon_settings(long actor_index, long weapon_tag_index);

/* Returns the selected grenade's settings or NULL without a unit, selection or matching entry. */
void *__fastcall actor_get_current_grenade_settings(long actor_index);

/* Returns the first match by grenade type in the character or its parents, or NULL. */
void *__fastcall character_grenade_settings_get(long character_index, short grenade_type);

/* Returns the first nonempty looking block in the inheritance chain, or NULL. */
s_actor_looking_properties *__fastcall character_looking_settings_get(long character_index);

/* Returns the perception settings for the actor's vehicle and alert state.
   Uses the first nonempty perception block in the parent chain. Tries the vehicle entry
   (second), then high alert (third, state 4 or higher) or low alert (fourth, state 1 or lower).
   Falls back to the first entry in that block. Returns NULL only if the whole chain lacks settings. */
void *__fastcall actor_get_character_perception_settings(long actor_index);

#endif
