// @flags /O2 /arch:SSE /Gr
// A weapon turns its holder's controls into shots, reloads and animations. weapon_tick updates
// animations, heat, magazines, triggers and barrels in that order and queues successful shots.
// weapons_fire_pending_shots fires them after physics and again after deferred updates.
// A fire event from the network attempts its shot and fires any pending shots at once.
// Some projectiles spawn only on the host.
// weapon_tick is the place to start. It stands after the smaller functions that it uses.
//
// The functions before weapon_tick cover damaged barrels, ammunition and batteries, zoom, what a weapon
// allows its holder, aiming at a target for the AI, reloading and chambering, charging and lock-on,
// first-person animations, the snapshot for the heads-up display (HUD) and the setup of a new weapon.
// weapon_drain_battery_on_kill uses battery power for certain melee kills in campaign.
// weapon_barrel_take_shot checks the attempt, spends player-held rounds and selects any firing effect.
// weapon_barrel_create_projectiles works out the aim, spread and damage around the muzzle.
// weapon_take_ammunition_from_object handles pickups. weapon_get_function_value supplies the model
// with values such as the ammunition digits and the progress of arming a bomb.
//
// A tag is a definition stored in the map.
// A unit is a character or vehicle. An actor is the AI that controls a unit.
// A trigger interprets a pull. A barrel decides when to shoot, which muzzle to use and what to fire.
// A burst lasts until the barrel pauses to recover. Chambering prepares the next round to fire.
// A player holds the trigger for half a second with a recent target to lock on. The target can change during that time.
// The shot can then follow the target.
// A muzzle marker is a named position and direction on the visible model.
// A dry fire is a rejected shot attempt. Only barrels with firing effects record it.
// More weapon queries are in weapon_holder.cpp and weapon_target_lock.cpp.

#include "tag_groups.h"
#include "angles.h"
#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "weapon_definition.h"
#include "tag_links.h"
#include "unit_record.h"
#include "actor_datum.h"
#include "projectile_datum.h"
#include "object_iterator.h"
#include "player_datum.h"
#include "player_hud_markers.h"
#include "object_datum.h"
#include "object_dispatch.h"
#include "x87_round.h"
#include "globals.h"
#include "object_markers.h"
#include "model_tag.h"
#include <math.h>
#include <string.h>
#include "animation_graph_lookups.h"
#include "effects.h"
#include "animation_state.h"
#include "unit_requests.h"
#include "unit_weapon_views.h"
#include "object_tag_definitions.h"
#include "bit_vector.h"
#include "axis_rotation.h"
#include "normalize3d.h"
#include "vector_products.h"

#include "weapons.h"
#include "weapon_status.h"
#include "record_pool.h"
#include "sound_play_requests.h"
#include "weapon_magazine_busy.h"
#include "game_engine_shared_rules.h"
#include "simulation_entity_create.h"
#include "weapon_holder.h"
#include "weapon_target_lock.h"
#include "effect_instances.h"
#include "projectiles.h"
#include "first_person_weapon_lookup.h"
#include "unit_actions.h"
#include "unit_dual_wielding.h"
#include "unit_weapon_queries.h"
#include "first_person_users.h"
#include "unit_weapon_zoom.h"
#include "object_queries.h"
#include "unit_object_type.h"
#include "simulation_objects.h"
#include "simulation_object_state.h"
#include "object_placement_data.h"
#include "layout_checks.h"
#include "scenario_object_placement.h"
#include "location_queries.h"
#include "unit_accessors.h"
#include "hud_messages.h"
#include "object_attachment.h"
#include "object_placement_flags.h"
#include "items.h"
#include "equipment.h"
#include "ctf_assault.h"
#include "player_marker_activity.h"
#include "object_base_type.h"
#include "object_deletion.h"
#include "simulation_event_senders.h"
#include "object_lifecycle.h"
#include "curve_tables.h"
#include "player_control_view.h"
#include "player_lifecycle.h"
#include "machine_object_type.h"
#include "moving_platform_velocity.h"
#include "unit_eye_position.h"
#include "collision_queries.h"
#include "aim_assist.h"
#include "actor_firing_patterns.h"
#include "game_loop.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "random_numbers.h"
#include "vector_angle_and_perpendicular.h"
#include "object_nodes_access.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "damage.h"
#include "damage_report.h"
#include "simulation_event_shots.h"
#include "animation_playback_sampling.h"
#include "value_limits.h"
#include "ai_team_sides.h"

// Requests an appearance for one region (part of the model) or, for NONE, all regions.
// Each region's bit in bit_mask sets its flag at bit_index. If no appearance matches, it tries again with all flags
// clear, and failing that the current one stays.
// The declaration is separate because object_regions.h declares a different view of the object header.
void __stdcall object_set_region_state_flag(long object_index, long region_index, long bit_index, long bit_mask);

// pull_direction records which way the analog trigger last moved. It starts still.
// Blocked input resets it to still when an idle press-and-hold trigger checks its input.
enum
{
	_weapon_pull_falling = -1,
	_weapon_pull_still = 0,
	_weapon_pull_rising = 1
};

enum
{
	k_weapon_marker_capacity = 64, // The most muzzle markers that one lookup returns.
	// input_index of s_weapon_trigger_definition: the button that works the trigger.
	_weapon_input_primary = 0,
	_weapon_input_secondary = 1,
	_weapon_input_third = 2,
	k_weapon_input_count = 3,
	_weapon_firing_permutation_bit = 0, // A permutation is one appearance of a model region.
	k_weapon_recent_fire_ticks = 1,
	k_weapon_display_radix = 10,
	k_ammunition_modifier_divisor = 2,
	k_barrel_timer_limit = 127,
	k_hold_tick_limit = 255,
	// Both thresholds are on the scale of trigger_pull, 0 to 255.
	k_pull_reversal_threshold = 20,
	k_full_pull_threshold = 250,
	// The masks of has_detected_press and has_detected_hold in s_weapon_trigger::flags.
	k_trigger_detected_press = 8,
	k_trigger_detected_hold = 0x10
};

#define k_weapon_digit_scale 0.1f
#define k_fan_half_spacing 0.5f
#define k_weapon_lock_seconds 0.5f // duration of a lock-on attempt
#define k_weapon_byte_scale 255.0f
#define k_weapon_placement_lift 0.05f // world units
#define k_barrel_cycle_ticks 7.0f // About the ticks of one barrel_cycle at full firing level.
#define k_kill_battery_cost 0.1f // the share of the battery that a melee kill uses
#define k_reduced_kill_drain_scale 0.25f // for a kill of a unit of the Flood or the Sentinels

// The muzzle markers of the two barrels if the tag names none, and the flags for the weapon's own animations.
enum
{
	_weapon_default_marker_0 = 0xf0000db,
	_weapon_default_marker_1 = 0x110000dc,
	// Both weapon sets pass bit 7 through to animation_set. Neither it nor animation_lookup tests it.
	k_weapon_animation_flags = 0x80 | k_animation_set_tries_default_set_flag,
	k_weapon_idle_animation_flags = k_weapon_animation_flags | k_animation_set_accepts_names_flag |
		k_animation_set_clears_first_flag,
	k_weapon_playback_flags = k_channel_scripted | k_channel_without_effects_flag | k_channel_plays_flag,
	k_weapon_chamber_event = 1 << _animation_event_primary
};

// Masks for object_flags.
enum
{
	k_weapon_hidden = 1 << _object_hidden_bit,
	k_weapon_exempt_from_cleanup = 0x8000 // is_exempt_from_cleanup in object_base_type.cpp
};

// The masks select bits in status_flags. The two clear masks apply to its low byte alone.
enum
{
	_weapon_pending_shot_bit,
	_weapon_overheated_bit,
	_weapon_started_recovery_bit,
	_weapon_second_barrel_overheat_pending_bit,
	_weapon_switch_effect_handled_bit,
	k_weapon_pending_shot = 1 << _weapon_pending_shot_bit,
	k_weapon_overheated = 1 << _weapon_overheated_bit,
	k_weapon_started_recovery = 1 << _weapon_started_recovery_bit,
	k_weapon_switch_effect_handled = 1 << _weapon_switch_effect_handled_bit,
	k_weapon_clear_second_barrel_overheat = 0xff ^ (1 << _weapon_second_barrel_overheat_pending_bit),
	k_weapon_clear_overheat = 0xff ^ (k_weapon_overheated | k_weapon_started_recovery)
};

enum
{
	k_barrel_clear_pending_shot = 0xff ^ k_barrel_pending_shot
};

enum
{
	_unit_project_aim_origin_bit = 3 // In a unit tag's flags, moves the shot's origin onto the aim line through the eyes.
};

// Names of the model inputs that weapon_get_function_value returns. A model input is a value from 0 to 1 that the
// model can show, such as the heat or a digit of the ammunition count. Each number is a string handle that stands
// for the name (see string_handles.h).
enum
{
	_weapon_function_enabled_output = 0x1d0007ba,
	_weapon_function_battery_used = 0x03000577,
	_weapon_function_heat = 0x04000567,
	_weapon_function_switch = 0x05000081,
	_weapon_function_battery_ready = 0x09000568,
	_weapon_function_bomb_armed = 0x0d0006e7,
	_weapon_function_bomb_arming = 0x0e0006e6,
	_weapon_function_bomb_unarmed = 0x0f0006e5,
	_weapon_function_bomb_arming_progress = 0x120006e4,
	_weapon_function_recent_fire_0 = 0x0e000572,
	_weapon_function_recent_fire_1 = 0x10000573,
	_weapon_function_charge_0 = 0x0f000574,
	_weapon_function_charge_1 = 0x11000575,
	_weapon_function_magazine_fraction_0 = 0x1200056a,
	_weapon_function_magazine_fraction_1 = 0x1400056d,
	_weapon_function_firing_level_0 = 0x14000570,
	_weapon_function_firing_level_1 = 0x16000571,
	_weapon_function_shot_pulse_0 = 0x1500056e,
	_weapon_function_shot_pulse_1 = 0x1700056f,
	_weapon_function_primary_pressed = 0x14000578,
	_weapon_function_secondary_pressed = 0x16000579,
	_weapon_function_rounds_ones = 0x1700056b,
	_weapon_function_rounds_tens = 0x1700056c
};

// Each macro reads one field of a trigger, a barrel or its definition: TRIGGER_FLAGS(trigger) is trigger->flags, and
// BARREL_FIELD(real, barrel, shot_output) is barrel->shot_output. The byte addressing keeps the reads separate when the
// compiler optimizes the firing loop.
#define TRIGGER_SHORT(trigger, field) (*(short *)((byte *)(trigger) + offsetof(s_weapon_trigger_definition, field)))
#define TRIGGER_CHARGE_SCALE(trigger) (*(real *)((byte *)(trigger) + offsetof(s_weapon_trigger_definition, charge_output_scale)))
#define TRIGGER_FLAGS(trigger) (*(dword *)((byte *)(trigger) + offsetof(s_weapon_trigger, flags)))
#define BARREL_SETTING(type, definition, field) (*(type *)((byte *)(definition) + offsetof(s_weapon_barrel_definition, field)))
#define BARREL_FIELD(type, barrel, field) (*(type *)((byte *)(barrel) + offsetof(s_weapon_barrel, field)))

// How a shot attempt can end, which selects its effect: a shot, an accepted attempt that the battery fails, which
// refunds no rounds, or a dry fire.
enum
{
	_firing_effect_shot,
	_firing_effect_failure,
	_firing_effect_dry_fire,
	k_firing_effect_count
};

// Each entry gives an effect and recoil damage for each outcome of a shot attempt.
// The attempt count is fixed for equal limits, otherwise random from the minimum up to
// but excluding the maximum. A nonpositive count skips the entry unless it repeats the last one.
struct s_weapon_firing_effect
{
	short minimum_attempts;
	short maximum_attempts;
	s_tag_reference effects[k_firing_effect_count];
	s_tag_reference recoil_damage[k_firing_effect_count];
};
CHECK_OFFSET(s_weapon_firing_effect, effects, 4);
CHECK_OFFSET(s_weapon_firing_effect, recoil_damage, 0x1c);
CHECK_SIZE(s_weapon_firing_effect, 0x34);

// What a barrel keeps from tick to tick. weapon_holder.cpp reads state as an unsigned byte through
// s_weapon_barrel_view. The reals from firing_level to kick_fraction run from 0 to 1.
struct s_weapon_barrel
{
	char timer; // Waiting ticks since the last attempt. Starts and tops out at 127.
	char state; // e_barrel_states
	short ticks; // Ticks left in this phase of recovery.
	union
	{
		word flags;
		byte flags_low;
		struct
		{
			word is_fire_requested : 1;
			word has_pending_shot : 1;
			word is_disabled : 1;
			word uses_firing_permutation : 1;
			word : 1;
			word is_damaged : 1;
			word has_dry_fired : 1;
			word has_unreported_dry_fire : 1;
			word : 8;
		};
	};
	word burst_shot_count;
	word used_firing_effects; // One bit per entry selected in this round, including skipped entries.
	short firing_effect_index; // The entry in use.
	short firing_effect_attempts_remaining; // Attempts before the next entry is chosen.
	short shots_since_tracer; // This counts projectile attempts since the last tracer, a round that shows its path.
	real firing_level; // Rises during a burst and sets the rate of fire between its limits.
	// shot_pulse and shot_output are model inputs. Each rises only if its setting in the barrel definition is positive.
	// An attempt that the battery fails still counts as accepted.
	real shot_pulse; // Rises to 1 on acceptance or chambering, then decays.
	real shot_output; // Rises to 1 on acceptance, then decays.
	real spread_fraction; // Place between the minimum and maximum spread.
	real kick_fraction; // Input to the curve that sets the player's view kick.
	// Shots owed beyond the one per attempt. On a barrel faster than one shot per tick, each shot that is due adds the
	// full number of shots per tick. Each accepted extra shot takes one away.
	real shots_due;
	real recovery_tick_remainder; // Fractions of a tick that whole ticks of recovery left over so far.
	// Shots beyond the first in the last accepted attempt, even on battery failure. Only the first muzzle to compute
	// its projectile count includes them.
	short extra_shots;
	byte marker_counter; // Selects the muzzle of a cycling barrel. Advances once per accepted attempt, extras included.
	byte unknown2f[0x30 - 0x2f];
	long effect_index; // Last firing effect saved for reuse, or NONE. It may have ended.
};
CHECK_OFFSET(s_weapon_barrel, flags, 0x4);
CHECK_OFFSET(s_weapon_barrel, used_firing_effects, 0x8);
CHECK_OFFSET(s_weapon_barrel, firing_effect_index, 0xa);
CHECK_OFFSET(s_weapon_barrel, firing_effect_attempts_remaining, 0xc);
CHECK_OFFSET(s_weapon_barrel, shots_since_tracer, 0xe);
CHECK_OFFSET(s_weapon_barrel, firing_level, 0x10);
CHECK_OFFSET(s_weapon_barrel, shot_output, 0x18);
CHECK_OFFSET(s_weapon_barrel, spread_fraction, 0x1c);
CHECK_OFFSET(s_weapon_barrel, kick_fraction, 0x20);
CHECK_OFFSET(s_weapon_barrel, shots_due, 0x24);
CHECK_OFFSET(s_weapon_barrel, extra_shots, 0x2c);
CHECK_OFFSET(s_weapon_barrel, marker_counter, 0x2e);
CHECK_OFFSET(s_weapon_barrel, effect_index, 0x30);
CHECK_SIZE(s_weapon_barrel, 0x34);

// What a trigger keeps from tick to tick. Timed release does not end when the timer reaches zero.
struct s_weapon_trigger
{
	char state; // e_trigger_states
	byte unknown01;
	short timer; // Ticks left in the current charge, hold, release or lock phase.
	union
	{
		dword flags;
		struct
		{
			// The next pull may request a shot on once-per-pull, zoom-select and lock-on triggers.
			// While idle, letting go or blocking input sets it. A shot on release with a lock leaves it as it is.
			dword is_rearmed : 1;
			dword : 2;
			dword has_detected_press : 1; // This pull has already counted as a press.
			dword has_detected_hold : 1;
			dword is_requesting_fire : 1;
			dword is_replicated_charge : 1; // Started by the holder on another machine.
			dword is_forced_down : 1; // Held by a script.
			dword : 24;
		};
	};
	long effect_index;
};
CHECK_OFFSET(s_weapon_trigger, flags, 4);
CHECK_SIZE(s_weapon_trigger, 0xc);

// The first k_weapon_control_* bits of weapons.h as single fields. Reload checks and model inputs read the
// primary and secondary trigger buttons. Automatic reloads also check whether trigger input is blocked.
struct s_weapon_control_bits
{
	word toggle_switch : 1;
	word is_primary_pressed : 1;
	word is_secondary_pressed : 1;
	word replicated_primary : 1;
	word replicated_secondary : 1;
	word blocks_trigger_input : 1;
	word : 10;
};
CHECK_SIZE(s_weapon_control_bits, 2);

// The whole weapon object. s_weapon_firing_view in weapons.h explains the fields that other files share.
// The holder supplies input_commands. The weapon's pending flag tells the update loop to check its barrels.
// Its s_object_common_datum prefix supplies location and position. The optional animation state sits
// in a separate block at animation_state_offset bytes from the start of the object.
struct s_weapon
{
	long definition_index;
	dword object_flags;
	byte unknown008[0x14 - 8];
	long parent_index;
	byte unknown018[0x12a - 0x18];
	short animation_state_offset;
	union
	{
		byte item_flags;
		struct
		{
			byte in_inventory : 1;
			byte is_stowed : 1;
			byte : 6;
		};
	};
	byte unknown12d[0x154 - 0x12d];
	long unit_index;
	byte unknown158[0x16c - 0x158];
	union
	{
		word status_flags;
		byte status_low;
		struct
		{
			word has_pending_shot : 1;
			word is_overheated : 1;
			word has_started_overheat_recovery : 1;
			word second_barrel_overheat_pending : 1;
			word switch_effect_handled : 1;
			word draw_delay_elapsed : 1;
			word : 10;
		};
	};
	union
	{
		short input_commands;
		s_weapon_control_bits controls;
	};
	byte trigger_pull;
	byte previous_trigger_pull;
	byte pull_baseline;
	char pull_direction;
	char trigger_hold_ticks;
	byte barrel_cycle; // The HUD gets it as a fraction, 0 to 1.
	byte unknown176;
	char target_marker_index; // Entry in the target model's list of aim points, or NONE.
	long state;
	short state_ticks;
	short objective_index;
	real heat;
	real battery_used_fraction;
	real charged_output_fraction;
	real switch_value;
	real switch_target;
	long target_object_index;
	byte unknown198[0x19e - 0x198];
	short draw_delay_ticks;
	byte unknown1a0[2];
	short second_barrel_projectile_multiplier;
	s_weapon_barrel barrels[k_weapon_barrel_slots];
	s_weapon_trigger triggers[k_weapon_trigger_slots];
	s_weapon_magazine magazines[k_weapon_magazine_slots];
	long overheat_effect_index;
	long last_shot_time;
	long last_target_time;
	long animation_graph_index;
	c_animation_in_graph current_animation;
	real playback_time;
};
CHECK_OFFSET(s_weapon, object_flags, 4);
CHECK_OFFSET(s_weapon, item_flags, 0x12c);
CHECK_OFFSET(s_weapon, unit_index, 0x154);
CHECK_OFFSET(s_weapon, status_low, 0x16c);
CHECK_OFFSET(s_weapon, input_commands, 0x16e);
CHECK_OFFSET(s_weapon, controls, 0x16e);
CHECK_OFFSET(s_weapon, barrel_cycle, 0x175);
CHECK_OFFSET(s_weapon, second_barrel_projectile_multiplier, 0x1a2);
CHECK_OFFSET(s_weapon, objective_index, 0x17e);
CHECK_OFFSET(s_weapon, heat, 0x180);
CHECK_OFFSET(s_weapon, charged_output_fraction, 0x188);
CHECK_OFFSET(s_weapon, switch_value, 0x18c);
CHECK_OFFSET(s_weapon, switch_target, 0x190);
CHECK_OFFSET(s_weapon, draw_delay_ticks, 0x19e);
CHECK_OFFSET(s_weapon, overheat_effect_index, 0x244);
CHECK_OFFSET(s_weapon, last_shot_time, 0x248);
CHECK_SIZE(s_weapon, 0x25c);

// The object table's entry for a weapon.
struct s_weapon_header
{
	byte identifier_bytes[2];
	byte flags;
	byte type_cluster_and_size[k_object_header_type_cluster_and_size_bytes];
	s_weapon *weapon;
};

CHECK_SIZE(s_weapon_header, 0xc);

// The low half of the index selects a header. Its pointer leads to the live weapon.
// The definition index selects the tag shared by all weapons of this kind.
#define WEAPON_GET(index) (((s_weapon_header *)g_object_headers->data)[(index) & k_object_pool_index_mask].weapon)
#define WEAPON_DEFINITION(weapon) ((s_weapon_definition *)g_tag_instances[(weapon)->definition_index & k_tag_index_mask].bytes)

// Disables the barrel and returns true if the weapon has that barrel.
// weapon_barrel_can_fire then rejects new requests. The index must be nonnegative.
// @retail 0x100390
bool weapon_barrel_disable(long weapon_index, long barrel_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool result = false;

	if (definition->barrel_count > barrel_index)
	{
		s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
		barrel->is_disabled = true;
		result = true;
	}
	return result;
}

// Marks the barrel as damaged and returns true if the weapon has that barrel.
// Shots can then deflect at one randomly chosen muzzle marker. The index must be nonnegative.
// @retail 0x1003e0
bool weapon_barrel_set_damaged(long weapon_index, long barrel_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool result = false;

	if (definition->barrel_count > barrel_index)
	{
		s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
		barrel->is_damaged = true;
		result = true;
	}
	return result;
}

// Tells whether the weapon has anything left to fire. A depleted battery always counts as empty. Otherwise
// only the first magazine matters, and only if it can hold rounds. Either loaded rounds or this weapon's own
// reserve suffice.
// @retail 0x100f00
bool weapon_has_ammunition(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool result = true;

	if (weapon->battery_used_fraction >= 1.0f)
	{
		result = false;
	}
	else if (definition->magazine_count > 0 && definition->magazines[_first_magazine].rounds_loaded_maximum > 0
		&& weapon->magazines[_first_magazine].rounds_loaded == 0 && weapon->magazines[_first_magazine].rounds_unloaded == 0)
	{
		result = false;
	}
	return result;
}

// Returns the zoom level that follows zoom_level, from NONE (no zoom) through the levels and back to NONE.
// A busy magazine leaves the level as it is. Without zoom levels NONE stays NONE. Any other level that
// the weapon does not have gives zero.
// @retail 0x101010
short weapon_get_next_zoom_level(long weapon_index, short zoom_level)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	if (!weapon_magazine_is_busy(weapon_index, NONE))
	{
		if (zoom_level >= 0 && zoom_level < definition->zoom_level_count - 1)
		{
			zoom_level++;
		}
		else
		{
			zoom_level = zoom_level == definition->zoom_level_count - 1 ? NONE : 0;
		}
	}
	return zoom_level;
}

// Tells whether the weapon has a zoom level to go to and no magazine is busy.
// @retail 0x100f70
bool weapon_can_zoom(long weapon_index)
{
	return weapon_get_next_zoom_level(weapon_index, NONE) != NONE;
}

// Tells whether the weapon has any zoom level. Unlike weapon_can_zoom, this ignores reloading and chambering.
// @retail 0x100fd0
bool weapon_has_zoom(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	return definition->zoom_level_count > 0;
}

// Returns the zoom level's magnification, or 1 for an invalid level.
// Successive levels have equal magnification ratios from the minimum to the maximum. A single level uses the
// minimum. A limit of zero or less counts as 1.
// @retail 0x101090
real weapon_zoom_level_to_scale(long weapon_index, short zoom_level)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	real result = 1.0f;

	if (zoom_level >= 0 && zoom_level < definition->zoom_level_count)
	{
		real fraction;
		real minimum;
		real maximum;

		if (definition->zoom_level_count > 1)
			fraction = (real)zoom_level / (real)(definition->zoom_level_count - 1);
		else
			fraction = 0.0f;
		if (definition->zoom_magnification_minimum > 0.0f)
			minimum = definition->zoom_magnification_minimum;
		else
			minimum = 1.0f;
		if (definition->zoom_magnification_maximum > 0.0f)
			maximum = definition->zoom_magnification_maximum;
		else
			maximum = 1.0f;
		result = (real)pow(maximum / minimum, fraction) * minimum;
	}
	return result;
}

// Tells whether a trigger of the weapon is after a target: waiting for one, locking on, holding a lock or
// searching again after losing it. A fully charged trigger also counts if the weapon has a tracking mode.
// @retail 0x101160
bool weapon_is_tracking_target(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool result = false;

	for (long i = 0; i < definition->trigger_count; i++)
	{
		byte state = weapon->triggers[i].state;
		if (state == _trigger_waiting_for_target || state == _trigger_lost_target || state == _trigger_locking_on ||
			state == _trigger_locked_on || state == _trigger_charged && definition->tracking_mode)
			result = true;
	}
	return result;
}

// Tells whether the weapon has a lock-on trigger that is idle.
// @retail 0x1011d0
bool weapon_is_ready_to_track(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool result = false;

	for (long i = 0; i < definition->trigger_count; i++)
	{
		if (weapon->triggers[i].state == _trigger_idle && definition->triggers[i].behavior == _trigger_behavior_lock_on)
			result = true;
	}
	return result;
}

// Returns true if the weapon normally has to be dropped when it cannot be readied.
// Multiplayer rules can still allow the carrier to stow it when entering a vehicle.
// @retail 0x101240
bool weapon_cannot_be_put_away(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	bool result = TEST_FIELD_BIT(definition->cannot_be_stowed);
	return result;
}

// Tells whether the weapon has longer melee reach and can request a lunge when its holder fires at a distant unit
// with full aim.
// NONE gives false.
// @retail 0x1012c0
bool weapon_is_melee_weapon(long weapon_index)
{
	bool result = false;

	if (weapon_index != NONE)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
		result = TEST_FIELD_BIT(definition->is_melee_weapon);
	}
	return result;
}

// Returns true if the fire button can request a plain melee attack under the weapon's definition.
// @retail 0x101300
bool weapon_has_alternate_melee_input(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	bool result = TEST_FIELD_BIT(definition->has_alternate_melee_input);
	return result;
}

// Tells whether holding the weapon keeps the player from building up the sprint.
// @retail 0x101340
bool weapon_prevents_sprinting(long weapon_index)
{
	bool result = false;

	if (weapon_index != NONE)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
		result = TEST_FIELD_BIT(definition->prevents_sprinting);
	}
	return result;
}

// Tells whether the weapon keeps its holder out of a driver's seat. Multiplayer rules that allow carriers in
// vehicles override the weapon's tag.
// @retail 0x101380
bool weapon_prevents_driver_seat(long weapon_index)
{
	bool result = false;

	if (weapon_index != NONE)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

		result = TEST_FIELD_BIT(definition->prevents_driver_seat);
		if (g_current_game->game_mode == _game_mode_multiplayer && !game_engine_bars_carrier_from_vehicles())
			result = false;
	}
	return result;
}

// Tells whether the weapon keeps its holder out of a gunner's seat. Multiplayer rules that allow carriers in
// vehicles override the weapon's tag.
// @retail 0x1013e0
bool weapon_prevents_gunner_seat(long weapon_index)
{
	bool result = false;

	if (weapon_index != NONE)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

		result = TEST_FIELD_BIT(definition->prevents_gunner_seat);
		if (g_current_game->game_mode == _game_mode_multiplayer && !game_engine_bars_carrier_from_vehicles())
			result = false;
	}
	return result;
}

// Tells whether the weapon, by its definition or its present state, prevents throwing a grenade.
// @retail 0x101440
bool weapon_blocks_grenades(long weapon_index)
{
	bool result = false;

	if (weapon_index != NONE)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
		result = TEST_FIELD_BIT(definition->prevents_grenade_throwing);
		if (weapon->state >= _weapon_state_reload_0 && weapon->state <= _weapon_state_stowing)
			result = true;
	}
	return result;
}

// Tells whether the weapon can be one of two that a unit wields together. Offhand-only weapons also qualify.
// @retail 0x101640
bool weapon_can_dual_wield(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	if (TEST_FIELD_BIT(definition->can_dual_wield) || TEST_FIELD_BIT(definition->is_offhand_only))
		return true;
	return false;
}

// Loads rounds_loaded rounds and puts the rest of rounds_total in reserve. Neither count can fall below zero.
// The reserve is computed before the magazine's capacity limits the loaded count and can exceed its usual maximum.
// @retail 0x101980
void weapon_magazine_set_rounds(long weapon_index, short rounds_loaded, short magazine_index, short rounds_total)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_magazine_definition *magazine_definition = &definition->magazines[magazine_index];
	short loaded = rounds_loaded < 0 ? 0 : rounds_loaded;
	short unloaded = rounds_total - loaded < 0 ? 0 : rounds_total - loaded;

	weapon->magazines[magazine_index].rounds_loaded = loaded > magazine_definition->rounds_loaded_maximum ?
		magazine_definition->rounds_loaded_maximum : loaded;
	weapon->magazines[magazine_index].rounds_unloaded = unloaded;
}

// Gets the name of the marker a barrel fires from, or the default name for that barrel.
// An index outside the two barrel slots gives zero. With that name, object_find_markers
// counts the object's first node (the root of its skeleton) as a match if it finds no marker.
// @retail 0x101b10
long weapon_barrel_get_marker_name(long weapon_index, long barrel_index)
{
	long result = 0;

	if (barrel_index >= 0 && barrel_index < k_weapon_barrel_slots)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

		result = barrel_index ? _weapon_default_marker_1 : _weapon_default_marker_0;
		if (barrel_index < definition->barrel_count)
		{
			s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
			if (barrel_definition->muzzle_marker_name && barrel_definition->muzzle_marker_name != NONE)
				result = barrel_definition->muzzle_marker_name;
		}
	}
	return result;
}

// Tells whether the weapon has no magazines or a barrel with a battery cost per shot.
// @retail 0x101d20
bool weapon_uses_battery(long weapon_index)
{
	bool result = false;
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	if (!definition->magazine_count)
	{
		result = true;
	}
	else
	{
		short i = 0;
		long count = definition->barrel_count;
		if (i < count)
		{
			s_weapon_barrel_definition *barrels = definition->barrels;
			do
			{
				if (barrels[i].battery_cost_per_shot > 0.0f)
				{
					result = true;
					break;
				}
			}
			while (++i < count);
		}
	}
	return result;
}

// Returns true during the opening stage of a staged reload, which loads no rounds.
// @retail 0x1029d0
bool weapon_is_starting_staged_reload(long weapon_index, short magazine_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);

	return weapon->magazines[magazine_index].state == _magazine_reload_first_stage;
}

// Returns the weapon at an index, as WEAPON_GET does. The index and header lookup stay separate to match the
// original's code.
static inline s_weapon *weapon_get_unchecked(long weapon_index)
{
	long index = weapon_index & k_object_pool_index_mask;
	s_weapon_header *headers = (s_weapon_header *)g_object_headers->data;
	return headers[index].weapon;
}

// Releases a fully charged trigger. Without a release_time it requests a charged shot from the second barrel, if any,
// and resets the trigger. A positive release_time starts a timed release instead. No code fires when that timer
// expires. The shot never comes, and the trigger stays in this state until something else resets it, such as
// weapon_begin_stow. This is a fault of the original game (docs/notes/original_faults.md).
// @retail 0x102e10
void weapon_trigger_fire_charged_shot(long weapon_index, short trigger_index)
{
	s_weapon *weapon = weapon_get_unchecked(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_trigger_definition *trigger_tag_entry = &definition->triggers[trigger_index];

	if (trigger_tag_entry->release_time > 0.0f)
	{
		long ticks = real_to_long((real)g_game_time_globals->ticks_per_second * trigger_tag_entry->release_time);
		weapon = weapon_get_unchecked(weapon_index);
		weapon->triggers[trigger_index].state = _trigger_timed_release;
		weapon->triggers[trigger_index].timer = (short)ticks;
	}
	else
	{
		short barrel_index = trigger_tag_entry->second_barrel_index;
		if (barrel_index != NONE)
		{
			s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
			barrel->is_fire_requested = true;
		}
		weapon = weapon_get_unchecked(weapon_index);
		weapon->triggers[trigger_index].state = _trigger_idle;
		weapon->triggers[trigger_index].timer = 0;
		s_weapon_trigger *trigger = &weapon_get_unchecked(weapon_index)->triggers[trigger_index];
		trigger->has_detected_press = false;
		trigger->has_detected_hold = false;
	}
}

// Clears the mark of a refused shot on a barrel that is not firing.
// @retail 0x102f70
void weapon_barrel_clear_dry_fire(long weapon_index, short barrel_index)
{
	if (barrel_index >= 0 && barrel_index < k_weapon_barrel_slots)
	{
		s_weapon_barrel *barrel = &WEAPON_GET(weapon_index)->barrels[barrel_index];
		if (barrel->state != _barrel_firing)
			barrel->has_dry_fired = false;
	}
}

// Tells whether the trigger may start to charge. The battery needs some charge left, and the second barrel has to
// be idle if the trigger has one.
// @retail 0x103a90
bool weapon_trigger_can_charge(long weapon_index, short trigger_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_trigger_definition *trigger_tag_entry = &definition->triggers[trigger_index];
	bool result = true;

	if (trigger_tag_entry->second_barrel_index != NONE)
	{
		short barrel_index = trigger_tag_entry->second_barrel_index;

		if (barrel_index < definition->barrel_count && weapon->barrels[barrel_index].state != _barrel_idle)
			result = false;
	}
	if (weapon->battery_used_fraction >= 1.0f)
		result = false;
	return result;
}

// Moves the rounds of a second weapon of the same kind into the reserve, as far as there is room, and swaps
// their batteries if the second weapon has more charge left.
// @retail 0x101740
void weapon_merge_ammunition(long weapon_index, long other_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon *other = WEAPON_GET(other_index);

	object_wake_with_parents(weapon_index);
	object_wake_with_parents(other_index);
	if (weapon->definition_index == other->definition_index)
	{
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

		for (long i = 0; i < definition->magazine_count; i++)
		{
			s_weapon_magazine_definition *magazine_definition = &definition->magazines[i];
			s_weapon_magazine *magazine = &weapon->magazines[i];
			s_weapon_magazine *other_magazine = &other->magazines[i];

			if (magazine->rounds_unloaded < magazine_definition->rounds_unloaded_maximum && other_magazine->rounds_unloaded > 0)
			{
				long space = magazine_definition->rounds_unloaded_maximum - magazine->rounds_unloaded;
				short count = (short)(other_magazine->rounds_unloaded <= space ? other_magazine->rounds_unloaded : space);
				magazine->rounds_unloaded += count;
				other_magazine->rounds_unloaded -= count;
			}
			if (magazine->rounds_unloaded < magazine_definition->rounds_unloaded_maximum && other_magazine->rounds_loaded > 0)
			{
				long space = magazine_definition->rounds_unloaded_maximum - magazine->rounds_unloaded;
				short count = (short)(other_magazine->rounds_loaded <= space ? other_magazine->rounds_loaded : space);
				magazine->rounds_unloaded += count;
				other_magazine->rounds_loaded -= count;
			}
		}
		if (weapon->battery_used_fraction > other->battery_used_fraction)
		{
			real battery_used_fraction = weapon->battery_used_fraction;
			weapon->battery_used_fraction = other->battery_used_fraction;
			other->battery_used_fraction = battery_used_fraction;
		}
	}
}

// Sets or clears a script's request to hold the trigger down and wakes the weapon.
// When input is allowed, weapon_tick treats the trigger as pressed. The request supplies
// no analog pull to distinguish a press from a hold. NONE and triggers that the weapon lacks are ignored.
// @retail 0x102a00
void weapon_trigger_set_forced_down(long weapon_index, long trigger_index, bool forced_down)
{
	if (weapon_index != NONE)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);

		if (trigger_index >= 0 && trigger_index < WEAPON_DEFINITION(weapon)->trigger_count)
		{
			s_weapon_trigger *trigger = &weapon->triggers[trigger_index];

			if (forced_down)
				trigger->is_forced_down = true;
			else
				trigger->is_forced_down = false;
			object_wake_with_parents(weapon_index);
		}
	}
}

// Resets the barrel to idle and clears its timer and burst shot count.
// The barrel also clears its fire request unless its definition says to keep it.
// @retail 0x103dd0
void weapon_barrel_reset(long weapon_index, short barrel_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
	s_weapon_barrel *barrel = &weapon->barrels[barrel_index];

	barrel->timer = 0;
	barrel->burst_shot_count = 0;
	barrel->state = _barrel_idle;
	if (!TEST_FIELD_BIT(barrel_definition->keeps_fire_request))
	{
		barrel = &WEAPON_GET(weapon_index)->barrels[barrel_index];
		barrel->is_fire_requested = false;
	}
}

// Raises shot_pulse, an input of the model, to 1 at the chambering animation's frame event instead of on the
// shot if the barrel pulses on chambering and has a positive pulse setting. The pulse then decays.
// @retail 0x105740
void weapon_on_chambering_frame_event(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);

	switch (weapon->state)
	{
	case _weapon_state_chamber_0:
	{
		s_weapon_barrel_definition *barrel_definition = &WEAPON_DEFINITION(weapon)->barrels[_weapon_barrel_0];
		if (barrel_definition->shot_pulse_setting > 0.0f && TEST_FIELD_BIT(barrel_definition->pulses_on_chambering))
			weapon->barrels[_weapon_barrel_0].shot_pulse = 1.0f;
		break;
	}
	case _weapon_state_chamber_1:
	{
		s_weapon_barrel_definition *barrel_definition = &WEAPON_DEFINITION(weapon)->barrels[_weapon_barrel_1];
		if (barrel_definition->shot_pulse_setting > 0.0f && TEST_FIELD_BIT(barrel_definition->pulses_on_chambering))
			weapon->barrels[_weapon_barrel_1].shot_pulse = 1.0f;
		break;
	}
	}
}

// Returns the first-person animation state for this reload phase, or NONE between stages.
// Only the first stage of a staged reload uses the same animation state for empty and partial magazines.
// @retail 0x105ba0
long weapon_reload_first_person_state(short reload_state, bool empty)
{
	long result = NONE;

	switch (reload_state)
	{
	case _magazine_reload:
		result = empty ? _first_person_reload_empty : _first_person_reload_partial;
		break;
	case _magazine_reload_first_stage:
		result = _first_person_reload_first_stage;
		break;
	case _magazine_reload_later_stage:
		result = empty ? _first_person_reload_later_stage_empty : _first_person_reload_later_stage_partial;
		break;
	case _magazine_between_stages:
		break;
	default:
		__assume(0);
	}
	return result;
}

// Clears the animation the weapon plays for its holder.
// @retail 0x105be0
void weapon_animation_clear(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	// Both indices are cleared through one reference to the current animation to match the original's code.
	c_animation_in_graph &animation = weapon->current_animation;

	animation.graph_index = NONE;
	animation.index = NONE;
	weapon->playback_time = 0.0f;
	weapon->animation_graph_index = NONE;
}

// Returns the unit that has the weapon in its inventory, or NONE. weapon_get_owner_unit_index below gives the
// same without the test of the stored index. Both forms stand to match the original's code.
static inline long weapon_inventory_unit_get(long weapon_index)
{
	s_weapon *weapon = weapon_get_unchecked(weapon_index);
	long result = NONE;

	if (TEST_FIELD_BIT(weapon->in_inventory) && weapon->unit_index != NONE)
		result = weapon->unit_index;
	return result;
}

// Tells whether the holding player has unlimited ammunition by the rules of the multiplayer game.
// @retail 0x106030
bool weapon_has_infinite_ammunition(long weapon_index)
{
	bool result = false;

	if (g_current_game->game_mode == _game_mode_multiplayer)
	{
		long unit_index = weapon_inventory_unit_get(weapon_index);

		if (unit_index != NONE)
		{
			s_unit_record *unit = UNIT_RECORD_AT(unit_index);
			long player_index = unit->controlling_player;

			if (unit->controlling_player != NONE && game_engine_player_has_infinite_ammunition(player_index))
				result = true;
		}
	}
	return result;
}

// Adds the weapon's reserve for this magazine to rounds. With unlimited ammunition it adds a full reserve, or
// nothing if the weapon's definition lacks the magazine.
static __forceinline void weapon_magazine_add_reserve_rounds(s_weapon *weapon, long magazine_index, bool infinite, long &rounds)
{
	if (infinite)
	{
		if (WEAPON_DEFINITION(weapon)->magazine_count > magazine_index)
			rounds += WEAPON_DEFINITION(weapon)->magazines[magazine_index].rounds_unloaded_maximum;
	}
	else
	{
		rounds += weapon->magazines[magazine_index].rounds_unloaded;
	}
}

// Counts reserve rounds for one magazine. Unless weapon_only is set, the count includes
// the same magazine on the holder's other weapons of the same kind.
// Unlimited ammunition counts each reserve as full if the weapon's definition has the magazine.
// @retail 0x1008f0
long weapon_get_reserve_rounds(long magazine_index, long weapon_index, bool weapon_only)
{
	long rounds = 0;
	s_weapon *weapon = weapon_get_unchecked(weapon_index);

	// This weapon comes first. The loop below adds only reserves from matching weapons.
	// The byte offset of the magazine stands to match the original's code.
	long magazine_offset = magazine_index * sizeof(s_weapon_magazine);
	bool infinite = weapon_has_infinite_ammunition(weapon_index);
	{
		if (infinite)
		{
			if (WEAPON_DEFINITION(weapon)->magazine_count > magazine_index)
				rounds += WEAPON_DEFINITION(weapon)->magazines[magazine_index].rounds_unloaded_maximum;
		}
		else
		{
			s_weapon_magazine const *magazine =
				(s_weapon_magazine const *)((byte const *)weapon->magazines + magazine_offset);
			rounds += magazine->rounds_unloaded;
		}
	}

	if (weapon->unit_index != NONE && !weapon_only)
	{
		s_unit_record *unit = UNIT_RECORD_AT(weapon->unit_index);

		for (long i = 0; i < k_unit_weapon_slot_count; i++)
		{
			long other_index = unit->weapon_object_indices[i];

			if (other_index != NONE && other_index != weapon_index)
			{
				s_weapon *other = weapon_get_unchecked(other_index);
				if (other->definition_index == weapon->definition_index)
				{
					weapon_magazine_add_reserve_rounds(other, magazine_index, infinite, rounds);
				}
			}
		}
	}
	return rounds;
}

// Counts the rounds for a magazine, loaded and in reserve. weapon_only has the same meaning as in
// weapon_get_reserve_rounds.
// @retail 0x100b40
long weapon_get_total_rounds(long magazine_index, long weapon_index, bool weapon_only)
{
	s_weapon_magazine *magazine = &WEAPON_GET(weapon_index)->magazines[magazine_index];

	return weapon_get_reserve_rounds(magazine_index, weapon_index, weapon_only) + magazine->rounds_loaded;
}

// Starts the first stage of a barrel's recovery, during which it cannot fire. That follows a burst, any attempt
// to put the weapon away, even a refused one, and an attempted shot from the network.
// Fractions of a tick carry over to later recoveries.
// @retail 0x103e60
void weapon_barrel_begin_recovery(long weapon_index, short barrel_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
	s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
	real total = (real)g_game_time_globals->ticks_per_second * barrel_definition->recovery_time;
	real partial = (1.0f - barrel_definition->late_recovery_fraction) * total;
	long ticks = (long)floor(partial);
	real fraction = (real)(total - floor(total));

	barrel->recovery_tick_remainder += fraction;
	if (barrel->recovery_tick_remainder >= 1.0f)
	{
		real whole = (real)floor(barrel->recovery_tick_remainder);
		barrel->recovery_tick_remainder -= whole;
		ticks += (long)whole;
	}
	barrel->ticks = (short)ticks;
	barrel->state = _barrel_recovering;
}

// Starts late recovery, when the barrel can already accept a request for the next shot.
// If this stage lasts no ticks, the barrel resets to idle at once.
// @retail 0x103f60
void weapon_barrel_begin_late_recovery(long weapon_index, short barrel_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
	s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
	long total_ticks = (long)floor(g_game_time_globals->ticks_per_second * barrel_definition->recovery_time);
	long skipped_ticks = (long)floor((1.0f - barrel_definition->late_recovery_fraction) *
		g_game_time_globals->ticks_per_second * barrel_definition->recovery_time);
	long ticks = total_ticks - skipped_ticks;

	barrel->state = _barrel_late_recovery;
	barrel->ticks = (short)ticks;
	if (!ticks)
		weapon_barrel_reset(weapon_index, barrel_index);
}

// Plays the sound of an animation frame event at its marker, or at the root of the weapon.
// @retail 0x105dd0
void __stdcall weapon_animation_sound_event(long weapon_index, real frame, s_animation_frame_event const *event)
{
	if (event->category == _animation_event_category_sound && event->tag_index != NONE)
	{
		s_object_marker marker;

		if (event->marker_name == NONE || event->marker_name == _marker_unspecified ||
			object_find_markers(weapon_index, event->marker_name, &marker, 1, false) < 1)
		{
			marker.node_index = 0;
			marker.node_matrix.position = *g_real_math_origin3d;
			marker.node_matrix.forward = *g_real_math_forward3d;
		}
		sound_play_on_node(weapon_index, marker.node_index, &marker.node_matrix.position, &marker.node_matrix.forward,
			1.0f, event->tag_index);
	}
}

// Records the holder's controls and trigger pull (0 to 1). If the player's first trigger uses lock-on behavior,
// a valid target refreshes the stored target and its time until it locks on. Without one both stay.
// @retail 0x100430
void weapon_set_control_input(long weapon_index, s_weapon_control_flags commands, real trigger_pull)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	weapon->input_commands = (short)commands.bits;
	weapon->trigger_pull = (byte)(long)(trigger_pull * k_weapon_byte_scale);
	if (definition->trigger_count > 0 && definition->triggers[_first_trigger].behavior == _trigger_behavior_lock_on &&
		weapon->triggers[_first_trigger].state != _trigger_locked_on)
	{
		long unit_index = weapon_get_inventory_owner(weapon_index);

		if (unit_index != NONE && UNIT_RECORD_AT(unit_index)->controlling_player != NONE)
		{
			long object_index;
			byte marker_index;

			if (unit_get_lock_on_target(unit_index, &object_index, &marker_index))
			{
				weapon->target_object_index = object_index;
				weapon->target_marker_index = marker_index;
				weapon->last_target_time = g_game_time_globals->game_time;
			}
		}
	}
	if (commands.bits & k_weapon_wake_commands)
		object_wake_with_parents(weapon_index);
}

// Averages the world positions of up to 64 matching muzzle markers and returns true on a match.
// The lookup starts at the object that shows the weapon. It can go on to that object's parent or holder.
// A barrel index outside the two slots gives a zero marker name. If no marker matches that
// name, the visible object's first node counts as a match. Failure leaves point unchanged.
// @retail 0x101b80
bool weapon_barrel_get_position(long weapon_index, short barrel_index, point3f *point)
{
	s_object_marker markers[k_weapon_marker_capacity];
	bool result = false;
	long marker_object_index = weapon_get_visible_object(weapon_index);
	long marker_name = weapon_barrel_get_marker_name(weapon_index, barrel_index);
	short count = object_find_markers(marker_object_index, marker_name, markers, k_weapon_marker_capacity, false);

	if (count > 0)
	{
		*point = *g_real_math_origin3d;
		for (short i = 0; i < count; i++)
		{
			point3f *position = &markers[i].matrix.position;
			point->x = position->x + point->x;
			point->y = position->y + point->y;
			point->z = position->z + point->z;
		}

		real scale = 1.0f / (real)count;
		point->x *= scale;
		point->y *= scale;
		point->z *= scale;
		result = true;
	}
	return result;
}

// Requests streamed animations for the weapon and those the supplied unit needs to use it.
// An animation graph lists the clips for a model. A local player's character can have its own graph.
// A unit without an animation state requests neither its own clips nor that graph.
// @retail 0x1060a0
void weapon_request_animations(long weapon_index, long unit_index)
{
	s_weapon_definition *definition = WEAPON_DEFINITION(WEAPON_GET(weapon_index));

	if (definition->model_index != NONE)
	{
		long graph_index = ((s_model_tag_view *)g_tag_instances[definition->model_index & k_tag_index_mask].bytes)->animation_graph_index;
		if (graph_index != NONE)
			animation_graph_request_all_resources((s_graph_tag *)g_tag_instances[graph_index & k_tag_index_mask].bytes);
	}
	if (unit_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);

		// The unit also stores its optional animation state at a byte offset from the start of the object.
		if (UNIT_RECORD_AT(unit_index)->animation_state_offset != NONE)
		{
			s_animation_state *state = (s_animation_state *)((byte *)unit + unit->animation_state_offset);

			// The unit asks for the urgent clips alone.
			state->resources_request(_string_id_current, definition->animation_weapon_class,
				definition->animation_weapon_type, true, false);
			if (unit->controlling_player != NONE)
			{
				s_player_datum *player = PLAYER_DATUM_AT(unit->controlling_player);

				if (player->user_index != NONE)
				{
					long character_index = player->settings.representation_index;

					if (character_index >= 0 && character_index < definition->player_animation_count)
					{
						s_weapon_player_animation *player_animation = &definition->player_animations[character_index];

						if (player_animation->animation_graph_index != NONE)
							animation_graph_request_all_resources((s_graph_tag *)g_tag_instances[player_animation->animation_graph_index & k_tag_index_mask].bytes);
					}
				}
			}
		}
	}
}

// Requests a weapon effect or sound and returns the effect index, or NONE for a sound or no effect.
// If effect_index still runs the same effect, it restarts without new scales. A new effect
// uses both scales on the visible object. A sound uses only scale_a and plays on the unit that has the weapon
// in its inventory. Outside an inventory it gets NONE for the object.
// @retail 0x1039a0
long weapon_play_effect(long weapon_index, long tag_index, long effect_index, real scale_a, real scale_b)
{
	long result = NONE;

	if (tag_index != NONE)
	{
		long visible_object_index = weapon_get_visible_object(weapon_index);
		s_weapon *weapon = WEAPON_GET(weapon_index);
		long unit_index = NONE;

		if (TEST_FIELD_BIT(weapon->in_inventory))
			unit_index = weapon->unit_index;
		// This lookup takes the low half of the tag index as a signed short.
		switch (g_tag_instances[(short)tag_index].group_tag)
		{
		case _tag_code_effect:
			result = effect_index;
			if (!effect_restart_if_same_tag(effect_index, tag_index))
				result = effect_start_at_object_position(tag_index, (s_effect_owner const *)NULL, visible_object_index, scale_a,
					scale_b, NULL, NULL);
			break;
		case _tag_code_sound:
			sound_play_on_node(unit_index, NONE, g_real_math_origin3d, g_real_math_forward3d, scale_a, tag_index);
			break;
		}
	}
	return result;
}

// Requests an effect on the object that shows the weapon and returns its index or NONE.
// The separate declaration keeps the call to weapon_attach_effect out of line.
__declspec(noinline) long weapon_attach_effect(long weapon_index, long tag_index);

// Requests an effect attached to the weapon or the object that shows it and returns its index or NONE.
// The effect runs while that object is shown. No object function drives its scales and no object color tints it.
// @retail 0x103a60
long weapon_attach_effect(long weapon_index, long tag_index)
{
	long result = NONE;

	if (tag_index != NONE)
	{
		long visible_object_index = weapon_get_visible_object(weapon_index);
		if (visible_object_index != NONE)
			result = effect_new_as_object_attachment(visible_object_index, tag_index, _string_id_none, _string_id_none, 0);
	}
	return result;
}

// Estimates flight time in seconds from the projectile's launch speed, including any difficulty adjustment.
// An invalid barrel, a missing projectile or a nonpositive speed gives zero.
// @retail 0x100ea0
real weapon_barrel_estimate_time_to_target(long weapon_index, short barrel_index, real distance)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	real result = 0.0f;

	if (barrel_index >= 0 && barrel_index < definition->barrel_count)
	{
		s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
		if (barrel_definition->projectile_definition_index != NONE)
			result = projectile_get_flight_duration(barrel_definition->projectile_definition_index, distance);
	}
	return result;
}

// Returns the unit of a local user's player, or NONE.
static inline long user_get_unit_index(long user_index)
{
	bool valid = false;
	long player_index;

	if (user_index != NONE)
	{
		player_index = g_local_player_assignments->players_by_user[user_index];
		valid = player_index != NONE;
	}
	if (valid)
		return PLAYER_DATUM_AT(player_index)->unit_index;
	return NONE;
}

// Requests a first-person animation for the hand that holds the weapon. state is one of e_held_weapon_view_state
// (_first_person_*), not an e_weapon_state. The view is that of the last local user with the weapon in either hand,
// inactive slots included. If no local user has it, it requests the holder animation instead.
// @retail 0x105fa0
void weapon_notify_player_view(long weapon_index, long state)
{
	long user_index = first_person_find_user_of_weapon(weapon_index);
	long unit_index = user_get_unit_index(user_index);
	long hand = _unit_hand_primary;

	if (unit_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		short slot = unit->primary_weapon_slot;
		long current_weapon_index = NONE;

		if (slot != NONE)
			current_weapon_index = unit->weapon_object_indices[slot];
		// The comparison gives the hand number, zero for the primary hand and one for the offhand.
		hand = current_weapon_index != weapon_index;
	}
	first_person_weapon_apply_state(user_index, state, hand, weapon_index);
}

// Tells whether the weapon is one of the two that its holder has in hand.
// @retail 0x101690
bool weapon_is_dual_wielded(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	bool result = false;

	if (weapon->parent_index != NONE && ((1 << UNIT_RECORD_AT(weapon->parent_index)->object_type) & k_object_unit_mask))
	{
		if (unit_is_dual_wielding(weapon->parent_index) &&
			(weapon_index == unit_inventory_weapon_index(weapon->parent_index,
				UNIT_RECORD_AT(weapon->parent_index)->primary_weapon_slot) ||
			weapon_index == unit_inventory_weapon_index(weapon->parent_index,
				UNIT_RECORD_AT(weapon->parent_index)->secondary_weapon_slot)))
			result = true;
		else
			result = false;
	}
	return result;
}

/* Aims from the origin to the target along the projectile's flight path, or straight at speed 1
   without a projectile. Any valid barrel gives true even if the trajectory solver finds no path. The direction is
   then that of the slowest arc to the target. The distance along an arc is the launch speed times the flight time.
   Optional outputs give flight time in seconds, distance, speed and whether the straight solver was selected. */
// @retail 0x100dd0
bool weapon_barrel_aim(long weapon_index, short barrel_index, point3f const *origin, point3f const *target,
	real const *time_scale, bool high_arc, vector3f *direction, real *time, real *distance, real *speed_out, bool *linear)
{
	bool result = false;
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	if (barrel_index >= 0 && barrel_index < definition->barrel_count)
	{
		s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];

		if (barrel_definition->projectile_definition_index != NONE)
		{
			projectile_solve_launch_trajectory(barrel_definition->projectile_definition_index, NULL, origin, target, NULL,
				time_scale, NULL, high_arc,
				direction, speed_out, time, distance, linear);
			result = true;
		}
		else
		{
			result = projectile_aim_straight(1.0f, origin, target, direction, distance, speed_out, time);
			if (linear)
				*linear = true;
		}
	}
	return result;
}

// Sets the magazine state and timers. Animated reload phases request a first-person animation
// and use its length. A separate timer loads rounds at the primary event or, if missing or at
// frame zero, at the end. A missing animation makes the phase timer zero and the load timer zero if used.
// The first stage of a staged reload has no load timer and loads nothing.
// Chambering uses the magazine's own duration.
// @retail 0x105a80
void weapon_magazine_enter_reload_phase(short state, long weapon_index, short magazine_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
	s_weapon_magazine_definition *magazine_definition = &WEAPON_DEFINITION(weapon)->magazines[magazine_index];
	bool empty = magazine->rounds_loaded == 0;
	short load_ticks = NONE;
	short ticks = NONE;
	long first_person_state = NONE;

	switch (state)
	{
	case _magazine_chambering:
	{
		ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * magazine_definition->chambering_time);
		break;
	}
	case _magazine_reload:
	case _magazine_reload_first_stage:
	case _magazine_reload_later_stage:
	case _magazine_between_stages:
		first_person_state = weapon_reload_first_person_state(state, empty);
		if (first_person_state != NONE)
		{
			long animation = first_person_weapon_state_animation((short)first_person_state);

			ticks = first_person_weapon_animation_ticks(weapon_index, animation, _weapon_timing_full_length);
			if (state == _magazine_reload_first_stage)
				load_ticks = NONE;
			else
				load_ticks = first_person_weapon_animation_ticks(weapon_index, animation, _weapon_timing_primary_or_end);
		}
		break;
	case _magazine_idle:
		break;
	case _magazine_waiting_to_chamber:
		break;
	default:
		__assume(0);
	}
	magazine->state = state;
	magazine->ticks = ticks;
	magazine->remaining_load_ticks = load_ticks;
	magazine->initial_load_ticks = load_ticks;
	if (first_person_state != NONE)
		weapon_notify_player_view(weapon_index, first_person_state);
}

// The item flags of a weapon as a word, which is how the item code reads them. The weapon also tests the low byte alone.
// The view names two bits that s_weapon leaves out, for a player-controlled carrier and for immunity to impulses.
// It is separate to keep the load at 16 bits when placement changes ignores_impulses.
struct s_weapon_item_flags_view
{
	byte unknown000[offsetof(s_weapon, item_flags)];
	union
	{
		byte flags;
		struct
		{
			word in_inventory : 1;
			word : 2;
			word is_held_by_player : 1;
			word : 3;
			word ignores_impulses : 1;
			word : 8;
		};
	};
};

static inline long weapon_get_owner_unit_index(long weapon_index);

// Uses a fraction of the battery on a player-held weapon unless ammunition is unlimited.
// At full depletion the weapon requests its depletion effect and switches to its
// replacement definition if one is set.
// @retail 0x101db0
void weapon_drain_battery(long weapon_index, real amount)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool has_unlimited_ammunition = false;
	long unit_index = weapon_get_owner_unit_index(weapon_index);

	if (unit_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);

		if (unit->controlling_player != NONE)
			has_unlimited_ammunition = game_engine_player_has_infinite_ammunition(unit->controlling_player);
	}
	if (TEST_FIELD_BIT(((s_weapon_item_flags_view *)weapon)->is_held_by_player) && weapon->battery_used_fraction < 1.0f &&
		!has_unlimited_ammunition)
	{
		weapon->battery_used_fraction = amount + weapon->battery_used_fraction;
		if (weapon->battery_used_fraction >= 1.0f)
		{
			weapon->battery_used_fraction = 1.0f;
			weapon_play_effect(weapon_index, definition->depletion_effect, NONE, 0.0f, 0.0f);
			if (definition->depleted_definition_index != NONE)
				weapon->definition_index = definition->depleted_definition_index;
		}
	}
}

// Plays the first barrel's first dry fire effect, if present, without firing.
// @retail 0x105840
void weapon_play_first_dry_fire_effect(long weapon_index)
{
	s_weapon_definition *definition = WEAPON_DEFINITION(WEAPON_GET(weapon_index));

	if (definition->barrel_count > 0)
	{
		s_weapon_barrel_definition *barrel_definition = &definition->barrels[_weapon_barrel_0];

		if (barrel_definition->firing_effect_count > 0)
		{
			long effect_tag_index = barrel_definition->firing_effects[0].effects[_firing_effect_dry_fire].tag_index;

			if (effect_tag_index != NONE)
				weapon_play_effect(weapon_index, effect_tag_index, NONE, 1.0f, 0.0f);
		}
	}
}

// Returns the unit that has the weapon in its inventory, or NONE. The trigger and firing functions use this form,
// which tests the inventory flag alone.
static inline long weapon_get_owner_unit_index(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	long result = NONE;

	if (TEST_FIELD_BIT(weapon->in_inventory))
		result = weapon->unit_index;
	return result;
}

// Makes the trigger wait for a target to lock on to. Like the next four functions, it also takes the holder out of
// zoom unless the weapon in the primary hand can zoom now.
// @retail 0x103b10
void weapon_trigger_begin_tracking(long weapon_index, short trigger_index)
{
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	s_weapon *weapon = WEAPON_GET(weapon_index);

	weapon->triggers[trigger_index].state = _trigger_waiting_for_target;
	weapon->triggers[trigger_index].timer = 0;
	if (unit_index != NONE)
		unit_zoom_cancel(unit_index, true);
}

// Puts a trigger in the state after a lost target, where letting go does not fire.
// @retail 0x103b70
void weapon_trigger_lose_target(long weapon_index, short trigger_index)
{
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	s_weapon *weapon = WEAPON_GET(weapon_index);

	weapon->triggers[trigger_index].state = _trigger_lost_target;
	weapon->triggers[trigger_index].timer = 0;
	if (unit_index != NONE)
		unit_zoom_cancel(unit_index, true);
}

// Locks on or renews the lock with a one-second timer. Only a player's lock expires.
// @retail 0x103bd0
void weapon_trigger_lock_target(long weapon_index, short trigger_index)
{
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	s_weapon *weapon = WEAPON_GET(weapon_index);
	// The volatile read keeps the tick rate load here.
	long ticks = ((s_game_time_globals const volatile *)g_game_time_globals)->ticks_per_second;

	weapon->triggers[trigger_index].timer = (short)ticks;
	weapon->triggers[trigger_index].state = _trigger_locked_on;
	if (unit_index != NONE)
		unit_zoom_cancel(unit_index, true);
}

// Starts a half-second attempt to lock on to a target.
// A nonplayer's hold action can skip this wait and lock immediately.
// @retail 0x103c40
void weapon_trigger_begin_lock_on(long weapon_index, short trigger_index)
{
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	long ticks = real_to_long((real)g_game_time_globals->ticks_per_second * k_weapon_lock_seconds);
	s_weapon *weapon = WEAPON_GET(weapon_index);
	weapon->triggers[trigger_index].state = _trigger_locking_on;
	weapon->triggers[trigger_index].timer = (short)ticks;
	if (unit_index != NONE)
		unit_zoom_cancel(unit_index, true);
}

// Starts charging the trigger and requests its charging effect, if set.
// @retail 0x103ce0
void weapon_trigger_begin_charging(long weapon_index, short trigger_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_trigger_definition *trigger_tag_entry = &WEAPON_DEFINITION(weapon)->triggers[trigger_index];
	s_weapon_trigger *trigger = &weapon->triggers[trigger_index];
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	long ticks;

	trigger->effect_index = weapon_play_effect(weapon_index, trigger_tag_entry->effect_tag_index, NONE, 0.0f, 0.0f);
	ticks = real_to_long((real)g_game_time_globals->ticks_per_second * trigger_tag_entry->charge_build_time);
	weapon = WEAPON_GET(weapon_index);
	weapon->triggers[trigger_index].state = _trigger_charging;
	weapon->triggers[trigger_index].timer = (short)ticks;
	if (unit_index != NONE)
		unit_zoom_cancel(unit_index, true);
}

// Ends a reload and makes the magazine wait to chamber. Between stages, only an interruption
// requests a change of first-person state.
// @retail 0x102c60
void weapon_magazine_end_reload(long weapon_index, short magazine_index, bool interrupted)
{
	s_weapon_magazine *magazine = &WEAPON_GET(weapon_index)->magazines[magazine_index];

	if (!interrupted && magazine->state == _magazine_reload_later_stage)
		weapon_notify_player_view(weapon_index, _first_person_reload_end);
	else if (interrupted || magazine->state != _magazine_between_stages)
		weapon_notify_player_view(weapon_index, _first_person_idle);
	weapon_magazine_enter_reload_phase(_magazine_waiting_to_chamber, weapon_index, magazine_index);
}

// Resets all triggers and magazines to idle and clears the animation the weapon plays for its holder.
// The weapon's own state stays unchanged.
// @retail 0x104080
void __stdcall weapon_clear_triggers_and_magazines(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	short index;

	for (index = 0; index < definition->trigger_count; index++)
	{
		s_weapon_trigger *trigger = &weapon->triggers[index];

		trigger->state = _trigger_idle;
		trigger->timer = 0;
	}
	for (index = 0; index < definition->magazine_count; index++)
		weapon_magazine_enter_reload_phase(_magazine_idle, weapon_index, index);
	weapon_animation_clear(weapon_index);
	object_wake_with_parents(weapon_index);
}

// Requests battery drain for a melee kill in campaign if the weapon drains on kills. The caller checks for body
// depletion and the damage kind _damage_melee_battery_drain. This function checks that the victim is a unit.
// The cost is a tenth of the battery, or a quarter of that if the victim's tag gives it to the Flood or the Sentinels.
// @retail 0x101c80
void weapon_drain_battery_on_kill(long weapon_index, long victim_unit_index)
{
	s_weapon_definition *definition = WEAPON_DEFINITION(WEAPON_GET(weapon_index));

	if (TEST_FIELD_BIT(definition->drains_on_kill) && g_current_game->game_mode == _game_mode_campaign_level)
	{
		s_unit_record *unit = (s_unit_record *)object_try_get(victim_unit_index, k_object_unit_mask);

		if (unit)
		{
			real scale = 1.0f;
			long default_team = ((s_unit_definition *)g_tag_instances[unit->definition_index & k_tag_index_mask].bytes)->unit.default_team;

			// The numbers of the two teams follow each other.
			if (default_team >= k_ai_flood_team && default_team <= k_ai_sentinel_team)
				scale = k_reduced_kill_drain_scale;
			weapon_drain_battery(weapon_index, scale * k_kill_battery_cost);
		}
	}
}

/* Tells whether one state of a weapon may give way to another without force: the idle state to any, the two
   firing states to the same or a higher one, and all others to none. */
static inline bool weapon_state_replaceable(long current, long state)
{
	bool result = false;

	switch (current)
	{
	case _weapon_state_idle:
		result = true;
		break;
	case _weapon_state_fire_0:
	case _weapon_state_fire_1:
		result = state >= current;
		break;
	}
	return result;
}

// Requests a weapon state and animation and returns true if the current state allows the request
// or force bypasses the check. If the animation request fails or the weapon has no animation state, the weapon
// keeps its state but still notifies the unit that has it in its inventory.
// Any state can fall back to the idle clip. The animation request for idle itself succeeds even if no names match.
// @retail 0x1058b0
bool weapon_change_state_and_animation(long weapon_index, long state, bool force)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	bool result = false;

	object_wake_with_parents(weapon_index);
	if (force || weapon_state_replaceable(weapon->state, state))
	{
		s_weapon *current = WEAPON_GET(weapon_index);
		if (current->animation_state_offset != NONE)
		{
			s_animation_state *animation = (s_animation_state *)((byte *)weapon + weapon->animation_state_offset);
			long set;

			// Choose the animation for the requested weapon state.
			// Both magazines use reload 0 and both triggers use charge 1.
			switch (state)
			{
			case _weapon_state_idle:
				set = _animation_idle;
				break;
			case _weapon_state_fire_0:
				set = _animation_fire_0;
				break;
			case _weapon_state_fire_1:
				set = _animation_fire_1;
				break;
			case _weapon_state_chamber_0:
				set = _animation_chamber_0;
				break;
			case _weapon_state_chamber_1:
				set = _animation_chamber_1;
				break;
			case _weapon_state_reload_0:
				set = _animation_reload_0;
				break;
			case _weapon_state_reload_1:
				set = _animation_reload_0;
				break;
			case _weapon_state_charged_0:
				set = _animation_charge_1;
				break;
			case _weapon_state_charged_1:
				set = _animation_charge_1;
				break;
			case _weapon_state_draw:
				set = _animation_draw;
				break;
			case _weapon_state_stowing:
				set = _animation_put_away;
				break;
			default:
				__assume(0);
			}

			// Try the dual-wield class first when both hands are occupied.
			long state_flags = k_weapon_animation_flags;

			if (set == _animation_idle)
				state_flags = k_weapon_idle_animation_flags;
			long weapon_class = _string_id_default;
			long unit_index = weapon_get_inventory_owner(weapon_index);

			if (unit_index != NONE && unit_is_dual_wielding(unit_index))
				weapon_class = _animation_dual_weapon_class;
			if (animation->animation_set(_string_id_current, weapon_class, _string_id_default, set, state_flags,
				k_channel_usual_flags))
			{
				weapon->state = state;
			}
			else if (weapon_class == _animation_dual_weapon_class &&
				animation->animation_set(_string_id_current, _string_id_default, _string_id_default, set, state_flags,
					k_channel_usual_flags))
			{
				weapon->state = state;
			}
		}
		weapon = WEAPON_GET(weapon_index);

		// Notify the holder even if neither animation lookup succeeded.
		if (TEST_FIELD_BIT(weapon->in_inventory) && weapon->unit_index != NONE)
			unit_on_weapon_state_changed(weapon->unit_index, weapon_index, state);
		result = true;
	}
	return result;
}

// Requests idle and returns true if the weapon is being put away, even if its state stays unchanged.
// @retail 0x100350
bool weapon_cancel_stowing(long weapon_index)
{
	bool result = false;

	if (WEAPON_GET(weapon_index)->state == _weapon_state_stowing)
	{
		weapon_change_state_and_animation(weapon_index, _weapon_state_idle, true);
		result = true;
	}
	return result;
}

// Requests idle when the animation ends unless the weapon is charged or being put away.
// The weapon keeps its state if the animation request fails.
// @retail 0x105800
void weapon_on_animation_finished(long weapon_index)
{
	switch (WEAPON_GET(weapon_index)->state)
	{
	case _weapon_state_charged_0:
	case _weapon_state_charged_1:
	case _weapon_state_stowing:
		break;
	default:
		weapon_change_state_and_animation(weapon_index, _weapon_state_idle, true);
	}
}

// Tries to start a reload or its next stage and returns true if it starts.
// The weapon and both triggers must be idle. The magazine needs room and rounds in reserve.
// A reload can start while waiting to chamber. The first stage of a staged reload loads nothing.
// @retail 0x102a80
bool weapon_magazine_begin_reload(long weapon_index, short magazine_index)
{
	// Taking the address keeps the index on the stack.
	long const *weapon_reference = &weapon_index;
	s_weapon *weapon = WEAPON_GET(*weapon_reference);
	s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
	s_weapon_magazine_definition *magazine_definition = &WEAPON_DEFINITION(weapon)->magazines[magazine_index];
	bool result = false;
	short state;

	if (WEAPON_DEFINITION(weapon)->weapon_behavior_style == _weapon_style_interruptible_reload)
	{
		if (magazine->state == _magazine_reload_later_stage || magazine->state == _magazine_between_stages)
			state = _magazine_reload_later_stage;
		else
			state = _magazine_reload_first_stage;
	}
	else
	{
		state = _magazine_reload;
	}
	switch (magazine->state)
	{
	case _magazine_between_stages:
		if (state != _magazine_reload_later_stage)
			break;
	case _magazine_idle:
	case _magazine_waiting_to_chamber:
		// Only the low byte of the long result is tested, to match the original's code.
		if ((byte)weapon_is_idle(weapon_index) && weapon_get_reserve_rounds(magazine_index, weapon_index, false) > 0 &&
			magazine->rounds_loaded < magazine_definition->rounds_loaded_maximum)
		{
			weapon_change_state_and_animation(weapon_index, magazine_index + _weapon_state_reload_0, false);
			weapon_magazine_enter_reload_phase(state, weapon_index, magazine_index);
			weapon_play_effect(weapon_index, magazine_definition->reloading_effect, NONE, 0.0f, 0.0f);
			result = true;
		}
		break;
	}
	return result;
}

// Attempts to reload a magazine and returns true if the reload starts.
// Success resets all triggers to idle and clears dry fire on barrels that are not firing.
// It also resets the barrels unless a shot can interrupt the staged reload.
// @retail 0x101490
bool weapon_reload_and_reset_triggers(long weapon_index, long magazine_index)
{
	s_weapon_definition *definition = WEAPON_DEFINITION(WEAPON_GET(weapon_index));
	bool result = false;

	if (magazine_index >= 0 && magazine_index < definition->magazine_count &&
		weapon_magazine_begin_reload(weapon_index, (short)magazine_index))
	{
		long i;

		result = true;
		object_wake_with_parents(weapon_index);
		for (i = 0; i < definition->trigger_count; i++)
		{
			// Read the pool again on each pass through the trigger loop.
			s_weapon_header *headers = (s_weapon_header *)((s_record_pool volatile *)g_object_headers)->data;
			s_weapon *weapon = headers[weapon_index & k_object_pool_index_mask].weapon;
			weapon->triggers[(short)i].state = _trigger_idle;
			weapon->triggers[(short)i].timer = 0;
		}
		for (i = 0; i < definition->barrel_count; i++)
		{
			if ((short)i >= 0 && (short)i < k_weapon_barrel_slots)
			{
				s_weapon_barrel *barrel = &WEAPON_GET(weapon_index)->barrels[(short)i];
				if (barrel->state != _barrel_firing)
					barrel->has_dry_fired = false;
			}
			if (definition->weapon_behavior_style != _weapon_style_interruptible_reload)
				weapon_barrel_reset(weapon_index, (short)i);
		}
	}
	return result;
}

// Looks up the named weapon animation for the player's character and returns true if it
// saves the animation for playback. It searches overlays (clips that add motion to a base
// pose) first. It clears the previous animation even if the lookup fails.
// @retail 0x105c20
bool __stdcall weapon_play_holder_animation(long weapon_index, long animation_name)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool result = false;

	weapon_animation_clear(weapon_index);
	if (weapon->unit_index != NONE)
	{
		long player_index = UNIT_RECORD_AT(weapon->unit_index)->controlling_player;

		if (player_index != NONE)
		{
			long character_index = PLAYER_DATUM_AT(player_index)->settings.representation_index;

			if (character_index >= 0 && character_index < definition->player_animation_count)
			{
				s_weapon_player_animation *player_animation = &definition->player_animations[character_index];

				if (player_animation->animation_graph_index != NONE)
				{
					s_animation_state state;

					if (state.initialize(player_animation->animation_graph_index, NONE, true))
					{
						c_animation_in_graph animation_id = state.overlay_or_animation_get(NONE, animation_name, NONE);

						if (animation_id.index != NONE)
						{
							long graph_index = player_animation->animation_graph_index;

							weapon->animation_graph_index = graph_index;
							weapon->current_animation = animation_id;
							weapon->playback_time = 0.0f;
							object_wake_with_parents(weapon_index);
							result = true;
						}
					}
					state.channels_clear_partial();
				}
			}
		}
	}
	return result;
}

// Requests stowing and returns true if allowed or immediate bypasses the check.
// Even refusal resets the triggers and starts barrel recovery. Acceptance blocks firing until the first-person
// put-away animation would reach its interrupt event or its end, even if the weapon keeps its state. Without that
// animation the delay is zero. weapon_tick counts it down before it checks whether firing is blocked.
// @retail 0x100130
bool __stdcall weapon_begin_stow(long weapon_index, bool immediate)
{
	bool result = false;
	s_weapon *weapon = weapon_get_unchecked(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	long i;

	// Even a failed attempt interrupts firing.
	for (i = 0; i < definition->trigger_count; i++)
	{
		s_weapon *updated = WEAPON_GET(weapon_index);

		updated->triggers[(short)i].state = _trigger_idle;
		updated->triggers[(short)i].timer = 0;
	}
	for (i = 0; i < definition->barrel_count; i++)
		weapon_barrel_begin_recovery(weapon_index, (short)i);

	// The weapon and its holder are looked up again at each step to match the original's code.
	s_record_pool *objects = g_object_headers;
	s_weapon *current = WEAPON_GET(weapon_index);

	object_wake_with_parents(weapon_index);
	if (immediate || weapon_state_replaceable(current->state, _weapon_state_stowing))
	{
		s_weapon *animated = ((s_weapon_header *)objects->data)[weapon_index & k_object_pool_index_mask].weapon;

		// With both hands full, the put-away animation for two weapons comes first and the default one second.
		if (animated->animation_state_offset != NONE)
		{
			s_animation_state *animation = (s_animation_state *)((byte *)current + current->animation_state_offset);
			long weapon_class = _string_id_default;
			long unit_index = NONE;

			if (TEST_FIELD_BIT(animated->in_inventory) && animated->unit_index != NONE)
				unit_index = animated->unit_index;
			if (unit_index != NONE &&
				((s_unit_header *)objects->data)[unit_index & k_object_pool_index_mask].unit->primary_weapon_slot != NONE &&
				((s_unit_header *)objects->data)[unit_index & k_object_pool_index_mask].unit->secondary_weapon_slot != NONE)
				weapon_class = _animation_dual_weapon_class;
			if (animation->animation_set(_string_id_current, weapon_class, _string_id_default, _animation_put_away,
				k_weapon_animation_flags, k_channel_usual_flags))
			{
				current->state = _weapon_state_stowing;
			}
			else if (weapon_class == _animation_dual_weapon_class &&
				animation->animation_set(_string_id_current, _string_id_default, _string_id_default, _animation_put_away,
					k_weapon_animation_flags, k_channel_usual_flags))
			{
				current->state = _weapon_state_stowing;
			}
		}

		s_record_pool *units = g_object_headers;
		s_weapon *put_away = WEAPON_GET(weapon_index);

		if (TEST_FIELD_BIT(put_away->in_inventory) && put_away->unit_index != NONE)
		{
			short slot = ((s_unit_header *)units->data)[put_away->unit_index & k_object_pool_index_mask].unit->primary_weapon_slot;
			long current_weapon_index = NONE;

			if (slot != NONE)
				current_weapon_index =
					((s_unit_header *)units->data)[put_away->unit_index & k_object_pool_index_mask].unit->weapon_object_indices[slot];
			// Stowing checks whether this is the current weapon to match the original's code.
			// It ignores the result.
			volatile bool is_current = weapon_index == current_weapon_index;
		}
		// First person timing still applies without a model animation.
		weapon->state_ticks = first_person_weapon_animation_ticks(weapon_index, _animation_put_away, _weapon_timing_interrupt_or_end);
		result = true;
	}
	return result;
}

// Tries to take count rounds and returns true if the reported reserve covers them.
// It takes rounds from this weapon first, then from the holder's other weapons of the same kind.
// If the reported reserve is too small, it returns false and takes nothing.
// Unlimited ammunition can make the check pass even when fewer rounds are taken.
// @retail 0x100b80
bool weapon_consume_reserve_rounds(long magazine_index, long weapon_index, long count)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	long available = weapon_get_reserve_rounds(magazine_index, weapon_index, false);
	bool result = false;

	// The second check for unlimited ammunition is here to match the original's code.
	// The reported reserve allows the attempt. Actual reserves limit the transfer.
	weapon_has_infinite_ammunition(weapon_index);
	if (available >= count)
	{
		long taken = 0;
		if (magazine_index >= 0 && magazine_index < definition->magazine_count)
		{
			s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
			short unloaded = magazine->rounds_unloaded;
			long take = count <= unloaded ? count : unloaded;

			taken = take;
			magazine->rounds_unloaded = unloaded - (short)taken;
			if (taken > 0)
				object_wake_with_parents(weapon_index);
		}
		if (weapon->unit_index != NONE && taken < count)
		{
			// Look for the remaining rounds in matching weapons in the holder's inventory.
			s_record_pool *pool = g_object_headers;
			s_unit_record *unit = ((s_unit_header *)pool->data)[weapon->unit_index & k_object_pool_index_mask].unit;

			for (long i = 0; i < k_unit_weapon_slot_count; i++)
			{
				long other_index = unit->weapon_object_indices[i];

				if (other_index != NONE && other_index != weapon_index)
				{
					s_weapon *other = ((s_weapon_header *)pool->data)[other_index & k_object_pool_index_mask].weapon;
					if (other->definition_index == weapon->definition_index)
					{
						s_weapon_magazine *magazine = &other->magazines[magazine_index];
						long take = count - taken > magazine->rounds_unloaded ? magazine->rounds_unloaded : count - taken;

						if (take > 0)
						{
							magazine->rounds_unloaded = magazine->rounds_unloaded - (short)take;
							taken += take;
						}
					}
				}
			}
		}
		result = true;
	}
	return result;
}

// Loads the rounds of one reload, or of one stage of it. Some magazines discard the rounds still loaded
// first. The reserve only shrinks if a player holds the weapon.
// @retail 0x102b90
void weapon_magazine_load_rounds(long weapon_index, short magazine_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
	s_weapon_magazine_definition *magazine_definition = &WEAPON_DEFINITION(weapon)->magazines[magazine_index];

	if (magazine_definition->flags & k_magazine_discard_loaded)
		magazine->rounds_loaded = 0;

	long available = weapon_get_reserve_rounds(magazine_index, weapon_index, false);
	long rounds_to_add = magazine_definition->rounds_reloaded > available ? available : magazine_definition->rounds_reloaded;
	short rounds = (short)(magazine->rounds_loaded + rounds_to_add);

	if (rounds > magazine_definition->rounds_loaded_maximum)
		rounds = magazine_definition->rounds_loaded_maximum;
	if (TEST_FIELD_BIT(((s_weapon_item_flags_view *)weapon)->is_held_by_player))
		weapon_consume_reserve_rounds(magazine_index, weapon_index, rounds - magazine->rounds_loaded);
	magazine->rounds_loaded = rounds;
	magazine->remaining_load_ticks = NONE;
	magazine->initial_load_ticks = NONE;
	simulation_weapon_mark_ammunition_changed(weapon_index);
}

// Ends the reloads of a weapon that is interrupted. A single-stage reload past halfway to its load event still
// adds its rounds. No other reload does. The test also passes when both load timers are already NONE.
// All magazines and triggers then return to idle.
// @retail 0x1015a0
void weapon_finish_late_reloads(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	for (short i = 0; i < definition->magazine_count; i++)
	{
		s_weapon_magazine *magazine = &weapon->magazines[i];

		if (magazine->state == _magazine_reload && magazine->remaining_load_ticks * 2 < magazine->initial_load_ticks)
		{
			weapon_magazine_load_rounds(weapon_index, i);
			weapon_notify_player_view(weapon_index, _first_person_idle);
			weapon_magazine_enter_reload_phase(_magazine_waiting_to_chamber, weapon_index, i);
		}
	}
	weapon_clear_triggers_and_magazines(weapon_index);
}

// Starts chambering when the weapon and both triggers are idle and the magazine is idle
// or waiting to chamber. The effect and animation can fail without stopping chambering.
// @retail 0x102cc0
void weapon_magazine_begin_chambering(long weapon_index, short magazine_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	switch (weapon->magazines[magazine_index].state)
	{
	case _magazine_idle:
	case _magazine_waiting_to_chamber:
		// The cast is the one in weapon_magazine_begin_reload.
		if ((byte)weapon_is_idle(weapon_index))
		{
			weapon_play_effect(weapon_index, WEAPON_DEFINITION(weapon)->magazines[magazine_index].chambering_effect_index,
				NONE, 0.0f, 0.0f);
			weapon_change_state_and_animation(weapon_index, magazine_index + _weapon_state_chamber_0, false);
			weapon_magazine_enter_reload_phase(_magazine_chambering, weapon_index, magazine_index);
		}
		break;
	case _magazine_between_stages:
		return;
	default:
		break;
	}
}

// Puts the trigger in the charged state, sets its hold timer and requests the charged animation.
// The trigger can stay charged after the timer expires or the animation request fails.
// @retail 0x102d60
void weapon_trigger_set_charged(long weapon_index, short trigger_index)
{
	s_weapon_definition *definition = WEAPON_DEFINITION(WEAPON_GET(weapon_index));
	long ticks = real_to_long(g_game_time_globals->ticks_per_second * definition->triggers[trigger_index].charged_hold_time);
	s_weapon *weapon = WEAPON_GET(weapon_index);
	weapon->triggers[trigger_index].state = _trigger_charged;
	weapon->triggers[trigger_index].timer = (short)ticks;
	weapon_change_state_and_animation(weapon_index, trigger_index + _weapon_state_charged_0, true);
	weapon_notify_player_view(weapon_index, _first_person_charge);
}

// Sets the total of each magazine, loaded and in reserve, from an array of counts. Loaded rounds stay loaded
// as far as the total allows, and the rest goes into the reserve up to its limit.
// @retail 0x1018b0
void weapon_assign_ammunition_per_magazine(long weapon_index, short const *rounds)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	for (short i = 0; i < definition->magazine_count; i++)
	{
		s_weapon_magazine *magazine = &weapon->magazines[i];
		s_weapon_magazine_definition *magazine_definition = &definition->magazines[i];
		magazine->rounds_loaded = magazine->rounds_loaded > rounds[i] ? rounds[i] : magazine->rounds_loaded;
		long unloaded = rounds[i] - magazine->rounds_loaded;
		magazine->rounds_unloaded = (short)(unloaded > magazine_definition->rounds_unloaded_maximum ?
			magazine_definition->rounds_unloaded_maximum : unloaded);
	}
	simulation_weapon_mark_ammunition_changed(weapon_index);
	object_wake_with_parents(weapon_index);
}

// Sets the remaining battery charge or the fill level of the first magazine.
// The fraction is clamped to 0 through 1. Battery use becomes one minus that fraction.
// Other weapons load that fraction of the first magazine's capacity. The reserve gets the previous
// total minus the new load, limited to zero through the reserve capacity.
// @retail 0x101a10
void weapon_set_ammunition_fraction(long weapon_index, real fraction)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool uses_battery = weapon_uses_battery(weapon_index);
	fraction = fraction < 0.0f ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);
	if (uses_battery)
		weapon->battery_used_fraction = 1.0f - fraction;
	else if (definition->magazine_count > 0)
	{
		s_weapon_magazine_definition *magazine_definition = &definition->magazines[_first_magazine];
		long loaded = real_to_long(magazine_definition->rounds_loaded_maximum * fraction);
		short unloaded = weapon->magazines[_first_magazine].rounds_unloaded - (short)loaded + weapon->magazines[_first_magazine].rounds_loaded;
		weapon->magazines[_first_magazine].rounds_unloaded = unloaded < 0 ? 0 : (unloaded > magazine_definition->rounds_unloaded_maximum ?
			magazine_definition->rounds_unloaded_maximum : unloaded);
		weapon->magazines[_first_magazine].rounds_loaded = (short)loaded;
	}
	object_wake_with_parents(weapon_index);
	simulation_weapon_mark_ammunition_changed(weapon_index);
}

// Advances the holder animation one tick and returns true if the channel starts and stays active.
// Failure to start or reaching the end clears the animation. A missing graph or animation
// index gives false without clearing it.
// @retail 0x105e80
bool weapon_animation_update(volatile long weapon_index)
{
	// The volatile parameter keeps the index on the stack across the animation callbacks.
	s_weapon *weapon = WEAPON_GET(weapon_index);
	bool result = false;
	if (weapon->animation_graph_index != NONE && weapon->current_animation.index != NONE)
	{
		s_animation_state state;
		if (state.initialize(weapon->animation_graph_index, NONE, true))
		{
			c_animation_channel channel;
			if (state.channel_play(&channel, weapon->current_animation, k_weapon_playback_flags))
			{
				channel.set_frame_position(weapon->playback_time * k_animation_frames_per_second);
				state.channel_update(&channel, weapon_animation_sound_event, weapon_index);
				weapon->playback_time = channel.frame_position * (1.0f / k_animation_frames_per_second);
				result = !((bool)((channel.status_flags >> (long)_channel_has_ended_bit) & 1));
			}
		}
		if (!result)
			weapon_animation_clear(weapon_index);
		state.channels_clear_partial();
	}
	return result;
}

// Rotates a projectile's direction about the axis for a fan spread. Other modes leave it unchanged.
// Spacing is in radians. Counted in steps of it, the angles of an odd number of projectiles run 0, 0, 0, -1, 1, -2, 2
// and those of an even number -1/2, 1/2, 1/2, -1/2, 3/2, -3/2, as far as the number reaches.
// @retail 0x1055b0
void weapon_projectile_spread_direction(vector3f *direction, vector3f const *axis, short index, short spread_mode, real spacing,
	short projectile_count)
{
	real offset;
	if (projectile_count & 1)
	{
		if (!index)
			offset = 0.0f;
		else
		{
			short step = index - 1;

			if (step & 1)
				step >>= 1;
			else
				step = -(step >> 1);
			offset = (real)step;
		}
	}
	else
	{
		offset = (real)(index >> 1) - k_fan_half_spacing;
		if (index & 1)
			offset = -offset;
	}
	real cosine = (real)cos(offset * spacing);
	real sine = (real)sin(offset * spacing);
	switch (spread_mode)
	{
	case _weapon_spread_fan:
	{
		real dot = (1.0f - cosine) * dot3f(direction, axis);
		real cross_i = direction->j * axis->k - direction->k * axis->j;
		real cross_j = direction->k * axis->i - direction->i * axis->k;
		real cross_k = direction->i * axis->j - direction->j * axis->i;

		direction->i = direction->i * cosine + axis->i * dot - cross_i * sine;
		direction->j = direction->j * cosine + axis->j * dot - cross_j * sine;
		direction->k = direction->k * cosine + axis->k * dot - cross_k * sine;
	}
	}
}

/* Counts one sample of a rising or steady pull. Once the count reaches ticks, it sets pressed if the pull is below 250
   and its rise from pull_baseline is below threshold, otherwise held. The other output stays unchanged. */
PRIVATE __forceinline void weapon_trigger_hold(s_weapon *weapon, long ticks, long threshold, bool *pressed, bool *held)
{
	long delta = weapon->trigger_pull - weapon->pull_baseline;
	// The limit is 255, but the signed counter wraps from 127 to -128 before it can reach that limit.
	weapon->trigger_hold_ticks = (char)MIN(weapon->trigger_hold_ticks + 1, k_hold_tick_limit);
	if (weapon->trigger_hold_ticks >= ticks)
	{
		if (delta < threshold && weapon->trigger_pull < k_full_pull_threshold)
			*pressed = true;
		else
			*held = true;
	}
}

// Reads the trigger pull and reports a press, a hold or a release.
// While the direction is rising, further rises and steady samples count toward a press or hold.
// weapon_trigger_hold tests the count against hold_detection_time in ticks. Counts above 127 are unreachable.
// Letting go after a rise of more than 20 is a press too. Pulling again after a fall of more than 20 is a release.
// So is a pull of zero without a press or hold. One pull reports each of press and hold once at most, and no press
// after a hold. Reading the pull saves it as the previous sample and clears it.
// @retail 0x1027b0
void weapon_trigger_read_pull(long weapon_index, long trigger_index, bool *pressed, bool *held, bool *released)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_trigger *trigger = &weapon->triggers[trigger_index];
	s_weapon_trigger_definition *trigger_tag_entry = &WEAPON_DEFINITION(weapon)->triggers[trigger_index];
	real duration = g_game_time_globals->ticks_per_second * trigger_tag_entry->hold_detection_time;
	long ticks = real_to_long(duration);
	long threshold = (byte)(long)(trigger_tag_entry->hold_pull_threshold * k_weapon_byte_scale);
	*pressed = false;
	*held = false;
	*released = false;

	// A reversal moves the baseline to the previous sample and resets the hold counter.
	if (weapon->trigger_pull < weapon->previous_trigger_pull)
	{
		if (weapon->pull_direction == _weapon_pull_rising)
		{
			if (weapon->previous_trigger_pull - weapon->pull_baseline > k_pull_reversal_threshold)
				*pressed = true;
			weapon->pull_direction = _weapon_pull_falling;
			weapon->pull_baseline = weapon->previous_trigger_pull;
			weapon->trigger_hold_ticks = 0;
		}
	}
	else if (weapon->trigger_pull == weapon->previous_trigger_pull)
	{
		if (weapon->pull_direction == _weapon_pull_rising)
			weapon_trigger_hold(weapon, ticks, threshold, pressed, held);
	}
	else if (weapon->pull_direction == _weapon_pull_falling)
	{
		if (weapon->pull_baseline - weapon->previous_trigger_pull > k_pull_reversal_threshold)
			*released = true;
		weapon->pull_baseline = weapon->previous_trigger_pull;
		weapon->pull_direction = _weapon_pull_rising;
		weapon->trigger_hold_ticks = 0;
	}
	else if (weapon->pull_direction == _weapon_pull_still)
	{
		weapon->pull_baseline = 0;
		weapon->pull_direction = _weapon_pull_rising;
		weapon->trigger_hold_ticks = 0;
	}
	else
		weapon_trigger_hold(weapon, ticks, threshold, pressed, held);

	// A pull of zero without a press or hold is a release. Otherwise a press or hold that this pull has already
	// reported is dropped. So is a hold after a press if the trigger's definition lets the press block it.
	if (!weapon->trigger_pull && !*pressed && !*held)
		*released = true;
	else if (!*released)
	{
		if (*pressed && (TRIGGER_FLAGS(trigger) & (k_trigger_detected_press | k_trigger_detected_hold)))
			*pressed = false;
		if (!*released && *held)
		{
			if ((TRIGGER_FLAGS(trigger) & k_trigger_detected_hold) ||
				((trigger_tag_entry->flags & k_trigger_press_blocks_hold) && (TRIGGER_FLAGS(trigger) & k_trigger_detected_press)))
				*held = false;
		}
	}
	weapon->previous_trigger_pull = weapon->trigger_pull;
	weapon->trigger_pull = 0;
}

// Two flags, one of a unit and one of a weapon. weapon_barrel_create_projectiles reads them through this view to match
// the original's code.
// On a unit, body_depleted is the flag of the same name in s_object_common_datum.
// On a weapon, is_zoomed is the k_weapon_control_zoom bit of s_weapon::input_commands.
struct s_weapon_status_bits
{
	byte before_vitality_flags[0x10a];
	word : 2;
	word body_depleted : 1;
	word : 13;
	byte between_vitality_flags_and_input_commands[0x16e - 0x10c];
	word : 6;
	word is_zoomed : 1;
	word : 9;
};

// Returns true if the barrel can accept a fire request. Early recovery, overheating and water all refuse it, and so do
// the conditions in the weapon's definition. A barrel that damage has disabled refuses too. One that is only marked
// as damaged still fires, but its shots can deflect.
// ignore_magazine_state skips the check for a busy magazine and leaves its state alone. The round count still matters.
// Otherwise a busy magazine blocks firing unless reloads are interruptible. In that case even a chambering
// magazine goes back to waiting to chamber and stays there if the underwater check rejects the shot.
// @retail 0x102540
bool weapon_barrel_can_fire(long weapon_index, short barrel_index, bool ignore_magazine_state)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	// The volatile result keeps the early exits on a common return path.
	volatile bool result = false;
	if (barrel_index >= 0 && barrel_index < definition->barrel_count)
	{
		s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
		s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
		long unit_index = NONE;
		if (weapon->item_flags & k_item_carried_flag)
			unit_index = weapon->unit_index;
		if (TEST_FIELD_BIT(definition->stops_when_depleted) && weapon->battery_used_fraction >= 1.0f &&
			barrel->has_dry_fired && !weapon_has_infinite_ammunition(weapon_index))
			goto done;
		if (TEST_FIELD_BIT(definition->blocks_on_parent_death) && weapon->parent_index != NONE &&
			TEST_FIELD_BIT(OBJECT_DATUM_AT(weapon->parent_index)->body_depleted))
			goto done;
		word flags = barrel->flags;
		if ((flags & k_barrel_disabled) || barrel->state == _barrel_recovering)
			goto done;
		if (TEST_FIELD_BIT(definition->blocks_fire_while_boosting) && unit_index != NONE &&
			((1 << ((s_object_header_datum *)g_object_headers->data)[unit_index & k_object_pool_index_mask].type) & k_object_vehicle_flag) &&
			unit_get_boost_fraction(unit_index) > 0.0f)
			goto done;
		if (TEST_FIELD_BIT(weapon->is_overheated))
			goto done;

		// With one lock-on trigger and two barrels, each waits for the other's early recovery to end.
		if (definition->trigger_count == 1 && definition->barrel_count == k_weapon_barrel_slots &&
			definition->triggers[_first_trigger].behavior == _trigger_behavior_lock_on &&
			weapon->barrels[barrel_index == _weapon_barrel_0].state == _barrel_recovering)
			goto done;

		// With too few rounds the barrel can try until it records a dry fire. Only barrels with firing effects
		// record one. A weapon with interruptible reloads does not even try if it lacks the rounds for one
		// shot and partial shots are not allowed.
		short magazine_index = barrel_definition->magazine_index;
		if (magazine_index != NONE)
		{
			s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
			if (magazine->rounds_loaded < barrel_definition->rounds_per_shot &&
				!TEST_FIELD_BIT(barrel_definition->allows_partial_shots) &&
				(definition->weapon_behavior_style == _weapon_style_interruptible_reload || (flags & k_barrel_dry_fired)))
				goto done;
			if (magazine->rounds_loaded < barrel_definition->rounds_minimum && (flags & k_barrel_dry_fired))
				goto done;
			if (magazine->state != _magazine_idle && !ignore_magazine_state)
			{
				if (definition->weapon_behavior_style != _weapon_style_interruptible_reload)
					goto done;
				weapon_notify_player_view(weapon_index, _first_person_idle);
				weapon_magazine_enter_reload_phase(_magazine_waiting_to_chamber, weapon_index, magazine_index);
			}
		}

		// The location comes from the weapon's common object data.
		point3f point;
		result = true;
		if (location_point_is_submerged(&((s_object_common_datum *)weapon)->location,
			object_get_world_position(weapon_index, &point), NULL))
			result = false;
	done:;
	}
	return result;
}

// Fills the HUD's snapshot of the weapon with its ammunition, heat, charge and target lock.
// @retail 0x100520
void weapon_get_status(long weapon_index, s_weapon_status *status)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	memset(status, 0, sizeof(*status));
	status->heat = weapon->heat;
	status->battery_used_fraction = weapon->battery_used_fraction;
	status->barrel_cycle_fraction = (real)weapon->barrel_cycle * (1.0f / k_weapon_byte_scale);
	status->is_overheated = (bool)((weapon->status_low >> _weapon_overheated_bit) & 1);
	status->is_trigger_pressed = (bool)((((byte)weapon->input_commands) >> _weapon_control_primary_bit) & 1);

	// Report loaded and reserve rounds separately for each magazine.
	status->magazine_count = (short)definition->magazine_count;
	for (short i = 0; i < definition->magazine_count; i++)
	{
		s_weapon_magazine *current_magazine = &weapon->magazines[i];
		s_weapon_magazine_definition *magazine_definition = &definition->magazines[i];
		bool active = false;
		long state = WEAPON_GET(weapon_index)->magazines[i].state;
		if (state > _magazine_idle && state <= _magazine_chambering)
			active = true;
		status->magazines[i].active = active;
		status->magazines[i].idle = current_magazine->state == _magazine_idle;
		status->magazines[i].loaded_round_count = WEAPON_GET(weapon_index)->magazines[i].rounds_loaded;
		status->magazines[i].magazine_capacity = magazine_definition->rounds_loaded_maximum;
		status->magazines[i].reserve_round_count = (short)weapon_get_reserve_rounds(i, weapon_index, false);
		status->magazines[i].reserve_capacity = magazine_definition->rounds_unloaded_maximum;
	}

	// A recent target can be available before the lock starts.
	if (definition->trigger_count > 0 && definition->triggers[_first_trigger].behavior == _trigger_behavior_lock_on &&
		weapon->magazines[_first_magazine].rounds_loaded > 0)
	{
		byte state = weapon->triggers[_first_trigger].state;
		if (state == _trigger_idle)
		{
			long target_index;
			byte marker_index;
			if (weapon_get_recent_target(weapon_index, &target_index, &marker_index))
				status->can_lock_on = true;
		}
		else if (state == _trigger_locking_on || state == _trigger_locked_on)
		{
			long target_index = weapon->target_object_index;
			if (target_index != NONE)
			{
				s_object_common_datum *target = (s_object_common_datum *)object_try_get(target_index, NONE);
				if (target && weapon->target_marker_index != NONE)
				{
					long model_index = ((s_object_definition *)g_tag_instances[target->definition_index & k_tag_index_mask].bytes)->model_tag_index;
					if (model_index != NONE)
					{
						s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
						char marker_index = weapon->target_marker_index;
						if (marker_index >= 0 && marker_index < model->target_count)
						{
							s_object_marker marker;
							long name = model->targets[marker_index].marker_name;
							if (object_find_markers(target_index, name, &marker, 1, false) == 1)
								status->target_position = marker.matrix.position;
						}
					}
				}
			}

			// Show progress during acquisition, then signal a complete lock.
			if (weapon->triggers[_first_trigger].state == _trigger_locking_on)
			{
				real duration = g_game_time_globals->ticks_per_second * k_weapon_lock_seconds;
				long ticks = real_to_long(duration);
				status->is_locking_on = true;
				status->target_fraction = 1.0f - (real)weapon->triggers[_first_trigger].timer / ticks;
			}
			else
				status->has_target_lock = true;
		}
	}

	// A press-and-hold weapon can also report a stored charge.
	weapon = WEAPON_GET(weapon_index);
	definition = WEAPON_DEFINITION(weapon);
	if (definition->trigger_count > 0)
	{
		s_weapon_trigger_definition *trigger_tag_entry = definition->triggers;
		if (weapon->triggers[_first_trigger].state == _trigger_charged && trigger_tag_entry->behavior == _trigger_behavior_press_and_hold &&
			trigger_tag_entry->hold_action == _trigger_action_charge)
			status->is_charged = true;
	}
}

// Scenario placement supplies the ammunition and initial physics settings.
struct s_scenario_weapon_view
{
	byte common[offsetof(s_scenario_object_placement, type_specific)];
	short rounds_total;
	short rounds_loaded;
	struct
	{
		dword at_rest : 1;
		dword : 1;
		dword accelerates : 1;
		dword : 29;
	} flags;
};

CHECK_SIZE(s_scenario_weapon_view, 0x54);

// Sets the first magazine's rounds and the initial physics from the scenario and returns the weapon index.
// The half ammunition modifier halves both round counts in campaign.
// Weapons that do not start at rest are raised slightly.
// @retail 0xfda00
long __stdcall weapon_place_from_scenario(long weapon_index, s_scenario_weapon_view *placement)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	if (definition->magazine_count > 0)
	{
		short loaded = placement->rounds_loaded;
		short total = placement->rounds_total;
		if (g_current_game->game_mode == _game_mode_campaign_level &&
			g_campaign_modifiers_active[_campaign_modifier_half_ammunition])
		{
			loaded /= k_ammunition_modifier_divisor;
			total /= k_ammunition_modifier_divisor;
		}
		weapon_magazine_set_rounds(weapon_index, loaded, _first_magazine, total);
	}
	object_set_physics_at_rest(weapon_index, TEST_FIELD_BIT(placement->flags.at_rest));
	dword *flags = &weapon->object_flags;
	*flags |= k_weapon_exempt_from_cleanup;
	if (!TEST_FIELD_BIT(placement->flags.accelerates))
		((s_weapon_item_flags_view *)weapon)->ignores_impulses = true;
	else
		((s_weapon_item_flags_view *)weapon)->ignores_impulses = false;
	if (!TEST_FIELD_BIT(placement->flags.at_rest))
		((s_object_common_datum *)weapon)->position.z += k_weapon_placement_lift;
	return weapon_index;
}

// Sets up a new weapon and always returns true. It uses neither the placement nor the failure flag.
// The weapon starts idle without a target. Each magazine loads its initial rounds up to capacity
// and puts the remainder in reserve up to the reserve limit.
// The indices of the running overheat, trigger and barrel effects start at NONE. Barrel timers start at 127.
// @retail 0xfdad0
bool __stdcall weapon_initialize(long weapon_index, void *placement, bool *failed)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	weapon->state = _weapon_state_idle;
	weapon->target_object_index = NONE;
	weapon->overheat_effect_index = NONE;
	weapon->switch_target = 0.0f;
	weapon->switch_value = 0.0f;
	weapon_change_state_and_animation(weapon_index, _weapon_state_idle, true);
	// Clear the target again after the idle request.
	weapon->target_object_index = NONE;
	weapon->target_marker_index = NONE;
	weapon->last_target_time = 0;
	weapon->pull_direction = _weapon_pull_still;
	weapon->trigger_hold_ticks = 0;
	weapon->pull_baseline = 0;
	weapon->previous_trigger_pull = 0;
	short magazine_index;
	short i;
	for (magazine_index = 0; magazine_index < definition->magazine_count; magazine_index++)
	{
		s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
		s_weapon_magazine_definition *magazine_definition = &definition->magazines[magazine_index];
		magazine->rounds_loaded = magazine_definition->initial_rounds > magazine_definition->rounds_loaded_maximum ?
			magazine_definition->rounds_loaded_maximum : magazine_definition->initial_rounds;
		long remaining = magazine_definition->initial_rounds - magazine->rounds_loaded;
		magazine->rounds_unloaded = remaining > magazine_definition->rounds_unloaded_maximum ?
			magazine_definition->rounds_unloaded_maximum : remaining;
	}
	for (i = 0; i < definition->trigger_count; i++)
		weapon->triggers[i].effect_index = NONE;
	for (i = 0; i < definition->barrel_count; i++)
	{
		s_weapon_barrel *barrel = &weapon->barrels[i];
		barrel->timer = k_barrel_timer_limit;
		barrel->effect_index = NONE;
	}
	weapon->objective_index = NONE;
	weapon_animation_clear(weapon_index);
	return true;
}

// Asks the holder to reload the selected magazine and returns true if the unit accepts the request.
// The request identifies the hand holding the weapon. If neither hand holds it, the result is false.
// @retail 0xfdc70
bool __stdcall weapon_request_unit_reload(long weapon_index, short magazine_index)
{
	long unit_index = NONE;
	s_record_pool *objects = g_object_headers;
	// Read the header table separately for each hand.
	byte *volatile *headers = &objects->data;
	s_weapon *weapon = WEAPON_GET(weapon_index);
	if (TEST_FIELD_BIT(weapon->in_inventory))
		unit_index = weapon->unit_index;
	bool result = false;
	if (unit_index != NONE)
	{
		s_unit_record *unit = ((s_unit_header *)*headers)[unit_index & k_object_pool_index_mask].unit;
		short current_slot = unit->primary_weapon_slot;
		long current_weapon = NONE;
		if (current_slot != NONE)
			current_weapon = unit->weapon_object_indices[current_slot];
		bool current = weapon_index == current_weapon;
		unit = ((s_unit_header *)*headers)[unit_index & k_object_pool_index_mask].unit;
		short other_slot = unit->secondary_weapon_slot;
		long other_weapon = NONE;
		if (other_slot != NONE)
			other_weapon = unit->weapon_object_indices[other_slot];
		if (current || weapon_index == other_weapon)
		{
			if (magazine_index == _first_magazine)
				result = unit_request_by_type(unit_index, current ? _unit_request_reload_0 : _unit_request_offhand_reload_0);
			if (magazine_index == _second_magazine)
				result = unit_request_by_type(unit_index, current ? _unit_request_reload_1 : _unit_request_offhand_reload_1);
		}
	}
	return result;
}

// Advances a magazine by one tick and returns true if it needs to keep the weapon awake.
// Recharging, running a timer or being outside the idle state keeps the weapon awake.
// The update also advances the stages of reloading and chambering.
// @retail 0xfdd50
bool __stdcall weapon_magazine_update(long weapon_index, long magazine_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
	s_weapon_magazine_definition *magazine_definition = &WEAPON_DEFINITION(weapon)->magazines[magazine_index];
	bool result = false;

	// Carry fractional rounds into later ticks.
	if (magazine_definition->recharge_rounds_per_second > 0 && magazine->rounds_loaded < magazine_definition->rounds_loaded_maximum)
	{
		long recharge_divisor = g_game_time_globals->ticks_per_second;
		long rounds = magazine_definition->recharge_rounds_per_second / recharge_divisor;
		long remainder = magazine_definition->recharge_rounds_per_second % recharge_divisor;
		magazine->rounds_loaded += (short)rounds;
		magazine->rounds_fraction += (short)remainder;
		if (magazine->rounds_fraction >= g_game_time_globals->ticks_per_second)
		{
			magazine->rounds_loaded++;
			magazine->rounds_fraction -= g_game_time_globals->ticks_per_second;
		}
		if (magazine->rounds_loaded > magazine_definition->rounds_loaded_maximum)
			magazine->rounds_loaded = magazine_definition->rounds_loaded_maximum;
		simulation_weapon_mark_ammunition_changed(weapon_index);
		result = true;
	}

	// ticks counts down the phase. remaining_load_ticks counts down to the frame that loads the rounds, if the phase
	// has one.
	if (magazine->ticks > 0)
	{
		magazine->ticks--;
		result = true;
	}
	if (magazine->remaining_load_ticks > 0)
	{
		magazine->remaining_load_ticks--;
		result = true;
	}
	if (magazine->state != _magazine_idle)
		result = true;
	switch (magazine->state)
	{
	case _magazine_reload:
	case _magazine_reload_first_stage:
	case _magazine_reload_later_stage:
		if (magazine->remaining_load_ticks > magazine->ticks)
			magazine->remaining_load_ticks = magazine->ticks;
		if (magazine->remaining_load_ticks == 0)
			weapon_magazine_load_rounds(weapon_index, (short)magazine_index);

		// At the end of a reload phase, a pressed trigger prevents the next reload request if its barrel can fire,
		// even if only a dry fire would come of it.
		if (magazine->ticks == 0)
		{
			long reserve = weapon_get_reserve_rounds(magazine_index, weapon_index, false);
			if (magazine->state == _magazine_reload)
				weapon_magazine_enter_reload_phase(_magazine_idle, weapon_index, (short)magazine_index);
			else
				weapon_magazine_enter_reload_phase(_magazine_between_stages, weapon_index, (short)magazine_index);
			bool primary_can_fire =
				TEST_FIELD_BIT(weapon->controls.is_primary_pressed) &&
				weapon_barrel_can_fire(weapon_index, _weapon_barrel_0, true);
			bool secondary_can_fire =
				TEST_FIELD_BIT(weapon->controls.is_secondary_pressed) &&
				weapon_barrel_can_fire(weapon_index, _weapon_barrel_1, true);
			if (!(reserve > 0 && magazine->rounds_loaded < magazine_definition->rounds_loaded_maximum &&
				!(magazine_definition->flags & k_magazine_discard_loaded) && !primary_can_fire && !secondary_can_fire &&
					weapon_request_unit_reload(weapon_index, (short)magazine_index)))
				weapon_magazine_end_reload(weapon_index, (short)magazine_index, primary_can_fire | secondary_can_fire);
		}
		break;
	case _magazine_between_stages:
		break;
	case _magazine_waiting_to_chamber:
		weapon_magazine_begin_chambering(weapon_index, (short)magazine_index);
		break;
	case _magazine_chambering:
		if (magazine->ticks == 0)
			weapon_magazine_enter_reload_phase(_magazine_idle, weapon_index, (short)magazine_index);
		break;
	default:
		break;
	}
	return result;
}

bool __stdcall weapon_tick(long weapon_index);

// Looks up a model input by its string handle (a number identifying the name) and returns true if recognized.
// The outputs give its value from 0 to 1 and whether it is above 0.
// An unknown name returns false and leaves both outputs untouched.
// @retail 0xff5f0
bool __stdcall weapon_get_function_value(long weapon_index, long function_name, real *function_value, bool *active)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	real result = 0.0f;
	long index;
	switch (function_name)
	{
	case _weapon_function_enabled_output:
		// Scripts can suppress this output without changing the underlying charge.
		if (g_object_globals->weapon_output_disabled)
			result = 0.0f;
		else
			return weapon_get_function_value(weapon_index, _weapon_function_shot_charge_or_heat, function_value, active);
		break;
	case _weapon_function_shot_charge_or_heat:
	{
		// The strongest of firing, charging and heat drives this input.
		long i;
		for (i = 0; i < definition->barrel_count; i++)
			result = result > weapon->barrels[i].shot_output ? result : weapon->barrels[i].shot_output;
		for (i = 0; i < definition->trigger_count; i++)
		{
			s_weapon_trigger_definition *trigger_tag = &definition->triggers[i];
			if (trigger_tag->charge_build_time > 0.0f)
			{
				real candidate = weapon_trigger_get_charge_fraction(weapon_index,
					(short)i) * TRIGGER_CHARGE_SCALE(trigger_tag);
				result = result > candidate ? result : candidate;
			}
			if (weapon->triggers[i].state == _trigger_charged)
			{
				real candidate = TRIGGER_CHARGE_SCALE(trigger_tag) +
					(1.0f - TRIGGER_CHARGE_SCALE(trigger_tag)) * weapon->charged_output_fraction;
				result = result > candidate ? result : candidate;
			}
		}
		real candidate = weapon->heat * definition->heat_output_scale;
		if (!(result > candidate))
			result = candidate;
		break;
	}

	// The model can also show battery use, heat and the switch. Two inputs share their string handles with animations.
	// _animation_draw is 1 while a hand holds the weapon. _animation_overheated falls to 0 as an overheated weapon
	// cools to its recovery threshold.
	case _weapon_function_battery_used:
		result = weapon->battery_used_fraction;
		break;
	case _weapon_function_heat:
		result = weapon->heat;
		break;
	case _animation_draw:
		if (item_is_held_in_hand(weapon_index))
			result = 1.0f;
		break;
	case _weapon_function_switch:
		result = weapon->switch_value;
		break;
	case _weapon_function_battery_ready:
		if (!item_is_held_in_hand(weapon_index) ||
			((bool)(((dword)weapon->status_flags >> _weapon_draw_delay_elapsed_bit) & 1)))
		{
			if (weapon->battery_used_fraction < 1.0f)
				result = 1.0f;
		}
		break;
	case _animation_overheated:
		if (((bool)(((dword)weapon->status_flags >> _weapon_overheated_bit) & 1)) &&
			definition->overheat_recovery_threshold != 1.0f)
			result = (weapon->heat - definition->overheat_recovery_threshold) /
				(1.0f - definition->overheat_recovery_threshold);
		break;
	case _unit_function_barrel_cycle:
		result = (real)weapon->barrel_cycle * (1.0f / k_weapon_byte_scale);
		break;

	// The bomb has three indicators as well as a continuous arming fraction.
	case _weapon_function_bomb_armed:
	case _weapon_function_bomb_arming:
	case _weapon_function_bomb_unarmed:
		// Both bomb paths start with a zero result.
		result = 0.0f;
		if (g_current_game->game_mode == _game_mode_multiplayer && weapon->objective_index != NONE &&
			game_engine_is_assault_bomb(weapon_index))
		{
			real progress = assault_bomb_get_arming_progress(weapon_index);
			if (function_name == _weapon_function_bomb_unarmed)
			{
				if (progress == 0.0f)
					result = 1.0f;
			}
			else if (function_name == _weapon_function_bomb_arming)
			{
				if (progress > 0.0f && progress < 1.0f)
					result = 1.0f;
			}
			else if (function_name == _weapon_function_bomb_armed)
			{
				if (progress == 1.0f)
					result = 1.0f;
			}
		}
		break;
	case _weapon_function_bomb_arming_progress:
		result = 0.0f;
		if (g_current_game->game_mode == _game_mode_multiplayer && weapon->objective_index != NONE &&
			game_engine_is_assault_bomb(weapon_index))
			result = assault_bomb_get_arming_progress(weapon_index);
		break;

	// Recent fire gives this barrel's firing level through the tick after either barrel's
	// last accepted shot, even on battery failure. The ordinary level has no time limit.
	case _weapon_function_recent_fire_0:
	case _weapon_function_recent_fire_1:
		index = function_name == _weapon_function_recent_fire_0 ? _weapon_barrel_0 : _weapon_barrel_1;
		if (index < definition->barrel_count)
		{
			result = weapon->barrels[index].firing_level;
			if ((long)(g_game_time_globals->game_time - weapon->last_shot_time) > k_weapon_recent_fire_ticks)
				result = 0.0f;
		}
		break;
	case _weapon_function_charge_0:
	case _weapon_function_charge_1:
		index = function_name == _weapon_function_charge_0 ? _first_trigger : _second_trigger;
		if (index < definition->trigger_count)
			result = weapon_trigger_get_charge_fraction(weapon_index, (short)index);
		break;
	case _weapon_function_magazine_fraction_0:
	case _weapon_function_magazine_fraction_1:
		index = function_name == _weapon_function_magazine_fraction_0 ? _first_magazine : _second_magazine;
		if (index < definition->magazine_count)
		{
			s_weapon_magazine_definition *magazine_definition = &definition->magazines[index];
			if (magazine_definition->rounds_loaded_maximum != 0)
				result = (real)weapon->magazines[index].rounds_loaded / (real)magazine_definition->rounds_loaded_maximum;
		}
		break;
	case _weapon_function_firing_level_0:
	case _weapon_function_firing_level_1:
		index = function_name == _weapon_function_firing_level_0 ? _weapon_barrel_0 : _weapon_barrel_1;
		if (index < definition->barrel_count)
			result = weapon->barrels[index].firing_level;
		break;
	case _weapon_function_shot_pulse_0:
	case _weapon_function_shot_pulse_1:
		index = function_name == _weapon_function_shot_pulse_0 ? _weapon_barrel_0 : _weapon_barrel_1;
		if (index < definition->barrel_count)
			result = weapon->barrels[index].shot_pulse;
		break;
	case _weapon_function_primary_pressed:
		if (TEST_FIELD_BIT(weapon->controls.is_primary_pressed))
			result = 1.0f;
		break;
	case _weapon_function_secondary_pressed:
		if (TEST_FIELD_BIT(weapon->controls.is_secondary_pressed))
			result = 1.0f;
		break;

	// The ammunition display drives each decimal digit separately.
	case _weapon_function_rounds_ones:
		if (definition->magazine_count > 0)
			result = (real)(weapon->magazines[_first_magazine].rounds_loaded % (long)k_weapon_display_radix)
				* k_weapon_digit_scale;
		break;
	case _weapon_function_rounds_tens:
		if (definition->magazine_count > 0)
			result = (real)((weapon->magazines[_first_magazine].rounds_loaded / (long)k_weapon_display_radix) %
				(long)k_weapon_display_radix)
				* k_weapon_digit_scale;
		break;
	default:
		return false;
	}
	if (result < 0.0f)
		result = 0.0f;
	else if (result > 1.0f)
		result = 1.0f;
	*function_value = result;
	*active = result > 0.0f;
	return true;
}

// The table of functions that the object system calls for weapons, laid out as s_object_type_definition. It names
// only the slots that weapons fill, and the placement callback takes the weapon's own scenario record.
// type_hierarchy lists the kinds whose functions also run for a weapon: object, item and weapon.
struct s_weapon_type_definition_view
{
	char const *name;
	dword group_tag;
	short datum_size;
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
	void *before_create[sizeof(((s_object_type_definition *)0)->callbacks_before_create) / sizeof(void *)];
	bool (__stdcall *create)(long, void *, bool *);
	long (__stdcall *place)(long, s_scenario_weapon_view *);
	void *before_update[(offsetof(s_object_type_definition, update) -
		offsetof(s_object_type_definition, release_groups)) / sizeof(void *)];
	bool (__stdcall *update)(long);
	void *before_query_function_value[(offsetof(s_object_type_definition, query_function_value) -
		offsetof(s_object_type_definition, late_update)) / sizeof(void *)];
	bool (__stdcall *query_function_value)(long, long, real *, bool *);
	void *after_query_function_value[(offsetof(s_object_type_definition, type_hierarchy) -
		offsetof(s_object_type_definition, attach_simulation_entity)) / sizeof(void *)];
	void *type_hierarchy[k_object_type_hierarchy_size];
	void *next;
};

CHECK_OFFSET(s_weapon_type_definition_view, create, offsetof(s_object_type_definition, create));
CHECK_OFFSET(s_weapon_type_definition_view, query_function_value, offsetof(s_object_type_definition, query_function_value));
CHECK_OFFSET(s_weapon_type_definition_view, type_hierarchy, offsetof(s_object_type_definition, type_hierarchy));
CHECK_SIZE(s_weapon_type_definition_view, sizeof(s_object_type_definition));

s_weapon_type_definition_view g_object_type_weapon =
{
	"weapon", _tag_code_weapon, sizeof(s_weapon),
	offsetof(s_loaded_scenario, weapon_placement_count), offsetof(s_loaded_scenario, weapon_palette_count),
	sizeof(s_scenario_weapon_view),
	{ NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	weapon_initialize, weapon_place_from_scenario,
	{ NULL, NULL, NULL }, weapon_tick, { NULL, NULL }, weapon_get_function_value,
	{ NULL },
	{ &g_object_type_base, &g_object_type_item, &g_object_type_weapon }
};

// Asks the holder for a reload if the barrel's magazine holds too few rounds for a shot. Returns true if a reload is
// needed and the magazine has room and rounds in reserve, even if no request goes through. A request needs a parent
// object and trigger input that is not blocked.
// Without room or reserves, a needed reload resets all triggers and starts recovery on firing barrels.
// @retail 0x1023d0
bool weapon_barrel_reload_if_empty(long weapon_index, long barrel_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
	bool result = false;
	if (barrel_definition->magazine_index != NONE)
	{
		s_weapon_magazine_definition *magazine_definition = &definition->magazines[barrel_definition->magazine_index];
		s_weapon_magazine *magazine = &weapon->magazines[barrel_definition->magazine_index];
		if ((magazine->rounds_loaded < barrel_definition->rounds_per_shot &&
			!TEST_FIELD_BIT(barrel_definition->allows_partial_shots)) ||
			magazine->rounds_loaded < barrel_definition->rounds_minimum || magazine->rounds_loaded == 0)
		{
			long magazine_index = barrel_definition->magazine_index;
			if (weapon_get_reserve_rounds(magazine_index, weapon_index, false) > 0 &&
				magazine->rounds_loaded < magazine_definition->rounds_loaded_maximum)
			{
				if (!TEST_FIELD_BIT(weapon->controls.blocks_trigger_input) &&
					weapon->parent_index != NONE)
					weapon_request_unit_reload(weapon_index, barrel_definition->magazine_index);
				result = true;
			}
			else
			{
				for (long i = 0; i < definition->trigger_count; ++i)
				{
					s_weapon *current = WEAPON_GET(weapon_index);
					current->triggers[(short)i].state = _trigger_idle;
					current->triggers[(short)i].timer = 0;
				}
				for (long i = 0; i < definition->barrel_count; ++i)
					if (weapon->barrels[i].state == _barrel_firing)
						weapon_barrel_begin_recovery(weapon_index, (short)i);
			}
		}
	}
	return result;
}

// Plays the detonation effect and requests deletion, except on a distributed client (a console in a network game
// whose host decides what happens to objects).
// @retail 0x104030
void weapon_explode_and_delete(long weapon_index)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
		weapon_play_effect(weapon_index, definition->detonation_effect, NONE, 0.0f, 0.0f);
		object_request_deletion(weapon_index);
	}
}

// Applies the configured action when a locally charged trigger's timer reaches zero.
// It requests detonation, begins releasing a charged shot or does nothing.
// Releasing a full charge without a delay clears the timer on the same tick.
// @retail 0x102f10
void weapon_trigger_charge_expired(long weapon_index, short trigger_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_trigger_definition *trigger_tag_entry = &WEAPON_DEFINITION(weapon)->triggers[trigger_index];
	switch (trigger_tag_entry->charge_expired_action)
	{
	case _charge_expired_detonate:
		weapon_explode_and_delete(weapon_index);
		break;
	case _charge_expired_fire:
		weapon_trigger_fire_charged_shot(weapon_index, trigger_index);
		break;
	}
}

// A conversion gives the pickup definition and the maximum reserve rounds it supplies.
struct s_ammo_conversion_entry
{
	short count;
	byte unknown02[6];
	long definition_index;
};

// Moves rounds from a pickup into the weapon's reserve, as far as its magazines have room, and writes their number to
// *rounds. The pickup is a weapon of the same kind or an object that a magazine's definition converts into rounds.
// Returns true if the last magazine with room got rounds from a weapon of the same kind, or if a conversion matched
// a magazine with room, even for zero rounds. Distributed clients take nothing and return false.
// On success, a pickup that seems empty is marked for deletion unless it can be dual wielded. It seems empty if
// no magazine that supplied rounds has any left. Only magazines that supplied rounds count toward this test.
// A local user_index enables the pickup sound. unit_index is the unit whose player the simulation tells of the pickup.
// @retail 0xffc60
bool __stdcall weapon_take_ammunition_from_object(long weapon_index, long pickup_index, long unit_index,
	long user_index, short *rounds)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_object_common_datum *pickup = OBJECT_DATUM_AT(pickup_index);
	s_object_definition *pickup_definition =
		(s_object_definition *)g_tag_instances[pickup->definition_index & k_tag_index_mask].bytes;
	bool source_has_rounds_left = false;
	bool pickup_succeeded = false;
	*rounds = 0;

	// Limit each magazine by its own free reserve space.
	for (short i = 0; i < definition->magazine_count; ++i)
	{
		s_weapon_magazine *magazine = &weapon->magazines[i];
		s_weapon_magazine_definition *magazine_definition = &definition->magazines[i];
		short available = magazine_definition->rounds_unloaded_maximum - magazine->rounds_unloaded;
		if (available > 0)
		{
			s_weapon_magazine *source = NULL;
			short transfer = 0;
			if (weapon->definition_index == pickup->definition_index)
			{
				// Only a matching weapon supplies rounds from a live magazine.
				source = &((s_weapon *)pickup)->magazines[i];
				transfer = (short)MIN(source->rounds_unloaded + source->rounds_loaded, available);
				pickup_succeeded = transfer > 0;
			}
			else
			{
				for (short j = 0; j < magazine_definition->conversion_count; ++j)
				{
					s_ammo_conversion_entry *conversion = &magazine_definition->conversions[j];
					if (conversion->definition_index == pickup->definition_index)
					{
						transfer = MIN(conversion->count, available);
						pickup_succeeded = true;
						break;
					}
				}
			}

			// Spend the source reserve before taking rounds from its loaded magazine.
			if (transfer > 0 && g_current_game->simulation_mode != _simulation_distributed_client)
			{
				if (source)
				{
					short unloaded = MIN(source->rounds_unloaded, transfer);
					long loaded = transfer - unloaded;
					loaded = MIN(source->rounds_loaded, loaded);
					source->rounds_unloaded -= unloaded;
					source->rounds_loaded -= (short)loaded;
					if (source->rounds_unloaded > 0 || source->rounds_loaded > 0)
						source_has_rounds_left = true;
				}
				magazine->rounds_unloaded += transfer;
				*rounds += transfer;
			}
		}
	}

	// Wake both objects even when the host must perform the transfer.
	if (pickup_succeeded)
	{
		object_wake_with_parents(weapon_index);
		object_wake_with_parents(pickup_index);
		if (g_current_game->simulation_mode == _simulation_distributed_client)
		{
			pickup_succeeded = false;
		}
		else
		{
			bool retained = ((bool)((((dword)1 << pickup_definition->object_type_low) >> _object_kind_weapon) & 1)) ?
				weapon_can_dual_wield(pickup_index) : false;
			// Weapons that can be dual wielded survive pickup even when they seem empty.
			if (!source_has_rounds_left && !retained)
				object_request_deletion(pickup_index);
			if (user_index != NONE)
			{
				if ((1 << pickup_definition->object_type_low) & k_object_weapon_flag)
				{
					if (definition->ammunition_pickup_sound != NONE)
						sound_play_nonspatial(1.0f, definition->ammunition_pickup_sound);
				}
				else
				{
					// Non-weapon ammunition uses the equipment pickup sound.
					s_pickup_equipment_tag *equipment_tag =
						(s_pickup_equipment_tag *)g_tag_instances[pickup->definition_index & k_tag_index_mask].bytes;
					if (equipment_tag->pickup_sound_index != NONE)
						sound_play_nonspatial(1.0f, equipment_tag->pickup_sound_index);
				}
			}

			// Notify the player and flag ammunition changes for comparison on the host.
			simulation_event_send_pickup_ammunition(unit_index, pickup->definition_index, weapon->definition_index, *rounds);
			simulation_weapon_mark_ammunition_changed(weapon_index);
			if ((1 << pickup_definition->object_type_low) & k_object_weapon_flag)
			{
				// The simulation calls are followed by a fresh lookup of the pickup.
				s_object_common_datum *pickup_object = OBJECT_DATUM_AT(pickup_index);
				if (pickup_object->replication_entity_index != NONE)
					simulation_entity_mark_changed(pickup_object->replication_entity_index, k_weapon_ammo_flag);
			}
		}
	}
	return pickup_succeeded;
}

// Accounts for one or more shots, applies heat and recoil and queues successful shots for
// weapon_barrel_create_projectiles. A rejected attempt can still play a dry fire effect.
// Excess heat can destroy the weapon even then.
// @retail 0x102fb0
void __stdcall weapon_barrel_take_shot(long weapon_index, short barrel_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	// This offset selects weapon->barrels[barrel_index]. After notifying the view, the code fetches
	// the weapon again and reuses the offset to set updated->barrels[barrel_index].shot_pulse.
	long barrel_offset = barrel_index * (long)sizeof(s_weapon_barrel);
	s_weapon_barrel *barrel = (s_weapon_barrel *)((byte *)weapon->barrels + barrel_offset);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_barrel_definition *barrel_tag = &definition->barrels[barrel_index];
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	long recoil_damage_index = NONE, effect_tag_index = NONE;
	real heat_fraction = 0.0f, effect_strength = 0.0f;
	bool shot_accepted = false, battery_failure = false;
	long rounds = barrel_tag->rounds_per_shot;
	long extra_shot_count = 0;
	object_wake_with_parents(weapon_index);

	// Count all extra shots due this tick. If the magazine can cover one full shot but not all of them,
	// the check below requests just one. The extras stay in shots_due for a later attempt.
	// With less than one full shot, it keeps the extras in this attempt and tests whether the barrel
	// allows partial shots and has its minimum number of rounds.
	if (barrel->shots_due >= 1.0f)
	{
		extra_shot_count = (long)floor(barrel->shots_due);
		rounds *= extra_shot_count + 1;
	}

	// Check the shot before choosing its effect. Only player-held weapons spend rounds.
	if (barrel_tag->magazine_index != NONE)
	{
		s_weapon_magazine_definition *magazine_definition = &definition->magazines[barrel_tag->magazine_index];
		s_weapon_magazine *magazine = &weapon->magazines[barrel_tag->magazine_index];
		if (magazine->rounds_loaded < rounds && magazine->rounds_loaded >= barrel_tag->rounds_per_shot)
		{
			extra_shot_count = 0;
			rounds = barrel_tag->rounds_per_shot;
		}
		if ((magazine->rounds_loaded >= rounds || TEST_FIELD_BIT(barrel_tag->allows_partial_shots)) &&
			(!TEST_FIELD_BIT(definition->stops_when_depleted) || !(weapon->battery_used_fraction >= 1.0f) ||
				weapon_has_infinite_ammunition(weapon_index)) &&
			magazine->rounds_loaded >= barrel_tag->rounds_minimum &&
			(!TEST_FIELD_BIT(definition->blocks_fire_while_boosting) || unit_index == NONE ||
				!(((1 << ((s_object_header_datum *)g_object_headers->data)[unit_index & k_object_pool_index_mask].type) & k_object_vehicle_flag)) ||
				!(unit_get_boost_fraction(unit_index) > 0.0f)) && !barrel->is_disabled)
		{
			if (TEST_FIELD_BIT(((s_weapon_item_flags_view *)weapon)->is_held_by_player))
				magazine->rounds_loaded -= (short)rounds;
			if (magazine->rounds_loaded <= 0)
				magazine->rounds_loaded = 0;
			else if (magazine_definition->flags & k_magazine_chamber_after_shot)
				weapon_magazine_enter_reload_phase(_magazine_waiting_to_chamber, weapon_index,
					barrel_tag->magazine_index);
			shot_accepted = true;
		}
	}
	else if (!TEST_FIELD_BIT(definition->stops_when_depleted) || !(weapon->battery_used_fraction >= 1.0f))
	{
		shot_accepted = true;
	}
	if (shot_accepted)
		simulation_weapon_mark_ammunition_changed(weapon_index);

	// Only barrels with firing effects test for battery failure or record a dry fire.
	if (barrel_tag->firing_effect_count > 0)
	{
		/* Each effect gets a fixed or random number of attempts. Even a skipped entry counts toward using the full
		   set before repeating. */
		if (barrel->firing_effect_attempts_remaining <= 0)
		{
			short previous_effect = barrel->firing_effect_index;
			short effect_index = previous_effect;
			if (TEST_FIELD_BIT(barrel_tag->randomizes_firing_effects))
				effect_index = (short)((long)_random(&g_random_seeds->deterministic_seed, NULL,
					0) % barrel_tag->firing_effect_count);
			do
			{
				if (barrel->used_firing_effects == ((1 << barrel_tag->firing_effect_count) - 1))
					barrel->used_firing_effects = 0;
				do
				{
					++effect_index;
					if (effect_index >= barrel_tag->firing_effect_count)
						effect_index = 0;
				} while (barrel->used_firing_effects & (1 << effect_index));
				s_weapon_firing_effect *entry = &barrel_tag->firing_effects[effect_index];
				barrel->firing_effect_index = effect_index;
				barrel->used_firing_effects |= (word)(1 << effect_index);
				short lower = entry->minimum_attempts, upper = entry->maximum_attempts;
				if (lower == upper)
					barrel->firing_effect_attempts_remaining = lower;
				else
					barrel->firing_effect_attempts_remaining = (short)(lower + ((_random(&g_random_seeds->deterministic_seed, NULL,
						0) * (upper - lower)) >> (long)k_random_result_shift));
			} while (barrel->firing_effect_attempts_remaining <= 0 && effect_index != previous_effect);
		}
		--barrel->firing_effect_attempts_remaining;
		s_weapon_firing_effect *entry = &barrel_tag->firing_effects[barrel->firing_effect_index];
		/* A failure from battery use prevents projectile creation without refunding any rounds spent. */
		if (definition->battery_failure_threshold > 0.0f && definition->battery_failure_threshold < 1.0f &&
			weapon->battery_used_fraction > definition->battery_failure_threshold)
		{
			real chance = (weapon->battery_used_fraction - definition->battery_failure_threshold) *
				definition->battery_failure_probability / (1.0f - definition->battery_failure_threshold);
			if (chance > random_next_real(&g_random_seeds->deterministic_seed, NULL, 0))
				battery_failure = true;
		}

		// Select the effect and recoil damage for this outcome.
		short effect_kind;
		if (!shot_accepted)
		{
			effect_kind = _firing_effect_dry_fire;
			barrel->has_dry_fired = true;
			barrel->has_unreported_dry_fire = true;
			effect_strength = 1.0f;
			heat_fraction = 0.0f;
		}
		else
		{
			effect_strength = barrel->firing_level;
			if (battery_failure)
			{
				effect_kind = _firing_effect_failure;
				heat_fraction = 0.0f;
			}
			else
			{
				effect_kind = _firing_effect_shot;
				if (definition->overheat_threshold == 0.0f)
					heat_fraction = 0.0f;
				else
					heat_fraction = weapon->heat / definition->overheat_threshold;
			}
		}
		// The tag indices of effects[effect_kind] and recoil_damage[effect_kind], read by byte address to match
		// the original's code.
		effect_tag_index = *(long *)((byte *)entry + offsetof(s_weapon_firing_effect,
			effects[0].tag_index) + effect_kind * sizeof(s_tag_reference));
		recoil_damage_index = *(long *)((byte *)entry + offsetof(s_weapon_firing_effect,
			recoil_damage[0].tag_index) + effect_kind * sizeof(s_tag_reference));
	}

	if (shot_accepted)
	{
		// The burst counts accepted shots even on battery failure. The muzzle advances only once.
		if (extra_shot_count)
			barrel->shots_due -= (real)extra_shot_count;
		barrel->burst_shot_count += (short)(extra_shot_count + 1);
		barrel->extra_shots = (short)extra_shot_count;
		++barrel->marker_counter;
		weapon->last_shot_time = g_game_time_globals->game_time;
		weapon_notify_player_view(weapon_index, battery_failure ? (barrel_index ? _first_person_failed_shot_1 :
			_first_person_failed_shot_0) : (barrel_index ? _first_person_fire_1 : _first_person_fire_0));
		s_weapon *updated = WEAPON_GET(weapon_index);
		s_record_pool *objects = g_object_headers;
		s_weapon_barrel_definition *updated_definition = &WEAPON_DEFINITION(updated)->barrels[barrel_index];
		if (updated_definition->shot_pulse_setting > 0.0f && !TEST_FIELD_BIT(updated_definition->pulses_on_chambering))
			((s_weapon_barrel *)((byte *)updated->barrels + barrel_offset))->shot_pulse = 1.0f;
		if (BARREL_SETTING(real, barrel_tag, shot_output_setting) > 0.0f)
			barrel->shot_output = 1.0f;

		// In multiplayer, request a firing marker for the player who fires. Distributed clients ignore the request.
		// In any game, ask to weaken the player carrier's camouflage. Each accepted attempt adds heat once,
		// even on battery failure. Player-held weapons use battery power unless ammunition is unlimited or the
		// weapon drains on kills.
		if (g_current_game->game_mode == _game_mode_multiplayer)
		{
			long controlling_unit_index = weapon_find_operating_unit(weapon_index);
			if (controlling_unit_index != NONE)
			{
				s_unit_record *controlling_unit = ((s_unit_header *)objects->data)[controlling_unit_index & k_object_pool_index_mask].unit;
				if (controlling_unit->controlling_player != NONE)
					player_marker_set_activity(controlling_unit->controlling_player, k_marker_activity_firing);
			}
		}
		if (unit_index != NONE && ((s_unit_header *)objects->data)[unit_index & k_object_pool_index_mask].unit->controlling_player != NONE)
			unit_camouflage_weaken(unit_index, definition->camouflage_weakening, definition->camouflage_limit);
		weapon->heat += BARREL_SETTING(real, barrel_tag, heat_per_shot);
		if (!TEST_FIELD_BIT(((s_weapon_item_flags_view *)weapon)->is_held_by_player) &&
			weapon->heat > definition->overheat_threshold)
			weapon->heat = definition->overheat_threshold;
		else if (weapon->heat > 1.0f)
			weapon->heat = 1.0f;
		if (!TEST_FIELD_BIT(definition->drains_on_kill))
			weapon_drain_battery(weapon_index, barrel_tag->battery_cost_per_shot);
		weapon_change_state_and_animation(weapon_index, barrel_index ? _weapon_state_fire_1 : _weapon_state_fire_0, false);

		// Only successful shots queue projectiles.
		if (!battery_failure)
		{
			barrel->has_pending_shot = true;
			weapon->has_pending_shot = true;
			unit_report_weapon_noise(unit_index, BARREL_SETTING(short, barrel_tag, firing_noise), true);
		}

		// The last gunner takes recoil damage in place of the carrier, but not the view kick.
		if (unit_index != NONE && recoil_damage_index != NONE)
		{
			long gunner_index = unit_get_last_gunner(unit_index);
			long recoil_target = unit_index;
			if (gunner_index != NONE)
				recoil_target = gunner_index;
			unit_apply_weapon_recoil_damage(recoil_target, recoil_damage_index);
		}
		if (definition->weapon_behavior_style == _weapon_style_second_barrel_overheat && barrel_index == _weapon_barrel_1)
			weapon->second_barrel_overheat_pending = true;
		if (unit_index != NONE)
		{
			if (unit_get_player_index(unit_index) != NONE)
			{
				long user_index = PLAYER_DATUM_AT(unit_get_player_index(unit_index))->user_index;
				if (user_index != NONE)
				{
					real kick_scale = curve_evaluate_transition(barrel->kick_fraction, BARREL_SETTING(short, barrel_tag, kick_transition));
					point2f kick = { 0.0f, BARREL_SETTING(real, barrel_tag, kick_minimum) +
						(barrel_tag->kick_maximum - BARREL_SETTING(real, barrel_tag, kick_minimum)) * kick_scale };
					player_control_apply_look_delta(user_index, kick.x, kick.y);
				}
			}
			unit_zoom_cancel(unit_index, true);
		}
	}

	// Excess heat can destroy the weapon even after a failed attempt.
	if (weapon->heat > definition->detonation_heat_threshold &&
		definition->detonation_probability > random_next_real(&g_random_seeds->deterministic_seed, NULL, 0))
		weapon_explode_and_delete(weapon_index);
	barrel->timer = 0;

	// On a cycling barrel, the firing effect follows the muzzle counter. The shot does too if it considers all markers.
	if (TEST_FIELD_BIT(barrel_tag->cycles_markers))
	{
		s_object_marker markers[k_weapon_marker_capacity];
		long marker_name = weapon_barrel_get_marker_name(weapon_index, barrel_index);
		long marker_object_index = weapon_get_visible_object(weapon_index);
		long count = object_find_markers(marker_object_index, marker_name, markers, k_weapon_marker_capacity, false);
		if (count >= 1)
		{
			long selected = barrel->marker_counter % count;
			long visible_object_index = weapon_get_visible_object(weapon_index);
			s_effect_marker marker;
			marker.name = marker_name;
			marker.position = markers[selected].matrix.position;
			marker.forward = markers[selected].matrix.forward;
			effect_new_on_object_node(NULL, effect_strength, effect_tag_index, visible_object_index,
				markers[selected].node_index, 1, &marker, heat_fraction, NULL, NULL, false);
		}
	}
	else
		barrel->effect_index = weapon_play_effect(weapon_index, effect_tag_index, barrel->effect_index, effect_strength, heat_fraction);
}

// Resets the trigger to idle and clears its timer.
// The byte offset into triggers stands to match the original's code.
PRIVATE __forceinline void weapon_clear_trigger(long weapon_index, short trigger_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	long offset = trigger_index * (long)sizeof(s_weapon_trigger);
	((s_weapon_trigger *)(offset + (byte *)weapon->triggers))->state = _trigger_idle;
	((s_weapon_trigger *)(offset + (byte *)weapon->triggers))->timer = 0;
}

// Returns the object whose model shows the weapon. While the weapon is hidden, pending deletion or without a model,
// that is its parent if it has one. Otherwise it is the weapon itself. weapon_get_visible_object gives the same.
// This copy is inlined to keep the header access in the barrel loop.
PRIVATE __forceinline long weapon_visible_model_owner(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_header *header = &((s_weapon_header *)g_object_headers->data)[weapon_index & k_object_pool_index_mask];
	byte header_flags = header->flags;
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	long result = weapon_index;
	bool hidden = (header_flags & k_object_header_pending_deletion) ||
		(weapon->object_flags & k_weapon_hidden);
	if (hidden || definition->model_index == NONE)
		if (weapon->parent_index != NONE)
			result = weapon->parent_index;
	return result;
}

// Asks a barrel to fire. The barrel loop of weapon_tick decides whether it does.
PRIVATE __forceinline void weapon_trigger_barrel(long weapon_index, short barrel_index)
{
	s_weapon_barrel *barrel = &WEAPON_GET(weapon_index)->barrels[barrel_index];
	barrel->is_fire_requested = true;
}

// Updates the weapon for one tick and returns true if it needs to stay awake.
// It updates animations, heat, magazines, triggers and barrels in that order, so a trigger
// can request a shot and the barrel can fire it on the same tick.
// Many flags are tested here by shifting their word by the number of the bit. s_weapon names the same bits.
// @retail 0xfdfb0
bool __stdcall weapon_tick(long weapon_index)
{
	s_weapon *weapon = weapon_get_unchecked(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool dual_wielding = weapon_is_dual_wielded(weapon_index);
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	real barrel_blend = unit_weapon_get_barrel_blend(unit_index, weapon_index);
	bool fire_blocked = false;
	long player_index = NONE;
	// barrel_blend is the weight of the alternate spread settings, for a weapon in each hand, against the normal ones.
	if (TEST_FIELD_BIT(definition->uses_dual_wield_spread))
		barrel_blend = dual_wielding ? 1.0f : 0.0f;

	// Find the player whose unit controls the weapon.
	long controlling_unit_index = weapon_find_operating_unit(weapon_index);
	if (controlling_unit_index != NONE)
	{
		s_unit_record *controlling_unit = UNIT_RECORD_AT(controlling_unit_index);
		if (controlling_unit->controlling_player != NONE)
			player_index = controlling_unit->controlling_player;
	}
	if (weapon->target_object_index != NONE && !object_try_get(weapon->target_object_index, NONE))
		weapon->target_object_index = NONE;

	// Advance the holder and weapon model animations, then check the model for chambering or animation end.
	// Chambering comes first, and a clip of one frame counts as ended.
	bool keep_awake = weapon_animation_update(weapon_index);
	if (WEAPON_GET(weapon_index)->animation_state_offset != NONE)
	{
		s_animation_state *state = (s_animation_state *)((byte *)weapon + weapon->animation_state_offset);
		s_animation *animation = state->channels[_animation_channel_base].animation_channel_get_clip();
		state->update(object_play_animation_event, weapon_index, 0, NULL, NULL);
		long channel_status = state->channels[_animation_channel_base].status_flags;
		if (state->channels[_animation_channel_base].triggered_events & k_weapon_chamber_event)
			weapon_on_chambering_frame_event(weapon_index);
		else if ((channel_status & k_channel_is_ending_flag) || (animation && animation->frame_count == 1))
			weapon_on_animation_finished(weapon_index);
		if (state->channels[_animation_channel_base].graph_tag_index != NONE &&
			state->channels[_animation_channel_base].animation_id.index != NONE &&
			(state->channels[_animation_channel_base].flags & k_channel_plays_flag) &&
			!(state->channels[_animation_channel_base].status_flags & k_channel_stands_still_mask) &&
			animation->frame_count > 1)
			keep_awake = true;
	}

	// Finish the draw delay and check whether the loose weapon should detonate.
	if (!(bool)((weapon->status_flags >> _weapon_draw_delay_elapsed_bit) & 1))
	{
		--weapon->draw_delay_ticks;
		if (weapon->draw_delay_ticks <= 0)
			weapon->status_low |= k_weapon_draw_delay_elapsed;
		keep_awake = true;
	}
	if (TEST_FIELD_BIT(definition->detonates_when_loose) && weapon->parent_index == NONE &&
		((bool)((weapon->object_flags >> (long)_object_in_clusters_bit) & 1)))
		item_start_detonation(weapon_index);
	if ((bool)(((word)weapon->input_commands >> _weapon_control_dry_fire_bit) & 1))
		weapon_play_first_dry_fire_effect(weapon_index);

	// Holding the switch command toggles the target and rearms the effect every tick.
	if (weapon->input_commands & k_weapon_control_switch)
	{
		if (weapon->switch_target == 0.0f)
		{
			weapon->status_flags &= ~k_weapon_switch_effect_handled;
			weapon->switch_target = 1.0f;
		}
		else
		{
			weapon->status_flags &= ~k_weapon_switch_effect_handled;
			weapon->switch_target = 0.0f;
		}
	}
	if (weapon->switch_value != weapon->switch_target)
	{
		bool increasing = weapon->switch_target > weapon->switch_value;
		if (!(bool)((weapon->status_flags >> _weapon_switch_effect_handled_bit) & 1))
		{
			long tag = increasing ? definition->switch_on_effect : definition->switch_off_effect;
			if (tag != NONE)
				weapon_play_effect(weapon_index, tag, NONE, 0.0f, 0.0f);
			weapon->status_low |= k_weapon_switch_effect_handled;
		}
		if (increasing)
		{
			weapon->switch_value += definition->switch_on_rate * g_game_time_globals->seconds_per_tick;
			weapon->switch_value = weapon->switch_value > weapon->switch_target ? weapon->switch_target :
				weapon->switch_value;
		}
		else
		{
			weapon->switch_value -= definition->switch_off_rate * g_game_time_globals->seconds_per_tick;
			weapon->switch_value = weapon->switch_value > weapon->switch_target ? weapon->switch_value :
				weapon->switch_target;
		}
		keep_awake = true;
	}

	// Enter overheat at the upper threshold and recover below the lower one.
	if (weapon->heat > 0.0f)
	{
		if (weapon->heat >= definition->overheat_threshold && !TEST_FIELD_BIT(weapon->is_overheated))
		{
			word *flags = &weapon->status_flags;
			*flags |= k_weapon_overheated;
			long owner = weapon_get_inventory_owner(weapon_index);
			if (owner != NONE)
				unit_zoom_cancel(owner, false);
			// A pending second-barrel attempt skips the overheat request, even on battery failure.
			// Its normal firing animation leads to the overheated loop. Its failed-shot animation leads to idle.
			if (definition->weapon_behavior_style == _weapon_style_second_barrel_overheat &&
				(bool)((weapon->status_flags >> _weapon_second_barrel_overheat_pending_bit) & 1))
				weapon->status_low &= k_weapon_clear_second_barrel_overheat;
			else
				weapon_notify_player_view(weapon_index, _first_person_overheat);
		}

		// Cooling pauses while the charged output is active.
		if (weapon->charged_output_fraction == 0.0f)
		{
			bool overheated = (bool)((weapon->status_flags >> _weapon_overheated_bit) & 1);
			real rate;
			if (overheated && definition->overheated_cooling_rate > 0.0f)
				rate = definition->overheated_cooling_rate;
			else
				rate = definition->cooling_rate;
			real delta = g_game_time_globals->seconds_per_tick * rate;
			if (definition->battery_cooling_penalty > 0.0f)
				delta *= 1.0f - weapon->battery_used_fraction * definition->battery_cooling_penalty;
			weapon->heat -= delta;
			if (weapon->heat < 0.0f)
				weapon->heat = 0.0f;

			// Request recovery once the estimated cooling time to the threshold fits within the time to the
			// animation's interrupt event or end. Allow at least one tick even if the animation is missing.
			if (overheated && !(bool)((weapon->status_flags >> _weapon_started_recovery_bit) & 1))
			{
				short ticks = first_person_weapon_animation_ticks(weapon_index, _animation_recover, _weapon_timing_interrupt_or_end);
				if (ticks <= 1)
					ticks = 1;
				if ((weapon->heat - definition->overheat_recovery_threshold) / delta <= (real)ticks)
				{
					weapon->status_flags |= k_weapon_started_recovery;
					weapon_notify_player_view(weapon_index, _first_person_recover);
				}
			}
		}
		if ((bool)((weapon->status_flags >> _weapon_overheated_bit) & 1) &&
			definition->overheat_recovery_threshold > weapon->heat)
			weapon->status_low &= k_weapon_clear_overheat;
		keep_awake = true;
	}

	// Stowing ends the overheat effect. It stops emitting at once and is gone when its last particles are.
	// Cooling below the recovery threshold pauses it. Its next update while the object is shown starts finishing it.
	long overheated_tag = definition->overheat_effect;
	if (overheated_tag != NONE)
	{
		bool stowed = TEST_FIELD_BIT(weapon->is_stowed);
		bool active = (bool)((weapon->status_flags >> _weapon_overheated_bit) & 1) && !stowed;
		long effect = weapon->overheat_effect_index;
		bool has_effect = (effect != NONE);
		if (active != has_effect)
		{
			if (active)
				weapon->overheat_effect_index = weapon_attach_effect(weapon_index, overheated_tag);
			else
			{
				if (stowed)
					effect_finish(effect);
				else
					effect_pause_or_finish(effect, true);
				weapon->overheat_effect_index = NONE;
			}
		}
	}

	// Clear the previous charge output before reading the trigger commands.
	weapon->charged_output_fraction = 0.0f;
	if (weapon->state_ticks > 0)
	{
		--weapon->state_ticks;
		keep_awake = true;
	}

	// Separate local button presses from remote requests to sustain fire or charge.
	// In the trigger loop, local_trigger_down includes a script's request. Blocked input leaves both
	// local_trigger_down and replicated_down false. A trigger that distinguishes a press from a hold
	// reads the analog pull separately.
	bool pressed[k_weapon_input_count], replicated_inputs[k_weapon_input_count];
	replicated_inputs[_weapon_input_primary] = (bool)(((word)weapon->input_commands >> _weapon_control_replicated_primary_bit) & 1);
	replicated_inputs[_weapon_input_secondary] = (bool)(((word)weapon->input_commands >> _weapon_control_replicated_secondary_bit) & 1);
	pressed[_weapon_input_primary] = (bool)(((word)weapon->input_commands >> _weapon_control_primary_bit) & 1);
	pressed[_weapon_input_secondary] = (bool)(((word)weapon->input_commands >> _weapon_control_secondary_bit) & 1);
	pressed[_weapon_input_third] = (bool)(((word)weapon->input_commands >> _weapon_control_third_bit) & 1);
	replicated_inputs[_weapon_input_third] = false;
	s_weapon *updated = WEAPON_GET(weapon_index);
	if ((bool)(((word)updated->input_commands >> _weapon_control_block_fire_bit) & 1) || updated->state_ticks > 0 ||
		(bool)((updated->status_flags >> _weapon_overheated_bit) & 1))
	{
		weapon->trigger_hold_ticks = 0;
		fire_blocked = true;
		keep_awake = true;
	}

	// Finish magazine work before a trigger can request a shot.
	for (short i = 0; i < definition->magazine_count; ++i)
		keep_awake |= weapon_magazine_update(weapon_index, i);
	for (short i = 0; i < definition->trigger_count; ++i)
	{
		s_weapon_trigger *trigger = &weapon->triggers[i];
		s_weapon_trigger_definition *trigger_tag = &definition->triggers[i];
		bool local_trigger_down = false;
		bool replicated_down = false;
		if (trigger->timer > 0)
		{
			--trigger->timer;
			keep_awake = true;
		}
		if (!fire_blocked)
		{
			long input = TRIGGER_SHORT(trigger_tag, input_index);
			local_trigger_down = pressed[input];
			replicated_down = replicated_inputs[input];
			if (trigger->is_forced_down)
				local_trigger_down = true;
		}
		switch (trigger->state)
		{
		// An idle trigger interprets the pull according to its behavior.
		case _trigger_idle:
			switch (trigger_tag->behavior)
			{
			case _trigger_behavior_automatic:
				if ((local_trigger_down || replicated_down) && TRIGGER_SHORT(trigger_tag, first_barrel_index) != NONE &&
					weapon_barrel_can_fire(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index), false))
				{
					trigger->is_requesting_fire = true;
					weapon_trigger_barrel(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index));
				}
				else
					trigger->is_requesting_fire = false;
				if (!local_trigger_down || replicated_down)
					weapon_barrel_clear_dry_fire(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index));
				break;
			case _trigger_behavior_once_per_pull:
				if (local_trigger_down)
				{
					if (trigger->is_rearmed && TRIGGER_SHORT(trigger_tag, first_barrel_index) != NONE &&
						weapon_barrel_can_fire(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index), false))
					{
						weapon_trigger_barrel(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index));
						trigger->is_rearmed = false;
					}
				}
				else
				{
					trigger->is_rearmed = true;
					weapon_barrel_clear_dry_fire(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index));
				}
				break;

			// While held and armed, retry the barrel selected by the current zoom.
			case _trigger_behavior_zoom_select:
				if (local_trigger_down)
				{
					if (trigger->is_rearmed)
					{
						bool zoomed = (bool)(((word)weapon->input_commands >> _weapon_control_zoom_bit) & 1);
						if (!zoomed)
						{
							if (TRIGGER_SHORT(trigger_tag, first_barrel_index) != NONE &&
								weapon_barrel_can_fire(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index), false))
							{
								weapon_trigger_barrel(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index));
								trigger->is_rearmed = false;
							}
						}
						if (zoomed)
						{
							if (TRIGGER_SHORT(trigger_tag, second_barrel_index) != NONE &&
								weapon_barrel_can_fire(weapon_index, TRIGGER_SHORT(trigger_tag, second_barrel_index), false))
							{
								weapon_trigger_barrel(weapon_index, TRIGGER_SHORT(trigger_tag, second_barrel_index));
								trigger->is_rearmed = false;
							}
						}
					}
				}
				else
				{
					trigger->is_rearmed = true;
					weapon_barrel_clear_dry_fire(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index));
					weapon_barrel_clear_dry_fire(weapon_index, TRIGGER_SHORT(trigger_tag, second_barrel_index));
				}
				break;

			// A player without a target can still fire immediately.
			case _trigger_behavior_lock_on:
				if (local_trigger_down)
				{
					if (trigger->is_rearmed && weapon_barrel_can_fire(weapon_index, _weapon_barrel_0, false))
					{
						if (player_index != NONE)
						{
							long target;
							byte target_marker_index;
							if (weapon_get_recent_target(weapon_index, &target, &target_marker_index))
								weapon_trigger_begin_lock_on(weapon_index, i);
							else
							{
								if (TRIGGER_SHORT(trigger_tag, first_barrel_index) != NONE &&
									weapon_barrel_can_fire(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index), false))
								{
									weapon_trigger_barrel(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index));
									trigger->is_rearmed = false;
								}
							}
						}
						else if (TRIGGER_SHORT(trigger_tag, second_barrel_index) != NONE &&
							weapon_barrel_can_fire(weapon_index, TRIGGER_SHORT(trigger_tag, second_barrel_index), false))
						{
							weapon_trigger_barrel(weapon_index, TRIGGER_SHORT(trigger_tag, second_barrel_index));
							trigger->is_rearmed = false;
						}
					}
				}
				else
				{
					trigger->is_rearmed = true;
					weapon_barrel_clear_dry_fire(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index));
					weapon_barrel_clear_dry_fire(weapon_index, TRIGGER_SHORT(trigger_tag, second_barrel_index));
				}
				break;

			// A press and a hold can select different barrels or start different actions.
			case _trigger_behavior_press_and_hold:
				if (!fire_blocked)
				{
					if (weapon->trigger_pull > 0 || weapon->previous_trigger_pull > 0)
					{
						bool press, hold, release;
						weapon_trigger_read_pull(weapon_index, i, &press, &hold, &release);
						if (press)
						{
							trigger->has_detected_press = true;
							switch (TRIGGER_SHORT(trigger_tag, press_action))
							{
							case _trigger_action_fire:
								if (TRIGGER_SHORT(trigger_tag, first_barrel_index) != NONE &&
									weapon_barrel_can_fire(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index), false))
									weapon_trigger_barrel(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index));
								break;
							case _trigger_action_fire_reversed:
								if (TRIGGER_SHORT(trigger_tag, second_barrel_index) != NONE &&
									weapon_barrel_can_fire(weapon_index, TRIGGER_SHORT(trigger_tag, second_barrel_index), false))
									weapon_trigger_barrel(weapon_index, TRIGGER_SHORT(trigger_tag, second_barrel_index));
								break;
							case _trigger_action_charge:
								if (weapon_trigger_can_charge(weapon_index, i))
									weapon_trigger_begin_charging(weapon_index, i);
								break;
							case _trigger_action_track:
								weapon_trigger_begin_tracking(weapon_index, i);
								break;
							}
						}
						// A hold selects the second barrel for fire and the first for reversed fire.
						if (hold)
						{
							trigger->has_detected_hold = true;
							switch (TRIGGER_SHORT(trigger_tag, hold_action))
							{
							case _trigger_action_fire:
								if (TRIGGER_SHORT(trigger_tag, second_barrel_index) != NONE &&
									weapon_barrel_can_fire(weapon_index, TRIGGER_SHORT(trigger_tag, second_barrel_index), false))
									weapon_trigger_barrel(weapon_index, TRIGGER_SHORT(trigger_tag, second_barrel_index));
								break;
							case _trigger_action_fire_reversed:
								if (TRIGGER_SHORT(trigger_tag, first_barrel_index) != NONE &&
									weapon_barrel_can_fire(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index), false))
									weapon_trigger_barrel(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index));
								break;
							case _trigger_action_charge:
								if (weapon_trigger_can_charge(weapon_index, i))
									weapon_trigger_begin_charging(weapon_index, i);
								break;
							case _trigger_action_track:
								if (player_index != NONE)
									weapon_trigger_begin_tracking(weapon_index, i);
								else
									weapon_trigger_lock_target(weapon_index, i);
								break;
							}
						}
						if (release)
						{
							trigger->has_detected_press = false;
							trigger->has_detected_hold = false;
							weapon_barrel_clear_dry_fire(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index));
							weapon_barrel_clear_dry_fire(weapon_index, TRIGGER_SHORT(trigger_tag, second_barrel_index));
						}
					}
					else
					{
						// Without a local pull, remote input can only start charging.
						if (replicated_down)
						{
							if (TRIGGER_SHORT(trigger_tag, hold_action) == _trigger_action_charge &&
								weapon_trigger_can_charge(weapon_index, i))
							{
								weapon_trigger_begin_charging(weapon_index, i);
								trigger->is_replicated_charge = true;
							}
						}
						else
						{
							trigger->has_detected_press = false;
							trigger->has_detected_hold = false;
							weapon_barrel_clear_dry_fire(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index));
							weapon_barrel_clear_dry_fire(weapon_index, TRIGGER_SHORT(trigger_tag, second_barrel_index));
						}
					}
				}
				else
				{
					weapon->previous_trigger_pull = 0;
					weapon->trigger_pull = 0;
					weapon->pull_direction = _weapon_pull_still;
				}
				break;

			// Either local or replicated input can start a charge.
			case _trigger_behavior_charge:
				if ((local_trigger_down || replicated_down) && weapon_trigger_can_charge(weapon_index, i))
				{
					if (replicated_down)
						trigger->is_replicated_charge = true;
					weapon_trigger_begin_charging(weapon_index, i);
				}
				else
					weapon_barrel_clear_dry_fire(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index));
				break;
			}
			break;

		// Losing both inputs cancels an early charge. A local charge also requests the first barrel if set.
		case _trigger_charging:
			if (trigger->timer)
			{
				if (!local_trigger_down && !replicated_down)
				{
					if (trigger->is_replicated_charge)
						trigger->is_replicated_charge = false;
					else if (TRIGGER_SHORT(trigger_tag, first_barrel_index) != NONE)
						weapon_trigger_barrel(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index));
					weapon_clear_trigger(weapon_index, i);
					if (trigger->effect_index != NONE)
					{
						effect_pause_or_finish(trigger->effect_index, true);
						trigger->effect_index = NONE;
					}
				}
			}
			else
				weapon_trigger_set_charged(weapon_index, i);
			break;

		// A replicated charge ends silently when remote input stops or firing is blocked.
		// A local release without delay also runs the expiration action on the same tick.
		// A zero timer runs that action even while firing is blocked.
		case _trigger_charged:
			if (!trigger->is_replicated_charge)
			{
				if (!local_trigger_down && !fire_blocked)
					weapon_trigger_fire_charged_shot(weapon_index, i);
				if (!trigger->timer)
					weapon_trigger_charge_expired(weapon_index, i);
			}
			else if (!replicated_down)
			{
				weapon_clear_trigger(weapon_index, i);
				if (trigger->effect_index != NONE)
				{
					effect_pause_or_finish(trigger->effect_index, true);
					trigger->effect_index = NONE;
				}
				trigger->is_replicated_charge = false;
			}
			break;

		// Releasing while waiting requests a shot without a lock if possible. After target loss it cancels the shot.
		case _trigger_waiting_for_target:
		case _trigger_lost_target:
			if (!local_trigger_down && !fire_blocked)
			{
				if (trigger->state != _trigger_lost_target)
				{
					if (TRIGGER_SHORT(trigger_tag, first_barrel_index) != NONE &&
						weapon_barrel_can_fire(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index), false))
					{
						weapon_trigger_barrel(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index));
						trigger->is_rearmed = false;
					}
				}
				weapon_clear_trigger(weapon_index, i);
			}
			else
			{
				long target;
				byte target_marker_index;
				if (weapon_get_recent_target(weapon_index, &target, &target_marker_index))
					weapon_trigger_begin_lock_on(weapon_index, i);
			}
			break;

		// Compare the recent target with the weapon's stored target. Both come from the same field.
		// A change of aim can already have replaced that field, so the timer can continue across a change.
		case _trigger_locking_on:
			if (!local_trigger_down && !fire_blocked)
			{
				if (TRIGGER_SHORT(trigger_tag, first_barrel_index) != NONE &&
					weapon_barrel_can_fire(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index), false))
				{
					weapon_trigger_barrel(weapon_index, TRIGGER_SHORT(trigger_tag, first_barrel_index));
					trigger->is_rearmed = false;
				}
				weapon_clear_trigger(weapon_index, i);
			}
			else
			{
				long target;
				byte target_marker_index;
				if (weapon_get_recent_target(weapon_index, &target, &target_marker_index))
				{
					if (weapon->target_object_index == target)
					{
						weapon->target_marker_index = target_marker_index;
						if (!trigger->timer)
							weapon_trigger_lock_target(weapon_index, i);
					}
					else
					{
						weapon_trigger_begin_lock_on(weapon_index, i);
						weapon->target_object_index = target;
						weapon->target_marker_index = target_marker_index;
					}
				}
				else
					weapon_trigger_lose_target(weapon_index, i);
			}
			break;

		// Release tries the second barrel. Otherwise refresh the lock only if the current target still matches.
		// Only player locks time out.
		case _trigger_locked_on:
			if (!local_trigger_down && !fire_blocked)
			{
				if (TRIGGER_SHORT(trigger_tag, second_barrel_index) != NONE &&
					weapon_barrel_can_fire(weapon_index, TRIGGER_SHORT(trigger_tag, second_barrel_index), false))
					weapon_trigger_barrel(weapon_index, TRIGGER_SHORT(trigger_tag, second_barrel_index));
				weapon_clear_trigger(weapon_index, i);
			}
			else
			{
				long target;
				byte target_marker_index;
				long owner = weapon_get_owner_unit_index(weapon_index);
				if (unit_get_lock_on_target(owner, &target, &target_marker_index) && weapon->target_object_index == target)
					weapon_trigger_lock_target(weapon_index, i);
				if (!trigger->timer && player_index != NONE)
					weapon_trigger_lose_target(weapon_index, i);
			}
			break;
		case _trigger_timed_release:
			// The timer counts down above, but reaching zero leaves the trigger in this state.
			// The charged shot never fires. This is a fault of the original game.
			break;
		}
		if (trigger->state != _trigger_idle || local_trigger_down || replicated_down)
			keep_awake = true;
	}

	// Advance each barrel in turn after all trigger requests are in.
	for (short i = 0; i < definition->barrel_count; ++i)
	{
		s_weapon_barrel *barrel = &weapon->barrels[i];
		s_weapon_barrel_definition *barrel_tag = &definition->barrels[i];
		bool active = false;
		if (barrel->shot_pulse > 0.0f)
		{
			barrel->shot_pulse -= BARREL_SETTING(real, barrel_tag, shot_pulse_decay) * g_game_time_globals->seconds_per_tick;
			if (barrel->shot_pulse <= 0.0f)
				barrel->shot_pulse = 0.0f;
			keep_awake = true;
		}
		if (BARREL_FIELD(real, barrel, shot_output) > 0.0f)
		{
			BARREL_FIELD(real, barrel, shot_output) -= BARREL_SETTING(real, barrel_tag, shot_output_decay) * g_game_time_globals->seconds_per_tick;
			if (BARREL_FIELD(real, barrel, shot_output) <= 0.0f)
				BARREL_FIELD(real, barrel, shot_output) = 0.0f;
			keep_awake = true;
		}
		if (barrel->ticks > 0)
		{
			--barrel->ticks;
			keep_awake = true;
		}

		// Wait for the other barrel's burst or late recovery if linked. The shot check covers early recovery.
		switch (barrel->state)
		{
		case _barrel_idle:
			if (fire_blocked)
				barrel->is_fire_requested = false;
			else if (barrel->is_fire_requested)
			{
				bool wait = false;
				if ((TEST_FIELD_BIT(barrel_tag->waits_for_burst_end) ||
					TEST_FIELD_BIT(barrel_tag->waits_for_recovery_end)) && definition->barrel_count > 1)
				{
					s_weapon_barrel *other = &weapon->barrels[i == _weapon_barrel_0];
					if (other->state == _barrel_firing && TEST_FIELD_BIT(barrel_tag->waits_for_burst_end))
						wait = true;
					if (other->state == _barrel_late_recovery && TEST_FIELD_BIT(barrel_tag->waits_for_recovery_end))
						wait = true;
				}
				if (!wait)
					barrel->state = _barrel_firing;
				keep_awake = true;
			}
			else if (weapon_barrel_reload_if_empty(weapon_index, i))
				keep_awake = true;
			if (barrel->state != _barrel_firing)
				break;

		// An idle barrel can enter this case and shoot on the same tick.
		case _barrel_firing:
			{
				bool can_end_burst = false, must_end_burst = false;
				if (fire_blocked)
					weapon_barrel_begin_recovery(weapon_index, i);
				else if (weapon_barrel_shot_is_due(i, weapon_index, &can_end_burst, &must_end_burst))
				{
					if (can_end_burst && !barrel->is_fire_requested)
						weapon_barrel_begin_recovery(weapon_index, i);
					else
					{
						barrel->is_fire_requested = false;
						active = true;
						weapon_barrel_take_shot(weapon_index, i);
					}
				}
				else if (must_end_burst)
					weapon_barrel_begin_recovery(weapon_index, i);
				else if (can_end_burst && !barrel->is_fire_requested)
					weapon_barrel_begin_recovery(weapon_index, i);
				else
				{
					active = true;
					long ticks = barrel->timer + 1;
					barrel->timer = (char)(ticks > k_barrel_timer_limit ? k_barrel_timer_limit : ticks);
				}
			}
			break;
		case _barrel_recovering:
			if (!barrel->ticks)
				weapon_barrel_begin_late_recovery(weapon_index, i);
			break;
		case _barrel_late_recovery:
			if (!barrel->ticks)
				weapon_barrel_reset(weapon_index, i);
			break;
		}
		if (barrel->state != _barrel_idle || barrel->ticks > 0)
			keep_awake = true;

		// An active barrel requests the shared firing appearance above its nonzero threshold.
		// An inactive barrel requests its removal below the threshold. Each barrel tracks its own request
		// and sends it only when it changes. Equality leaves the request unchanged.
		if (active)
		{
			BARREL_FIELD(real, barrel, firing_level) += BARREL_SETTING(real, barrel_tag, firing_level_rise) * g_game_time_globals->seconds_per_tick;
			if (BARREL_FIELD(real, barrel, firing_level) > 1.0f)
				BARREL_FIELD(real, barrel, firing_level) = 1.0f;
			if (BARREL_SETTING(real, barrel_tag, firing_permutation_threshold) != 0.0f &&
				!barrel->uses_firing_permutation &&
				BARREL_FIELD(real, barrel, firing_level) > BARREL_SETTING(real, barrel_tag, firing_permutation_threshold))
			{
				object_set_region_state_flag(weapon_visible_model_owner(weapon_index), NONE, _weapon_firing_permutation_bit, NONE);
				barrel->uses_firing_permutation = true;
			}
		}
		else
		{
			if (BARREL_FIELD(real, barrel, firing_level) > 0.0f)
			{
				BARREL_FIELD(real, barrel, firing_level) -= BARREL_SETTING(real, barrel_tag, firing_level_decay) * g_game_time_globals->seconds_per_tick;
				if (BARREL_FIELD(real, barrel, firing_level) < 0.0f)
					BARREL_FIELD(real, barrel, firing_level) = 0.0f;
				keep_awake = true;
			}
			if (barrel->uses_firing_permutation &&
				BARREL_SETTING(real, barrel_tag, firing_permutation_threshold) > BARREL_FIELD(real, barrel, firing_level))
			{
				object_set_region_state_flag(weapon_visible_model_owner(weapon_index), NONE, _weapon_firing_permutation_bit, 0);
				barrel->uses_firing_permutation = false;
			}
		}

		// Both barrels feed the same HUD cycle even during decay. Each update drops fractional bytes.
		if (BARREL_FIELD(real, barrel, firing_level) > 0.0f)
		{
			real cycle = (real)weapon->barrel_cycle * (1.0f / k_weapon_byte_scale);
			real increment = BARREL_FIELD(real, barrel, firing_level) * (1.0f / k_barrel_cycle_ticks);
			if (BARREL_SETTING(real, barrel_tag, barrel_cycle_scale) > 0.0f)
				increment = (BARREL_FIELD(real, barrel, firing_level) * (1.0f / k_barrel_cycle_ticks)) *
					BARREL_SETTING(real, barrel_tag, barrel_cycle_scale);
			weapon->barrel_cycle = (byte)(long)((increment + cycle) * k_weapon_byte_scale);
		}

		// Blend the spread rates and update spread and kick. Queued shots can use the new spread
		// but have already applied the old kick. Both stop decaying when spread reaches zero.
		if (active)
		{
			BARREL_FIELD(real, barrel, kick_fraction) += BARREL_SETTING(real, barrel_tag, kick_rise) * g_game_time_globals->seconds_per_tick;
			BARREL_FIELD(real, barrel, kick_fraction) = (real)(BARREL_FIELD(real, barrel, kick_fraction) > 1.0 ? 1.0 :
				BARREL_FIELD(real, barrel, kick_fraction));
			BARREL_FIELD(real, barrel, spread_fraction) +=
				((1.0f - barrel_blend) * BARREL_SETTING(real, barrel_tag, spread_rise) +
				barrel_blend * BARREL_SETTING(real, barrel_tag, alternate_spread_rise)) * g_game_time_globals->seconds_per_tick;
			BARREL_FIELD(real, barrel, spread_fraction) = BARREL_FIELD(real, barrel, spread_fraction) > 1.0f ? 1.0f :
				BARREL_FIELD(real, barrel, spread_fraction);
			keep_awake = true;
		}
		else if (BARREL_FIELD(real, barrel, spread_fraction) > 0.0f)
		{
			BARREL_FIELD(real, barrel, kick_fraction) -= BARREL_SETTING(real, barrel_tag, kick_decay) * g_game_time_globals->seconds_per_tick;
			BARREL_FIELD(real, barrel, kick_fraction) = (real)(BARREL_FIELD(real, barrel, kick_fraction) > 0.0 ?
				BARREL_FIELD(real, barrel, kick_fraction) : 0.0);
			BARREL_FIELD(real, barrel, spread_fraction) -=
				((1.0f - barrel_blend) * BARREL_SETTING(real, barrel_tag, spread_decay) +
				barrel_blend * BARREL_SETTING(real, barrel_tag, alternate_spread_decay)) * g_game_time_globals->seconds_per_tick;
			BARREL_FIELD(real, barrel, spread_fraction) = BARREL_FIELD(real, barrel, spread_fraction) > 0.0f ?
				BARREL_FIELD(real, barrel, spread_fraction) : 0.0f;
			keep_awake = true;
		}
	}
	return keep_awake;
}

// The damage a barrel does around the origin of its shot, laid out as s_damage_event. It gets the defaults of
// damage_event_initialize, with a plain short for the material.
struct s_barrel_damage_event
{
	long definition_index;
	long flags;
	s_damage_owner owner;
	long owner_object_index;
	long ignored_object_index;
	s_location location;
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real scale;
	real feedback_scale;
	real damage_multiplier;
	real distance;
	real distance_scale;
	bool in_shield_bypass_radius;
	byte unused_after_shield_bypass[3];
	vector3f cone_direction;
	real remaining_vitality;
	short material_index;
	short shot_identifier;
	void const *material_response;
	byte damage_kind;
	byte unused_after_damage_kind[3];
};
CHECK_OFFSET(s_barrel_damage_event, location, 0x1c);
CHECK_OFFSET(s_barrel_damage_event, scale, 0x54);
CHECK_OFFSET(s_barrel_damage_event, cone_direction, 0x6c);
CHECK_OFFSET(s_barrel_damage_event, material_index, 0x7c);
CHECK_OFFSET(s_barrel_damage_event, damage_kind, 0x84);
CHECK_SIZE(s_barrel_damage_event, 0x88);

// Byte addressing, as in BARREL_FIELD. This matches the original's code.
#define DAMAGE_FIELD(type, field) (*(type *)(damage + (long)offsetof(s_barrel_damage_event, field)))

extern short g_surface_material_none;

// The shot log takes the kind of damage in the low six bits of a byte.
union u_damage_kind_code
{
	byte raw;
	struct
	{
		byte damage_kind : 6;
		byte : 2;
	};
};

// This form of s_projectile_target takes only the low short of the model target index in s_unit_aim_target.
// A named filler or a union in its place would change the original's code.
struct s_shot_target
{
	long object_index;
	short marker_index;
};
CHECK_SIZE(s_shot_target, 8);

// Creates the queued projectiles from each selected muzzle, using the model marker or the unit's aim.
// A muzzle is skipped if the actor that aims allows no shot.
// Only the first muzzle to reach the count calculation gets the extra shots. The barrel can deal
// damage around the origin without a projectile. Distributed clients skip area damage and host-created projectiles.
// @retail 0x104150
void __stdcall weapon_barrel_create_projectiles(long weapon_index, short barrel_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_barrel_definition *barrel_tag = &definition->barrels[barrel_index];
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	long controlling_unit_index = weapon_find_operating_unit(weapon_index);
	dword seed = (dword)weapon_index;
	long damaged_marker = NONE;
	bool create_projectile = true;
	bool network_projectile = false;
	bool send_fire_event = false;
	short shot_id = NONE;
	bool dual_wielding = weapon_is_dual_wielded(weapon_index);
	real barrel_blend = unit_weapon_get_barrel_blend(unit_index, weapon_index);
	long synchronized_target = NONE;
	short synchronized_node = NONE;
	point3f synchronized_point = { 0.0f };
	// barrel_blend is the weight of the alternate spread and damage settings, for a weapon in each hand.
	if (TEST_FIELD_BIT(definition->uses_dual_wield_spread))
		barrel_blend = dual_wielding ? 1.0f : 0.0f;
	long mode = g_current_game->simulation_mode;

	// Distributed games can create each shot locally or replicate it from the host.
	if (mode >= _simulation_distributed_client && mode <= k_last_network_simulation_mode)
	{
		switch (BARREL_SETTING(short, barrel_tag, projectile_mode))
		{
		case _weapon_projectile_local:
			break;
		case _weapon_projectile_local_with_event:
			send_fire_event = true;
			break;
		default:
			send_fire_event = true;
			network_projectile = true;
			create_projectile = !game_is_distributed_client();
			break;
		}
	}

	// Some actors aim from the average position of the usable muzzles.
	s_object_marker markers[k_weapon_marker_capacity];
	long marker_name = weapon_barrel_get_marker_name(weapon_index, barrel_index);
	long marker_object_index = weapon_get_visible_object(weapon_index);
	short marker_count = object_find_markers(marker_object_index, marker_name, markers, k_weapon_marker_capacity, false);
	// Even with no match, object_find_markers fills markers[0] from the object's first node.
	if (!marker_count)
		marker_count = 1;
	if (!TEST_FIELD_BIT(barrel_tag->considers_all_markers))
		marker_count = 1;
	point3f average_origin;
	if (TEST_FIELD_BIT(barrel_tag->aims_from_average))
	{
		// Averaging treats each muzzle position as a vector from the world origin.
		average_origin = *g_real_math_origin3d;
		for (short i = 0; i < marker_count; ++i)
		{
			point3f const *pos = &markers[i].matrix.position;
			vector3f_add((vector3f const *)pos, (vector3f const *)&average_origin, (vector3f *)&average_origin);
		}
		vector3f_scale((vector3f *)&average_origin, 1.0f / (real)marker_count, (vector3f *)&average_origin);
	}
	/* The weapon index seeds the choice of damaged marker. Only shots using that marker deflect. */
	if (BARREL_FIELD(byte, barrel, flags_low) & k_barrel_damaged)
	{
		damaged_marker = (long)_random(&seed, NULL, 0) % marker_count;
	}

	// All projectiles share one multiplayer shot ID, or NONE if unlogged.
	// The log uses the usual projectile's damage type even when the second barrel supplies the shot.
	long projectile_tag = BARREL_SETTING(long, barrel_tag, projectile_definition_index);
	if (projectile_tag != NONE && controlling_unit_index != NONE)
	{
		s_unit_record const *controlling_unit = UNIT_RECORD_AT(controlling_unit_index);
		if (controlling_unit->controlling_player != NONE)
		{
			s_projectile_definition const *fired_projectile_tag =
				(s_projectile_definition const *)g_tag_instances[projectile_tag & k_tag_index_mask].bytes;
			u_damage_kind_code code;
			code.damage_kind = fired_projectile_tag->damage_reporting_type;
			shot_id = player_shot_log_add(controlling_unit->controlling_player, code.raw & k_damage_reporting_mask);
		}
	}
	vector3f repeated_direction;
	for (short marker_index = 0; marker_index < marker_count; ++marker_index)
	{
		vector3f motion = *g_real_math_zero_vector3d;
		vector3f platform_velocity;
		bool has_platform_velocity = false;
		real inherited_speed = 0.0f;
		real spread = 0.0f;
		real actor_launch_speed = 0.0f;
		bool original_unit_has_player = false;
		// A cycling barrel uses just one marker on this shot.
		bool selected = true;
		if (marker_count > 1 && TEST_FIELD_BIT(barrel_tag->cycles_markers))
		{
			long next_marker = BARREL_FIELD(byte, barrel, marker_counter) % marker_count;
			selected = next_marker == marker_index;
		}
		if (!selected)
			continue;

		// A living unit can adjust the muzzle position and direction.
		s_shot_target target;
		target.object_index = NONE;
		target.marker_index = NONE;
		point3f origin = markers[marker_index].matrix.position;
		vector3f direction = markers[marker_index].matrix.forward;
		if (!(TEST_FIELD_BIT(barrel_tag->uses_marker_aim)) && unit_index != NONE)
		{
			s_unit_record *unit = UNIT_RECORD_AT(unit_index);
			// When s_object_common_datum::body_depleted is set, the unit supplies no aim correction.
			if (!TEST_FIELD_BIT(((s_weapon_status_bits *)unit)->body_depleted))
			{
				long player_index = unit->controlling_player;
				long actor_index = unit->actor_index;
				s_unit_aim_target *aim = &unit->aim_target;
				s_unit_definition const *unit_tag =
					(s_unit_definition const *)g_tag_instances[unit->definition_index & k_tag_index_mask].bytes;
				bool project_origin = (bool)((unit_tag->unit.flags >> _unit_project_aim_origin_bit) & 1);
				long aiming_index = unit_index;
				bool use_aim = true;
				if (player_index != NONE)
					original_unit_has_player = true;
				// Follow the gunner chain to get the last gunner's player, actor and aim target.
				// With a gunner, use_aim is cleared before the call to unit_get_aim_origin.
				// The original unit still decides whether the shot may start outside a level cluster
				// (a region of the map).
				s_unit_record *aiming_unit = unit;
				long const *gunner_index = &unit->gunner_index;
				while (aiming_unit->gunner_index != NONE)
				{
					aiming_index = *gunner_index;
					aiming_unit = UNIT_RECORD_AT(aiming_index);
					actor_index = aiming_unit->actor_index;
					player_index = aiming_unit->controlling_player;
					aim = &aiming_unit->aim_target;
					gunner_index = &aiming_unit->gunner_index;
				}

				// With a gunner or primary-only AI fire, unit_get_aim_origin keeps the muzzle direction.
				if (actor_index != NONE)
				{
					bool keep_direction = ((s_actor_view *)g_actors->data)[actor_index & k_record_pool_index_mask].firing_state == _actor_firing_primary_only;
					if (keep_direction)
						use_aim = false;
				}
				if (unit->gunner_index != NONE)
					use_aim = false;
				unit_get_aim_origin(aiming_index, &origin, &direction, &motion,
					player_index != NONE ?
						&BARREL_SETTING(real, barrel_tag, aim_offsets) :
						NULL, project_origin, use_aim, true);
				has_platform_velocity = object_get_platform_velocity(aiming_index, &platform_velocity, true);
				// Only the forward component of the aiming unit's root velocity along the aim counts here.
				inherited_speed = dot3f(&motion, &direction);
				if (inherited_speed < 0.0f)
					inherited_speed = 0.0f;

				// Start at each muzzle, clipped against obstructions from the carrier's eye.
				if (TEST_FIELD_BIT(barrel_tag->considers_all_markers))
				{
					// The muzzle replaces the origin from unit_get_aim_origin. A hit outside all clusters leaves it there.
					origin = markers[marker_index].matrix.position;
					point3f center, clipped;
					unit_get_eye_position(unit_index, &center);
					long ignore_index = object_get_controlling_parent(unit_index);
					if (collision_move_point_until_blocked(&center, &origin, ignore_index, NONE, &clipped))
						origin = clipped;
				}

				// Tracking takes priority. Rejecting a charged shot's target skips both the stored target and aim
				// assistance.
				if (player_index != NONE)
				{
					bool primary = unit_weapon_in_slot(unit_weapon_view_get(unit_index),
						unit_weapon_view_get(unit_index)->primary_weapon_slot) == weapon_index;
					if ((barrel_tag->flags_low & k_barrel_track_aim) && aim->target_object_index != NONE &&
						aim->primary_aim_strength > 0.0f)
					{
						// The tracking test takes just the first two fields of the unit's aim.
						if (!(weapon_charges_on_hold(weapon_index, true) && barrel_index == _weapon_barrel_1 &&
							!weapon_charged_shot_can_track((s_weapon_target_reference *)aim)))
						{
							target.object_index = aim->target_object_index;
							// A shot carries only the low short of the marker index.
							target.marker_index = *(short const *)&aim->target_marker_index;
						}
					}
					else if (TEST_FIELD_BIT(barrel_tag->tracks_stored_target) && weapon->target_object_index != NONE)
					{
						target.object_index = weapon->target_object_index;
						target.marker_index = weapon->target_marker_index;
					}
					else
						player_adjust_shot_direction(player_index, aim, primary, &origin, &direction);
				}

				// Actors can supply a launch speed and spread as well as a direction.
				else if (actor_index != NONE)
				{
					bool actor_allows_shot;
					if (TEST_FIELD_BIT(barrel_tag->aims_from_average))
						actor_allows_shot = actor_get_shot_aim(actor_index, &average_origin, &direction, &actor_launch_speed, &spread,
							&target.object_index);
					else
						actor_allows_shot = actor_get_shot_aim(actor_index, &origin, &direction, &actor_launch_speed, &spread,
							&target.object_index);
					if (TEST_FIELD_BIT(barrel_tag->tracks_stored_target) && target.object_index != NONE)
					{
						// With stored target tracking, AI shots can track only vehicles and seated bipeds.
						s_object_header_datum *header =
							&((s_object_header_datum *)g_object_headers->data)[target.object_index & k_object_pool_index_mask];
						long target_kind = header->type;
						if (!((target_kind == _object_kind_biped &&
							UNIT_RECORD_AT(target.object_index)->parent_seat_index != NONE) ||
							target_kind == _object_kind_vehicle))
						{
							target.object_index = NONE;
							target.marker_index = NONE;
						}
					}
					if (!actor_allows_shot)
						continue;
				}
			}
		}
		if ((BARREL_FIELD(byte, barrel, flags_low) & k_barrel_damaged) && marker_index == damaged_marker)
		{
			// Only the damaged muzzle deflects, by a repeatable random angle.
			vector3f axis = markers[marker_index].matrix.up;
			real lower = BARREL_SETTING(real, barrel_tag, damaged_deflection_minimum) * k_radians_per_degree;
			real upper = BARREL_SETTING(real, barrel_tag, damaged_deflection_maximum) * k_radians_per_degree;
			real angle = random_real_between(&seed, NULL, 0, lower, upper);
			real turn = random_real_between(&seed, NULL, 0, 0.0f, k_radians_per_turn);
			vector3f_rotate_about_axis(&axis, &direction, (real)sin(turn), (real)cos(turn));
			vector3f_rotate_about_axis(&direction, &axis, (real)sin(angle), (real)cos(angle));
		}
		long projectile_definition_index;
		short projectile_count;
		// The first muzzle to use the multiplier takes the second barrel's projectile
		// and multiplies the first barrel's count. Later muzzles use their usual settings.
		// The barrel's extra shots for this tick apply separately below.
		if (barrel_index == _weapon_barrel_0 && weapon->second_barrel_projectile_multiplier > 0)
		{
			s_weapon_barrel_definition const *second_barrel = &definition->barrels[_weapon_barrel_1];
			projectile_definition_index = second_barrel->projectile_definition_index;
			projectile_count = BARREL_SETTING(short, barrel_tag, projectile_count) *
				weapon->second_barrel_projectile_multiplier;
			weapon->second_barrel_projectile_multiplier = 0;
		}
		else
		{
			projectile_definition_index = BARREL_SETTING(long, barrel_tag, projectile_definition_index);
			projectile_count = BARREL_SETTING(short, barrel_tag, projectile_count);
		}
		/* Only the first marker to reach this point gets the extra shots for the tick. */
		word extra_shots = (word)BARREL_FIELD(short, barrel, extra_shots);
		if (extra_shots > 0)
		{
			projectile_count = (short)(projectile_count * (extra_shots + 1));
			BARREL_FIELD(short, barrel, extra_shots) = 0;
		}

		// Credit the operating unit, player and team. Without an operator all three are NONE.
		if (projectile_definition_index != NONE)
		{
			long projectile_owner_index = weapon_find_operating_unit(weapon_index);
			for (short i = 0; i < projectile_count; ++i)
			{
				bool tracer = false;
				s_effect_owner owner;
				if (projectile_owner_index != NONE)
				{
					s_unit_record *projectile_owner = UNIT_RECORD_AT(projectile_owner_index);
					owner.object_index = projectile_owner_index;
					owner.player_index = projectile_owner->controlling_player;
					// The team is read by byte address to match the original's code.
					owner.team = *(short *)((byte *)projectile_owner + offsetof(s_unit_record, team));
				}
				else
				{
					owner.object_index = NONE;
					owner.player_index = NONE;
					owner.team = NONE;
				}
				s_object_placement_data creation;
				object_placement_set_defaults(&creation, projectile_definition_index, projectile_owner_index, &owner);
				creation.position = origin;
				creation.forward = direction;
				if (original_unit_has_player)
					creation.flags |= k_placement_allow_no_cluster_flag;
				// The interval counts projectiles between tracers. At zero firing level all are tracers.
				if (BARREL_FIELD(real, barrel, firing_level) == 0.0f ||
					BARREL_FIELD(short, barrel, shots_since_tracer)++ >= BARREL_SETTING(short, barrel_tag, tracer_interval))
				{
					tracer = true;
					BARREL_FIELD(short, barrel, shots_since_tracer) = 0;
				}

				// A zero spread from the actor falls back to the barrel's spread.
				if (spread == 0.0f)
				{
					real fraction = BARREL_FIELD(real, barrel, spread_fraction);
					real low = BARREL_SETTING(real, barrel_tag, alternate_spread_minimum) == 0.0f ?
						BARREL_SETTING(real, barrel_tag, spread_minimum) :
							BARREL_SETTING(real, barrel_tag, alternate_spread_minimum);
					real high = BARREL_SETTING(real, barrel_tag, alternate_spread_maximum) == 0.0f ?
						BARREL_SETTING(real, barrel_tag, spread_maximum) :
							BARREL_SETTING(real, barrel_tag, alternate_spread_maximum);
					low = low * barrel_blend + BARREL_SETTING(real, barrel_tag, spread_minimum) * (1.0f - barrel_blend);
					high = high * barrel_blend + BARREL_SETTING(real, barrel_tag, spread_maximum) * (1.0f - barrel_blend);
					spread = low + (high - low) * fraction;
				}
				// k_weapon_control_zoom in input_commands can suppress the random cone. Fan spacing still applies.
				if (!(TEST_FIELD_BIT(barrel_tag->no_random_spread_when_zoomed) &&
					TEST_FIELD_BIT(((s_weapon_status_bits *)weapon)->is_zoomed)))
				{
					real minimum = BARREL_SETTING(real, barrel_tag, alternate_minimum_angle) * barrel_blend +
						BARREL_SETTING(real, barrel_tag, minimum_angle) * (1.0f - barrel_blend);
					random_vector_in_cone(&g_random_seeds->deterministic_seed, &creation.forward, minimum, spread,
						&creation.forward);
				}

				// A fan can share one random direction before the spacing is applied.
				if (TEST_FIELD_BIT(barrel_tag->shares_random_direction))
				{
					if (!i)
						repeated_direction = creation.forward;
					else
						creation.forward = repeated_direction;
				}
				vector3f_get_any_perpendicular(&creation.forward, &creation.up);
				normalize_inline(&creation.up);
				weapon_projectile_spread_direction(&creation.forward, &creation.up, i, BARREL_SETTING(short, barrel_tag, spread_mode),
					BARREL_SETTING(real, barrel_tag, projectile_spacing), projectile_count);

				// The shot takes that forward speed along its own direction, after spread. On a moving platform it also
				// takes the platform's sideways velocity.
				vector3f_scale(&creation.forward, inherited_speed, &creation.linear_velocity);
				if (has_platform_velocity)
				{
					vector3f parallel, perpendicular;
					vector3f_scale(&creation.forward, dot3f(&creation.forward, &platform_velocity), &parallel);
					// Subtracting the two velocity endpoints leaves the sideways component.
					vector3d_from_points3d(&parallel.xyz, &platform_velocity.xyz, &perpendicular);
					vector3f_add(&creation.linear_velocity, &perpendicular, &creation.linear_velocity);
				}

				// Creation adds scaled launch speed. For a slower AI shot, subtract the difference
				// from the usual projectile's unscaled speed even if the second barrel supplies the shot.
				if (actor_launch_speed > 0.0f)
				{
					s_projectile_definition const *fired_projectile_tag =
						(s_projectile_definition const *)g_tag_instances[BARREL_SETTING(long, barrel_tag, projectile_definition_index) & k_tag_index_mask].bytes;
					if (fired_projectile_tag->launch_speed > actor_launch_speed)
						vector3f_add_scaled(&creation.linear_velocity, &creation.forward,
							actor_launch_speed - fired_projectile_tag->launch_speed, &creation.linear_velocity);
				}

				// The shot ID and target are in place before the first movement can register a hit.
				if (create_projectile)
				{
					long projectile_index = object_new_from_placement(&creation);
					if (projectile_index != NONE)
					{
						// The object table points at the common start of the new projectile.
						s_projectile *projectile = (s_projectile *)OBJECT_DATUM_AT(projectile_index);
						projectile->damage_scale = (1.0f - barrel_blend) + BARREL_SETTING(real, barrel_tag, alternate_damage_scale) * barrel_blend;
						// shot_id, and target below, are stored by byte address to match the original's code.
						*(short *)((byte *)projectile + offsetof(s_projectile, shot_id)) = shot_id;
						// Any positive request skips the usual acceleration toward terminal speed.
						if (actor_launch_speed > 0)
							projectile->projectile.flags |= k_projectile_speed_override;
						*(s_shot_target *)((byte *)OBJECT_DATUM_AT(projectile_index) + offsetof(s_projectile, target)) = target;
						if (!tracer)
							bit_vector_set(&((s_projectile *)OBJECT_DATUM_AT(projectile_index))->projectile.flags,
								_projectile_tracer_bit, false);
						if (network_projectile)
							simulation_object_create_entities(projectile_index);
						projectile->weapon_definition_index = weapon->definition_index;

						// A projectile that moves immediately can hit a moving part of a networked object.
						projectile_run_launch_tick(projectile_index);
						s_projectile_definition *projectile_tag_data =
							(s_projectile_definition *)g_tag_instances[projectile->tag_index & k_tag_index_mask].bytes;
						if (send_fire_event && BARREL_SETTING(short, barrel_tag, projectile_mode) == _weapon_projectile_local_with_event &&
							TEST_FIELD_BIT(projectile->flags.has_hit) &&
							TEST_FIELD_BIT(projectile_tag_data->flag_bits.flies_at_launch) &&
							TEST_FIELD_BIT(projectile->flags.has_saved_hit_target))
						{
							/* Save the position after the first move, possibly a bounce, relative to the first node
							   hit. */
							long hit_object_index = projectile->projectile.saved_hit_target.object_index;
							s_object_common_datum const *hit_object = OBJECT_DATUM_AT(hit_object_index);
							if (hit_object->replication_entity_index != NONE)
							{
								long node_count = 0;
								transform4x3f *matrices = object_nodes_get(hit_object_index, &node_count);
								short node = projectile->projectile.saved_hit_target.node_index;
								if (node >= 0 && node < node_count)
								{
									point3f point;
									transform4x3f inverse;
									object_get_world_position(projectile_index, &point);
									matrix4x3_invert(&matrices[node], &inverse);
									transform4x3f_apply_point(&inverse, &point, &synchronized_point);
									synchronized_node = node;
									synchronized_target = hit_object_index;
								}
							}
						}
					}
				}
			}
		}

		// The muzzle can deal area damage even when it creates no projectile.
		long loop_mode = g_current_game->simulation_mode;
		if (loop_mode != _simulation_distributed_client)
		{
			long damage_tag = BARREL_SETTING(long, barrel_tag, area_damage_index);
			if (damage_tag != NONE)
			{
				// The event uses a byte array on the stack to match the original's code.
				byte damage[sizeof(s_barrel_damage_event)];
				memset(damage, 0, sizeof(damage));
				DAMAGE_FIELD(long, definition_index) = damage_tag;
				DAMAGE_FIELD(short, material_index) = g_surface_material_none;
				DAMAGE_FIELD(long, owner.object_index) = NONE;
				DAMAGE_FIELD(long, owner.player_index) = NONE;
				DAMAGE_FIELD(short, owner.team) = NONE;
				DAMAGE_FIELD(long, owner_object_index) = NONE;
				DAMAGE_FIELD(long, location.leaf_index) = NONE;
				DAMAGE_FIELD(short, location.cluster_index) = NONE;
				DAMAGE_FIELD(short, location.bsp_index) = g_scenario_loaded_structure;
				DAMAGE_FIELD(real, feedback_scale) = 1.0f;
				DAMAGE_FIELD(real, damage_multiplier) = 1.0f;
				DAMAGE_FIELD(short, shot_identifier) = NONE;
				DAMAGE_FIELD(long, flags) |= k_damage_scale_for_actor;
				DAMAGE_FIELD(real, scale) = 1.0f;
				DAMAGE_FIELD(point3f, position) = origin;
				DAMAGE_FIELD(point3f, origin) = origin;
				DAMAGE_FIELD(vector3f, cone_direction) = direction;
				DAMAGE_FIELD(long, ignored_object_index) = unit_index;
				((s_barrel_damage_event *)damage)->damage_kind = BARREL_SETTING(byte, barrel_tag, damage_reporting_type) & k_damage_reporting_mask;
				object_get_root_location(weapon_index, &((s_barrel_damage_event *)damage)->location);
				if (unit_index != NONE)
					object_get_damage_owner(unit_index, &((s_barrel_damage_event *)damage)->owner);
				damage_apply_in_radius((s_damage_event *)damage, unit_index);
			}
		}
	}

	// Request one fire event with the last saved hit, if any.
	if (send_fire_event)
		simulation_event_send_weapon_fire(weapon_index, barrel_index,
			synchronized_target, synchronized_node, &synchronized_point);
}

// Fires each barrel that has a shot queued, once, and clears the barrel's and the weapon's pending flags.
// @retail 0xfd980
void __stdcall weapon_fire_pending_barrels(long weapon_index)
{
	// Taking both addresses keeps the index and weapon on the stack across projectile creation.
	long const *index_reference = &weapon_index;
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon *const *weapon_reference = &weapon;
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	for (long i = 0; i < definition->barrel_count; ++i)
	{
		s_weapon_barrel *barrel = &weapon->barrels[i];
		if (barrel->flags_low & k_barrel_pending_shot)
		{
			weapon_barrel_create_projectiles(*index_reference, (short)i);
			barrel->flags_low &= k_barrel_clear_pending_shot;
		}
	}
	// Clear weapon->has_pending_shot after clearing each barrel's pending flag.
	// The separate view of status_flags writes that same bit to match the original's code.
	struct s_pending_shot_view
	{
		word pending : 1;
		word other_flags : 15;
	};
	s_pending_shot_view *view =
		(s_pending_shot_view *)((byte *)*weapon_reference + (long)offsetof(s_weapon, status_flags));
	view->pending = false;
}

// Fires the pending shots of all awake weapons after regular and deferred object updates.
// @retail 0xfd910
void weapons_fire_pending_shots()
{
	struct
	{
		s_weapon *weapon;
		s_object_table_cursor iterator;
	} state;
	state.iterator.signature = k_object_iterator_signature;
	state.iterator.type_mask = k_object_weapon_flag;
	state.iterator.flags = k_object_header_awake;
	state.iterator.index = 0;
	state.iterator.object_index = NONE;
	// The type mask restricts the object walk to weapons.
	while ((state.weapon = (s_weapon *)object_advance_walk(&state.iterator)) != NULL)
		if (state.weapon->status_low & k_weapon_pending_shot)
			weapon_fire_pending_barrels(state.iterator.object_index);
}
