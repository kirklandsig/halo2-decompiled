/* Defines the damage rules and the calls that apply hits, blasts and falls to objects.
   Start with damage_apply_to_object for a hit or damage_apply_in_radius for a blast.
   s_damage_definition holds the settings for one kind of damage (its tag).
   damage_event.h describes the incoming hit. damage_report.h describes the result for each
   object. The calls below also handle shields, body vitality, riders and breakable parts.
   In distributed play the host decides damage. Clients play local effects and apply the
   host's reports. object_advance_timers handles recharge and delayed damage each tick. */

#ifndef DAMAGE_H
#define DAMAGE_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "camera_damage_settings.h"

/* Selects the player's shield option and handicap in game_engine_get_maximum_shield. */
enum { k_player_shield_limit_selector = 2 };

/* The shield-recharging hint checks this bit in the object's vitality flags. */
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
	k_damage_from_attached_projectile = 0x1000, /* Direct damage by an exploding projectile to the object it is attached to. */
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

/* Some of the damage kinds in the low six bits of a report (k_damage_reporting_mask). Projectile and weapon
   tags supply the kind. Melee defaults to ordinary melee unless the weapon overrides it.
   Codes 0x17, 0x18 and 0x1a count as melee for medals but use statistics categories 25, 26 and 27.
   The source does not tell which weapons they are.
   A death in a blocked teleporter shares category zero. It has an event of its own, so the general death
   announcement stays silent. */
enum e_damage_reporting_kind
{
	_damage_fatal_fall = 1,  /* a fall to the death or a kill volume */
	_damage_collision = 2,
	_damage_melee_ordinary = 3,
	_damage_item_detonation = 4,  /* the blast of an item, or of a grenade that a hit on a lethal region sets off */
	_damage_sniper_medal_first = 0xd,
	_damage_sniper_medal_second = 0xe,
	_damage_melee_battery_drain = 0x14,  /* A kill can drain the attacking weapon's battery. */
	_damage_nonsticky_grenade = 0x15,
	_damage_sticky = 0x16,
	_damage_melee_17 = 0x17,
	_damage_melee_18 = 0x18,
	_damage_bomb_blast = 0x19,  /* the blast of the Assault bomb. It skips the general no-attacker announcement. */
	_damage_melee_1a = 0x1a,
	/* A striking vehicle reports _damage_collision unless its model supplies a nonzero collision_category
	   (impact_damage_events.cpp). In the game's maps each of these kinds goes with one vehicle and the guns on it. The
	   names give the physics type of that vehicle (e_vehicle_physics_type in vehicle_tag_definition.h). No model in the
	   maps names 31 or 32. */
	_damage_flying_vehicle = 29,
	_damage_skating_vehicle_30 = 30,
	_damage_vehicle_31 = 31,
	_damage_vehicle_32 = 32,
	_damage_skating_vehicle_33 = 33,
	_damage_wheeled_vehicle = 35,
	_damage_skating_vehicle_37 = 37,
	_damage_differential_drive_vehicle = 38,
	_damage_blocked_teleporter = 0x29
};

/* s_damage_definition::area_flags: how a blast works */
enum
{
	k_area_preserve_scale = 0x1, /* the damage does not fall with distance */
	k_area_players_only = 0x2
};

/* s_damage_definition::hit_rules: whom a hit can hurt and what stops it */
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
	k_hit_rule_skip_direct_rider_multiplier = 0x2000,
	k_hit_rule_exclude_campaign_players = 0x8000
};

/* s_damage_definition::side_effect: what a hit does besides its damage */
enum
{
	_damage_side_effect_kill_from_behind = 2,
	_damage_side_effect_drain_shield = 3
};

/* The categories of damage (s_damage_definition::category) that some code tests. Each is named for what it decides,
   since nothing here tells what the damage itself is. An incident is a kill of an ally that counts toward the end
   of the alliance. Categories 3, 4 and 9 cause one only outside combat, and all three choose the same death cry. */
enum
{
	/* Body and shield hits of this category use capacities without the difficulty factor.
	   Campaign enemy damage still scales. */
	_damage_category_ignore_capacity_difficulty = 1,
	_damage_category_single_incident_outside_combat = 3, /* counts once */
	_damage_category_triple_incident_outside_combat = 4, /* counts three times, as category 9 does */
	_damage_category_surprise_death_cry = 6, /* low alert or, without an actor, lingering body damage
	                                            at most 0.2 above recent body damage */
	_damage_category_special_death_cry = 7, /* the same cry as _special_death_cry_bit in the damage tag */
	_damage_category_driver_credit = 9 /* credits the attacking vehicle's driver, never its gunner */
};

/* The highest damage_level, and the two parts of pending where code reads the word as a whole */
enum
{
	k_full_damage_level = 255,
	k_pending_stage_mask = 7,
	k_pending_ticks_shift = 3,
	k_pending_ticks_mask = 0xfff8
};

/* Stores the state of one damage region of an object (8 bytes, from the region damage block).
   A damage region takes damage in stages. A stage can change the visible version (permutation)
   of a model region. The two regions have separate indices.
   A model variant can attach other objects (variant children) at named points (markers).
   damage_level goes from 0 to 255 on the way to the next stage.
   pending holds a delayed stage and the ticks until it comes.
   A set bit in spent_stages rules out another attempt. Ordinary damage spends a stage
   it skips unless riders alone postpone it. Forced destruction leaves skipped stages available. */
struct s_object_region_state
{
	word spent_stages; /* bit i corresponds to stages[i] in s_damage_info_region */
	byte damage_level;
	byte unknown03;
	union
	{
		word pending;
		struct
		{
			word pending_stage_index : 3;
			word pending_ticks : 13;
		};
	};
	short damage_level_ticks; /* ticks before partial damage can decay, paused on body depletion.
	                             A zero decay rate leaves the damage in place. */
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
	long delayed_death_damage_index; /* applied to a unit when its death timer runs out */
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
   and the original bool or byte access to damage_kind. */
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
	real direct_multiplier; /* Scales the damage left by the vehicle when the rider is hit directly. */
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

/* Holds the settings of one kind of damage (its tag): the blast, the hit, the feedback to the
   player and the impact sound. stun_increment, maximum_stun and stun_time slow a player's walk,
   turn and jump in multiplayer. They are not the shield or body stun that delays recharge.
   Blast distances use world units and angles use radians. A positive player_radius can extend
   the search. The feedback scale for player rumble, camera kick and shake falls to zero
   at that radius. The screen flash uses the damage scale. After range and cover tests,
   a distributed client uses full scales for local players, even beyond player_radius.
   Each search target gets its own event copy, which attached objects can share.
   For creature-only damage, the single-creature rule rejects a hit if k_damage_creature_hit
   is set, even if the copy inherited the bit from the original event. */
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
	/* Inside this radius the body can receive the full hit plus any shield overflow.
	   An overcharging shield still blocks both when the hit goes through the shield. */
	real shield_bypass_radius;
	long response_count;
	s_damage_screen_response *responses; /* rumble uses the first match for the shield state */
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

/* Requests a charge toward triple strength. Returns true at or below normal shield strength,
   even if already charging. On success, clears shield stun and raises an empty shield to 0.01.
   Charging needs damage settings, an undepleted body and a positive shield maximum. */
bool __fastcall object_start_shield_overcharge(long object_index);

/* Writes who gets credit for the damage. A unit with a driver uses the driver's owner.
   Without a driver, a player- or actor-controlled unit gets credit itself. Other objects
   use their stored owner. NONE gives an empty owner. */
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner);

/* Marks the shield depleted once, clears recent shield damage and requests the depleted
   appearance for each model region. A region can fall back to an unflagged appearance
   or stay unchanged. The effect needs damage settings and a positive shield maximum. */
void __fastcall object_mark_shield_depleted(long object_index);

/* Marks body and shield depleted once. Distributed clients leave the following work to the host.
   Destroys flagged regions with the given owner and requests an outright kill for each biped
   seated directly in a dying vehicle. Protection against death can prevent the kill.
   Pass true for stage_selected if an earlier stage of this hit set the selection flag.
   Stages can require or exclude that flag. With notify_parent, the parent's deferred death
   is scheduled if no other seated unit remains. This search includes riders on units
   attached by the model variant. The dying child need not be seated. */
void __stdcall object_mark_body_depleted(
	long object_index, s_damage_owner const *owner, bool notify_parent, bool stage_selected);

/* Marks the body depleted, destroys flagged regions and requests deletion.
   Marking depletion leaves vitality unchanged, but a region stage can zero it.
   A biped can spawn characters. Attached objects pass the notice down until one handles it. */
void __stdcall damage_destroy_object(long object_index);

/* Applies a blast to the objects around the event's position. Marks the event as a blast and searches
   for up to 64 objects. ignore_object_index skips a list entry (NONE skips none). Hits can still reach it
   through attachments or seats.
   event->ignored_object_index excludes an object from cover tests and hits passed to riders.
   Returns the last unit with a player after its test, otherwise the first unit tested,
   the last object tested or NONE. Cover does not affect the choice.
   Except on distributed clients, the blast can also damage breakable surfaces.
   The surface search requires breaking to be enabled and at least one nonzero damage bound. */
long __stdcall damage_apply_in_radius(s_damage_event *event, long ignore_object_index);

/* Writes the global surface material for a model slot and returns material. A missing object or model
   gives g_surface_material_none. The caller supplies an in-range slot. */
short *__fastcall object_lookup_model_material(long object_index, long model_material_index, short *material);

/* Requests an outright kill with the default kill tag. Protection against death can prevent the kill.
   Does nothing if the body is already depleted or the tag is missing. The owner can be null.
   The game passes team_change_kill for an unscored kill when a player changes teams. It only sets
   k_damage_team_change_kill, whose effect is unknown. */
void __fastcall damage_apply_default_kill(
	long object_index, s_damage_owner const *owner, bool suppress_reaction, bool unscored, bool team_change_kill);

/* Records recent damage, applies impulses and triggers unit reactions. Scores eligible unit
   deaths except on distributed clients. Scoring needs a score table and a body depletion
   report without the unscored flag. The network code decides whether to send the report. */
void __fastcall damage_apply_aftermath(s_damage_report const *report, long object_index);

/* Applies a hit and reports it for each object visited. Each carrier passes the remaining
   damage down to the target, starting with the outermost carrier. The blast, outright kill
   and passed-to-rider flags skip carriers. Even a single melee hit can carry the blast flag.
   Target node, region and material can be NONE. The impact normal is optional.
   Carriers reuse the node for reactions. The material or model default selects the damage
   region regardless of the supplied region index. The hit can update the event's material and
   remaining vitality and consume its shot identifier. */
void __stdcall damage_apply_to_object(
	s_damage_event *event, long object_index, short node_index, short hit_region_index,
	short model_material_index, vector3f const *impact_normal);

/* Enables or disables ordinary body and shield damage for listed objects and their immediate
   model variant children. Outright kills and region hits through markers can bypass protection. */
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
   Returns false without a match. Other constraints can still hold the parts rigidly together. */
bool __fastcall damage_constraint_is_loosened(long object_index, long constraint_type, long constraint_index);

/* Clears the object's damage flags and makes spent stages available again in restorable regions. Requests
   the default appearance for specified parts. A part stays as it is without a matching
   permutation. Leaves vitality, partial damage and pending stages alone.
   Does nothing on a distributed client. */
void __fastcall object_restore_damage_state(long object_index);

/* Lets a vehicle recover once a unit has left it and no biped remains inside. Cancels deferred vehicle
   death, raises vehicle vitality to at least 0.25 and clears partial damage and its timers in the departing
   unit's damaged regions. All three require the unit's body to be undepleted and the rider search to find
   no biped, seated or otherwise.
   The search climbs while the vehicle is a variant child of another unit. It checks that
   root unit's children and the riders of its variant children. A death already requested still takes effect. */
void __fastcall damage_on_vehicle_exit(long unit_index, long vehicle_index);

/* Replays a damage stage reported by the host. _damage_section_delay_effect (simulation_unit_events.h)
   plays only the warning effect during the delay. _damage_section_destroy runs the stage's
   actions, which can include a change in appearance. */
void __fastcall damage_apply_remote_stage(
	long region_index, long object_index, long stage_index, long mode);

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
