/* The tag of a weapon, its record in the map, which all copies of the weapon share. It describes how the weapon
   handles, fires, reloads, heats up and runs out of charge.
   Start at s_weapon_definition near the end of this file. Its arrays lead to the records above it. A trigger
   selects a barrel, and the barrel selects the magazine that supplies its rounds, or NONE.
   This view covers the first 0x308 bytes. At 0x308 s_first_person_weapon_definition in first_person_users.cpp
   adds first_person_offset. For the starting rounds of a single weapon see s_scenario_weapon_view in weapons.cpp. */

#ifndef WEAPON_DEFINITION_H
#define WEAPON_DEFINITION_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "tag_links.h"

/* Flags of a magazine. */
enum
{
	k_magazine_discard_loaded = 1,  /* a reload throws away the rounds that are still loaded */
	k_magazine_chamber_after_shot = 2  /* wait to chamber if rounds remain after firing */
};

/* How a trigger reads the pull. An automatic trigger requests shots while held if its barrel can fire.
   A once-per-pull trigger rearms when released or when trigger input is blocked.
   An early local release requests the first barrel. A full local charge requests the second on release
   only if there is no release delay. Replicated charges end without either request.
   A player's lock-on trigger requests the first barrel without a recent target or on release while locking on.
   Release with a lock requests the second barrel. Release after losing the target cancels the shot.
   Without a player, an idle lock-on trigger requests the second barrel at once. */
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

/* What a fully charged local trigger does at zero on its timer (charge_expired_action). Any other value does nothing.
   A trigger released without a delay clears the timer, so this runs on that tick too. */
enum
{
	_charge_expired_detonate = 1,
	_charge_expired_fire = 2
};

/* A flag of a trigger. After a press the same pull no longer counts as a hold. */
enum { k_trigger_press_blocks_hold = 1 };

/* The strikes in s_unit_melee_box. */
enum
{
	_melee_entry_first = 0,
	_melee_entry_second = 1,
	_melee_entry_third = 2,
	_melee_entry_lunge = 3,
	k_melee_entry_count = 4
};

/* Where the unit reads blocks_unit_zoom: the index in flag_bytes and the mask of the bit in that byte. */
enum
{
	k_weapon_blocks_unit_zoom_byte = 2,
	k_weapon_blocks_unit_zoom_byte_mask = 1
};

/* How the projectiles of a barrel reach other machines in distributed play (projectile_mode). With these two values
   each machine creates its own, from the player's controls alone or also from a shot event. With any other value
   the host creates them and sends them out. */
enum
{
	_weapon_projectile_local = 1,
	_weapon_projectile_local_with_event = 2
};

// The model of the weapon and the graph (tag) of its animations in the first-person view of one kind of character.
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

/* A spread_mode of a barrel. It turns projectiles in steps of projectile_spacing. An even projectile count
   shifts the offsets by half a step. Some offsets repeat. */
enum { _weapon_spread_fan = 1 };

// One barrel of a weapon. It controls the rate of fire, the rounds a shot costs and the projectiles a shot creates.
// The spread, a random angle between the aim and the shot, and the damage have a normal and an alternate setting for
// a weapon in each hand. A shot blends the two. The alternate one weighs most just after the other hand fires, and
// unit_weapon_get_barrel_blend gives its weight, which is 1 without a unit. With uses_dual_wield_spread the
// weight is 1 while two weapons are held and 0 otherwise. An alternate spread limit of zero stands for the
// normal limit. A nonzero spread from the computer-controlled character that fires replaces the blend.
struct s_weapon_barrel_definition
{
	union
	{
		long flags;
		byte flags_low;
		struct
		{
			dword tracks_aim_target : 1;  /* lets projectiles track an eligible player aim target */
			dword randomizes_firing_effects : 1;  /* the next entry of firing_effects is drawn by lot */
			dword allows_partial_shots : 1;  /* fires with fewer loaded rounds than rounds_per_shot */
			/* The shot considers up to 64 muzzle markers, named positions on the model. It tries each one,
			   or one in turn with cycles_markers. An AI character can skip a muzzle. */
			dword considers_all_markers : 1;
			dword pulses_on_chambering : 1;  /* shot_pulse rises with the chambering animation and not with the shot */
			dword no_random_spread_when_zoomed : 1;  /* projectile_spacing still applies */
			dword uses_marker_aim : 1;  /* the shot goes where the muzzle points and not where the unit aims */
			dword shares_random_direction : 1;  /* the projectiles of a muzzle all take the random turn of the first */
			dword aims_from_average : 1;  /* an AI character aims from the average place of the muzzles */
			dword waits_for_burst_end : 1;  /* this and the next hold the barrel back while the other one is busy */
			dword waits_for_recovery_end : 1;
			dword keeps_fire_request : 1;  /* a request made in late recovery outlasts the recovery */
			dword cycles_markers : 1;
			/* Uses the stored target as a player fallback and limits AI targets to vehicles and seated bipeds */
			dword tracks_stored_target : 1;
			dword : 18;
		};
	};
	/* The rate goes from the first to the second as the barrel's firing level goes from 0 to 1. The level rises while
	   the barrel is firing and falls while it is not. */
	real initial_shots_per_second;
	real final_shots_per_second;
	byte unknown0c[8];
	/* A positive value scales how fast this barrel moves barrel_cycle on, an input of the heads-up display that both
	   barrels share (s_weapon_firing_view in weapons.h). */
	real barrel_cycle_scale;
	/* The model takes its firing appearance when an active barrel's firing level rises above this, and its normal one
	   when an inactive barrel's falls below. Zero turns this off. */
	real firing_permutation_threshold;
	short minimum_burst;  /* Shots between two recoveries. Zero sets no limit. */
	short maximum_burst;
	real recovery_time;  /* seconds after a burst in which the barrel cannot fire */
	real late_recovery_fraction;  /* last share of that time (0 to 1), when a trigger can already request a shot */
	short magazine_index;
	/* A barrel that fires more than once per tick requests as many again for each extra shot. If the magazine covers
	   one full shot but not all of them, the extra shots wait. */
	short rounds_per_shot;
	short rounds_minimum;  /* fewest loaded rounds with which the barrel fires, also with allows_partial_shots */
	short tracer_interval;  /* projectiles between tracers above zero firing level. At zero all are tracers. */
	long muzzle_marker_name;  /* zero or NONE selects the default muzzle for this barrel */
	short projectile_mode;  /* _weapon_projectile_* */
	/* Loudness of a shot for the AI, zero for none. ai_weapon_noise.h tells how far 1 to 4 carry. 2 also counts as a
	   loud shot (_weapon_noise_loud in object_lifecycle.cpp). */
	short firing_noise;
	byte unknown38[8];
	/* A damaged muzzle turns the shot aside by a random angle between these two. They are in degrees. All other angles
	   of this record are in radians. */
	real damaged_deflection_minimum;
	real damaged_deflection_maximum;
	byte unknown48[8];
	/* The alternate setting. Each field has a normal one of the same name below, except that the damage normally has a
	   scale of 1. */
	real alternate_spread_rise;
	real alternate_spread_decay;
	real alternate_minimum_angle;
	real alternate_spread_minimum;
	real alternate_spread_maximum;
	real alternate_damage_scale;
	short spread_mode;  /* _weapon_spread_fan, or any other value for no fan */
	short projectile_count;  /* for one shot of one muzzle */
	real projectile_spacing;  /* radians per step of the fan offset */
	/* The random turn ranges from the blended minimum angle to the spread. Zoom can suppress it, and projectiles
	   can share one turn. The spread goes from its minimum to its maximum as the barrel fires. */
	real minimum_angle;
	real spread_minimum;
	real spread_maximum;
	/* World units by which the start of a player's shot moves forward, left and up, as seen along the aim. */
	real aim_offsets[k_weapon_aim_offset_count];
	byte damage_reporting_type;  /* one of the _damage_ names in damage.h, for the damage of area_damage_index */
	byte unknown89[0x90 - 0x89];
	long projectile_definition_index;
	byte unknown94[4];
	long area_damage_index;
	/* Positive values raise shot_pulse and shot_output, two inputs of the model, to 1 at each accepted shot. Each then
	   falls at its own rate. pulses_on_chambering moves the pulse to the chambering animation. */
	real shot_pulse_setting;
	real shot_output_setting;
	/* What each accepted attempt adds to the heat and takes from the battery, once even if the battery fails.
	   With drains_on_kill in the weapon's flags, certain melee kills in campaign use the battery and shots do not.
	   Only player-held weapons spend rounds or charge. Unlimited ammunition prevents battery drain. */
	real heat_per_shot;
	real battery_cost_per_shot;
	byte unknownac[4];
	/* Radians of pitch added once per accepted attempt to a local player's view. The kick goes from the first
	   to the second as the
	   barrel fires, along the curve that kick_transition selects. */
	real kick_minimum;
	real kick_maximum;
	byte unknownb8[8];
	short kick_transition;  /* _transition_curve_* in curve_tables.h */
	byte unknownc2[2];
	/* Changes per second of the values from 0 to 1 that a barrel keeps, such as its firing level. Those with a rise
	   grow while it fires and decay while it does not. Kick stops decaying when spread reaches zero.
	   shot_output and shot_pulse decay all the time. */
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

CHECK_OFFSET(s_weapon_barrel_definition, barrel_cycle_scale, 0x14);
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

/* The mask of tracks_aim_target in the barrel's flags. */
enum { k_barrel_track_aim = 1 };

/* How much a magazine holds and how it refills. A new weapon loads as many of initial_rounds as fit.
   The remaining rounds go into reserve up to its capacity. */
struct s_weapon_magazine_definition
{
	byte flags;  /* k_magazine_discard_loaded and k_magazine_chamber_after_shot */
	byte unknown01[0x4 - 0x1];
	short recharge_rounds_per_second;
	short initial_rounds;
	short pickup_check;  /* positive if unit_get_weapon_pickup_options looks here to see whether the weapon is empty */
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
	byte flags;  /* k_trigger_press_blocks_hold */
	byte unknown01[3];
	short input_index;  /* the button that works it: 0 primary, 1 secondary, 2 third (_weapon_input_ in weapons.cpp) */
	short behavior;  /* _trigger_behavior_* */
	short first_barrel_index;  /* Automatic and once-per-pull triggers use this barrel. */
	short second_barrel_index; /* A charged shot requests this barrel only without a release delay. */
	short replication_mode;  /* 1 sends a fire request only if the first barrel uses _weapon_projectile_local.
	                           2 reports whether the trigger is charging or fully charged. */
	byte unknown0e[2];
	real hold_detection_time;
	real hold_pull_threshold;  /* A hold needs this rise, as a fraction of full pull, or a pull from 250/255 up. */
	short hold_action;  /* _trigger_action_* */
	short press_action;
	real charge_build_time;  /* time to full charge */
	real charged_hold_time;  /* initial hold timer at full charge, in seconds */
	short charge_expired_action;  /* _charge_expired_*, or any other value for none */
	byte unknown26[0x28 - 0x26];
	real charge_output_scale;  /* scales the model's charge input during buildup and at full charge */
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

/* The settings that all copies of a weapon share. The weapon object keeps the current heat, charge and rounds.
   The tag starts with the 0x12c bytes of s_item_definition (object_tag_definitions.h), which starts with
   s_object_definition. This view names just the two fields of those that its readers need.
   The members for an effect, a sound, damage, a model or another definition hold the index of its tag, or NONE. */
struct s_weapon_definition
{
	byte object_type_low;  /* low byte of the object type, as in s_object_definition */
	byte object_fields_before_model[0x38 - 1];
	long model_index;
	byte item_fields_after_model[0x12c - 0x3c];
	union
	{
		dword flags;
		byte flag_bytes[sizeof(dword)];
		struct
		{
			dword : 3;
			dword cannot_be_stowed : 1;  /* The holder normally drops it when it cannot stay in hand. */
			dword exempt_from_weapon_limit : 1;  /* It does not count toward the weapons a player may carry. */
			dword aim_assist_requires_zoom : 1;
			dword prevents_grenade_throwing : 1;  /* A character throws none while this is in the main hand. */
			dword : 2;
			dword blocks_melee : 1;
			dword detonates_when_loose : 1;  /* It requests a detonation countdown when parentless and in a level cluster. */
			dword stops_when_depleted : 1;  /* An empty battery blocks fire except with a magazine and unlimited ammunition. */
			dword blocks_grenade_input : 1;  /* Blocks the regular grenade request. A boarding seat can still request a throw. */
			dword : 2;
			/* Outside a seat, the primary weapon's melee_damage_index overrides the unit's melee area damage. */
			dword override_melee_damage : 1;
			dword blocks_unit_zoom : 1;
			dword holds_firing_animation : 1;  /* Repeated barrel 0 shots keep the first-person firing animation going. */
			dword prevents_sprinting : 1;
			dword blocks_fire_while_boosting : 1;  /* for the weapon of a vehicle */
			dword prevents_driver_seat : 1;
			dword prevents_gunner_seat : 1;
			dword can_dual_wield : 1;
			dword is_offhand_only : 1;
			dword is_melee_weapon : 1;
			dword blocks_on_parent_death : 1;  /* weapon_barrel_can_fire refuses a request if the parent's body is depleted. */
			dword drains_on_kill : 1;  /* Certain melee kills in campaign use the battery. Shots do not. */
			dword uses_dual_wield_spread : 1;  /* see s_weapon_barrel_definition */
			dword has_alternate_melee_input : 1;  /* The fire button can request a plain melee attack. */
			dword exclude_players : 1;  /* A unit with a controlling player cannot ready it. */
			dword : 2;
		};
	};
	byte unknown130[0x138 - 0x130];
	/* Seconds before the model can show a charged battery as ready after a normal draw. How soon it can fire
	   depends on the draw animation. An immediate draw leaves the battery timer alone. */
	real draw_delay;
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
		s_unit_melee_box melee;  /* zoom_level_count below lies in the unused bytes after its last field */
		struct
		{
			byte melee_bytes_before_zoom_count[0x1fe - 0x1b0];
			short zoom_level_count;  /* in the unused bytes at the end of melee */
		};
	};
	real zoom_magnification_minimum;
	real zoom_magnification_maximum;
	/* The aim assist, for a view without zoom. Angles are in radians and distances in world units.
	   aim_assist_get_weapon_limits reads it. */
	real shot_angle;  /* how far from the aim and how far away a target can bend a shot */
	real shot_range;
	real turn_angle;  /* the same for a target that helps to turn the player's view */
	real turn_range;
	real outer_angle;  /* seated aim limit before zoom. Both weapons contribute the larger of this and shot_angle. */
	byte unknown21c[0x238 - 0x21c];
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
	real camouflage_weakening;  /* requested reduction in a player's camouflage per accepted attempt */
	real camouflage_limit;  /* fastest fade of that camouflage after a shot, per second. Zero means 0.25 */
	long hand_marker_name;
	long animation_weapon_class;
	long animation_weapon_type;
	short objective_type;  /* zero for ordinary weapons, see weapon_objective_type.h */
	/* 1 allows staged reloads, 2 blends the ammo display during a reload, 3 follows the second barrel's
	   firing animation with the overheated animation. The heat threshold still determines whether the
	   weapon overheats. The _weapon_style_* values are in weapons.h. */
	short weapon_behavior_style;
	/* _weapon_tracking_lock_on (1) or _weapon_tracking_homing (2) in aim_assist.cpp, zero for none.
	   weapon_is_tracking_target counts a fully charged trigger for any nonzero value. */
	short tracking_mode;
	byte unknown296[0x2a8 - 0x296];
	long player_animation_count;
	/* First-person models use campaign representation indices even in multiplayer.
	   Resource requests and holder animations use the representation index in the player's settings. */
	s_weapon_player_animation *player_animations;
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
	long deployed_definition_index;  /* object that stands in the weapon's place once a character sets it up, or NONE */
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
CHECK_OFFSET(s_weapon_definition, shot_angle, 0x208);
CHECK_OFFSET(s_weapon_definition, outer_angle, 0x218);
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
