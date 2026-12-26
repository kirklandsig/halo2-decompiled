/* Each tick, weapons update their triggers, barrels, magazines, heat and animations. */

#ifndef WEAPONS_H
#define WEAPONS_H

#include "base_definitions.h"
#include "layout_checks.h"

// The second barrel can start the overheat loop as its firing animation ends.
enum
{
	_reload_style_second_barrel_overheat = 3,
	_weapon_draw_delay_elapsed_bit = 5,
	k_weapon_draw_delay_elapsed = 1 << _weapon_draw_delay_elapsed_bit
};

// The live weapon stores its lock separately from the wielder's aim target.
// The magazine state is the first short of each s_weapon_magazine in weapons.cpp.
enum
{
	_first_magazine = 0,
	_second_magazine = 1,
	k_weapon_magazine_slots = 2,
	k_weapon_barrel_slots = 2,
	k_weapon_trigger_slots = 2
};

struct s_magazine_state_view
{
	short state;
	short ticks;
	short reload_reference_ticks;
	short rounds_unloaded;
	short rounds_loaded;
	byte unknown0a[6];
};
CHECK_OFFSET(s_magazine_state_view, ticks, 2);
CHECK_OFFSET(s_magazine_state_view, reload_reference_ticks, 4);
CHECK_OFFSET(s_magazine_state_view, rounds_unloaded, 6);
CHECK_OFFSET(s_magazine_state_view, rounds_loaded, 8);
CHECK_SIZE(s_magazine_state_view, 0x10);

// A control packet consumes a pending dry fire on the barrel and samples the
// current fire request on the trigger. The request is in the low byte of its flags.
struct s_barrel_state_view
{
	byte unknown00[4];
	word flags;
	byte unknown06[0x34 - 6];
};
CHECK_OFFSET(s_barrel_state_view, flags, 4);
CHECK_SIZE(s_barrel_state_view, 0x34);

struct s_trigger_state_view
{
	byte state;
	byte unknown01[3];
	byte flags_low;
	byte unknown05[0xc - 5];
};
CHECK_OFFSET(s_trigger_state_view, flags_low, 4);
CHECK_SIZE(s_trigger_state_view, 0xc);

struct s_weapon_firing_view
{
	union
	{
		long definition_index;
		dword definition_index_bits;
	};
	byte unknown04[0x12c - 4];
	byte item_flags;
	byte unknown12d[0x14c - 0x12d];
	long ignore_object_index;
	byte unknown150[4];
	long unit_index;
	byte unknown158[0x16c - 0x158];
	union
	{
		word status_flags;
		struct
		{
			word : 1;
			word is_overheated : 1;
			word has_started_overheat_recovery : 1;
			word : 3;
			word is_objective : 1;
			word : 9;
		};
	};
	short input_commands;
	byte unknown170[0x177 - 0x170];
	union
	{
		char target_marker_index;
		byte target_marker_byte;
	};
	byte unknown178[4];
	short state_ticks;
	short objective_index;
	real heat;
	real battery_used_fraction;
	real charged_output_fraction;
	byte unknown18c[0x194 - 0x18c];
	long target_object_index;
	byte unknown198[0x19e - 0x198];
	short draw_delay_ticks;
	byte unknown1a0[4];
	s_barrel_state_view barrels[k_weapon_barrel_slots];
	union
	{
		byte primary_trigger_state;
		char primary_trigger_code;
		s_trigger_state_view triggers[k_weapon_trigger_slots];
	};
	s_magazine_state_view magazines[k_weapon_magazine_slots];
	byte unknown244[0x24c - 0x244];
	long last_target_time;
};
CHECK_OFFSET(s_weapon_firing_view, item_flags, 0x12c);
CHECK_OFFSET(s_weapon_firing_view, ignore_object_index, 0x14c);
CHECK_OFFSET(s_weapon_firing_view, unit_index, 0x154);
CHECK_OFFSET(s_weapon_firing_view, status_flags, 0x16c);
CHECK_OFFSET(s_weapon_firing_view, input_commands, 0x16e);
CHECK_OFFSET(s_weapon_firing_view, state_ticks, 0x17c);
CHECK_OFFSET(s_weapon_firing_view, objective_index, 0x17e);
CHECK_OFFSET(s_weapon_firing_view, battery_used_fraction, 0x184);
CHECK_OFFSET(s_weapon_firing_view, draw_delay_ticks, 0x19e);
CHECK_OFFSET(s_weapon_firing_view, target_marker_index, 0x177);
CHECK_OFFSET(s_weapon_firing_view, target_object_index, 0x194);
CHECK_OFFSET(s_weapon_firing_view, barrels, 0x1a4);
CHECK_OFFSET(s_weapon_firing_view, triggers, 0x20c);
CHECK_OFFSET(s_weapon_firing_view, primary_trigger_state, 0x20c);
CHECK_OFFSET(s_weapon_firing_view, charged_output_fraction, 0x188);
CHECK_OFFSET(s_weapon_firing_view, magazines, 0x224);
CHECK_OFFSET(s_weapon_firing_view, last_target_time, 0x24c);
CHECK_SIZE(s_weapon_firing_view, 0x250);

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

// Each hand sends the same command word. Holding back input alone does not wake the weapon.
struct s_weapon_control_flags
{
	word bits;
};
CHECK_SIZE(s_weapon_control_flags, 2);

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

// A unit passes these model queries on to its current weapon.
enum
{
	_unit_function_shot_or_charge = 0xc000569,
	_unit_function_barrel_accumulator = 0xb0005a9
};

union point3f;
union vector3f;
struct s_weapon_status;
struct s_weapon_type_definition_view;

/* A depleted battery always counts as empty. Otherwise only the first magazine matters, and only if it can hold
   rounds. Either loaded rounds or this weapon's own reserve suffice. */
bool __fastcall weapon_has_ammunition(long weapon_index);

/* Gets the zoom level after the given one: the first after -1, which is no zoom, and -1 after the last.
   The level stays as it is while a magazine is busy. */
short __fastcall weapon_get_next_zoom_level(long weapon_index, short zoom_level);

/* Tells whether the weapon has a zoom level to go to and no magazine is busy. */
bool __fastcall weapon_can_zoom(long weapon_index);

/* Unlike weapon_can_zoom, this ignores reloading and chambering. */
bool __fastcall weapon_has_zoom(long weapon_index);

/* Gets the magnification of a zoom level, spaced evenly in ratio from the least to the greatest. */
real __fastcall weapon_zoom_level_to_scale(long weapon_index, short zoom_level);

/* Tracking includes waiting for a target, locking on, holding a lock and searching again after losing it.
   A fully charged trigger also counts if the weapon has a tracking mode. */
bool __fastcall weapon_is_tracking_target(long weapon_index);

/* Tells whether the weapon has a lock-on trigger that is idle. */
bool __fastcall weapon_is_ready_to_track(long weapon_index);

/* Checks whether the holder normally drops the weapon when it cannot be readied. Multiplayer rules can
   still allow the carrier to stow it when entering a vehicle. */
bool __fastcall weapon_cannot_be_put_away(long weapon_index);

/* Tells whether the weapon is made for melee: longer reach and a lunge at a distant target. */
bool __fastcall weapon_is_melee_weapon(long weapon_index);

/* Tells whether the second melee input also starts a plain melee attack with this weapon. */
bool __fastcall weapon_has_alternate_melee_input(long weapon_index);

/* Tells whether holding the weapon keeps the player from building up the sprint. */
bool __fastcall weapon_prevents_sprinting(long weapon_index);

/* Multiplayer rules that allow carriers in vehicles override the weapon's driver seat restriction. */
bool __fastcall weapon_prevents_driver_seat(long weapon_index);

/* Multiplayer rules that allow carriers in vehicles override the weapon's gunner seat restriction. */
bool __fastcall weapon_prevents_gunner_seat(long weapon_index);

/* Tells whether the weapon, by its definition or its present state, prevents throwing a grenade. */
bool __fastcall weapon_blocks_grenades(long weapon_index);

/* Offhand-only weapons also qualify for dual wielding. */
bool __fastcall weapon_can_dual_wield(long weapon_index);

/* Computes the reserve from the requested loaded count before limiting that count to magazine capacity. */
void __fastcall weapon_magazine_set_rounds(
	long weapon_index, short rounds_loaded, short magazine_index, short rounds_total);

/* Tells whether the weapon has no magazines or a barrel that uses charge with each shot. */
bool __fastcall weapon_uses_battery(long weapon_index);

/* Tells whether a magazine is in the first stage of a reload that loads rounds in several steps. */
bool __fastcall weapon_is_starting_staged_reload(long weapon_index, short magazine_index);

/* Moves the rounds of a second weapon of the same kind into the reserve, as far as there is room, and
   swaps the battery fractions of the two if the second one has less. */
void __fastcall weapon_merge_ammunition(long weapon_index, long other_index);

/* Makes a trigger act as held down, or stops it, at the request of a script. */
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

/* Records the holder's controls and trigger pull. A player's lock-on trigger refreshes
   the stored target until it locks. */
void __fastcall weapon_set_control_input(long weapon_index, s_weapon_control_flags commands, real trigger_pull);

/* Averages up to 64 matching marker positions and returns false if there are none. */
bool __fastcall weapon_barrel_get_position(long weapon_index, short barrel_index, point3f *point);

/* Requests the streamed animations of the weapon and those its holder needs to use it. */
void __fastcall weapon_request_animations(long weapon_index, long unit_index);

/* Restarts a matching effect or starts one on the visible object and returns its index. A sound plays on
   the holder and returns NONE. */
long __fastcall weapon_play_effect(
	long object_index, long tag_index, long effect_index, real scale_a, real scale_b);

/* Gets the time a projectile of the barrel needs for a distance, or 0 for a barrel without a projectile. */
real __fastcall weapon_barrel_estimate_time_to_target(long weapon_index, short barrel_index, real distance);

/* Sets the first person state of the weapon for the local user who holds it, in either hand. */
void __fastcall weapon_notify_player_view(long weapon_index, long state);

/* Finds the direction in which a barrel hits a target from an origin: along the path of its projectile, or
   in a straight line at speed 1 for a barrel without one. */
bool __fastcall weapon_barrel_aim(
	long weapon_index, short barrel_index, point3f const *origin, point3f const *target,
	real const *time_scale, bool high_arc, vector3f *direction, real *time, real *distance, real *speed_out,
	bool *linear);

/* Returns all triggers and magazines to idle and clears the animation of the weapon. */
void __stdcall weapon_clear_triggers_and_magazines(long weapon_index);

/* Puts a weapon in a state, plays the animation of that state and tells the holder. */
bool __fastcall weapon_change_state_and_animation(long weapon_index, long state, bool force);

/* Requests idle only for a stowed weapon. Returns true if the weapon was stowed. */
bool __fastcall weapon_return_from_stowed_state(long weapon_index);

/* Starts reloading a magazine and, if that works, returns all triggers to idle. The barrels are reset as
   well, except in a reload in several steps, which a shot may interrupt. */
bool __fastcall weapon_reload_and_reset_triggers(long weapon_index, long magazine_index);

/* Clears the previous animation and looks up the new name in the weapon graph for the player's character.
   The lookup tries an overlay first. Returns false if no animation starts. */
bool __stdcall weapon_play_holder_animation(long weapon_index, long animation_name);

/* Resets triggers and starts barrel recovery even if the state then refuses to stow. immediate bypasses
   that check. */
bool __stdcall weapon_begin_stow(long weapon_index, bool immediate);

/* On interruption, only single-stage reloads past halfway to the load event add rounds. The test also
   passes when both load timers are already NONE. All magazines and triggers then return to idle. */
void __fastcall weapon_finish_late_reloads(long weapon_index);

/* Keeps loaded rounds up to each requested total and puts the rest in reserve up to its limit. */
void __fastcall weapon_assign_ammunition_per_magazine(long weapon_index, short const *rounds);

/* Clamps the fraction remaining to 0 through 1. Battery use is one minus that fraction. For other weapons it sets
   the first magazine's loaded fraction and adjusts the reserve within its limits. */
void __fastcall weapon_set_ammunition_fraction(long weapon_index, real fraction);

/* Fills in the weapon status for display: heat, rounds of each magazine, charge and target lock. */
void __fastcall weapon_get_status(long weapon_index, s_weapon_status *status);

bool __stdcall weapon_get_function_value(long weapon_index, long name, real *value, bool *active);

/* Fills reserves from a matching weapon or a conversion entry. */
bool __stdcall weapon_take_ammunition_from_object(
	long weapon_index, long other_index, long unit_index, long local_player_index, short *rounds);

/* Accounts for one or more shots, applies heat and recoil and queues successful shots for
   weapon_barrel_create_projectiles. */
void __stdcall weapon_barrel_take_shot(long weapon_index, short barrel_index);

void __stdcall weapon_fire_pending_barrels(long weapon_index);

/* Fires pending shots from awake weapons after object updates. */
void __fastcall weapons_fire_pending_shots();

extern s_weapon_type_definition_view g_object_type_weapon;

#endif
