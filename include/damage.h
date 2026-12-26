/* Damage to armor, shields and body vitality from a hit or blast. */

#ifndef DAMAGE_H
#define DAMAGE_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The state of one damage region of an object (8 bytes, from the region damage block). damage_level goes from
   0 to 255 on the way to the next stage. pending holds a delayed stage and the ticks until it comes. */
struct s_object_region_state
{
	word destroyed_permutations;
	byte damage_level;
	byte unknown03;
	union
	{
		word pending;
		struct
		{
			word pending_permutation : 3;
			word pending_ticks : 13;
		};
	};
	short damage_level_ticks;
};
CHECK_SIZE(s_object_region_state, 8);

// In the object vitality flags. The low-shield hint also checks this bit.
enum { _damage_object_flag_shield_recharging_bit = 9 };

// Event flags travel with the hit. An unscored kill also skips notification of the parent.
enum
{
	k_damage_blast = 0x1,
	_damage_kill_outright_bit = 2,
	k_damage_kill_outright = 1 << _damage_kill_outright_bit,
	_damage_scale_for_actor_bit = 3,
	k_damage_scale_for_actor = 1 << _damage_scale_for_actor_bit,
	k_damage_no_reaction = 0x10,
	k_damage_skip_shield = 0x20,
	k_damage_creature_hit = 0x40,
	_damage_unscored_bit = 7,
	k_damage_unscored = 1 << _damage_unscored_bit,
	k_damage_collision = 0x100,
	k_damage_passed_to_rider = 0x200,
	k_damage_kill_option_11 = 0x800,
	k_damage_to_projectile_host = 0x1000,
	k_damage_outside_blast = 0x2000
};

// The high two bits in the reported damage kind describe the hit.
enum
{
	k_damage_reporting_mask = 0x3f,
	k_damage_lethal_region = 0x40,
	k_damage_from_behind_or_attachment = 0x80
};

enum
{
	k_area_preserve_scale = 0x1,
	k_area_players_only = 0x2
};

enum
{
	k_hit_rule_exclude_owner = 0x1,
	k_hit_rule_lethal_regions = 0x2,
	k_hit_rule_enemies_only = 0x8,
	k_hit_rule_penetrate_protection = 0x20,
	k_hit_rule_skip_body = 0x40,
	k_hit_rule_skip_shield = 0x200,
	k_hit_rule_single_creature = 0x400,
	k_hit_rule_creatures_only = 0x1000,
	k_hit_rule_skip_rider_multiplier = 0x2000,
	k_hit_rule_exclude_campaign_players = 0x8000
};

enum
{
	_damage_side_effect_kill_from_behind = 2,
	_damage_side_effect_drain_shield = 3,
	_damage_category_ignore_difficulty = 1
};

// The fall observer and the fatal descent test use the same downward speed threshold.
struct s_falling_damage_settings
{
	byte unknown00[0x14];
	long default_kill_damage_index;
	byte unknown18[0x28 - 0x18];
	long fatal_fall_damage_index;
	byte unknown2c[0x5c - 0x2c];
	real fatal_fall_speed;
	byte unknown60[4];
	real jump_speed;
};
CHECK_OFFSET(s_falling_damage_settings, default_kill_damage_index, 0x14);
CHECK_OFFSET(s_falling_damage_settings, fatal_fall_damage_index, 0x28);
CHECK_OFFSET(s_falling_damage_settings, fatal_fall_speed, 0x5c);
CHECK_OFFSET(s_falling_damage_settings, jump_speed, 0x64);
CHECK_SIZE(s_falling_damage_settings, 0x68);

struct s_damage_event;
struct s_damage_owner;
struct s_damage_report;
union vector3f;

struct s_damage_constraint
{
	byte unknown00[4];
	long name;
	long group_name;
	real weight;
	short type;
	short index;
};
CHECK_SIZE(s_damage_constraint, 0x14);
CHECK_OFFSET(s_damage_constraint, name, 4);
CHECK_OFFSET(s_damage_constraint, group_name, 8);
CHECK_OFFSET(s_damage_constraint, weight, 0xc);
CHECK_OFFSET(s_damage_constraint, type, 0x10);
CHECK_OFFSET(s_damage_constraint, index, 0x12);

struct s_damage_seat
{
	long label;
	real direct_multiplier;
	real radius;
	real inner_multiplier;
	real outer_multiplier;
};
CHECK_SIZE(s_damage_seat, 0x14);
CHECK_OFFSET(s_damage_seat, direct_multiplier, 4);
CHECK_OFFSET(s_damage_seat, radius, 8);
CHECK_OFFSET(s_damage_seat, inner_multiplier, 0xc);
CHECK_OFFSET(s_damage_seat, outer_multiplier, 0x10);

// Starts at +0x10 in the damage tag. Its flags are the hit_rules below.
struct s_damage_effect_definition
{
	short side_effect;
	short category;
	union { dword flags; byte flags_low; };
	byte unknown08[4];
	real minimum_damage;
	real damage_lower;
	real damage_upper;
	byte unknown18[0x30 - 0x18];
	real impulse;
	byte unknown34[0x40 - 0x34];
	long damage_group; /* a string id, as damage_group_b */
	long damage_group_b;
};
CHECK_OFFSET(s_damage_effect_definition, minimum_damage, 0xc);
CHECK_OFFSET(s_damage_effect_definition, damage_lower, 0x10);
CHECK_OFFSET(s_damage_effect_definition, damage_upper, 0x14);
CHECK_OFFSET(s_damage_effect_definition, impulse, 0x30);
CHECK_SIZE(s_damage_effect_definition, 0x48);

/* Blast distances use world units and angles use radians. A positive player_radius sets the range
   of screen feedback and can extend the search. Each target gets its own event copy, so the single
   creature rule only stops subsequent hits that share that copy. */
struct s_damage_definition
{
	real minimum_radius;
	real maximum_radius;
	byte unknown08[4];
	dword area_flags;
	short side_effect;
	union { short category; word unsigned_category; };
	union { dword hit_rules; byte hit_rules_low; };
	real ray_spread;
	byte unknown1c[0x28 - 0x1c];
	real cone_inner_angle;
	real cone_outer_angle;
	real camouflage_weakening;
	real stun_increment;
	real maximum_stun;
	real stun_time;
	real impulse;
	real direct_rider_multiplier;
	real inner_rider_multiplier;
	real outer_rider_multiplier;
	byte unknown50[0x58 - 0x50];
	real ai_impulse_radius;
	real ai_impulse_at_radius;
	real ai_impulse_at_center;
	real player_radius;
	real shield_bypass_radius;
	byte unknown6c[0xac - 0x6c];
	long impact_sound_index;
};
CHECK_OFFSET(s_damage_definition, side_effect, 0x10);
CHECK_OFFSET(s_damage_definition, category, 0x12);
CHECK_OFFSET(s_damage_definition, hit_rules, 0x14);
CHECK_OFFSET(s_damage_definition, camouflage_weakening, 0x30);
CHECK_OFFSET(s_damage_definition, stun_increment, 0x34);
CHECK_OFFSET(s_damage_definition, maximum_stun, 0x38);
CHECK_OFFSET(s_damage_definition, stun_time, 0x3c);
CHECK_OFFSET(s_damage_definition, impulse, 0x40);
CHECK_OFFSET(s_damage_definition, ai_impulse_radius, 0x58);
CHECK_OFFSET(s_damage_definition, ai_impulse_at_radius, 0x5c);
CHECK_OFFSET(s_damage_definition, ai_impulse_at_center, 0x60);
CHECK_OFFSET(s_damage_definition, player_radius, 0x64);
CHECK_OFFSET(s_damage_definition, shield_bypass_radius, 0x68);
CHECK_OFFSET(s_damage_definition, impact_sound_index, 0xac);
CHECK_OFFSET(s_damage_definition, unsigned_category, 0x12);
CHECK_OFFSET(s_damage_definition, hit_rules_low, 0x14);
CHECK_SIZE(s_damage_definition, 0xb0);

/* Multiplies the factors of the damage table for both damage groups against both armor types. A pair that
   the table does not have counts as 1. */
real __fastcall damage_get_armor_multiplier(long group_a, long group_b, long armor_a, long armor_b);

void __fastcall object_set_vitality_limits(long object_index, real *body_vitality, real *shield_vitality);
void __fastcall damage_event_initialize(s_damage_event *event, long definition_index);

/* Heals a damaged body completely, unless it is depleted, and returns whether it did. */
bool __fastcall object_heal(long object_index);

/* Starts to charge a shield to three times its normal strength (object_advance_timers does the rest). */
bool __fastcall object_start_shield_overcharge(long object_index);

/* Gets who is responsible for what an object does: the driver of a vehicle, the unit itself if an actor or
   a player controls it, and else the owner noted in the object. */
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner);

/* Marks a shield as depleted and plays the effect for it, once. State flag 2 of the object's regions,
   which is set here, can change how they look. */
void __fastcall object_mark_shield_depleted(long object_index);

/* Marks body and shield depleted. */
void __stdcall object_mark_body_depleted(
	long object_index, s_damage_owner const *owner, bool notify_parent, bool stage_selected);

/* Destroys an object for good: depletes its body, destroys the regions marked for it, lets a biped spawn
   its characters, tells the attached objects and deletes the object. */
void __stdcall damage_destroy_object(long object_index);

/* Searches for up to 64 targets, including players in the wider feedback radius. */
long __stdcall damage_apply_in_radius(s_damage_event *event, long ignore_object_index);

// Map a model material slot to its global surface material. A missing model gives NONE.
short *__fastcall object_lookup_model_material(long object_index, long model_material_index, short *material);

/* Uses the default kill tag unless the body is already depleted. The owner can be null.
   The game sets bit 11 on some unscored kills but does not test it here. */
void __fastcall damage_apply_default_kill(
	long object_index, s_damage_owner const *owner, bool suppress_reaction, bool unscored, bool kill_option_11);

/* Records recent damage, applies impulses, scores deaths, triggers unit reactions and sends the report. */
void __fastcall damage_apply_aftermath(s_damage_report const *report, long object_index);

/* Direct hits visit carriers from the root down, passing on the remaining damage. */
void __stdcall damage_apply_to_object(
	s_damage_event *event, long object_index, short node_index, short hit_region_index,
	short model_material_index, vector3f const *impact_normal);

/* Makes the objects of an object list, and the attached objects of their model variants, invulnerable or
   lets them take damage again. */
void __fastcall object_list_set_damage_enabled(long list_index, bool can_take_damage);

/* Damages the region of a name, for scripts. damage is a share of the region's vitality. */
void __fastcall damage_apply_to_named_region(long object_index, long region_name, real damage);

/* Replays a death reported by the host using the default kill tag. */
void __fastcall damage_force_object_death(long object_index);

/* Whether damage has broken a constraint of an object's physics model. constraint_type is the kind of the constraint
   and constraint_index its index among those of its kind. */
bool __fastcall damage_constraint_is_broken(long object_index, long constraint_type, long constraint_index);

/* The same for a constraint that is loosened: it no longer makes one rigid body of the parts that it
   joins. */
bool __fastcall damage_constraint_is_loosened(long object_index, long constraint_type, long constraint_index);

/* Clears an object's damage flags and restores those of its regions that can be. The vitality stays as it
   is, and a network client does nothing. */
void __fastcall object_restore_damage_state(long object_index);

/* When a living unit leaves and no biped remains, cancel the vehicle's deferred death and raise its body
   vitality to at least 0.25. Only the departing unit's region damage levels are cleared. */
void __fastcall damage_on_vehicle_exit(long object_index, long vehicle_index);

/* Carries out what the host of a network game reports about a stage of a region: with mode 1 only the
   effect that plays during its delay, else its destruction. */
void __fastcall damage_apply_remote_permutation(
	long region_index, long object_index, long permutation_index, long mode);

/* Advances delayed stages, kill requests, recharge and damage decay by one tick. */
bool __fastcall object_advance_timers(long object_index);

/* Applies break_mask to break constraints and loosen_mask to loosen them, then rebuilds physics. */
void __stdcall damage_apply_constraint_changes(long object_index, short break_mask, short loosen_mask);

extern s_damage_owner const *g_damage_owner_none;

#endif
