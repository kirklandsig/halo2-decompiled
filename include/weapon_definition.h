/* A weapon tag describes how the weapon handles, fires, reloads, heats up and runs out of charge.
   Start at s_weapon_definition near the end of this file for the shared part of the tag.
   Its arrays lead to the records above it. A trigger selects a barrel, which selects the magazine
   that supplies its rounds or NONE. first_person_users.cpp extends the tag for the first-person view. */

#ifndef WEAPON_DEFINITION_H
#define WEAPON_DEFINITION_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "tag_links.h"

/* Flags of a magazine. */
enum
{
	k_magazine_discard_loaded = 1,
	k_magazine_chamber_after_shot = 2
};

/* How a trigger reads the pull. */
enum
{
	_trigger_behavior_automatic = 0,
	_trigger_behavior_once_per_pull = 1,
	_trigger_behavior_press_and_hold = 2,
	_trigger_behavior_charge = 3,
	_trigger_behavior_zoom_select = 4,
	_trigger_behavior_lock_on = 5
};

/* What a press or a hold does on a _trigger_behavior_press_and_hold trigger. Fire uses first_barrel_index
   for a press and second_barrel_index for a hold. Reversed swaps the two. */
enum
{
	_trigger_action_fire = 0,
	_trigger_action_charge = 1,
	_trigger_action_track = 2,
	_trigger_action_fire_reversed = 3
};

/* A full local charge runs the selected action when its timer reaches zero.
   Release without a delay clears the timer and runs the check that tick.
   The last constant is the trigger flag that lets a press block a hold. */
enum
{
	_charge_expired_detonate = 1,
	_charge_expired_fire = 2,
	k_trigger_press_blocks_hold = 1
};

/* The strikes in s_unit_melee_box. */
enum
{
	_melee_entry_first = 0,
	_melee_entry_second = 1,
	_melee_entry_third = 2,
	_melee_entry_lunge = 3,
	k_melee_entry_count = 4
};

/* The unit reads blocks_unit_zoom from the low bit of the third flag byte. */
enum
{
	k_weapon_blocks_unit_zoom_byte = 2,
	k_weapon_blocks_unit_zoom_byte_mask = 1
};

/* A barrel can fire locally from the controls alone or also send a shot event. */
enum
{
	_weapon_projectile_local = 1,
	_weapon_projectile_local_with_event = 2
};

// A character can have its own model and graph for the same weapon.
struct s_weapon_player_animation
{
	byte unknown00[4];
	long render_model_index;
	byte unknown08[4];
	long animation_graph_index;
};
CHECK_SIZE(s_weapon_player_animation, 0x10);
CHECK_OFFSET(s_weapon_player_animation, animation_graph_index, 0xc);

enum { k_weapon_aim_offset_count = 3 };

// A barrel controls the rate of fire, the rounds a shot costs and the projectiles it creates.
// A shot blends normal and alternate spread and damage using the other hand's firing timer.
// The alternate weight is 1 without a unit. With uses_dual_wield_spread it is 1 for two weapons and 0 otherwise.
// Zero alternate spread limits use normal limits. An actor's nonzero spread overrides the blend.
// A positive accumulator_scale multiplies this barrel's contribution to the heads-up display (HUD)
// cycle shared by both barrels.
// Above a nonzero firing_permutation_threshold, an active barrel requests the firing appearance.
// Below it, an inactive barrel requests the normal appearance.
// A positive shot_output_setting raises the model's shot_output to 1 at each accepted shot.
// A positive shot_pulse_setting does the same for shot_pulse, but pulses_on_chambering moves
// that pulse to the chambering animation. Each input then falls at its own rate.
struct s_weapon_barrel_definition
{
	union
	{
		long flags;
		byte flags_low;
		struct
		{
			dword tracks_aim_target : 1;
			dword randomizes_firing_effects : 1;
			dword allows_partial_shots : 1;
			dword uses_all_markers : 1;
			dword pulses_on_chambering : 1;
			dword no_spread_when_zoomed : 1;
			dword uses_marker_aim : 1;
			dword shares_random_direction : 1;
			dword aims_from_average : 1;
			dword waits_for_burst_end : 1;
			dword waits_for_recovery_end : 1;
			dword keeps_fire_request : 1;
			dword cycles_markers : 1;
			dword tracks_stored_target : 1;
			dword : 18;
		};
	};
	real initial_shots_per_second;
	real final_shots_per_second;
	byte unknown0c[8];
	real accumulator_scale;
	real firing_permutation_threshold;
	short minimum_burst;
	short maximum_burst;
	real recovery_time;
	real late_recovery_fraction;
	short magazine_index;
	short rounds_per_shot; // Each shot requests this many rounds, including extra shots in the same tick.
	short rounds_minimum; // Minimum loaded count even when partial shots are allowed.
	short tracer_interval;
	long muzzle_marker_name;  // Zero or NONE selects the default muzzle for this barrel.
	short projectile_mode;
	short firing_noise;
	byte unknown38[8];
	real damaged_deflection_minimum;
	real damaged_deflection_maximum;
	byte unknown48[8];
	real alternate_spread_rise;
	real alternate_spread_decay;
	real alternate_minimum_angle;
	real alternate_spread_minimum;
	real alternate_spread_maximum;
	real alternate_damage_scale;
	short spread_mode;
	short projectile_count;
	real projectile_spacing;
	real minimum_angle;
	real spread_minimum;
	real spread_maximum;
	real aim_offsets[k_weapon_aim_offset_count];  // These move the player's shot origin forward, left and up relative to the aim.
	byte damage_reporting_type;
	byte unknown89[0x90 - 0x89];
	long projectile_definition_index;
	byte unknown94[4];
	long area_damage_index;
	real shot_pulse_setting;
	real shot_output_setting;
	// Extra shots wait if the magazine covers one full shot but not all of them.
	// Each accepted attempt adds heat and requests battery drain once, even on battery failure.
	// drains_on_hit moves the drain to qualifying melee kills in campaign.
	// Only player-held weapons spend rounds or charge. Unlimited ammunition prevents battery drain.
	real heat_per_shot;
	real battery_cost_per_shot;
	byte unknownac[4];
	real kick_minimum;
	real kick_maximum;
	byte unknownb8[8];
	short kick_transition;
	byte unknownc2[2];
	real kick_rise;
	real kick_decay;
	real shot_output_decay;
	real shot_pulse_decay;
	real firing_level_rise;
	real firing_level_decay;
	real spread_rise;
	real spread_decay;
	long firing_effect_count;
	struct s_weapon_firing_effect *firing_effects;
};

CHECK_OFFSET(s_weapon_barrel_definition, accumulator_scale, 0x14);
CHECK_OFFSET(s_weapon_barrel_definition, firing_permutation_threshold, 0x18);
CHECK_OFFSET(s_weapon_barrel_definition, tracer_interval, 0x2e);
CHECK_OFFSET(s_weapon_barrel_definition, projectile_mode, 0x34);
CHECK_OFFSET(s_weapon_barrel_definition, firing_noise, 0x36);
CHECK_OFFSET(s_weapon_barrel_definition, damaged_deflection_minimum, 0x40);
CHECK_OFFSET(s_weapon_barrel_definition, damaged_deflection_maximum, 0x44);
CHECK_OFFSET(s_weapon_barrel_definition, alternate_spread_rise, 0x50);
CHECK_OFFSET(s_weapon_barrel_definition, alternate_spread_decay, 0x54);
CHECK_OFFSET(s_weapon_barrel_definition, alternate_minimum_angle, 0x58);
CHECK_OFFSET(s_weapon_barrel_definition, alternate_spread_minimum, 0x5c);
CHECK_OFFSET(s_weapon_barrel_definition, alternate_spread_maximum, 0x60);
CHECK_OFFSET(s_weapon_barrel_definition, alternate_damage_scale, 0x64);
CHECK_OFFSET(s_weapon_barrel_definition, spread_mode, 0x68);
CHECK_OFFSET(s_weapon_barrel_definition, projectile_count, 0x6a);
CHECK_OFFSET(s_weapon_barrel_definition, projectile_spacing, 0x6c);
CHECK_OFFSET(s_weapon_barrel_definition, minimum_angle, 0x70);
CHECK_OFFSET(s_weapon_barrel_definition, spread_minimum, 0x74);
CHECK_OFFSET(s_weapon_barrel_definition, spread_maximum, 0x78);
CHECK_OFFSET(s_weapon_barrel_definition, aim_offsets, 0x7c);
CHECK_OFFSET(s_weapon_barrel_definition, damage_reporting_type, 0x88);
CHECK_OFFSET(s_weapon_barrel_definition, projectile_definition_index, 0x90);
CHECK_OFFSET(s_weapon_barrel_definition, area_damage_index, 0x98);
CHECK_OFFSET(s_weapon_barrel_definition, shot_output_setting, 0xa0);
CHECK_OFFSET(s_weapon_barrel_definition, heat_per_shot, 0xa4);
CHECK_OFFSET(s_weapon_barrel_definition, kick_minimum, 0xb0);
CHECK_OFFSET(s_weapon_barrel_definition, kick_maximum, 0xb4);
CHECK_OFFSET(s_weapon_barrel_definition, kick_transition, 0xc0);
CHECK_OFFSET(s_weapon_barrel_definition, kick_rise, 0xc4);
CHECK_OFFSET(s_weapon_barrel_definition, kick_decay, 0xc8);
CHECK_OFFSET(s_weapon_barrel_definition, shot_output_decay, 0xcc);
CHECK_OFFSET(s_weapon_barrel_definition, shot_pulse_decay, 0xd0);
CHECK_OFFSET(s_weapon_barrel_definition, firing_level_rise, 0xd4);
CHECK_OFFSET(s_weapon_barrel_definition, firing_level_decay, 0xd8);
CHECK_OFFSET(s_weapon_barrel_definition, spread_rise, 0xdc);
CHECK_OFFSET(s_weapon_barrel_definition, spread_decay, 0xe0);
CHECK_OFFSET(s_weapon_barrel_definition, firing_effects, 0xe8);
CHECK_SIZE(s_weapon_barrel_definition, 0xec);

/* The low bit of the barrel flags lets the projectile track an aim target. */
enum { k_barrel_track_aim = 1 };

/* How much a magazine holds and how it refills. A new weapon loads as many of initial_rounds as fit.
   The remaining rounds go into reserve up to its capacity. */
struct s_weapon_magazine_definition
{
	byte flags;
	byte unknown01[0x4 - 0x1];
	short recharge_rounds_per_second;
	short initial_rounds;
	short pickup_check;  /* the empty weapon test checks this magazine if positive */
	short rounds_loaded_maximum;
	short rounds_unloaded_maximum;  /* reserve capacity, separate from loaded rounds */
	byte unknown0e[0x14 - 0xe];
	short rounds_reloaded;  /* maximum transfer at a load event */
	byte unknown16[0x18 - 0x16];
	real chambering_time;  /* seconds */
	byte unknown1c[0x38 - 0x1c];
	long reloading_effect;
	byte unknown3c[0x48 - 0x3c];
	long chambering_effect_index;
	byte unknown4c[0x54 - 0x4c];
	long conversion_count;
	struct s_ammo_conversion_entry *conversions;  /* other pickup definitions that supply this magazine */
};
CHECK_OFFSET(s_weapon_magazine_definition, recharge_rounds_per_second, 0x4);
CHECK_OFFSET(s_weapon_magazine_definition, initial_rounds, 0x6);
CHECK_OFFSET(s_weapon_magazine_definition, pickup_check, 8);
CHECK_OFFSET(s_weapon_magazine_definition, rounds_loaded_maximum, 0xa);
CHECK_OFFSET(s_weapon_magazine_definition, rounds_unloaded_maximum, 0xc);
CHECK_SIZE(s_weapon_magazine_definition, 0x5c);

/* One trigger in the weapon tag. Times are in seconds. A barrel index of NONE selects no barrel.
   A zoom-select trigger uses the first barrel without zoom and the second while zoomed. */
struct s_weapon_trigger_definition
{
	byte flags;
	byte unknown01[3];
	short input_index;  /* primary, secondary or third input */
	short behavior;  /* _trigger_behavior_* */
	short first_barrel_index;  /* Automatic and once-per-pull triggers use this barrel. */
	short second_barrel_index; /* A charged shot requests this barrel only without a release delay. */
	short replication_mode;  /* 1 sends a fire request only if the first barrel uses _weapon_projectile_local.
	                           2 reports whether the trigger is charging or fully charged. */
	byte unknown0e[2];
	real hold_detection_time;
	real hold_pull_threshold;  /* A hold requires this rise as a fraction of full pull, or a pull of at least 250/255. */
	short hold_action;
	short press_action;
	real charge_build_time;  /* time to full charge */
	real charged_hold_time;  /* This sets the initial time at full charge before the expiration check. */
	short charge_expired_action;
	byte unknown26[0x28 - 0x26];
	real charge_output_scale;  /* model scale during buildup, blending toward 1 at full charge */
	real release_time;  /* positive values start timed release. The trigger stays there even at zero ticks */
	byte unknown30[0x34 - 0x30];
	long effect_tag_index;  /* effect started when charging begins */
	byte unknown38[0x40 - 0x38];
};
CHECK_OFFSET(s_weapon_trigger_definition, input_index, 0x4);
CHECK_OFFSET(s_weapon_trigger_definition, first_barrel_index, 0x8);
CHECK_OFFSET(s_weapon_trigger_definition, second_barrel_index, 0xa);
CHECK_OFFSET(s_weapon_trigger_definition, replication_mode, 0xc);
CHECK_OFFSET(s_weapon_trigger_definition, hold_action, 0x18);
CHECK_OFFSET(s_weapon_trigger_definition, press_action, 0x1a);
CHECK_OFFSET(s_weapon_trigger_definition, charge_expired_action, 0x24);
CHECK_OFFSET(s_weapon_trigger_definition, charge_output_scale, 0x28);
CHECK_SIZE(s_weapon_trigger_definition, 0x40);

/* One strike of the weapon: the damage to the target and the response for the striker. */
struct s_unit_melee_entry
{
	s_tag_reference damage;
	s_tag_reference response;
};
CHECK_SIZE(s_unit_melee_entry, 0x10);

/* The volume a melee attack reaches and its strikes, one entry for each _melee_entry_*. */
struct s_unit_melee_box
{
	real width;
	real height;
	real depth;
	s_unit_melee_entry entries[k_melee_entry_count];
	byte damage_reporting_type;
};
CHECK_OFFSET(s_unit_melee_box, damage_reporting_type, 0x4c);

/* All copies of a weapon share this tag. The weapon object keeps the current heat, charge and rounds.
   The first 0x12c bytes are s_item_definition. This view reads only the low byte of the object type.
   s_first_person_weapon_definition in first_person_users.cpp continues through the view offset. */
struct s_weapon_definition
{
	byte object_type;
	byte unknown001[0x38 - 1];
	long model_index;
	byte unknown03c[0x12c - 0x3c];
	union
	{
		dword flags;
		byte flag_bytes[sizeof(dword)];
		struct
		{
			dword : 3;
			dword cannot_be_stowed : 1;
			dword exempt_from_weapon_limit : 1;
			dword : 1;
			dword prevents_grenade_throwing : 1;
			dword : 2;
			dword blocks_melee : 1;
			dword detonates_when_loose : 1;
			dword stops_when_depleted : 1;
			dword : 3;
			dword override_melee_damage : 1;
			dword blocks_unit_zoom : 1;
			dword holds_firing_animation : 1;
			dword prevents_sprinting : 1;
			dword blocks_fire_while_boosting : 1;
			dword prevents_driver_seat : 1;
			dword prevents_gunner_seat : 1;
			dword can_dual_wield : 1;
			dword is_offhand_only : 1;
			dword is_melee_weapon : 1;
			dword blocks_on_parent_death : 1;
			dword drains_on_hit : 1;
			dword uses_dual_wield_spread : 1;
			dword has_alternate_melee_input : 1;
			dword exclude_players : 1;
			dword : 2;
		};
	};
	byte unknown130[0x138 - 0x130];
	real draw_delay;  /* This delays the battery-ready display in seconds. The draw animation times firing separately. */
	byte unknown13c[0x144 - 0x13c];
	long draw_effect;
	byte unknown148[0x150 - 0x148];
	real overheat_recovery_threshold;  /* cool below this heat to recover */
	real overheat_threshold;
	real detonation_heat_threshold;
	real detonation_probability;  /* chance per attempt above detonation_heat_threshold */
	real cooling_rate;  /* base heat loss per second. Charged output pauses cooling */
	real heat_output_scale;  /* heat contribution to the model function */
	real overheated_cooling_rate;  /* positive values replace cooling_rate while overheated */
	byte unknown16c[0x170 - 0x16c];
	long overheat_effect;
	byte unknown174[0x180 - 0x174];
	long detonation_effect;
	byte unknown184[0x190 - 0x184];
	long melee_damage_index;
	byte unknown194[0x198 - 0x194];
	long melee_self_damage_index;
	byte unknown19c[0x1b0 - 0x19c];
	union
	{
		s_unit_melee_box melee;
		struct
		{
			byte unknown1b0[0x1fe - 0x1b0];
			short zoom_level_count;
		};
	};
	real zoom_magnification_minimum;
	real zoom_magnification_maximum;
	byte unknown208[0x238 - 0x208];
	real combat_strength;  /* added to the wielder's strength when AI compares threats */
	byte unknown23c[0x248 - 0x23c];
	long switch_on_effect;
	byte unknown24c[4];
	long switch_off_effect;
	real battery_cooling_penalty;  /* positive fraction of cooling lost at full depletion */
	real battery_delay_scale;  /* positive values slow repeat fire as the battery drains */
	real battery_failure_threshold;  /* depletion above which shots can fail (0 < threshold < 1) */
	real battery_failure_probability;  /* failure chance at full depletion */
	byte unknown264[4];
	long ammunition_pickup_sound;
	byte unknown26c[0x270 - 0x26c];
	long zoom_in_sound;
	byte unknown274[0x278 - 0x274];
	long zoom_out_sound;
	real camouflage_weakening;
	real camouflage_limit;  /* This caps the player's camouflage fade rate per second while ready. Zero means 0.25. */
	long hand_marker_name;
	long animation_weapon_class;
	long animation_weapon_type;
	short objective_type;  /* zero for ordinary weapons, see weapon_get_special_kind */
	/* 1 allows staged reloads, 2 blends the ammo display during a reload, 3 follows the second barrel's
	   firing animation with the overheated animation. The heat threshold still determines whether the
	   weapon overheats. The _weapon_style_* values are in weapons.h. */
	short weapon_behavior_style;
	short tracking_mode;  /* nonzero counts a fully charged trigger as tracking */
	byte unknown296[0x2a8 - 0x296];
	long player_animation_count;
	s_weapon_player_animation *player_animations;  /* indexed by character representation */
	byte unknown2b0[4];
	long hud_layout_index;
	s_tag_array preload_list;
	long magazine_count;
	s_weapon_magazine_definition *magazines;
	long trigger_count;
	s_weapon_trigger_definition *triggers;
	long barrel_count;
	s_weapon_barrel_definition *barrels;
	real switch_on_rate;  /* change in switch value per second */
	real switch_off_rate;  /* change in switch value per second */
	real movement_sway_acceleration;
	real movement_sway_speed;
	real look_sway_acceleration;
	real look_sway_speed;
	byte unknown2f0[4];
	long deployed_definition_index;
	byte unknown2f8[0x2fc - 0x2f8];
	long depletion_effect;
	byte unknown300[4];
	long depleted_definition_index;  /* replacement tag on depletion, or NONE */
};
CHECK_OFFSET(s_weapon_definition, flags, 0x12c);
CHECK_OFFSET(s_weapon_definition, draw_delay, 0x138);
CHECK_OFFSET(s_weapon_definition, draw_effect, 0x144);
CHECK_OFFSET(s_weapon_definition, overheat_recovery_threshold, 0x150);
CHECK_OFFSET(s_weapon_definition, overheat_threshold, 0x154);
CHECK_OFFSET(s_weapon_definition, detonation_heat_threshold, 0x158);
CHECK_OFFSET(s_weapon_definition, detonation_probability, 0x15c);
CHECK_OFFSET(s_weapon_definition, cooling_rate, 0x160);
CHECK_OFFSET(s_weapon_definition, heat_output_scale, 0x164);
CHECK_OFFSET(s_weapon_definition, overheated_cooling_rate, 0x168);
CHECK_OFFSET(s_weapon_definition, overheat_effect, 0x170);
CHECK_OFFSET(s_weapon_definition, detonation_effect, 0x180);
CHECK_OFFSET(s_weapon_definition, melee_damage_index, 0x190);
CHECK_OFFSET(s_weapon_definition, melee_self_damage_index, 0x198);
CHECK_OFFSET(s_weapon_definition, melee, 0x1b0);
CHECK_OFFSET(s_weapon_definition, zoom_level_count, 0x1fe);
CHECK_OFFSET(s_weapon_definition, combat_strength, 0x238);
CHECK_OFFSET(s_weapon_definition, switch_on_effect, 0x248);
CHECK_OFFSET(s_weapon_definition, switch_off_effect, 0x250);
CHECK_OFFSET(s_weapon_definition, battery_cooling_penalty, 0x254);
CHECK_OFFSET(s_weapon_definition, battery_delay_scale, 0x258);
CHECK_OFFSET(s_weapon_definition, battery_failure_threshold, 0x25c);
CHECK_OFFSET(s_weapon_definition, battery_failure_probability, 0x260);
CHECK_OFFSET(s_weapon_definition, ammunition_pickup_sound, 0x268);
CHECK_OFFSET(s_weapon_definition, zoom_in_sound, 0x270);
CHECK_OFFSET(s_weapon_definition, zoom_out_sound, 0x278);
CHECK_OFFSET(s_weapon_definition, camouflage_weakening, 0x27c);
CHECK_OFFSET(s_weapon_definition, camouflage_limit, 0x280);
CHECK_OFFSET(s_weapon_definition, hand_marker_name, 0x284);
CHECK_OFFSET(s_weapon_definition, animation_weapon_class, 0x288);
CHECK_OFFSET(s_weapon_definition, animation_weapon_type, 0x28c);
CHECK_OFFSET(s_weapon_definition, objective_type, 0x290);
CHECK_OFFSET(s_weapon_definition, weapon_behavior_style, 0x292);
CHECK_OFFSET(s_weapon_definition, hud_layout_index, 0x2b4);
CHECK_OFFSET(s_weapon_definition, magazine_count, 0x2c0);
CHECK_OFFSET(s_weapon_definition, triggers, 0x2cc);
CHECK_OFFSET(s_weapon_definition, barrels, 0x2d4);
CHECK_OFFSET(s_weapon_definition, switch_on_rate, 0x2d8);
CHECK_OFFSET(s_weapon_definition, switch_off_rate, 0x2dc);
CHECK_OFFSET(s_weapon_definition, deployed_definition_index, 0x2f4);
CHECK_OFFSET(s_weapon_definition, depleted_definition_index, 0x304);
CHECK_SIZE(s_weapon_definition, 0x308);

#endif
