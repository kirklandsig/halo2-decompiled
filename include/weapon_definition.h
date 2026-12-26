/* A weapon tag describes how the weapon handles, which barrels its triggers fire, how its magazines
   refill and what happens as it heats up or runs out of charge. */

#ifndef WEAPON_DEFINITION_H
#define WEAPON_DEFINITION_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "tag_links.h"

enum
{
	k_magazine_discard_loaded = 1,
	k_magazine_chamber_after_shot = 2
};

enum
{
	_trigger_behavior_automatic = 0,
	_trigger_behavior_once_per_pull = 1,
	_trigger_behavior_press_and_hold = 2,
	_trigger_behavior_charge = 3,
	_trigger_behavior_zoom_select = 4,
	_trigger_behavior_lock_on = 5
};

/* Fire uses barrel_index for a press and primary_barrel for a hold. Reversed swaps the two. */
enum
{
	_trigger_action_fire = 0,
	_trigger_action_charge = 1,
	_trigger_action_track = 2,
	_trigger_action_fire_reversed = 3
};

enum
{
	_charge_expired_detonate = 1,
	_charge_expired_fire = 2,
	k_trigger_press_blocks_hold = 1
};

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

struct s_weapon_player_animation;
struct s_weapon_barrel_definition;

/* The weapon fills each magazine from initial_rounds first and puts the remainder in reserve. */
struct s_weapon_magazine_definition
{
	byte flags;
	byte unknown01[0x4 - 0x1];
	short recharge_rounds_per_second;
	short initial_rounds;
	short pickup_check;  /* the empty weapon test checks this magazine if positive */
	short rounds_loaded_maximum;
	short rounds_total_maximum;  /* reserve capacity, separate from loaded rounds */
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
CHECK_OFFSET(s_weapon_magazine_definition, rounds_total_maximum, 0xc);
CHECK_SIZE(s_weapon_magazine_definition, 0x5c);

/* One trigger in the weapon tag. Times are in seconds. A barrel index of NONE selects no barrel. */
struct s_weapon_trigger_definition
{
	byte flags;
	byte unknown01[3];
	short input_index;  /* primary, secondary or third input */
	short behavior;  /* _trigger_behavior_* */
	short barrel_index;
	short primary_barrel;
	short replication_mode;  /* 1 sends a fire request for local projectiles, 2 sends charging or charged */
	byte unknown0e[2];
	real hold_detection_time;
	real hold_pull_threshold;  /* fraction of a full pull */
	short hold_action;
	short press_action;
	real charge_build_time;  /* time to full charge */
	real charged_hold_time;  /* time at full charge before charge_expired_action */
	short charge_expired_action;
	byte unknown26[0x28 - 0x26];
	real charge_output_scale;  /* contribution of a full charge to the model function */
	real charging_time;  /* positive values start timed release. The trigger stays there even at zero ticks */
	byte unknown30[0x34 - 0x30];
	long effect_tag_index;  /* effect started when charging begins */
	byte unknown38[0x40 - 0x38];
};
CHECK_OFFSET(s_weapon_trigger_definition, input_index, 0x4);
CHECK_OFFSET(s_weapon_trigger_definition, barrel_index, 0x8);
CHECK_OFFSET(s_weapon_trigger_definition, primary_barrel, 0xa);
CHECK_OFFSET(s_weapon_trigger_definition, replication_mode, 0xc);
CHECK_OFFSET(s_weapon_trigger_definition, hold_action, 0x18);
CHECK_OFFSET(s_weapon_trigger_definition, press_action, 0x1a);
CHECK_OFFSET(s_weapon_trigger_definition, charge_expired_action, 0x24);
CHECK_OFFSET(s_weapon_trigger_definition, charge_output_scale, 0x28);
CHECK_SIZE(s_weapon_trigger_definition, 0x40);

/* The weapon's melee box pairs damage to the target with a response for the striker. */
struct s_unit_melee_entry
{
	s_tag_reference damage;
	s_tag_reference response;
};
CHECK_SIZE(s_unit_melee_entry, 0x10);

/* The melee attack uses these dimensions and selects an entry by strike or lunge. */
struct s_unit_melee_box
{
	real width;
	real height;
	real depth;
	s_unit_melee_entry entries[k_melee_entry_count];
	byte damage_reporting_type;
};
CHECK_OFFSET(s_unit_melee_box, damage_reporting_type, 0x4c);

/* All copies of a weapon share this tag. The weapon object keeps the current heat, charge and rounds. */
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
			dword flag0 : 1;
			dword flag1 : 1;
			dword flag2 : 1;
			dword cannot_be_stowed : 1;
			dword exempt_from_weapon_limit : 1;
			dword flag5 : 1;
			dword prevents_grenade_throwing : 1;
			dword flag7 : 1;
			dword flag8 : 1;
			dword blocks_melee : 1;
			dword detonates_when_loose : 1;
			dword stops_when_depleted : 1;
			dword flag12 : 1;
			dword flag13 : 1;
			dword flag14 : 1;
			dword override_melee_damage : 1;
			dword blocks_unit_zoom : 1;
			dword flag17 : 1;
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
			dword flag30 : 1;
			dword flag31 : 1;
		};
	};
	byte unknown130[0x138 - 0x130];
	real draw_delay;  /* seconds before the model can show battery ready. The draw animation times firing separately */
	byte unknown13c[0x144 - 0x13c];
	long draw_effect;
	byte unknown148[0x150 - 0x148];
	real overheat_recovery_threshold;  /* cool below this heat to recover */
	real overheat_threshold;
	real detonation_heat_threshold;
	real detonation_probability;  /* chance per attempt above detonation_heat_threshold */
	real cooling_rate;  /* heat lost per second */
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
	real battery_cooling_penalty;  /* fractional reduction in cooling at full depletion */
	real battery_delay_scale;  /* lengthens the interval between shots as the battery drains */
	real battery_failure_threshold;  /* fraction used above which shots can fail, enabled between 0 and 1 */
	real battery_failure_probability;  /* failure chance at full depletion */
	byte unknown264[4];
	long ammunition_pickup_sound;
	byte unknown26c[0x270 - 0x26c];
	long zoom_in_sound;
	byte unknown274[0x278 - 0x274];
	long zoom_out_sound;
	real camouflage_weakening;
	real camouflage_limit;  /* maximum camouflage recovery per second after firing, or 0 for the default of 0.25 */
	long hand_marker_name;
	long animation_weapon_class;
	long animation_weapon_type;
	short objective_type;  /* zero for ordinary weapons, see weapon_get_special_kind */
	short reload_style;  /* 1 allows staged reloads, 2 blends the ammo display, 3 overheats after barrel 1 fires */
	short tracking_mode;  /* nonzero counts a fully charged trigger as tracking */
	byte unknown296[0x2a8 - 0x296];
	long player_animation_count;
	s_weapon_player_animation *player_animations;  /* indexed by the player's character representation */
	byte unknown2b0[4];
	long hud_layout_index;
	byte unknown2b8[0x2c0 - 0x2b8];
	long magazine_count;
	s_weapon_magazine_definition *magazines;
	long trigger_count;
	s_weapon_trigger_definition *triggers;
	long barrel_count;
	s_weapon_barrel_definition *barrels;
	real switch_on_rate;  /* change in switch value per second */
	real switch_off_rate;  /* change in switch value per second */
	byte unknown2e0[0x2f4 - 0x2e0];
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
CHECK_OFFSET(s_weapon_definition, reload_style, 0x292);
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
