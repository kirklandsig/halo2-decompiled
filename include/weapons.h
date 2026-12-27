/* A weapon turns the holder's input into shots, reloads and animations. It spends ammunition and builds
   heat during its tick, then fires pending shots after objects move. A replayed network event
   fires its pending shots immediately. s_weapon_firing_view covers the shared part of the weapon
   object. The full s_weapon in weapons.cpp adds the graph, clip and playback time for the
   holder's animation.
   The enumerations before it name its states and those of its magazines, triggers and barrels. */

#ifndef WEAPONS_H
#define WEAPONS_H

#include "base_definitions.h"
#include "layout_checks.h"

/* Values of weapon_behavior_style in the weapon tag. A shot can interrupt a staged reload.
   The other styles blend the displayed round count during a reload or start the overheat loop
   when the second barrel's firing animation ends. */
enum
{
	_weapon_style_interruptible_reload = 1,
	_weapon_style_blend_ammo_display = 2,
	_weapon_style_second_barrel_overheat = 3
};

/* A flag of status_flags. Until it is set, the model of a drawn weapon does not show that the battery is ready. */
enum
{
	_weapon_draw_delay_elapsed_bit = 5,
	k_weapon_draw_delay_elapsed = 1 << _weapon_draw_delay_elapsed_bit
};

/* A weapon has at most two of each part. */
enum
{
	_first_magazine = 0,
	_second_magazine = 1,
	k_weapon_magazine_slots = 2,
	_weapon_barrel_0 = 0,
	_weapon_barrel_1 = 1,
	k_weapon_barrel_slots = 2,
	_first_trigger = 0,
	_second_trigger = 1,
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

/* A plain reload loads its rounds in one phase. A staged reload starts with a phase that loads no rounds.
   Each later stage can load rounds. */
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

/* Triggers that charge or lock on to a target pass through these states. The others stay idle. */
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

/* What a barrel is doing. The next shot can already be requested during late recovery. */
enum e_barrel_states
{
	_barrel_idle = 0,
	_barrel_firing = 1,
	_barrel_recovering = 2,
	_barrel_late_recovery = 3
};

/* Some of the flags of s_barrel_state_view. */
enum
{
	k_barrel_pending_shot = 2,
	k_barrel_disabled = 4,
	k_barrel_damaged = 0x20,
	k_barrel_dry_fired = 0x40
};

/* The bits of s_weapon_control_flags, what the holder asks of the weapon in this tick. */
enum
{
	_weapon_control_switch_bit = 0,
	_weapon_control_primary_bit = 1,
	_weapon_control_secondary_bit = 2,
	_weapon_control_replicated_primary_bit = 3,
	_weapon_control_replicated_secondary_bit = 4,
	_weapon_control_block_fire_bit = 5,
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
	k_weapon_control_block_fire = 1 << _weapon_control_block_fire_bit,
	k_weapon_control_zoom = 1 << _weapon_control_zoom_bit,
	k_weapon_control_dry_fire = 1 << _weapon_control_dry_fire_bit,
	k_weapon_control_third = 1 << _weapon_control_third_bit
};

/* Any of these wakes the weapon, so that its tick runs. */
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

/* The rounds of one magazine and its reload. It counts down separately to the load event, the animation frame
   that loads the rounds, and to the end of the phase. */
struct s_weapon_magazine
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
CHECK_OFFSET(s_weapon_magazine, ticks, 2);
CHECK_OFFSET(s_weapon_magazine, reload_reference_ticks, 4);
CHECK_OFFSET(s_weapon_magazine, rounds_unloaded, 6);
CHECK_OFFSET(s_weapon_magazine, rounds_loaded, 8);
CHECK_SIZE(s_weapon_magazine, 0x10);

/* The part of a barrel that other files read. The control packet consumes its unreported dry fire (a pull
   that gave no shot). s_weapon_barrel in weapons.cpp describes the rest of its state. */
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

/* The part of a trigger that other files read. The control packet reports a charge from state or a fire
   request from flags_low. */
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
	byte barrel_accumulator;  /* both barrels advance the heads-up display (HUD) cycle */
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
	// A positive value makes the first barrel use the second barrel's projectile and
	// multiplies the first barrel's projectile count. The first muzzle to use it clears it.
	short second_barrel_projectile_multiplier;
	s_barrel_state_view barrels[k_weapon_barrel_slots];
	union
	{
		byte primary_trigger_state;
		char primary_trigger_code;
		s_trigger_state_view triggers[k_weapon_trigger_slots];
	};
	s_weapon_magazine magazines[k_weapon_magazine_slots];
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
CHECK_OFFSET(s_weapon_firing_view, second_barrel_projectile_multiplier, 0x1a2);
CHECK_OFFSET(s_weapon_firing_view, barrels, 0x1a4);
CHECK_OFFSET(s_weapon_firing_view, triggers, 0x20c);
CHECK_OFFSET(s_weapon_firing_view, primary_trigger_state, 0x20c);
CHECK_OFFSET(s_weapon_firing_view, magazines, 0x224);
CHECK_OFFSET(s_weapon_firing_view, overheat_effect_index, 0x244);
CHECK_OFFSET(s_weapon_firing_view, last_shot_time, 0x248);
CHECK_OFFSET(s_weapon_firing_view, last_target_time, 0x24c);
CHECK_SIZE(s_weapon_firing_view, 0x250);

/* The k_weapon_control_* bits for one weapon. Each hand sends its own. k_weapon_control_block_fire alone does
   not wake the weapon. */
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

/* Tells whether the weapon has anything left to fire. A depleted battery always counts as empty. Otherwise
   only the first magazine matters, and only if it can hold rounds. Either loaded rounds or this weapon's own
   reserve suffice. */
bool __fastcall weapon_has_ammunition(long weapon_index);

/* Returns the zoom level after the given one, from NONE through the available levels and back to NONE.
   The level stays as it is while a magazine is busy. */
short __fastcall weapon_get_next_zoom_level(long weapon_index, short zoom_level);

/* Tells whether the weapon has a zoom level to go to and no magazine is busy. */
bool __fastcall weapon_can_zoom(long weapon_index);

/* Tells whether the weapon has any zoom level, even during reloads and chambering. */
bool __fastcall weapon_has_zoom(long weapon_index);

/* Returns the magnification of a zoom level, or one for an invalid level.
   Each nonpositive endpoint is replaced by one. The levels are spaced by equal ratios from the
   resulting minimum to the maximum. A single level uses the minimum. */
real __fastcall weapon_zoom_level_to_scale(long weapon_index, short zoom_level);

/* Tells whether a trigger of the weapon is after a target: waiting for one, locking on, holding a lock or
   searching again after losing it. A fully charged trigger also counts if the weapon has a tracking mode. */
bool __fastcall weapon_is_tracking_target(long weapon_index);

/* Tells whether the weapon has a lock-on trigger that is idle. */
bool __fastcall weapon_is_ready_to_track(long weapon_index);

/* Checks whether the holder normally drops the weapon when it cannot be readied. Multiplayer rules can
   still allow the carrier to stow it when entering a vehicle. */
bool __fastcall weapon_cannot_be_put_away(long weapon_index);

/* Tells whether the weapon is made for melee: longer reach and a lunge at a distant target. NONE gives false. */
bool __fastcall weapon_is_melee_weapon(long weapon_index);

/* Tells whether the fire button also starts a plain melee attack with this weapon. */
bool __fastcall weapon_has_alternate_melee_input(long weapon_index);

/* Tells whether holding the weapon keeps the player from building up the sprint. NONE gives false. */
bool __fastcall weapon_prevents_sprinting(long weapon_index);

/* Tells whether the weapon keeps its holder out of a driver's seat. Multiplayer rules that allow carriers in
   vehicles override the weapon's tag. NONE gives false. */
bool __fastcall weapon_prevents_driver_seat(long weapon_index);

/* Tells whether the weapon keeps its holder out of a gunner's seat. Multiplayer rules that allow carriers in
   vehicles override the weapon's tag. NONE gives false. */
bool __fastcall weapon_prevents_gunner_seat(long weapon_index);

/* Tells whether the weapon keeps its holder from throwing a grenade. The tag can forbid grenades, and the
   reloading, charged, drawing and stowing states also block them. NONE gives false. */
bool __fastcall weapon_blocks_grenades(long weapon_index);

/* Tells whether the weapon can be one of two that a unit wields together. Offhand-only weapons also qualify. */
bool __fastcall weapon_can_dual_wield(long weapon_index);

/* Loads a magazine with rounds_loaded rounds and puts the rest of rounds_total in reserve. The reserve is
   computed before the load is limited to the magazine's capacity. Neither count goes below zero. The reserve
   can exceed its usual limit. */
void __fastcall weapon_magazine_set_rounds(
	long weapon_index, short rounds_loaded, short magazine_index, short rounds_total);

/* Tells whether the weapon runs on a battery: it has no magazines, or a barrel that uses charge with each shot. */
bool __fastcall weapon_uses_battery(long weapon_index);

/* Tells whether a magazine is in the first stage of a reload that loads rounds in several steps. */
bool __fastcall weapon_is_starting_staged_reload(long weapon_index, short magazine_index);

/* Combines ammunition for two weapons with matching tags. It fills the first weapon's reserve
   from the other's reserve and then its loaded rounds. The weapons swap batteries if the second
   has more charge left. Both weapons wake even if their tags differ. */
void __fastcall weapon_merge_ammunition(long weapon_index, long other_index);

/* Sets or clears a script's request to hold the trigger down and wakes the weapon.
   The request applies when trigger input is allowed. It supplies no analog pull for a trigger
   that distinguishes a press from a hold. NONE and triggers that the weapon does not have
   are ignored. */
void __fastcall weapon_trigger_set_forced_down(long weapon_index, long trigger_index, bool forced_down);

/* Tells whether the holding player has unlimited ammunition by the rules of the multiplayer game. */
bool __fastcall weapon_has_infinite_ammunition(long weapon_index);

/* Counts the reserve rounds for a magazine. Unless weapon_only is set, those of the holder's other weapons
   of the same kind count too. With unlimited ammunition every weapon counts as having a full reserve. */
long __fastcall weapon_get_reserve_rounds(long magazine_index, long weapon_index, bool weapon_only);

/* Counts the rounds for a magazine, loaded and in reserve. weapon_only has the same meaning as in
   weapon_get_reserve_rounds. */
long __fastcall weapon_get_total_rounds(long magazine_index, long weapon_index, bool weapon_only);

/* Starts the recovery after a burst, during which the barrel cannot fire. */
void __fastcall weapon_barrel_begin_recovery(long weapon_index, short barrel_index);

/* Gives the weapon the holder's command bits and trigger pull (0 to 1) for its next tick. If a player's first
   trigger supports lock-on, the stored target is refreshed until it locks. Any of k_weapon_wake_commands wakes
   the weapon. */
void __fastcall weapon_set_control_input(long weapon_index, s_weapon_control_flags commands, real trigger_pull);

/* Gets the barrel's average muzzle position and returns true if the marker lookup reports a match.
   It averages the world positions of up to 64 matching muzzle markers.
   An index outside the two barrel slots gives a zero marker name. For that name the lookup
   counts the object's first node as a match if it finds no marker.
   A lookup that reports no matches leaves point unchanged and gives false. */
bool __fastcall weapon_barrel_get_position(long weapon_index, short barrel_index, point3f *point);

/* Asks for the weapon model's streamed animations and, unless unit_index is NONE, for those its holder needs. */
void __fastcall weapon_request_animations(long weapon_index, long unit_index);

/* Plays an effect or sound tag for the weapon. If effect_index still runs the same effect, that one
   starts again without receiving new scales. Otherwise a new effect starts on the visible object
   with both scales. Returns the effect's index. A sound plays on the holder, uses only scale_a
   and returns NONE. A missing or unsupported tag does nothing and returns NONE. */
long __fastcall weapon_play_effect(
	long weapon_index, long tag_index, long effect_index, real scale_a, real scale_b);

/* Estimates how many seconds the barrel's projectile takes over distance world units. Returns zero for an
   invalid barrel, no projectile or nonpositive launch speed. */
real __fastcall weapon_barrel_estimate_time_to_target(long weapon_index, short barrel_index, real distance);

/* Requests the weapon animation for the given state. A local user sees it in the hand that
   holds the weapon. Without a local user, the weapon tries to play the holder animation. */
void __fastcall weapon_notify_player_view(long weapon_index, long state);

/* Computes an aim direction from origin to target and returns true for any valid barrel.
   The solver tries the high or low arc of the projectile. Failure to find that arc still gives true.
   A positive time_scale can reduce the launch speed to fit the requested fraction of the optimal flight time.
   A barrel without a projectile aims straight at speed one. Optional outputs give seconds of flight, distance
   in world units, speed and whether the straight solver was selected. A ballistic fallback still leaves
   linear false. */
bool __fastcall weapon_barrel_aim(
	long weapon_index, short barrel_index, point3f const *origin, point3f const *target,
	real const *time_scale, bool high_arc, vector3f *direction, real *time, real *distance, real *speed_out,
	bool *linear);

/* Resets all triggers and magazines to idle and clears the animation the weapon plays for its holder.
   The weapon's own state stays unchanged. */
void __stdcall weapon_clear_triggers_and_magazines(long weapon_index);

/* Requests a new weapon state and its animation and returns true if the current state allows the request
   or force bypasses the check. The weapon wakes even if the request fails.
   An accepted request notifies the holder even if no animation starts. The state changes only if the
   animation state accepts the request. For idle, the names alone suffice even if no clip starts. */
bool __fastcall weapon_change_state_and_animation(long weapon_index, long state, bool force);

/* Requests idle and returns true if the weapon is in _weapon_state_stowing.
   A failed animation request still gives true. Other weapon states give false. */
bool __fastcall weapon_cancel_stowing(long weapon_index);

/* Tries to reload a magazine and returns true if the reload starts.
   An invalid magazine or a refused reload gives false.
   Success resets the triggers and, except for interruptible reloads, the barrels. */
bool __fastcall weapon_reload_and_reset_triggers(long weapon_index, long magazine_index);

/* Tries to play the named weapon animation for its holder and returns true if it starts.
   It clears the previous animation even if the new one fails.
   It looks up the name in the weapon's animation graph for the player's character, first among the overlays. */
bool __stdcall weapon_play_holder_animation(long weapon_index, long animation_name);

/* Requests that the weapon be put away and returns true if the current state allows it or immediate
   bypasses the check. On acceptance, state_ticks blocks firing until the first-person put-away
   animation reaches its interrupt event or ends, whichever comes first. This delay applies even
   if the weapon state stays the same.
   A refused request still resets the triggers and starts the barrels' recovery. */
bool __stdcall weapon_begin_stow(long weapon_index, bool immediate);

/* Ends the reloads of a weapon that is interrupted. Only single-stage reloads past halfway to the load event
   add their rounds. The test also passes when both load timers are already NONE. All magazines and triggers
   then return to idle. */
void __fastcall weapon_finish_late_reloads(long weapon_index);

/* Sets the total of each magazine, loaded and in reserve, from an array of counts. Loaded rounds stay loaded as
   far as the total allows, and the rest goes into the reserve up to its limit. */
void __fastcall weapon_assign_ammunition_per_magazine(long weapon_index, short const *rounds);

/* Sets the remaining battery charge or the fill level of the first magazine.
   The fraction is clamped to 0 through 1. Battery use becomes one minus that fraction.
   Other weapons load that fraction of the first magazine's capacity. The reserve gets the previous
   total minus the new load, limited to zero through the reserve capacity. */
void __fastcall weapon_set_ammunition_fraction(long weapon_index, real fraction);

/* Fills the HUD's snapshot of the weapon: heat, battery, barrel cycle, rounds, charge and lock. */
void __fastcall weapon_get_status(long weapon_index, s_weapon_status *status);

/* Looks up a model input by its string ID and returns true if the name is recognized.
   The outputs give its value from zero to one and whether it is positive.
   An unknown name returns false without writing either output. */
bool __stdcall weapon_get_function_value(long weapon_index, long function_name, real *function_value, bool *active);

/* Fills reserves and returns true if the last matching weapon magazine checked supplies rounds
   or a pickup conversion matches a magazine with room. Writes the total transferred to rounds.
   For matching weapons, only magazines with room are checked. The last one can give false even
   if an earlier magazine gained rounds. A conversion can give true even for zero rounds.
   The pickup sound plays only for a local pickup (user_index other than NONE).
   Distributed clients leave pickup decisions to the host, set rounds to zero and return false. */
bool __stdcall weapon_take_ammunition_from_object(
	long weapon_index, long pickup_index, long unit_index, long user_index, short *rounds);

/* Accounts for a barrel's shot attempt and queues successful shots for weapon_fire_pending_barrels.
   Extra shots increase the round cost. An accepted attempt adds heat once and applies any battery
   cost once, even if the battery fails. A battery failure prevents the shots without refunding rounds. */
void __stdcall weapon_barrel_take_shot(long weapon_index, short barrel_index);

/* Fires each barrel with a pending shot once. A barrel can create projectiles and can deal
   damage around the muzzle even without a projectile. Clears each barrel's pending flag
   after firing it, then clears the weapon's flag. */
void __stdcall weapon_fire_pending_barrels(long weapon_index);

/* Fires pending shots from awake weapons after object updates. */
void __fastcall weapons_fire_pending_shots();

#endif
