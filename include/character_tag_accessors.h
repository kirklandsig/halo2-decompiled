/* An actor's character tag (s_actor_datum::character_index) can inherit settings from a parent.
   The accessors in src/character_tag_accessors.cpp check the parent when a block is empty or
   when a weapon, grenade or vehicle has no matching entry in the child. */

#ifndef CHARACTER_TAG_ACCESSORS_H
#define CHARACTER_TAG_ACCESSORS_H

#include "base_definitions.h"
#include "slot_handler.h"
#include <stddef.h>
#include "layout_checks.h"

/* a block of a character tag: its element count and its elements */
struct s_character_block
{
	long count;
	byte *address;
};
CHECK_SIZE(s_character_block, 8);

// The general settings can mark a character as flying regardless of its current physics mode.
enum { k_character_flying_flag = 2 };

// The path search uses radius for clearance and arrival_radius to stop at the goal.
struct s_character_movement_view
{
	byte flags;
	byte unknown01[3];
	real radius;
	real arrival_radius;
	byte unknown0c[0x1a - 0xc];
	short jump_height_class;
};
CHECK_SIZE(s_character_movement_view, 0x1c);
CHECK_OFFSET(s_character_movement_view, radius, 4);
CHECK_OFFSET(s_character_movement_view, arrival_radius, 8);
CHECK_OFFSET(s_character_movement_view, jump_height_class, 0x1a);

/* The limits for difficulty 3 also enter the average for difficulty 2. Times are in seconds. */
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
	real impulse_threshold;
	real impulse_time_lower;
	real impulse_time_upper;
	real heavy_shield_damage_threshold;
	real heavy_body_damage_threshold;
	real minimum_range;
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
CHECK_OFFSET(s_character_vitality_settings, minimum_range, 0x64);
CHECK_OFFSET(s_character_vitality_settings, body_recharge_rate, 0x68);
CHECK_OFFSET(s_character_vitality_settings, shield_recharge_rate, 0x6c);

// Target scoring uses the distance at which a melee attack can begin.
struct s_character_melee_range
{
	byte flags;
	byte unknown01[3];
	real attack_start_distance;
};
CHECK_OFFSET(s_character_melee_range, attack_start_distance, 4);

struct s_player_stare_delays
{
	real first_line_seconds;
	real second_line_seconds;
};
CHECK_SIZE(s_player_stare_delays, 8);

enum { k_weapon_crouch_at_rest_flag = 2 };

// Each entry in the weapons block is keyed by its weapon tag.
struct s_character_weapon_settings
{
	union
	{
		byte flags_low;
		struct { byte requires_stationary_fire : 1; };
	};
	byte unknown01[7];
	long weapon_tag_index;
	real maximum_firing_range;
	real minimum_range;
	real default_minimum_range;
	real default_maximum_range;
	real scatter_distance;
	real target_marker_range;
	real first_override_minimum_range;
	real first_override_maximum_range;
	real second_override_minimum_range;
	real second_override_maximum_range;
	byte unknown34[4];
	// At each end of this range the actor subtracts the fraction from the flight time scale.
	real aim_minimum_distance;
	real aim_maximum_distance;
	real aim_minimum_fraction;
	real aim_maximum_fraction;
	byte unknown48[0x58 - 0x48];
	real death_fire_chance;
	real death_fire_duration;
	byte unknown60[0x7a - 0x60];
	short special_type;
	byte unknown7c[0x84 - 0x7c];
	real special_damage_scale;
	real special_projectile_error;
	real minimum_ammunition_fraction;
	real maximum_ammunition_fraction;
	short minimum_rounds;
	short maximum_rounds;
	byte unknown98[0xcc - 0x98];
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
CHECK_OFFSET(s_character_weapon_settings, death_fire_chance, 0x58);
CHECK_OFFSET(s_character_weapon_settings, death_fire_duration, 0x5c);
CHECK_OFFSET(s_character_weapon_settings, special_type, 0x7a);
CHECK_OFFSET(s_character_weapon_settings, special_damage_scale, 0x84);
CHECK_OFFSET(s_character_weapon_settings, special_projectile_error, 0x88);
CHECK_OFFSET(s_character_weapon_settings, minimum_ammunition_fraction, 0x8c);
CHECK_OFFSET(s_character_weapon_settings, maximum_ammunition_fraction, 0x90);
CHECK_OFFSET(s_character_weapon_settings, minimum_rounds, 0x94);
CHECK_OFFSET(s_character_weapon_settings, maximum_rounds, 0x96);
CHECK_SIZE(s_character_weapon_settings, 0xcc);

/* an element of the weapon_extras block, keyed by the weapon's tag: the firing patterns for that weapon */
struct s_character_weapon_extra
{
	long unknown00;
	long weapon_tag_index;
	byte unknown08[8];
};
CHECK_SIZE(s_character_weapon_extra, 0x10);

/* an element of the grenades block, keyed by the type of grenade that a unit has selected */
struct s_character_grenade_settings
{
	byte unknown00[4];
	short grenade_type;
	short throw_setting; // NONE rules out a throw at a target, during retreat or at a last sighting.
	byte unknown08[0xc - 0x8];
	real enemy_radius;
	byte unknown10[0x14 - 0x10];
	real throw_speed;
	real minimum_distance;
	real maximum_distance;
	real friend_radius;
	real infantry_throw_chance;
	real throw_cooldown_time;
	real probe_throw_chance;
	real vehicle_throw_chance;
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

/* the number of style_blocks, and the size of an element of situation_entries */
enum
{
	k_character_style_block_count = 10,
	k_character_situation_entry_size = 0x34
};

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

/* Sight range falls from the forward range at near_angle to the peripheral range at far_angle. */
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
	real notice_durations[3];
	real surprise_distance;
};
CHECK_SIZE(s_sight_range_settings, k_character_situation_entry_size);
CHECK_OFFSET(s_sight_range_settings, forward_range, 4);
CHECK_OFFSET(s_sight_range_settings, hearing_range, 0x18);
CHECK_OFFSET(s_sight_range_settings, notice_durations, 0x24);
CHECK_OFFSET(s_sight_range_settings, surprise_distance, 0x30);

struct s_character_definition
{
	byte unknown00[8];
	long parent_index;                       /* the character it inherits from, or -1 */
	byte unknown0c[0x10 - 0xc];
	long unit_definition_index;
	byte unknown14[0x18 - 0x14];
	long creature_definition_index;
	byte unknown1c[0x28 - 0x1c];
	long substitute_character_index;
	byte unknown2c[0x34 - 0x2c];
	s_character_block general_settings;      /* starts with flags */
	s_character_block vitality_settings;
	s_character_block difficulty_values;     /* for replacing the character, per difficulty */
	s_character_block situation_entries;     /* perception, see actor_get_character_perception_settings */
	s_character_block looking_settings;
	s_character_block movement_settings;
	/* The blocks from which the actor's style picks an element. Each with the size of an element and the
	   number in s_ai_style::block_indices that picks it: 0 swarm (0x28 bytes, 10), 1 wait (0x8, 7),
	   2 crouch (0x10, 0), 3 melee (0x40, 6), 4 evasion (0x14, 1), 5 cover (0x40, 2), 6 retreat (0x4c, 5),
	   7 tracking (0x14, 3), 8 search (0x24, 4), 9 idle animations (0xc, 8). */
	s_character_block style_blocks[k_character_style_block_count];
	s_character_block player_stare_delays;   /* two durations in seconds */
	s_character_block vehicle_settings;
	s_character_block taunt_settings;
	s_character_block weapons;               /* s_character_weapon_settings */
	s_character_block weapon_extras;         /* s_character_weapon_extra */
	s_character_block grenades;              /* s_character_grenade_settings */
	s_character_block vehicle_entries;        /* s_tag_element, keyed by a vehicle's definition */
};
CHECK_OFFSET(s_character_definition, unit_definition_index, 0x10);
CHECK_OFFSET(s_character_definition, creature_definition_index, 0x18);
CHECK_OFFSET(s_character_definition, substitute_character_index, 0x28);
CHECK_OFFSET(s_character_definition, style_blocks, 0x64);
CHECK_OFFSET(s_character_definition, weapons, 0xcc);
CHECK_SIZE(s_character_definition, 0xec);

inline s_character_definition *character_definition_get(long character_index)
{
	return (s_character_definition *)g_tag_instances[character_index & 0xffff].bytes;
}

struct s_actor_looking_properties;

/* The character's general settings; the first byte holds flags. Like the next six, it gives 0 if neither
   the character nor any that it inherits from has the block. */
long __fastcall character_general_settings_get(long character_index);

long __fastcall character_get_difficulty_values(long character_index);
long __fastcall character_vitality_settings_get(long character_index);
long __fastcall character_movement_settings_get(long character_index);
long __fastcall character_get_player_stare_delays(long character_index);
long __fastcall character_vehicle_settings_get(long character_index);
long __fastcall character_taunt_settings_get(long character_index);

/* These ten lookups search the character and its parents for the first nonempty block, or return NULL. */
void *__fastcall actor_get_character_swarm_settings(long actor_index);

/* the settings for crouching (block 2) */
void *__fastcall actor_get_character_crouch_settings(long actor_index);

/* the settings for evasion (block 4) */
void *__fastcall actor_get_character_evasion_settings(long actor_index);

/* the settings for taking cover (block 5) */
void *__fastcall actor_get_character_cover_settings(long actor_index);

// The search draws its duration in seconds. Inspection uses the same block to score distances.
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
CHECK_OFFSET(s_character_tracking_settings, minimum_inspection_distance, 0xc);

/* the settings for tracking a target (block 7) */
void *__fastcall actor_get_character_tracking_settings(long actor_index);

/* the settings for searching (block 8) */
void *__fastcall actor_get_character_search_settings(long actor_index);

// Retreat triggers use the threat thresholds and loss chances. On foot the actor
// can weave as it withdraws and switch weapons for the retreat animation.
struct s_character_retreat_settings
{
	byte unknown00[4];
	real shield_threshold;
	real strength_gap_threshold;
	real threat_threshold;
	real proximity_threshold;
	byte unknown14[0x2c - 0x14]; // Rally settings in actor_behavior_rally.cpp.
	real leader_loss_chance;
	real peer_loss_chance;
	real repeated_loss_chance;
	real weave_angle;
	real weave_period_seconds;
	real grenade_throw_chance;
	byte unknown44[4];
	long weapon_tag_index;
};
CHECK_SIZE(s_character_retreat_settings, 0x4c);
CHECK_OFFSET(s_character_retreat_settings, leader_loss_chance, 0x2c);
CHECK_OFFSET(s_character_retreat_settings, weave_angle, 0x38);
CHECK_OFFSET(s_character_retreat_settings, weave_period_seconds, 0x3c);
CHECK_OFFSET(s_character_retreat_settings, grenade_throw_chance, 0x40);
CHECK_OFFSET(s_character_retreat_settings, weapon_tag_index, 0x48);

/* the settings for retreat (block 6) */
void *__fastcall actor_get_character_retreat_settings(long actor_index);

/* the settings for melee attacks (block 3) */
void *__fastcall actor_get_character_melee_settings(long actor_index);

/* the range of seconds that the wait behavior lasts (block 1) */
void *__fastcall actor_get_character_wait_range(long actor_index);

/* the settings for idle animations (block 9) */
void *__fastcall actor_get_idle_animation_settings(long actor_index);

void *__fastcall actor_get_character_firing_pattern_settings(long actor_index, long weapon_tag_index);

/* Returns settings for the active weapon or NULL. For a gunner, actor_find_active_weapon checks the weapon
   holder before the actor's own unit. */
void *__fastcall actor_get_current_weapon_settings(long actor_index);

/* Looks up the weapon tag in the actor's character and its parents. Returns the matching settings or null. */
void *__fastcall actor_get_character_weapon_settings(long actor_index, long weapon_tag_index);

void *__fastcall actor_get_current_grenade_settings(long actor_index);
void *__fastcall character_grenade_settings_get(long character_index, short grenade_type);
s_actor_looking_properties *__fastcall character_looking_settings_get(long character_index);

/* The perception settings of the actor's character for its situation: the second entry in a vehicle, the
   third at alert state 4 or more, the fourth at alert state 1 or less, else the first. */
void *__fastcall actor_get_character_perception_settings(long actor_index);

#endif
