/* A weapon turns the holder's input into shots, reloads and animations. It spends ammunition and builds
   heat during its tick, then fires pending shots after objects move. */

#ifndef WEAPONS_H
#define WEAPONS_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The second barrel can start the overheat loop as its firing animation ends. */
enum
{
	_reload_style_second_barrel_overheat = 3,
	_weapon_draw_delay_elapsed_bit = 5,
	k_weapon_draw_delay_elapsed = 1 << _weapon_draw_delay_elapsed_bit
};

enum
{
	_first_magazine = 0,
	_second_magazine = 1,
	k_weapon_magazine_slots = 2,
	k_weapon_barrel_slots = 2,
	k_weapon_trigger_slots = 2
};

/* States set by weapon_change_state_and_animation and by the magazine, trigger and barrel
   updates in weapons.cpp. The paired weapon states use the index of the part in the weapon. */
enum e_weapon_state
{
	_weapon_state_idle = 0,
	_weapon_state_fire_0 = 1,
	_weapon_state_fire_1 = 2,
	_weapon_state_chamber_0 = 3,
	_weapon_state_chamber_1 = 4,
	_weapon_state_reload_0 = 5,
	_weapon_state_reload_1 = 6,
	_weapon_state_charged_0 = 7,
	_weapon_state_charged_1 = 8,
	_weapon_state_draw = 9,
	_weapon_state_stowing = 10
};

enum e_magazine_states
{
	_magazine_idle = 0,
	_magazine_reload = 1,
	_magazine_reload_first_stage = 2,
	_magazine_reload_later_stage = 3,
	_magazine_between_stages = 4,
	_magazine_waiting_to_chamber = 5,
	_magazine_chambering = 6
};

enum e_trigger_states
{
	_trigger_idle = 0,
	_trigger_charging = 1,
	_trigger_charged = 2,
	_trigger_waiting_for_target = 3,
	_trigger_timed_release = 4,
	_trigger_locking_on = 5,
	_trigger_locked_on = 6,
	_trigger_lost_target = 7
};

enum e_barrel_states
{
	_barrel_idle = 0,
	_barrel_firing = 1,
	_barrel_recovering = 2,
	_barrel_late_recovery = 3
};

enum
{
	_weapon_control_switch_bit = 0,
	_weapon_control_primary_bit = 1,
	_weapon_control_secondary_bit = 2,
	_weapon_control_replicated_primary_bit = 3,
	_weapon_control_replicated_secondary_bit = 4,
	_weapon_control_held_bit = 5,
	_weapon_control_zoom_bit = 6,
	_weapon_control_dry_fire_bit = 7,
	_weapon_control_third_bit = 8
};

enum
{
	k_weapon_control_switch = 1 << _weapon_control_switch_bit,
	k_weapon_control_primary = 1 << _weapon_control_primary_bit,
	k_weapon_control_secondary = 1 << _weapon_control_secondary_bit,
	k_weapon_control_replicated_primary = 1 << _weapon_control_replicated_primary_bit,
	k_weapon_control_replicated_secondary = 1 << _weapon_control_replicated_secondary_bit,
	k_weapon_control_held = 1 << _weapon_control_held_bit,
	k_weapon_control_zoom = 1 << _weapon_control_zoom_bit,
	k_weapon_control_dry_fire = 1 << _weapon_control_dry_fire_bit,
	k_weapon_control_third = 1 << _weapon_control_third_bit
};

enum
{
	k_weapon_wake_commands = k_weapon_control_switch | k_weapon_control_primary | k_weapon_control_secondary |
		k_weapon_control_replicated_primary | k_weapon_control_replicated_secondary | k_weapon_control_zoom |
		k_weapon_control_dry_fire | k_weapon_control_third
};

/* A unit passes these model queries on to its current weapon. */
enum
{
	_unit_function_shot_or_charge = 0xc000569,
	_unit_function_barrel_accumulator = 0xb0005a9
};

/* Each magazine counts down separately to the load event and the end of the reload animation. */
struct s_magazine_state_view
{
	short state;  /* e_magazine_states */
	short ticks;  /* ticks left in this phase, or NONE without a timer */
	short reload_reference_ticks;  /* first-person ammunition displays subtract ticks from this */
	short rounds_unloaded;  /* reserve on this weapon alone */
	short rounds_loaded;
	short rounds_fraction;  /* one round per ticks_per_second units of recharge */
	short remaining_load_ticks;  /* NONE without a pending load event */
	short initial_load_ticks;  /* original countdown for the halfway test */
};
CHECK_OFFSET(s_magazine_state_view, ticks, 2);
CHECK_OFFSET(s_magazine_state_view, reload_reference_ticks, 4);
CHECK_OFFSET(s_magazine_state_view, rounds_unloaded, 6);
CHECK_OFFSET(s_magazine_state_view, rounds_loaded, 8);
CHECK_SIZE(s_magazine_state_view, 0x10);

/* The control packet consumes the barrel's unreported dry fire. s_weapon_barrel in weapons.cpp
   describes the rest of its firing and recovery state. */
struct s_barrel_state_view
{
	char timer;  /* ticks spent waiting between shot attempts in a burst, capped at 127 */
	char state;  /* e_barrel_states */
	short ticks;  /* recovery countdown */
	word flags;
	byte shot_data[0x34 - 6];  /* burst counters, firing levels, recoil and effects */
};
CHECK_OFFSET(s_barrel_state_view, flags, 4);
CHECK_SIZE(s_barrel_state_view, 0x34);

/* The control packet reports a charge from state or a fire request from flags_low. */
struct s_trigger_state_view
{
	byte state;  /* e_trigger_states */
	byte unknown01;
	short timer;  /* ticks left on the current charge, release or lock timer. Zero need not change the state */
	byte flags_low;
	byte upper_flags_and_effect[0xc - 5];  /* rest of the flag word and the effect index in s_weapon_trigger */
};
CHECK_OFFSET(s_trigger_state_view, flags_low, 4);
CHECK_SIZE(s_trigger_state_view, 0xc);

/* The part of the weapon object shared by unit actions, simulation and first-person views. The weapon
   remembers its target independently of the unit aiming it. */
struct s_weapon_firing_view
{
	union
	{
		long definition_index;
		dword definition_index_bits;
	};
	byte remaining_object_data[0x12c - 4];  /* s_object_common_datum after definition_index */
	byte item_flags;
	byte item_flags_high;
	short detonation_ticks;
	byte rest[0x14c - 0x130];  /* surface and support while at rest, see s_item_rest */
	long ignore_object_index;  /* unit to ignore after a drop, or NONE */
	long creation_time;  /* game tick when the item was created or last dropped */
	long unit_index;  /* inventory owner, or NONE */
	byte spin[0x16c - 0x158];  /* axis, sine and cosine for one tick, see s_item_spin */
	union
	{
		word status_flags;
		struct
		{
			word has_pending_shot : 1;
			word is_overheated : 1;
			word has_started_overheat_recovery : 1;
			word fired_second_barrel : 1;
			word played_switch_effect : 1;
			word draw_delay_elapsed : 1;
			word is_objective : 1;
			word : 9;
		};
	};
	short input_commands;  /* k_weapon_control_* bits from the holder */
	byte trigger_pull;  /* 0 to 255 */
	byte previous_trigger_pull;
	byte pull_baseline;
	char pull_direction;
	char trigger_hold_ticks;
	byte barrel_accumulator;  /* both barrels advance the HUD cycle */
	byte unknown176;
	union
	{
		char target_marker_index;  /* model target or NONE */
		byte target_marker_byte;
	};
	long state;  /* e_weapon_state */
	short state_ticks;  /* positive while the state blocks firing */
	short objective_index;  /* multiplayer objective slot or NONE */
	real heat;
	real battery_used_fraction;  /* zero when full, one when depleted */
	real charged_output_fraction;
	real switch_value;  /* moves toward switch_target at the rates in the tag */
	real switch_target;
	long target_object_index;  /* stored target or NONE */
	byte unknown198[0x19e - 0x198];
	short draw_delay_ticks;
	byte unknown1a0[2];
	short second_barrel_shot_count;
	s_barrel_state_view barrels[k_weapon_barrel_slots];
	union
	{
		byte primary_trigger_state;
		char primary_trigger_code;
		s_trigger_state_view triggers[k_weapon_trigger_slots];
	};
	s_magazine_state_view magazines[k_weapon_magazine_slots];
	long overheat_effect_index;  /* NONE without an effect */
	long last_shot_time;  /* game tick */
	long last_target_time;  /* game tick of the last target update */
};
CHECK_OFFSET(s_weapon_firing_view, item_flags, 0x12c);
CHECK_OFFSET(s_weapon_firing_view, ignore_object_index, 0x14c);
CHECK_OFFSET(s_weapon_firing_view, unit_index, 0x154);
CHECK_OFFSET(s_weapon_firing_view, status_flags, 0x16c);
CHECK_OFFSET(s_weapon_firing_view, input_commands, 0x16e);
CHECK_OFFSET(s_weapon_firing_view, barrel_accumulator, 0x175);
CHECK_OFFSET(s_weapon_firing_view, target_marker_index, 0x177);
CHECK_OFFSET(s_weapon_firing_view, state, 0x178);
CHECK_OFFSET(s_weapon_firing_view, state_ticks, 0x17c);
CHECK_OFFSET(s_weapon_firing_view, objective_index, 0x17e);
CHECK_OFFSET(s_weapon_firing_view, battery_used_fraction, 0x184);
CHECK_OFFSET(s_weapon_firing_view, charged_output_fraction, 0x188);
CHECK_OFFSET(s_weapon_firing_view, switch_value, 0x18c);
CHECK_OFFSET(s_weapon_firing_view, target_object_index, 0x194);
CHECK_OFFSET(s_weapon_firing_view, draw_delay_ticks, 0x19e);
CHECK_OFFSET(s_weapon_firing_view, second_barrel_shot_count, 0x1a2);
CHECK_OFFSET(s_weapon_firing_view, barrels, 0x1a4);
CHECK_OFFSET(s_weapon_firing_view, triggers, 0x20c);
CHECK_OFFSET(s_weapon_firing_view, primary_trigger_state, 0x20c);
CHECK_OFFSET(s_weapon_firing_view, magazines, 0x224);
CHECK_OFFSET(s_weapon_firing_view, overheat_effect_index, 0x244);
CHECK_OFFSET(s_weapon_firing_view, last_shot_time, 0x248);
CHECK_OFFSET(s_weapon_firing_view, last_target_time, 0x24c);
CHECK_SIZE(s_weapon_firing_view, 0x250);

/* Each hand sends one command word. Holding back input alone does not wake the weapon. */
struct s_weapon_control_flags
{
	word bits;
};
CHECK_SIZE(s_weapon_control_flags, 2);

union point3f;
union vector3f;
struct s_weapon_status;
struct s_weapon_type_definition_view;

extern s_weapon_type_definition_view g_object_type_weapon;

/* A depleted battery always counts as empty. Otherwise only the first magazine matters, and only if it can hold
   rounds. Either loaded rounds or this weapon's own reserve suffice. */
bool __fastcall weapon_has_ammunition(long weapon_index);

/* Cycle from NONE through the available zoom levels and back to NONE.
   The level stays as it is while a magazine is busy. */
short __fastcall weapon_get_next_zoom_level(long weapon_index, short zoom_level);

/* Tells whether the weapon has a zoom level to go to and no magazine is busy. */
bool __fastcall weapon_can_zoom(long weapon_index);

/* Test for zoom levels even during reloads and chambering. */
bool __fastcall weapon_has_zoom(long weapon_index);

/* Space magnifications by equal ratios. A single level uses the minimum. Invalid levels and nonpositive
   endpoints give a scale of one for that level or endpoint. */
real __fastcall weapon_zoom_level_to_scale(long weapon_index, short zoom_level);

/* Tracking includes waiting for a target, locking on, holding a lock and searching again after losing it.
   A fully charged trigger also counts if the weapon has a tracking mode. */
bool __fastcall weapon_is_tracking_target(long weapon_index);

/* Tells whether the weapon has a lock-on trigger that is idle. */
bool __fastcall weapon_is_ready_to_track(long weapon_index);

/* Checks whether the holder normally drops the weapon when it cannot be readied. Multiplayer rules can
   still allow the carrier to stow it when entering a vehicle. */
bool __fastcall weapon_cannot_be_put_away(long weapon_index);

/* Test the melee weapon flag. NONE returns false. */
bool __fastcall weapon_is_melee_weapon(long weapon_index);

/* Tells whether the second melee input also starts a plain melee attack with this weapon. */
bool __fastcall weapon_has_alternate_melee_input(long weapon_index);

/* Return false for NONE, otherwise test whether the weapon prevents sprinting. */
bool __fastcall weapon_prevents_sprinting(long weapon_index);

/* Multiplayer rules that allow carriers in vehicles override the weapon's driver seat restriction. */
bool __fastcall weapon_prevents_driver_seat(long weapon_index);

/* Multiplayer rules that allow carriers in vehicles override the weapon's gunner seat restriction. */
bool __fastcall weapon_prevents_gunner_seat(long weapon_index);

/* The tag can forbid grenades. Reloading, charged, drawing and stowing states also block them.
   NONE returns false. */
bool __fastcall weapon_blocks_grenades(long weapon_index);

/* Offhand-only weapons also qualify for dual wielding. */
bool __fastcall weapon_can_dual_wield(long weapon_index);

/* Subtract the requested load from rounds_total before limiting the load to magazine capacity.
   Neither count goes below zero. The reserve can exceed its usual limit. */
void __fastcall weapon_magazine_set_rounds(
	long weapon_index, short rounds_loaded, short magazine_index, short rounds_total);

/* Tells whether the weapon has no magazines or a barrel that uses charge with each shot. */
bool __fastcall weapon_uses_battery(long weapon_index);

/* Tells whether a magazine is in the first stage of a reload that loads rounds in several steps. */
bool __fastcall weapon_is_starting_staged_reload(long weapon_index, short magazine_index);

/* Wake both weapons. For matching tags, move the other's reserve then its loaded rounds into the
   first weapon's reserve up to capacity. Swap battery fractions if the other weapon has more charge. */
void __fastcall weapon_merge_ammunition(long weapon_index, long other_index);

/* Set or clear a scripted trigger hold and wake the weapon. Ignore NONE and out-of-range triggers. */
void __fastcall weapon_trigger_set_forced_down(long weapon_index, long trigger_index, bool forced_down);

/* Tells whether the holding player has unlimited ammunition by the rules of the multiplayer game. */
bool __fastcall weapon_has_infinite_ammunition(long weapon_index);

/* Counts the reserve rounds for a magazine. Unless weapon_only is set, those of the holder's other weapons
   of the same kind count too. With unlimited ammunition every weapon counts as having a full reserve. */
long __fastcall weapon_get_reserve_rounds(long magazine_index, long weapon_index, bool weapon_only);

/* Adds this magazine's loaded rounds to the reserve. weapon_only has the same meaning as in
   weapon_get_reserve_rounds. */
long __fastcall weapon_get_total_rounds(long magazine_index, long weapon_index, bool weapon_only);

/* Starts the recovery after a burst, during which the barrel cannot fire. */
void __fastcall weapon_barrel_begin_recovery(long weapon_index, short barrel_index);

/* Store the command bits and trigger pull (0 to 1). If a player's first trigger supports lock-on, refresh
   the stored target until it locks. Wake the weapon for any of k_weapon_wake_commands. */
void __fastcall weapon_set_control_input(long weapon_index, s_weapon_control_flags commands, real trigger_pull);

/* Write the mean world position of up to 64 matching muzzle markers. Without a match return false
   and leave point unchanged. */
bool __fastcall weapon_barrel_get_position(long weapon_index, short barrel_index, point3f *point);

/* Request the weapon model's animations and, unless unit_index is NONE, the holder's weapon animations. */
void __fastcall weapon_request_animations(long weapon_index, long unit_index);

/* Restarts a matching effect or starts one on the visible object and returns its index. A sound plays on
   the holder and returns NONE. A missing or unsupported tag does nothing and returns NONE. */
long __fastcall weapon_play_effect(
	long object_index, long tag_index, long effect_index, real scale_a, real scale_b);

/* Estimate seconds of flight over distance world units. Return zero for an invalid barrel, no projectile
   or nonpositive launch speed. */
real __fastcall weapon_barrel_estimate_time_to_target(long weapon_index, short barrel_index, real distance);

/* Sets the first person state of the weapon for the local user who holds it, in either hand. */
void __fastcall weapon_notify_player_view(long weapon_index, long state);

/* Write the launch direction for the high or low arc. A positive time_scale can reduce the launch speed
   to fit the requested fraction of the optimal flight time. Without a projectile, aim straight at speed one.
   Optional outputs give seconds of flight, distance in world units, speed and whether the straight solver
   was selected. A ballistic fallback still leaves linear false. Return true for any valid barrel,
   even if the projectile solver could not find the requested arc. */
bool __fastcall weapon_barrel_aim(
	long weapon_index, short barrel_index, point3f const *origin, point3f const *target,
	real const *time_scale, bool high_arc, vector3f *direction, real *time, real *distance, real *speed_out,
	bool *linear);

/* Returns all triggers and magazines to idle and clears the animation of the weapon. */
void __stdcall weapon_clear_triggers_and_magazines(long weapon_index);

/* Wake the weapon. Return false if the current state blocks replacement and force is clear. An accepted
   request notifies the holder even if no animation starts. Only a successful animation sets the state. */
bool __fastcall weapon_change_state_and_animation(long weapon_index, long state, bool force);

/* If the weapon is in _weapon_state_stowing, request idle and return true even if the animation
   fails. Otherwise return false. */
bool __fastcall weapon_return_from_stowed_state(long weapon_index);

/* Return false if the magazine is invalid or cannot start reloading. Success resets the triggers and,
   except for interruptible reloads, the barrels. */
bool __fastcall weapon_reload_and_reset_triggers(long weapon_index, long magazine_index);

/* Clears the previous animation and looks up the new name in the weapon graph for the player's character.
   The lookup tries an overlay first. Returns false if no animation starts. */
bool __stdcall weapon_play_holder_animation(long weapon_index, long animation_name);

/* Reset triggers and start barrel recovery even on refusal. immediate bypasses the state check.
   Success sets state_ticks from the first-person put-away animation. */
bool __stdcall weapon_begin_stow(long weapon_index, bool immediate);

/* On interruption, only single-stage reloads past halfway to the load event add rounds. The test also
   passes when both load timers are already NONE. All magazines and triggers then return to idle. */
void __fastcall weapon_finish_late_reloads(long weapon_index);

/* Keeps loaded rounds up to each requested total and puts the rest in reserve up to its limit. */
void __fastcall weapon_assign_ammunition_per_magazine(long weapon_index, short const *rounds);

/* Clamps the fraction remaining to 0 through 1. Battery use is one minus that fraction. For other weapons it sets
   the first magazine's loaded fraction and adjusts the reserve within its limits. */
void __fastcall weapon_set_ammunition_fraction(long weapon_index, real fraction);

/* Clear the HUD snapshot and fill in heat, battery, barrel cycle, rounds, charge and lock status. */
void __fastcall weapon_get_status(long weapon_index, s_weapon_status *status);

/* Look up a model function by string ID. Write a value from zero to one and set active for a positive
   value. An unknown name returns false without writing either output. */
bool __stdcall weapon_get_function_value(long weapon_index, long function_name, real *function_value, bool *active);

/* Take rounds from a matching weapon or a pickup listed in the magazine's conversions. Write the total
   transferred to rounds. Distributed clients leave it zero and return false. On the host the last matching
   weapon magazine checked can determine the result even if an earlier magazine gained rounds. */
bool __stdcall weapon_take_ammunition_from_object(
	long weapon_index, long other_index, long unit_index, long local_player_index, short *rounds);

/* Account for one or more shots and queue successful shots for weapon_barrel_create_projectiles.
   A battery failure can prevent a shot after rounds have been spent. */
void __stdcall weapon_barrel_take_shot(long weapon_index, short barrel_index);

/* Fire each barrel with a pending shot, clearing its flag and then the weapon's pending flag. */
void __stdcall weapon_fire_pending_barrels(long weapon_index);

/* Fires pending shots from awake weapons after object updates. */
void __fastcall weapons_fire_pending_shots();

#endif
