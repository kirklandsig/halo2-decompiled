/* Defines the damage rules and the calls that apply hits, blasts and falls to objects.
   Start with damage_apply_to_object for a hit or damage_apply_in_radius for a blast.
   s_damage_definition holds the settings for one kind of damage (its tag).
   damage_event.h describes the incoming hit. damage_report.h describes the result for each
   object. The calls below also handle shields, body vitality, riders and breakable parts. */

#ifndef DAMAGE_H
#define DAMAGE_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "camera_damage_settings.h"

/* In the object vitality flags. The low-shield hint also checks this bit. */
enum { _damage_object_flag_shield_recharging_bit = 9 };

/* Damage and scripts can restrict melee and firing through the object's ai_combat_flags. */
enum
{
	_unit_restrict_melee_bit = 0,
	_unit_forbids_fire_bit = 1,
	k_combat_restriction_restrict_melee = 1 << _unit_restrict_melee_bit,
	k_combat_restriction_no_firing = 1 << _unit_forbids_fire_bit
};

/* Event flags travel with the hit. An unscored outright kill also skips notification of the parent. */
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
	k_damage_team_change_kill = 0x800, /* Set on a team change. Its effect is unknown. */
	k_damage_to_projectile_host = 0x1000,
	k_damage_outside_blast = 0x2000
};

/* The high two bits of the reported damage kind select one modifier. Setting both marks a collision. */
enum
{
	k_damage_reporting_mask = 0x3f,
	k_damage_lethal_region = 0x40,
	k_damage_from_behind_or_attachment = 0x80
};
#define k_damage_collision_modifier_bits 0xc0

/* Kinds of damage in a damage report (k_damage_reporting_mask). Projectiles, weapons and melee strikes take theirs
   from their tags. These are the ones that lead to an announcement, a medal or a statistic of their own.
   The game counts codes 0x17, 0x18 and 0x1a as melee for medals. It records their statistics
   separately in categories 25, 26 and 27, respectively. */
enum e_damage_reporting_kind
{
	_damage_fatal_fall = 1,  /* a fall to the death or a kill volume */
	_damage_collision = 2,
	_damage_melee_ordinary = 3,
	_damage_sniper_medal_first = 0xd,
	_damage_sniper_medal_second = 0xe,
	_damage_melee_battery_drain = 0x14,  /* A kill can drain the attacking weapon's battery. */
	_damage_nonsticky_grenade = 0x15,
	_damage_sticky = 0x16,
	_damage_melee_17 = 0x17,
	_damage_melee_18 = 0x18,
	_damage_unannounced_without_attacker = 0x19,
	_damage_melee_1a = 0x1a,
	_damage_unannounced = 0x29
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

/* Stores the state of one damage region of an object (8 bytes, from the region damage block).
   A damage region takes damage in stages. A stage can change the visible version (permutation)
   of a model region. The two regions have separate indices.
   damage_level goes from 0 to 255 on the way to the next stage.
   pending holds a delayed stage and the ticks until it comes. */
struct s_object_region_state
{
	word destroyed_permutations; /* one bit per stage already destroyed, skipped or blocked */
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
	short damage_level_ticks; /* ticks left before damage starts to decay */
};
CHECK_SIZE(s_object_region_state, 8);
CHECK_OFFSET(s_object_region_state, pending, 4);

/* The globals tag supplies the default kill and fatal fall effects. Speeds are in world units per second. */
struct s_falling_damage_settings
{
	byte unknown00[0x14];
	long default_kill_damage_index;
	byte unknown18[0x28 - 0x18];
	long fatal_fall_damage_index; /* also used by kill volumes and blocked teleporters */
	byte unknown2c[0x48 - 0x2c];
	long delayed_death_damage_index;
	byte unknown4c[0x5c - 0x4c];
	real fatal_fall_speed; /* downward speed used by both the fall camera and the fatal descent test */
	byte unknown60[4];
	real jump_speed;
};
CHECK_OFFSET(s_falling_damage_settings, default_kill_damage_index, 0x14);
CHECK_OFFSET(s_falling_damage_settings, fatal_fall_damage_index, 0x28);
CHECK_OFFSET(s_falling_damage_settings, delayed_death_damage_index, 0x48);
CHECK_OFFSET(s_falling_damage_settings, fatal_fall_speed, 0x5c);
CHECK_OFFSET(s_falling_damage_settings, jump_speed, 0x64);
CHECK_SIZE(s_falling_damage_settings, 0x68);

/* damage_event.h defines the full event. Callers use local views to keep the material initializer
   and the original bool or byte access to the attack category at 0x84. */
struct s_damage_event;
struct s_damage_owner;
struct s_damage_report;
union vector3f;

/* A model damage entry identifies a physics constraint (a joint) by type and index within that type. */
struct s_damage_constraint
{
	byte unknown00[4];
	long name;
	long group_name;
	real weight; /* relative chance when choosing one constraint from the group */
	short type;
	short index;
};
CHECK_SIZE(s_damage_constraint, 0x14);
CHECK_OFFSET(s_damage_constraint, name, 4);
CHECK_OFFSET(s_damage_constraint, group_name, 8);
CHECK_OFFSET(s_damage_constraint, weight, 0xc);
CHECK_OFFSET(s_damage_constraint, type, 0x10);
CHECK_OFFSET(s_damage_constraint, index, 0x12);

/* A vehicle matches these entries to occupied seats by label. Each multiplier combines with the
   corresponding rider multiplier in the damage tag. */
struct s_damage_seat
{
	long label;
	real direct_multiplier; /* share of the damage left by the vehicle when the rider is hit directly */
	real radius; /* world units from the hit origin to the rider's bounds center. Equality uses the outer multiplier. */
	real inner_multiplier;
	real outer_multiplier;
};
CHECK_SIZE(s_damage_seat, 0x14);
CHECK_OFFSET(s_damage_seat, direct_multiplier, 4);
CHECK_OFFSET(s_damage_seat, radius, 8);
CHECK_OFFSET(s_damage_seat, inner_multiplier, 0xc);
CHECK_OFFSET(s_damage_seat, outer_multiplier, 0x10);

/* The hit calculation reads the part of s_damage_definition starting at side_effect. Its flags
   are the hit_rules of the full tag. Scale interpolates from minimum_damage to a roll between the bounds. */
struct s_damage_effect_definition
{
	short side_effect;
	short category;
	union
	{
		dword flags;
		byte flags_low;
	};
	real ray_spread; /* offset for extra cover tests against units */
	real minimum_damage;
	real damage_lower;
	real damage_upper;
	real cone_inner_angle;
	real cone_outer_angle;
	real camouflage_weakening;
	real stun_increment;
	real maximum_stun;
	real stun_time; /* seconds */
	real impulse;
	real direct_rider_multiplier;
	real inner_rider_multiplier;
	real outer_rider_multiplier;
	long damage_group; /* both groups are string IDs for the armor table */
	long damage_group_b;
};
CHECK_OFFSET(s_damage_effect_definition, minimum_damage, 0xc);
CHECK_OFFSET(s_damage_effect_definition, damage_lower, 0x10);
CHECK_OFFSET(s_damage_effect_definition, damage_upper, 0x14);
CHECK_OFFSET(s_damage_effect_definition, impulse, 0x30);
CHECK_SIZE(s_damage_effect_definition, 0x48);

struct s_damage_screen_response;

/* Blast distances use world units and angles use radians. A positive player_radius sets the range
   of controller rumble, camera kick and camera shake and can extend the search. In a damage report,
   the screen flash uses the damage scale. After the range and cover tests, a distributed client
   passes 1 for both the screen flash and player feedback scales. The host resolves the damage.
   Each target in the blast search gets its own event copy, so the single creature rule only stops
   subsequent hits that share that copy. */
struct s_damage_definition
{
	real minimum_radius; /* start of blast falloff */
	real maximum_radius;
	byte unknown08[4];
	dword area_flags;
	short side_effect;
	union
	{
		short category;
		word unsigned_category;
	};
	union
	{
		dword hit_rules;
		byte hit_rules_low;
	};
	real ray_spread; /* offset for extra cover tests against units */
	real minimum_damage;
	real damage_lower;
	real damage_upper;
	real cone_inner_angle;
	real cone_outer_angle;
	real camouflage_weakening;
	real stun_increment;
	real maximum_stun;
	real stun_time; /* seconds */
	real impulse;
	real direct_rider_multiplier;
	real inner_rider_multiplier;
	real outer_rider_multiplier;
	long damage_group;
	long damage_group_b;
	real ai_impulse_radius;
	real ai_impulse_at_radius;
	real ai_impulse_at_center;
	real player_radius;
	real shield_bypass_radius; /* inside this range shield absorption does not reduce body damage */
	long response_count;
	s_damage_screen_response *responses; /* gamepad_rumble.cpp reads the motor curves in each response */
	s_camera_kick_settings kick;
	s_camera_shake_settings shake;
	byte unknowna8[4];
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
CHECK_OFFSET(s_damage_definition, response_count, 0x6c);
CHECK_OFFSET(s_damage_definition, responses, 0x70);
CHECK_OFFSET(s_damage_definition, kick, 0x74);
CHECK_OFFSET(s_damage_definition, shake, 0x8c);
CHECK_OFFSET(s_damage_definition, impact_sound_index, 0xac);
CHECK_OFFSET(s_damage_definition, unsigned_category, 0x12);
CHECK_OFFSET(s_damage_definition, hit_rules_low, 0x14);
CHECK_SIZE(s_damage_definition, 0xb0);

/* No player, object or team receives credit. */
extern s_damage_owner const *g_damage_owner_none;

/* Multiplies the factors of the damage table for both damage groups against both armor types. A pair that
   the table does not have counts as 1. */
real __fastcall damage_get_armor_multiplier(long group_a, long group_b, long armor_a, long armor_b);

/* Sets both maxima from the model, or zero without damage info. Each non-null argument overrides
   its maximum. A positive maximum starts full, otherwise empty. */
void __fastcall object_set_vitality_limits(
	long object_index, real *maximum_body_vitality, real *maximum_shield_vitality);

/* Initializes an unowned hit in the loaded section of the level (BSP) with no material.
   Sets scale, feedback_scale and damage_multiplier to one. distance_scale starts at zero. */
void __fastcall damage_event_initialize(s_damage_event *event, long definition_index);

/* Heals a damaged body completely, unless it is depleted, and returns whether it did. */
bool __fastcall object_heal(long object_index);

/* Starts charging the shield toward triple strength and returns true if the charge starts.
   Clears stun on success. Returns false if the shield is already above normal strength. */
bool __fastcall object_start_shield_overcharge(long object_index);

/* Follows the driver first, then credits a controlled unit or copies the stored owner. NONE gives an empty owner. */
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner);

/* Marks the shield depleted once, clears recent shield damage and marks the object's regions.
   Plays the effect if the object has a shield and damage settings. */
void __fastcall object_mark_shield_depleted(long object_index);

/* Marks body and shield depleted once. A distributed client receives the outcome from the host.
   Other machines destroy flagged regions with the given owner and request an outright kill
   for each seated biped in a dying vehicle. Protection against death can prevent the kill.
   Pass true for stage_selected if an earlier stage of this hit has set the selection flag.
   A stage can require that flag or be skipped when it is set. With notify_parent, the last rider's
   death can also trigger a vehicle's deferred death. */
void __stdcall object_mark_body_depleted(
	long object_index, s_damage_owner const *owner, bool notify_parent, bool stage_selected);

/* Depletes the body, destroys flagged regions, lets a biped spawn characters, notifies attached objects
   and requests deletion. */
void __stdcall damage_destroy_object(long object_index);

/* Marks the event as a blast and tests up to 64 targets, skipping ignore_object_index (NONE skips none).
   The separate event->ignored_object_index excludes an object from cover tests and hits passed to riders.
   Returns the last player unit tested, otherwise the first unit, the last object or NONE. Cover can block
   damage without changing that choice. Except on distributed clients the blast also hits breakable surfaces. */
long __stdcall damage_apply_in_radius(s_damage_event *event, long ignore_object_index);

/* Writes the global surface material for a model slot and returns material. A missing object or model
   gives g_surface_material_none. The caller supplies an in-range slot. */
short *__fastcall object_lookup_model_material(long object_index, long model_material_index, short *material);

/* Requests an outright kill with the default kill tag. Protection against death can prevent the kill.
   Does nothing if the body is already depleted or the tag is missing. The owner can be null.
   The game sets bit 11 for an unscored kill when a player changes teams.
   This function does not test the bit. Its effect is unknown. */
void __fastcall damage_apply_default_kill(
	long object_index, s_damage_owner const *owner, bool suppress_reaction, bool unscored, bool team_change_kill);

/* Records recent damage, applies impulses, scores deaths and triggers unit reactions.
   Passes the report to the network code, which decides whether to send it. */
void __fastcall damage_apply_aftermath(s_damage_report const *report, long object_index);

/* Applies a hit to an object and delivers a damage report for each object it visits.
   Direct hits start at the outermost carrier and pass the remaining damage down to the target.
   Blasts, explicit kills and hits passed to riders skip carriers.
   Node, region and material refer to the target and can be NONE. The impact normal is optional.
   The hit material selects the damage region. Without a hit material, the model supplies
   the default region. The supplied region index does not select the damage region.
   The hit updates the event and can consume its shot identifier. */
void __stdcall damage_apply_to_object(
	s_damage_event *event, long object_index, short node_index, short hit_region_index,
	short model_material_index, vector3f const *impact_normal);

/* Makes the objects of an object list, and the attached objects of their model variants, invulnerable or
   lets them take damage again. */
void __fastcall object_list_set_damage_enabled(long list_index, bool can_take_damage);

/* Applies a fraction of region vitality by name. Ignores NONE objects and missing or empty names. */
void __fastcall damage_apply_to_named_region(long object_index, long region_name, real damage);

/* Replays a host death with the default kill tag if present and the body is still alive. An existing
   death animation suppresses a new reaction. */
void __fastcall damage_force_object_death(long object_index);

/* Returns true if the first constraint matching the type and index within that type is broken.
   Returns false without a match. */
bool __fastcall damage_constraint_is_broken(long object_index, long constraint_type, long constraint_index);

/* Returns true if the first constraint matching the type and index within that type is loosened.
   The joined parts no longer act as a single rigid body. Returns false without a match. */
bool __fastcall damage_constraint_is_loosened(long object_index, long constraint_type, long constraint_index);

/* Clears the object's damage flags and the destroyed stages of restorable regions. Restores their model
   parts where specified. Leaves vitality, partial region damage and pending stages alone.
   Does nothing on a distributed client. */
void __fastcall object_restore_damage_state(long object_index);

/* Cancels the vehicle's deferred death if a living unit leaves and no biped remains.
   Raises the vehicle's body vitality to at least 0.25. Clears the damage levels and their timers
   only in damaged regions of the departing unit. */
void __fastcall damage_on_vehicle_exit(long object_index, long vehicle_index);

/* Replays a region stage reported by the host. The mode _damage_section_delay_effect (simulation_unit_events.h)
   plays only the effect during the delay. Other modes destroy the permutation. */
void __fastcall damage_apply_remote_permutation(
	long region_index, long object_index, long permutation_index, long mode);

/* Advances damage by one tick and returns true if the object should stay awake for more updates.
   Processes delayed stages, kill requests, recharge and damage decay. */
bool __fastcall object_advance_timers(long object_index);

/* Records which constraints break or loosen when the object has damage info.
   Each mask uses one bit per damage constraint. The object keeps these changes even without a physics component.
   Rebuilds physics if the object has a model and a physics component.
   Breaking a constraint can detach regions from the root. */
void __stdcall damage_apply_constraint_changes(long object_index, short break_mask, short loosen_mask);

/* Returns the address of the model's damage information, or zero for NONE or a missing model or block. */
long __fastcall object_get_damage_info(long object_index);

#endif
