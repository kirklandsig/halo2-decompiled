// @flags /O2 /arch:SSE /Gr
// Each tick, weapons update their triggers, barrels, magazines, heat and animations. Shots wait until
// the objects finish updating before they produce projectiles. This file also covers zoom and ammunition.
// More weapon queries are in weapon_holder.cpp and weapon_target_lock.cpp.

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "object_markers.h"
#include <math.h>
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

#define MIN(a, b) ((a) > (b) ? (b) : (a))

/* A magazine of the weapon definition. flags: bit 0 a reload throws away the rounds still loaded, bit 1
   the next round is chambered after each shot. The short at 4 is the number of rounds that come back each
   second without a reload, and the one at 6 the rounds a new weapon starts with. */
struct s_weapon_magazine_definition
{
	byte flags;
	byte unknown01[0xa - 1];
	short rounds_loaded_maximum;
	short rounds_total_maximum;
	byte unknown0e[0x14 - 0xe];
	short rounds_reloaded;
	byte unknown16[0x18 - 0x16];
	real chambering_time;
	byte unknown1c[0x38 - 0x1c];
	long reloading_effect;
	byte unknown3c[0x48 - 0x3c];
	long chambering_effect_index;
	byte unknown4c[0x54 - 0x4c];
	long conversion_count;
	struct s_ammo_conversion_entry *conversions;
};

/* The short at 4 selects the trigger input. The barrel at offset 8 and primary_barrel
   can each be NONE. Charged shots and shots with a target lock use primary_barrel.
   Behavior 0 fires while held, 1 fires once per pull, 2 distinguishes a press from a hold and 3 charges
   while held. Behavior 4 fires once per pull and uses primary_barrel when zoomed. With behavior 5 a player
   starts locking on to a recent target or fires once without one. A nonplayer uses primary_barrel directly.
   The press action is at 0x1a and the hold action at 0x18. Action 0 fires the barrel at 8 on a press and
   primary_barrel on a hold. Action 3 reverses those choices. Action 1 charges and 2 starts tracking.
   The short at 0x24 tells what happens when a charge is held too long: 1 destroys the weapon, 2 fires. */
struct s_weapon_trigger_definition
{
	byte unknown00[6];
	short behavior;
	byte unknown08[2];
	short primary_barrel;
	byte unknown0c[4];
	real hold_detection_time;
	real hold_pull_threshold;
	byte unknown18[4];
	real charge_build_time;
	real charged_hold_time;
	byte unknown24[0x2c - 0x24];
	real charging_time;
	byte unknown30[0x34 - 0x30];
	long effect_tag_index;
	byte unknown38[0x40 - 0x38];
};

/* Barrel flag bit 0 lets projectiles track the player's aim target. Bit 13 lets them use the weapon's stored
   target instead and restricts which targets an actor can track. Bit 3 enables all muzzle markers and
   bit 12 cycles through them one at a time. Bit 8 lets an actor aim from their mean position.
   Bit 5 skips random spread while zoomed. Bit 7 reuses the first random direction at each marker before
   the barrel spreads the projectiles into a fan. */
struct s_weapon_barrel_definition
{
	dword flag0 : 1;
	dword randomizes_firing_effects : 1;
	dword allows_partial_shots : 1;
	dword flag3 : 1;
	dword pulses_on_chambering : 1;
	dword flag5 : 1;
	dword uses_marker_aim : 1;
	dword flag7 : 1;
	dword flag8 : 1;
	dword waits_for_burst_end : 1;
	dword waits_for_recovery_end : 1;
	dword keeps_fire_request : 1;
	dword : 20;
	byte unknown04[0x20 - 4];
	real recovery_time;
	real late_recovery_fraction;
	short magazine_index;
	short rounds_minimum;
	short rounds_per_shot;
	byte unknown2e[2];
	long name;
	byte unknown34[0x90 - 0x34];
	long projectile_definition_index;
	byte unknown94[0x9c - 0x94];
	real shot_pulse_setting;
	byte unknowna0[0xa8 - 0xa0];
	real heat_per_shot;
	byte unknownac[0xe4 - 0xac];
	long firing_effect_count;
	struct s_weapon_firing_effect *firing_effects;
};

/* The effect at 0x18 plays on dry fire. */
struct s_weapon_firing_effect
{
	byte unknown00[0x18];
	long effect_tag_index;
};

/* the animation graph of the weapon for one player character */
struct s_weapon_player_animation
{
	byte unknown00[0xc];
	long graph_index;
};

struct s_weapon_definition
{
	byte object_type;
	byte unknown001[0x38 - 1];
	long model_index;
	byte unknown03c[0x12c - 0x3c];
	dword flag0 : 1;
	dword flag1 : 1;
	dword flag2 : 1;
	dword cannot_be_stowed : 1;
	dword flag4 : 1;
	dword flag5 : 1;
	dword prevents_grenade_throwing : 1;
	dword flag7 : 1;
	dword flag8 : 1;
	dword flag9 : 1;
	dword detonates_when_loose : 1;
	dword stops_at_full_heat : 1;
	dword flag12 : 1;
	dword flag13 : 1;
	dword flag14 : 1;
	dword flag15 : 1;
	dword flag16 : 1;
	dword flag17 : 1;
	dword prevents_sprinting : 1;
	dword blocks_fire_while_boosting : 1;
	dword prevents_driver_seat : 1;
	dword prevents_gunner_seat : 1;
	dword can_dual_wield : 1;
	dword is_offhand_only : 1;
	dword is_melee_weapon : 1;
	dword blocks_on_parent_death : 1;
	dword heats_on_hit : 1;
	dword uses_dual_wield_spread : 1;
	dword has_alternate_melee_input : 1;
	dword flag29 : 1;
	dword flag30 : 1;
	dword flag31 : 1;
	byte unknown130[0x1fe - 0x130];
	short zoom_level_count;
	real zoom_magnification_minimum;
	real zoom_magnification_maximum;
	byte unknown208[0x288 - 0x208];
	long animation_weapon_class;
	long animation_weapon_type;
	short value_290;
	short reload_style;
	short tracking_mode;
	byte unknown296[0x2a8 - 0x296];
	long player_animation_count;
	s_weapon_player_animation *player_animations;
	byte unknown2b0[0x2c0 - 0x2b0];
	long magazine_count;
	s_weapon_magazine_definition *magazines;
	long trigger_count;
	s_weapon_trigger_definition *triggers;
	long barrel_count;
	s_weapon_barrel_definition *barrels;
	byte unknown2d8[0x2fc - 0x2d8];
	long overheated_effect;
	byte unknown300[4];
	long overheated_definition_index;
};

/* Barrel states are 0 idle, 1 firing, 2 recovering and 3 in late recovery. During a burst, timer counts
   ticks between attempts up to 127. During recovery, ticks counts down. Of the fields read by offset,
   8 has a bit for each firing effect used already, 0xa is the current firing effect, 0xc
   the shots it has left, 0xe the projectiles since the last tracer, 0x10 the firing level, which rises while
   the barrel fires and then falls again, 0x1c the growth of the spread and 0x20 that of the kick, both from 0
   to 1, 0x24 the shots still owed when more than one is due each tick, 0x2c the extra shots of this tick,
   0x2e the marker counter (one increment per firing even with extra shots), and 0x30 the effect index. */
struct s_weapon_barrel
{
	char timer;
	char state;
	short ticks;
	word is_fire_requested : 1;
	word has_pending_shot : 1;
	word is_disabled : 1;
	word uses_firing_permutation : 1;
	word flag4 : 1;
	word is_damaged : 1;
	word has_dry_fired : 1;
	word has_unreported_dry_fire : 1;
	word : 8;
	word burst_shot_count;
	byte unknown08[0x14 - 8];
	real shot_pulse;
	byte unknown18[0x28 - 0x18];
	real accumulator;
	byte unknown2c[0x34 - 0x2c];
};

/* A trigger of a weapon. state: 0 idle, 1 charging, 2 charged, 3 waiting for a target, 4 in the timed release
   of a charge, 5 locking on, 6 locked on, 7 after a lost target. timer is the ticks left of the state. */
struct s_weapon_trigger
{
	char state;
	byte unknown01;
	short timer;
	dword is_rearmed : 1;
	dword flag1 : 1;
	dword flag2 : 1;
	dword has_detected_press : 1;
	dword has_detected_hold : 1;
	dword is_requesting_fire : 1;
	dword is_replicated_charge : 1;
	dword is_forced_down : 1;
	dword : 24;
	long effect_index;
};

/* A magazine of a weapon. state: 0 idle, 1 reloading in one go, 2 in the first stage of a reload in several
   steps, 3 in a later stage, 4 between two stages, 5 waiting to chamber a round, 6 chambering it. */
struct s_weapon_magazine
{
	short state;
	short ticks;
	byte unknown04[2];
	short rounds_unloaded;
	short rounds_loaded;
	short rounds_fraction;
	short remaining_load_ticks;
	short initial_load_ticks;
};

/* A weapon, the data of the object.
   state: 0 idle, 1 and 2 firing the first or second barrel, 3 and 4 chambering a round of the first or second
   magazine, 5 and 6 reloading it, 7 and 8 charged by the first or second trigger, 9 being drawn, 10 put away.
   The holder sets input_commands. Bit 0 toggles the switch at 0x18c. Bits 1, 2 and 8 press inputs 0, 1
   and 2. Bits 3 and 4 can sustain automatic fire or replicate a charge on inputs 0 and 1. Releasing a
   replicated charge clears it without firing. Bit 5 blocks trigger input and firing, bit 6 indicates zoom
   and bit 7 plays the first barrel's effect at 0x18.
   In status_flags, bit 0 marks a pending shot and bit 1 marks overheating. Bit 2 records that the view
   has begun the end of the overheat animation. Bit 3 records a shot from the second barrel for reload
   style 3. Bit 4 prevents repeating the switch effect and bit 5 marks the end of the draw delay.
   The heat field measures the fraction used up, from 0 to 1. It does not decay. The separate value at
   0x180 can rise with each shot and cools over time. It controls temporary overheating. */
struct s_weapon
{
	long definition_index;
	byte unknown004[0x14 - 4];
	long parent_index;
	byte unknown018[0x12a - 0x18];
	short animation_state_offset;
	union
	{
		byte item_flags;
		struct
		{
			byte in_inventory : 1;
			byte item_flag1 : 1;
			byte item_flag2 : 1;
			byte item_flag3 : 1;
			byte item_flag4 : 1;
			byte item_flag5 : 1;
			byte item_flag6 : 1;
			byte item_flag7 : 1;
		};
	};
	byte unknown12d[0x154 - 0x12d];
	long unit_index;
	byte unknown158[0x16c - 0x158];
	union
	{
		word status_flags;
		struct
		{
			word status_flag0 : 1;
			word is_overheated : 1;
			word has_started_overheat_recovery : 1;
			word status_flag3 : 1;
			word status_flag4 : 1;
			word status_flag5 : 1;
			word status_flag6 : 1;
			word status_flag7 : 1;
			word : 8;
		};
	};
	short input_commands;
	byte trigger_pull;
	byte previous_trigger_pull;
	byte pull_baseline;
	char pull_direction;
	char trigger_hold_ticks;
	byte unknown175[2];
	char target_marker_index;
	long state;
	short state_ticks;
	byte unknown17e[0x184 - 0x17e];
	real heat;
	byte unknown188[0x194 - 0x188];
	long target_object_index;
	byte unknown198[0x1a4 - 0x198];
	s_weapon_barrel barrels[2];
	s_weapon_trigger triggers[2];
	s_weapon_magazine magazines[2];
	byte unknown244[0x24c - 0x244];
	long last_target_time;
	long animation_graph_index;
	c_animation_in_graph current_animation;
	real playback_time;
};

struct s_weapon_header
{
	byte unknown00[2];
	byte flags;
	byte unknown03[5];
	s_weapon *weapon;
};

#define WEAPON_GET(index) (((s_weapon_header *)g_object_headers->data)[(index) & 0xffff].weapon)
#define WEAPON_DEFINITION(weapon) ((s_weapon_definition *)g_tag_instances[(weapon)->definition_index & 0xffff].bytes)

/* the fields of a unit that matter to the weapons it holds */
struct s_weapon_unit
{
	byte unknown000[0xaa];
	byte object_type;
	byte unknown0ab[0x12a - 0xab];
	short animation_state_offset;
	byte unknown12c[0x13c - 0x12c];
	long player_index;
	byte unknown140[0x212 - 0x140];
	char current_weapon_slot;
	char other_weapon_slot;
	byte unknown214[0x218 - 0x214];
	long weapon_indices[4];
};

struct s_weapon_unit_header
{
	byte unknown00[8];
	s_weapon_unit *unit;
};

/* a sound event of a weapon's animation */
struct s_weapon_sound_event
{
	short type;
	byte unknown02[2];
	long sound_index;
	byte unknown08[8];
	long marker_name;
};

long sound_play_on_node(long object_index, short value, point3f const *position, vector3f const *direction, real scale, long tag_index);

#define WEAPON_UNIT_GET(index) (((s_weapon_unit_header *)g_object_headers->data)[(index) & 0xffff].unit)

bool weapon_magazine_is_busy(long weapon_index, long magazine_index);
bool game_engine_player_has_infinite_ammunition(long player_index);
bool game_engine_bars_carrier_from_vehicles(void);

// Disables the barrel so weapon_barrel_can_fire rejects new requests.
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

// Marks the barrel for a possible deflection at one randomly chosen muzzle marker.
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

// Full heat always counts as empty. Otherwise only the first magazine matters, and only if it can
// hold rounds. Either loaded rounds or this weapon's own reserve suffice.
// @retail 0x100f00
bool weapon_has_ammunition(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool result = true;

	if (weapon->heat >= 1.0f)
	{
		result = false;
	}
	else if (definition->magazine_count > 0 && definition->magazines[0].rounds_loaded_maximum > 0
		&& weapon->magazines[0].rounds_loaded == 0 && weapon->magazines[0].rounds_unloaded == 0)
	{
		result = false;
	}
	return result;
}

// Gets the zoom level after the given one: the first after -1, which is no zoom, and -1 after the last.
// The level stays as it is while a magazine is busy.
// @retail 0x101010
short weapon_get_next_zoom_level(long weapon_index, short field_240)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	if (!weapon_magazine_is_busy(weapon_index, NONE))
	{
		if (field_240 >= 0 && field_240 < definition->zoom_level_count - 1)
		{
			field_240++;
		}
		else
		{
			field_240 = field_240 == definition->zoom_level_count - 1 ? NONE : 0;
		}
	}
	return field_240;
}

// Tells whether the weapon has a zoom level to go to and no magazine is busy.
// @retail 0x100f70
bool weapon_can_zoom(long weapon_index)
{
	return weapon_get_next_zoom_level(weapon_index, NONE) != NONE;
}

// Unlike weapon_can_zoom, this ignores reloading and chambering.
// @retail 0x100fd0
bool weapon_has_zoom(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	return definition->zoom_level_count > 0;
}

// Gets the magnification of a zoom level, spaced evenly in ratio from the least to the greatest.
// @retail 0x101090
real weapon_zoom_level_to_scale(long weapon_index, short field_240)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	real result = 1.0f;

	if (field_240 >= 0 && field_240 < definition->zoom_level_count)
	{
		real fraction;
		real minimum;
		real maximum;

		if (definition->zoom_level_count > 1)
			fraction = (real)field_240 / (real)(definition->zoom_level_count - 1);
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

// Tracking includes waiting for a target, locking on, holding a lock and searching again after losing it.
// A fully charged trigger also counts if the weapon has a tracking mode.
// @retail 0x101160
bool weapon_is_tracking_target(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool result = false;

	for (long i = 0; i < definition->trigger_count; i++)
	{
		byte state = weapon->triggers[i].state;
		if (state == 3 || state == 7 || state == 5 || state == 6 || state == 2 && definition->tracking_mode)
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
		if (weapon->triggers[i].state == 0 && definition->triggers[i].behavior == 5)
			result = true;
	}
	return result;
}

// Checks whether the holder normally drops the weapon when it cannot be readied.
// Multiplayer rules can still allow the carrier to stow it when entering a vehicle.
// @retail 0x101240
bool weapon_cannot_be_put_away(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	bool result = TEST_FIELD_BIT(definition->cannot_be_stowed);
	return result;
}

// Tells whether the weapon is made for melee: longer reach and a lunge at a distant target.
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

// Tells whether the second melee input also starts a plain melee attack with this weapon.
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

// Multiplayer rules that allow carriers in vehicles override the weapon's driver seat restriction.
// @retail 0x101380
bool weapon_prevents_driver_seat(long weapon_index)
{
	bool result = false;

	if (weapon_index != NONE)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

		result = TEST_FIELD_BIT(definition->prevents_driver_seat);
		if (g_current_game_options->state == 2 && !game_engine_bars_carrier_from_vehicles())
			result = false;
	}
	return result;
}

// Multiplayer rules that allow carriers in vehicles override the weapon's gunner seat restriction.
// @retail 0x1013e0
bool weapon_prevents_gunner_seat(long weapon_index)
{
	bool result = false;

	if (weapon_index != NONE)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

		result = TEST_FIELD_BIT(definition->prevents_gunner_seat);
		if (g_current_game_options->state == 2 && !game_engine_bars_carrier_from_vehicles())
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
		if (weapon->state >= 5 && weapon->state <= 10)
			result = true;
	}
	return result;
}

// Offhand-only weapons also qualify for dual wielding.
// @retail 0x101640
bool weapon_can_dual_wield(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	if (TEST_FIELD_BIT(definition->can_dual_wield) || TEST_FIELD_BIT(definition->is_offhand_only))
		return true;
	return false;
}

// Computes the reserve from the requested loaded count before limiting that count to magazine capacity.
// The reserve cannot fall below zero but may exceed its usual maximum.
// @retail 0x101980
void weapon_magazine_set_rounds(long weapon_index, short rounds_loaded, short magazine_index, short rounds_total)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_magazine_definition *magazine_definition = &definition->magazines[magazine_index];
	short loaded = rounds_loaded < 0 ? 0 : rounds_loaded;
	short unloaded = rounds_total - loaded < 0 ? 0 : rounds_total - loaded;

	weapon->magazines[magazine_index].rounds_loaded = loaded > magazine_definition->rounds_loaded_maximum ? magazine_definition->rounds_loaded_maximum : loaded;
	weapon->magazines[magazine_index].rounds_unloaded = unloaded;
}

// Gets the name of the marker a barrel fires from, or the default name for that barrel.
// @retail 0x101b10
long weapon_barrel_get_marker_name(long weapon_index, long barrel_index)
{
	long result = 0;

	if (barrel_index >= 0 && barrel_index < 2)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

		result = barrel_index ? 0x110000dc : 0xf0000db;
		if (barrel_index < definition->barrel_count)
		{
			s_weapon_barrel_definition *barrel = &definition->barrels[barrel_index];
			if (barrel->name && barrel->name != NONE)
				result = barrel->name;
		}
	}
	return result;
}

// Tells whether the weapon has no magazines or a barrel that adds heat with each shot.
// @retail 0x101d20
bool weapon_uses_heat(long weapon_index)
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
				if (barrels[i].heat_per_shot > 0.0f)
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

// Tells whether a magazine is in the first stage of a reload that loads rounds in several steps.
// @retail 0x1029d0
bool weapon_is_starting_staged_reload(long weapon_index, short magazine_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);

	return weapon->magazines[magazine_index].state == 2;
}

static inline s_weapon *weapon_get_unchecked(long weapon_index)
{
	long index = weapon_index & 0xffff;
	s_weapon_header *headers = (s_weapon_header *)g_object_headers->data;
	return headers[index].weapon;
}

// Requests a shot from primary_barrel and resets the trigger, or enters state 4 for a timed release.
// In state 4 weapon_tick counts down the timer but takes no action when it reaches zero.
// @retail 0x102e10
void weapon_trigger_fire_charged_shot(long weapon_index, short trigger_index)
{
	s_weapon *weapon = weapon_get_unchecked(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_trigger_definition *trigger_settings = &definition->triggers[trigger_index];

	if (trigger_settings->charging_time > 0.0f)
	{
		long ticks = real_to_long((real)g_game_time_globals->ticks_per_second * trigger_settings->charging_time);
		weapon = weapon_get_unchecked(weapon_index);
		weapon->triggers[trigger_index].state = 4;
		weapon->triggers[trigger_index].timer = (short)ticks;
	}
	else
	{
		short barrel_index = trigger_settings->primary_barrel;
		if (barrel_index != NONE)
		{
			s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
			barrel->is_fire_requested = true;
		}
		weapon = weapon_get_unchecked(weapon_index);
		weapon->triggers[trigger_index].state = 0;
		weapon->triggers[trigger_index].timer = 0;
		s_weapon_trigger *trigger = &weapon_get_unchecked(weapon_index)->triggers[trigger_index];
		trigger->has_detected_press = false;
		trigger->has_detected_hold = false;
	}
}

// Clears the mark of a refused shot on a barrel that is not firing, once its trigger is let go.
// @retail 0x102f70
void weapon_barrel_clear_dry_fire(long weapon_index, short barrel_index)
{
	if (barrel_index >= 0 && barrel_index < 2)
	{
		s_weapon_barrel *barrel = &WEAPON_GET(weapon_index)->barrels[barrel_index];
		if (barrel->state != 1)
			barrel->has_dry_fired = false;
	}
}

// Charging requires heat below 1 and an idle primary_barrel if the trigger has one.
// @retail 0x103a90
bool weapon_trigger_can_charge(long weapon_index, short trigger_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_trigger_definition *trigger = &definition->triggers[trigger_index];
	bool result = true;

	if (trigger->primary_barrel != NONE)
	{
		short barrel_index = trigger->primary_barrel;

		if (barrel_index < definition->barrel_count && weapon->barrels[barrel_index].state)
			result = false;
	}
	if (weapon->heat >= 1.0f)
		result = false;
	return result;
}

void object_wake_with_parents(long object_index);

// Moves the rounds of a second weapon of the same kind into the reserve, as far as there is room, and swaps
// the heat of the two if the second one has less.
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

			if (magazine->rounds_unloaded < magazine_definition->rounds_total_maximum && other_magazine->rounds_unloaded > 0)
			{
				long space = magazine_definition->rounds_total_maximum - magazine->rounds_unloaded;
				short count = (short)(other_magazine->rounds_unloaded <= space ? other_magazine->rounds_unloaded : space);
				magazine->rounds_unloaded += count;
				other_magazine->rounds_unloaded -= count;
			}
			if (magazine->rounds_unloaded < magazine_definition->rounds_total_maximum && other_magazine->rounds_loaded > 0)
			{
				long space = magazine_definition->rounds_total_maximum - magazine->rounds_unloaded;
				short count = (short)(other_magazine->rounds_loaded <= space ? other_magazine->rounds_loaded : space);
				magazine->rounds_unloaded += count;
				other_magazine->rounds_loaded -= count;
			}
		}
		if (weapon->heat > other->heat)
		{
			real heat = weapon->heat;
			weapon->heat = other->heat;
			other->heat = heat;
		}
	}
}

// Makes a trigger act as held down, or stops it, at the request of a script.
// @retail 0x102a00
void weapon_trigger_set_forced_down(long weapon_index, long trigger_index, bool flag)
{
	if (weapon_index != NONE)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);

		if (trigger_index >= 0 && trigger_index < WEAPON_DEFINITION(weapon)->trigger_count)
		{
			s_weapon_trigger *trigger = &weapon->triggers[trigger_index];

			if (flag)
				trigger->is_forced_down = true;
			else
				trigger->is_forced_down = false;
			object_wake_with_parents(weapon_index);
		}
	}
}

// Returns a barrel to idle and clears its timer, shot count and, if allowed, its request to fire.
// @retail 0x103dd0
void weapon_barrel_reset(long weapon_index, short barrel_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
	s_weapon_barrel *barrel = &weapon->barrels[barrel_index];

	barrel->timer = 0;
	barrel->burst_shot_count = 0;
	barrel->state = 0;
	if (!TEST_FIELD_BIT(barrel_definition->keeps_fire_request))
	{
		barrel = &WEAPON_GET(weapon_index)->barrels[barrel_index];
		barrel->is_fire_requested = false;
	}
}

// Raises the shot_pulse of a barrel to 1, from where it falls again, when the chambering animation reaches
// its frame event. This is for barrels that pulse on chambering and not on the shot.
// @retail 0x105740
void weapon_on_chambering_frame_event(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);

	switch (weapon->state)
	{
	case 3:
	{
		s_weapon_barrel_definition *barrel_definition = &WEAPON_DEFINITION(weapon)->barrels[0];
		if (barrel_definition->shot_pulse_setting > 0.0f && TEST_FIELD_BIT(barrel_definition->pulses_on_chambering))
			weapon->barrels[0].shot_pulse = 1.0f;
		break;
	}
	case 4:
	{
		s_weapon_barrel_definition *barrel_definition = &WEAPON_DEFINITION(weapon)->barrels[1];
		if (barrel_definition->shot_pulse_setting > 0.0f && TEST_FIELD_BIT(barrel_definition->pulses_on_chambering))
			weapon->barrels[1].shot_pulse = 1.0f;
		break;
	}
	}
}

// Gets the first person state for a reloading state, by whether the magazine is empty, or -1.
// @retail 0x105ba0
long weapon_reload_first_person_state(short type, bool flag)
{
	long result = NONE;

	switch (type)
	{
	case 1:
		result = flag ? 7 : 8;
		break;
	case 2:
		result = 9;
		break;
	case 3:
		result = flag ? 10 : 11;
		break;
	case 4:
		break;
	default:
		__assume(0);
	}
	return result;
}

// Clears the animation the weapon plays for its holder. The reference matches the original's code.
// @retail 0x105be0
void weapon_animation_clear(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	c_animation_in_graph &animation = weapon->current_animation;

	animation.graph_index = NONE;
	animation.index = NONE;
	weapon->playback_time = 0.0f;
	weapon->animation_graph_index = NONE;
}

/* the unit that has the weapon in its inventory, or NONE */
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

	if (g_current_game_options->state == 2)
	{
		long unit_index = weapon_inventory_unit_get(weapon_index);

		if (unit_index != NONE)
		{
			s_weapon_unit *unit = WEAPON_UNIT_GET(unit_index);
			long player_index = unit->player_index;

			if (unit->player_index != NONE && game_engine_player_has_infinite_ammunition(player_index))
				result = true;
		}
	}
	return result;
}

static __forceinline void weapon_magazine_rounds_unloaded(s_weapon *weapon, long magazine_index, bool infinite, long &rounds)
{
	if (infinite)
	{
		if (WEAPON_DEFINITION(weapon)->magazine_count > magazine_index)
			rounds += WEAPON_DEFINITION(weapon)->magazines[magazine_index].rounds_total_maximum;
	}
	else
	{
		rounds += weapon->magazines[magazine_index].rounds_unloaded;
	}
}

// Counts the reserve rounds for a magazine. Unless weapon_only is set, those of the holder's other weapons of
// the same kind count too. With unlimited ammunition every weapon counts as having a full reserve.
// @retail 0x1008f0
long weapon_get_reserve_rounds(long magazine_index, long weapon_index, bool weapon_only)
{
	long rounds = 0;
	s_weapon *weapon = weapon_get_unchecked(weapon_index);
	long magazine_offset = magazine_index * sizeof(s_weapon_magazine);
	bool infinite = weapon_has_infinite_ammunition(weapon_index);
	{
		if (infinite)
		{
			if (WEAPON_DEFINITION(weapon)->magazine_count > magazine_index)
				rounds += WEAPON_DEFINITION(weapon)->magazines[magazine_index].rounds_total_maximum;
		}
		else
		{
			s_weapon_magazine const *magazine = (s_weapon_magazine const *)((byte const *)weapon->magazines + magazine_offset);
			rounds += magazine->rounds_unloaded;
		}
	}

	if (weapon->unit_index != NONE && !weapon_only)
	{
		s_weapon_unit *unit = WEAPON_UNIT_GET(weapon->unit_index);

		for (long i = 0; i < 4; i++)
		{
			long other_index = unit->weapon_indices[i];

			if (other_index != NONE && other_index != weapon_index)
			{
				s_weapon *other = weapon_get_unchecked(other_index);
				if (other->definition_index == weapon->definition_index)
				{
					weapon_magazine_rounds_unloaded(other, magazine_index, infinite, rounds);
				}
			}
		}
	}
	return rounds;
}

// Adds this magazine's loaded rounds to the reserve. weapon_only has the same meaning as in
// weapon_get_reserve_rounds.
// @retail 0x100b40
long weapon_get_total_rounds(long magazine_index, long weapon_index, bool weapon_only)
{
	s_weapon_magazine *magazine = &WEAPON_GET(weapon_index)->magazines[magazine_index];

	return weapon_get_reserve_rounds(magazine_index, weapon_index, weapon_only) + magazine->rounds_loaded;
}

// Starts the recovery after a burst, during which the barrel cannot fire.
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

	barrel->accumulator += fraction;
	if (barrel->accumulator >= 1.0f)
	{
		real whole = (real)floor(barrel->accumulator);
		barrel->accumulator -= whole;
		ticks += (long)whole;
	}
	barrel->ticks = (short)ticks;
	barrel->state = 2;
}

// Starts the last part of the recovery, during which the next shot may already be requested.
// @retail 0x103f60
void weapon_barrel_begin_late_recovery(long weapon_index, short barrel_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
	s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
	long total_ticks = (long)floor(g_game_time_globals->ticks_per_second * barrel_definition->recovery_time);
	long skipped_ticks = (long)floor((1.0f - barrel_definition->late_recovery_fraction) * g_game_time_globals->ticks_per_second * barrel_definition->recovery_time);
	long ticks = total_ticks - skipped_ticks;

	barrel->state = 3;
	barrel->ticks = (short)ticks;
	if (!ticks)
		weapon_barrel_reset(weapon_index, barrel_index);
}

// Plays the sound of an animation frame event at its marker, or at the root of the weapon.
// @retail 0x105dd0
void __stdcall weapon_animation_sound_event(long object_index, real frame, s_weapon_sound_event *event)
{
	if (event->type == 1 && event->sound_index != NONE)
	{
		s_object_marker marker;

		if (event->marker_name == NONE || event->marker_name == 0x600008a || object_find_markers(object_index, event->marker_name, &marker, 1, false) < 1)
		{
			marker.node_index = 0;
			marker.node_matrix.position = *g_real_math_origin3d;
			marker.node_matrix.forward = *g_real_math_forward3d;
		}
		sound_play_on_node(object_index, marker.node_index, &marker.node_matrix.position, &marker.node_matrix.forward, 1.0f, event->sound_index);
	}
}

long weapon_get_inventory_owner(long object_index);
bool unit_get_lock_on_target(long object_index, long *out_index, byte *out_entry);

/* the weapon's control flags from its holder: a word, passed by value */
struct s_weapon_control_flags
{
	word bits;
};

// Records the holder's controls and trigger pull. For a player's first trigger with behavior 5, the
// weapon updates its target and timestamp only until the trigger locks on.
// @retail 0x100430
void weapon_set_control_input(long weapon_index, s_weapon_control_flags value, real amount)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	weapon->input_commands = (short)value.bits;
	weapon->trigger_pull = (byte)(long)(amount * 255.0f);
	if (definition->trigger_count > 0 && definition->triggers[0].behavior == 5 && weapon->triggers[0].state != 6)
	{
		long unit_index = weapon_get_inventory_owner(weapon_index);

		if (unit_index != NONE && WEAPON_UNIT_GET(unit_index)->player_index != NONE)
		{
			long object_index;
			byte entry;

			if (unit_get_lock_on_target(unit_index, &object_index, &entry))
			{
				weapon->target_object_index = object_index;
				weapon->target_marker_index = entry;
				weapon->last_target_time = g_game_time_globals->game_time;
			}
		}
	}
	if (value.bits & 0x1df)
		object_wake_with_parents(weapon_index);
}

/* a view of the player (the player data, 0x21c bytes) */
struct s_weapon_player
{
	byte unknown000[0x28];
	short local_user_index;
	byte unknown02a[2];
	long unit_index;
	byte unknown030[0x88 - 0x30];
	char character_index;
};

#define WEAPON_PLAYER_GET(index) ((s_weapon_player *)(g_player_records->data + ((index) & 0xffff) * 0x21c))

struct s_model_definition_view
{
	byte unknown00[0x14];
	long animation_graph_index;
};


long weapon_get_visible_object(long object_index);

// Averages up to 64 matching marker positions and returns false if there are none.
// @retail 0x101b80
bool weapon_barrel_get_position(long weapon_index, short barrel_index, point3f *point)
{
	s_object_marker markers[64];
	bool result = false;
	long object_index = weapon_get_visible_object(weapon_index);
	long marker_name = weapon_barrel_get_marker_name(weapon_index, barrel_index);
	short count = object_find_markers(object_index, marker_name, markers, 64, false);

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

// Requests the streamed animations of the weapon and those its holder needs to use it.
// @retail 0x1060a0
void weapon_request_animations(long weapon_index, long unit_index)
{
	s_weapon_definition *definition = WEAPON_DEFINITION(WEAPON_GET(weapon_index));

	if (definition->model_index != NONE)
	{
		long graph_index = ((s_model_definition_view *)g_tag_instances[definition->model_index & 0xffff].bytes)->animation_graph_index;
		if (graph_index != NONE)
			animation_graph_request_all_resources((s_graph_tag *)g_tag_instances[graph_index & 0xffff].bytes);
	}
	if (unit_index != NONE)
	{
		s_weapon_unit *unit = WEAPON_UNIT_GET(unit_index);

		if (WEAPON_UNIT_GET(unit_index)->animation_state_offset != NONE)
		{
			s_animation_state *state = (s_animation_state *)((byte *)unit + unit->animation_state_offset);

			state->resources_request(0x7000101, definition->animation_weapon_class, definition->animation_weapon_type, true, false);
			if (unit->player_index != NONE)
			{
				s_weapon_player *player = WEAPON_PLAYER_GET(unit->player_index);

				if (player->local_user_index != NONE)
				{
					long character_index = player->character_index;

					if (character_index >= 0 && character_index < definition->player_animation_count)
					{
						s_weapon_player_animation *player_animation = &definition->player_animations[character_index];

						if (player_animation->graph_index != NONE)
							animation_graph_request_all_resources((s_graph_tag *)g_tag_instances[player_animation->graph_index & 0xffff].bytes);
					}
				}
			}
		}
	}
}

bool effect_restart_if_same_tag(long effect_index, long tag_index);

/* the group tag of a tag instance */
struct s_tag_group_view
{
	dword group_tag;
};

// Restarts a matching effect or starts one on the visible object and returns its index.
// A sound plays on the holder and returns NONE.
// @retail 0x1039a0
long weapon_play_effect(long object_index, long tag_index, long effect_index, real scale_a, real scale_b)
{
	long result = NONE;

	if (tag_index != NONE)
	{
		long owner_index = weapon_get_visible_object(object_index);
		s_weapon *weapon = WEAPON_GET(object_index);
		long unit_index = NONE;

		if (TEST_FIELD_BIT(weapon->in_inventory))
			unit_index = weapon->unit_index;
		switch (((s_tag_group_view *)&g_tag_instances[(short)tag_index])->group_tag)
		{
		case 'effe':
			result = effect_index;
			if (!effect_restart_if_same_tag(effect_index, tag_index))
				result = effect_start_at_object_position(tag_index, (s_effect_owner const *)NULL, owner_index, scale_a, scale_b, NULL, NULL);
			break;
		case 'snd!':
			sound_play_on_node(unit_index, NONE, g_real_math_origin3d, g_real_math_forward3d, scale_a, tag_index);
			break;
		}
	}
	return result;
}

long effect_new_as_object_attachment(long object_index, long tag_index, long unknown34, long unknown38, short unknown3c);

__declspec(noinline) long weapon_attach_effect(long object_index, long tag_index);

// Starts an effect attached to the weapon or the object that shows it, and returns its index.
// @retail 0x103a60
long weapon_attach_effect(long object_index, long tag_index)
{
	long result = NONE;

	if (tag_index != NONE)
	{
		long owner_index = weapon_get_visible_object(object_index);
		if (owner_index != NONE)
			result = effect_new_as_object_attachment(owner_index, tag_index, 0, 0, 0);
	}
	return result;
}

real projectile_get_flight_duration(long definition_index, real distance);

// Gets the time a projectile of the barrel needs for a distance, or 0 for a barrel without a projectile.
// @retail 0x100ea0
real weapon_barrel_estimate_time_to_target(long weapon_index, short barrel_index, real distance)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	real result = 0.0f;

	if (barrel_index >= 0 && barrel_index < definition->barrel_count)
	{
		s_weapon_barrel_definition *barrel = &definition->barrels[barrel_index];
		if (barrel->projectile_definition_index != NONE)
			result = projectile_get_flight_duration(barrel->projectile_definition_index, distance);
	}
	return result;
}

long first_person_find_user_of_weapon(long key);
void first_person_weapon_apply_state(long user_index, long state, long secondary, long weapon_index);

static inline long user_get_unit_index(long user_index)
{
	bool valid = false;
	long player_index;

	if (user_index != NONE)
	{
		player_index = g_local_player_assignments->entries[user_index];
		valid = player_index != NONE;
	}
	if (valid)
		return WEAPON_PLAYER_GET(player_index)->unit_index;
	return NONE;
}

// Sets the first person state of the weapon for the local user who holds it, in either hand.
// @retail 0x105fa0
void weapon_notify_player_view(long weapon_index, long state)
{
	long user_index = first_person_find_user_of_weapon(weapon_index);
	long unit_index = user_get_unit_index(user_index);
	long secondary = 0;

	if (unit_index != NONE)
	{
		s_weapon_unit *unit = WEAPON_UNIT_GET(unit_index);
		short slot = unit->current_weapon_slot;
		long current_weapon_index = NONE;

		if (slot != NONE)
			current_weapon_index = unit->weapon_indices[slot];
		secondary = current_weapon_index != weapon_index;
	}
	first_person_weapon_apply_state(user_index, state, secondary, weapon_index);
}

bool unit_is_dual_wielding(long unit_index);
long unit_inventory_weapon_index(long unit_index, short weapon_index);

// Tells whether the weapon is one of the two that its holder has in hand.
// @retail 0x101690
bool weapon_is_dual_wielded(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	bool result = false;

	if (weapon->parent_index != NONE && ((1 << WEAPON_UNIT_GET(weapon->parent_index)->object_type) & 3))
	{
		if (unit_is_dual_wielding(weapon->parent_index) &&
			(weapon_index == unit_inventory_weapon_index(weapon->parent_index, WEAPON_UNIT_GET(weapon->parent_index)->current_weapon_slot) ||
			weapon_index == unit_inventory_weapon_index(weapon->parent_index, WEAPON_UNIT_GET(weapon->parent_index)->other_weapon_slot)))
			result = true;
		else
			result = false;
	}
	return result;
}

bool projectile_aim_straight(real speed, point3f const *origin, point3f const *target, vector3f *direction,
	real *distance, real *speed_out, real *time);
bool projectile_solve_launch_trajectory(long definition_index, real const *speed_override, point3f const *origin, point3f const *target,
	real *unknown2, real const *unknown3, real const *unknown4, bool unknown5, vector3f *direction, real *speed_out,
	real *time, real *distance, bool *linear);

/* Finds the direction in which a barrel hits a target from an origin: along the path of its projectile, or in
   a straight line at speed 1 for a barrel without one. With a projectile the result is true even if no path
   was found. unknown3 is the time_scale and unknown5 the high_arc of projectile_solve_ballistic_arc. The
   order of the last parameters matches the original's code. */
// @retail 0x100dd0
bool weapon_barrel_aim(long weapon_index, short barrel_index, point3f const *origin, point3f const *target,
	real const *unknown3, bool unknown5, vector3f *direction, real *time, real *distance, real *speed_out, bool *linear)
{
	bool result = false;
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	if (barrel_index >= 0 && barrel_index < definition->barrel_count)
	{
		s_weapon_barrel_definition *barrel = &definition->barrels[barrel_index];

		if (barrel->projectile_definition_index != NONE)
		{
			projectile_solve_launch_trajectory(barrel->projectile_definition_index, NULL, origin, target, NULL, unknown3, NULL, unknown5,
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

long first_person_weapon_state_animation(short state);
short first_person_weapon_animation_ticks(long weapon_index, long animation_name, short type);

// Puts a magazine in a state, with the times and first person state of its animation.
// @retail 0x105a80
void weapon_magazine_enter_reload_phase(short state, long weapon_index, short magazine_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
	s_weapon_magazine_definition *magazine_definition = &WEAPON_DEFINITION(weapon)->magazines[magazine_index];
	bool empty = magazine->rounds_loaded == 0;
	short secondary_ticks = NONE;
	short ticks = NONE;
	long first_person_state = NONE;

	switch (state)
	{
	case 6:
	{
		ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * magazine_definition->chambering_time);
		break;
	}
	case 1:
	case 2:
	case 3:
	case 4:
		first_person_state = weapon_reload_first_person_state(state, empty);
		if (first_person_state != NONE)
		{
			long animation = first_person_weapon_state_animation((short)first_person_state);

			ticks = first_person_weapon_animation_ticks(weapon_index, animation, 0);
			if (state == 2)
				secondary_ticks = NONE;
			else
				secondary_ticks = first_person_weapon_animation_ticks(weapon_index, animation, 3);
		}
		break;
	case 0:
		break;
	case 5:
		break;
	default:
		__assume(0);
	}
	magazine->state = state;
	magazine->ticks = ticks;
	magazine->remaining_load_ticks = secondary_ticks;
	magazine->initial_load_ticks = secondary_ticks;
	if (first_person_state != NONE)
		weapon_notify_player_view(weapon_index, first_person_state);
}

/* the item flags of a weapon as the item code declares them */
struct s_weapon_item_flags_view
{
	byte unknown000[0x12c];
	union
	{
		byte flags;
		struct
		{
			word in_inventory : 1;
			word flag1 : 1;
			word flag2 : 1;
			word is_held_by_player : 1;
			word flag4 : 1;
			word flag5 : 1;
			word flag6 : 1;
			word ignores_impulses : 1;
			word : 8;
		};
	};
};

static inline long weapon_get_owner_unit_index(long weapon_index);

// Only player-held weapons without unlimited ammunition accumulate heat here. At full heat the weapon
// plays its overheated effect and switches definitions if a replacement is set.
// @retail 0x101db0
void weapon_add_heat(long weapon_index, real heat)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool overheat_disabled = false;
	long unit_index = weapon_get_owner_unit_index(weapon_index);

	if (unit_index != NONE)
	{
		s_weapon_unit *unit = WEAPON_UNIT_GET(unit_index);

		if (unit->player_index != NONE)
			overheat_disabled = game_engine_player_has_infinite_ammunition(unit->player_index);
	}
	if (TEST_FIELD_BIT(((s_weapon_item_flags_view *)weapon)->is_held_by_player) && weapon->heat < 1.0f && !overheat_disabled)
	{
		weapon->heat = heat + weapon->heat;
		if (weapon->heat >= 1.0f)
		{
			weapon->heat = 1.0f;
			weapon_play_effect(weapon_index, definition->overheated_effect, NONE, 0.0f, 0.0f);
			if (definition->overheated_definition_index != NONE)
				weapon->definition_index = definition->overheated_definition_index;
		}
	}
}

// Plays the first barrel's first dry fire effect without firing.
// @retail 0x105840
void weapon_play_first_firing_effect(long weapon_index)
{
	s_weapon_definition *definition = WEAPON_DEFINITION(WEAPON_GET(weapon_index));

	if (definition->barrel_count > 0)
	{
		s_weapon_barrel_definition *barrel = &definition->barrels[0];

		if (barrel->firing_effect_count > 0)
		{
			long effect_tag_index = barrel->firing_effects[0].effect_tag_index;

			if (effect_tag_index != NONE)
				weapon_play_effect(weapon_index, effect_tag_index, NONE, 1.0f, 0.0f);
		}
	}
}

void unit_zoom_cancel(long unit_index, bool keep_weapon_zoom);

/* the unit that has the weapon in its inventory, or NONE */
static inline long weapon_get_owner_unit_index(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	long result = NONE;

	if (TEST_FIELD_BIT(weapon->in_inventory))
		result = weapon->unit_index;
	return result;
}

// Puts a held trigger in the state that waits for a target to lock on.
// @retail 0x103b10
void weapon_trigger_begin_tracking(long weapon_index, short trigger_index)
{
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	s_weapon *weapon = WEAPON_GET(weapon_index);

	weapon->triggers[trigger_index].state = 3;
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

	weapon->triggers[trigger_index].state = 7;
	weapon->triggers[trigger_index].timer = 0;
	if (unit_index != NONE)
		unit_zoom_cancel(unit_index, true);
}

// Sets or refreshes the one-second lock timer. The volatile read matches the original's code.
// @retail 0x103bd0
void weapon_trigger_lock_target(long weapon_index, short trigger_index)
{
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	s_weapon *weapon = WEAPON_GET(weapon_index);
	long ticks = ((s_game_time_globals const volatile *)g_game_time_globals)->ticks_per_second;

	weapon->triggers[trigger_index].timer = (short)ticks;
	weapon->triggers[trigger_index].state = 6;
	if (unit_index != NONE)
		unit_zoom_cancel(unit_index, true);
}

// Starts the half second a trigger needs to lock on a target.
// @retail 0x103c40
void weapon_trigger_begin_lock_on(long weapon_index, short trigger_index)
{
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	long ticks = real_to_long((real)g_game_time_globals->ticks_per_second * 0.5f);
	s_weapon *weapon = WEAPON_GET(weapon_index);
	weapon->triggers[trigger_index].state = 5;
	weapon->triggers[trigger_index].timer = (short)ticks;
	if (unit_index != NONE)
		unit_zoom_cancel(unit_index, true);
}

// Starts charging a trigger for its charging time and plays the charging effect.
// @retail 0x103ce0
void weapon_trigger_begin_charging(long weapon_index, short trigger_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_trigger_definition *trigger_settings = &WEAPON_DEFINITION(weapon)->triggers[trigger_index];
	s_weapon_trigger *trigger = &weapon->triggers[trigger_index];
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	long ticks;

	trigger->effect_index = weapon_play_effect(weapon_index, trigger_settings->effect_tag_index, NONE, 0.0f, 0.0f);
	ticks = real_to_long((real)g_game_time_globals->ticks_per_second * trigger_settings->charge_build_time);
	weapon = WEAPON_GET(weapon_index);
	weapon->triggers[trigger_index].state = 1;
	weapon->triggers[trigger_index].timer = (short)ticks;
	if (unit_index != NONE)
		unit_zoom_cancel(unit_index, true);
}

// Ends a reload, sets the matching first person state and makes the magazine wait to chamber.
// @retail 0x102c60
void weapon_magazine_end_reload(long weapon_index, short magazine_index, bool interrupted)
{
	s_weapon_magazine *magazine = &WEAPON_GET(weapon_index)->magazines[magazine_index];

	if (!interrupted && magazine->state == 3)
		weapon_notify_player_view(weapon_index, 12);
	else if (interrupted || magazine->state != 4)
		weapon_notify_player_view(weapon_index, 0);
	weapon_magazine_enter_reload_phase(5, weapon_index, magazine_index);
}

// Returns all triggers and magazines to idle and clears the animation of the weapon.
// @retail 0x104080
void __stdcall weapon_clear_triggers_and_magazines(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	short index;

	for (index = 0; index < definition->trigger_count; index++)
	{
		s_weapon_trigger *trigger = &weapon->triggers[index];

		trigger->state = 0;
		trigger->timer = 0;
	}
	for (index = 0; index < definition->magazine_count; index++)
		weapon_magazine_enter_reload_phase(0, weapon_index, index);
	weapon_animation_clear(weapon_index);
	object_wake_with_parents(weapon_index);
}

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

/* the campaign metagame type in a unit's definition */
struct s_weapon_unit_definition
{
	byte unknown000[0xc0];
	short metagame_type;
};

// Adds a tenth of the full heat to a weapon that wears by hitting units, in the campaign only. A victim of
// metagame type 4 or 5 costs a quarter of that.
// @retail 0x101c80
void weapon_add_heat_from_hit(long weapon_index, long unit_index)
{
	s_weapon_definition *definition = WEAPON_DEFINITION(WEAPON_GET(weapon_index));

	if (TEST_FIELD_BIT(definition->heats_on_hit) && g_current_game_options->state == 1)
	{
		long *unit = (long *)object_try_get(unit_index, 3);

		if (unit)
		{
			real scale = 1.0f;
			long type = ((s_weapon_unit_definition *)g_tag_instances[*unit & 0xffff].bytes)->metagame_type;

			if (type >= 4 && type <= 5)
				scale = 0.25f;
			weapon_add_heat(weapon_index, scale * 0.1f);
		}
	}
}

void __stdcall unit_on_weapon_state_changed(long unit_index, long weapon_index, long state);

/* Tells whether one state of a weapon may give way to another without force: the idle state to any, the two
   firing states to the same or a higher one, and all others to none. */
static inline bool weapon_state_replaceable(long current, long state)
{
	bool result = false;

	switch (current)
	{
	case 0:
		result = true;
		break;
	case 1:
	case 2:
		result = state >= current;
		break;
	}
	return result;
}

// Puts a weapon in a state, plays the animation of that state and tells the holder. Without force the present
// state may refuse. A weapon that lacks the animation keeps its state, but the holder is told and the result
// is true all the same. The weapon class 0x400054b has the animations for a holder with two weapons.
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

			switch (state)
			{
			case 0:
				set = 0x400000c;
				break;
			case 1:
				set = 0x6000006;
				break;
			case 2:
				set = 0x6000007;
				break;
			case 3:
				set = 0x9000004;
				break;
			case 4:
				set = 0x9000005;
				break;
			case 5:
				set = 0x8000002;
				break;
			case 6:
				set = 0x8000002;
				break;
			case 7:
				set = 0x9000009;
				break;
			case 8:
				set = 0x9000009;
				break;
			case 9:
				set = 0x5000024;
				break;
			case 10:
				set = 0x8000025;
				break;
			default:
				__assume(0);
			}

			long state_flags = 0x82;

			if (set == 0x400000c)
				state_flags = 0x96;
			long weapon_class = 0x7000001;
			long unit_index = weapon_get_inventory_owner(weapon_index);

			if (unit_index != NONE && unit_is_dual_wielding(unit_index))
				weapon_class = 0x400054b;
			if (animation->animation_set(0x7000101, weapon_class, 0x7000001, set, state_flags, 0x3f))
			{
				weapon->state = state;
			}
			else if (weapon_class == 0x400054b &&
				animation->animation_set(0x7000101, 0x7000001, 0x7000001, set, state_flags, 0x3f))
			{
				weapon->state = state;
			}
		}
		weapon = WEAPON_GET(weapon_index);
		if (TEST_FIELD_BIT(weapon->in_inventory) && weapon->unit_index != NONE)
			unit_on_weapon_state_changed(weapon->unit_index, weapon_index, state);
		result = true;
	}
	return result;
}

// Requests idle only for a stowed weapon. Returns true if the weapon was stowed.
// @retail 0x100350
bool weapon_return_from_stowed_state(long weapon_index)
{
	bool result = false;

	if (WEAPON_GET(weapon_index)->state == 10)
	{
		weapon_change_state_and_animation(weapon_index, 0, true);
		result = true;
	}
	return result;
}

// Returns the weapon to the idle state after its animation, unless it is charged or put away.
// @retail 0x105800
void weapon_on_animation_finished(long weapon_index)
{
	switch (WEAPON_GET(weapon_index)->state)
	{
	case 7:
	case 8:
	case 10:
		break;
	default:
		weapon_change_state_and_animation(weapon_index, 0, true);
	}
}

long weapon_is_idle(long object_index);

// Starts reloading a magazine, or the next stage of a reload in several steps, which reload style 1 has. The
// weapon must be idle, with rounds in reserve and room in the magazine. The reference to weapon_index matches
// the original's code.
// @retail 0x102a80
bool weapon_magazine_begin_reload(long weapon_index, short magazine_index)
{
	long const *weapon_reference = &weapon_index;
	s_weapon *weapon = WEAPON_GET(*weapon_reference);
	s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
	s_weapon_magazine_definition *magazine_definition = &WEAPON_DEFINITION(weapon)->magazines[magazine_index];
	bool result = false;
	short state;

	if (WEAPON_DEFINITION(weapon)->reload_style == 1)
	{
		if (magazine->state == 3 || magazine->state == 4)
			state = 3;
		else
			state = 2;
	}
	else
	{
		state = 1;
	}
	switch (magazine->state)
	{
	case 4:
		if (state != 3)
			break;
	case 0:
	case 5:
		if ((byte)weapon_is_idle(weapon_index) && weapon_get_reserve_rounds(magazine_index, weapon_index, false) > 0 &&
			magazine->rounds_loaded < magazine_definition->rounds_loaded_maximum)
		{
			weapon_change_state_and_animation(weapon_index, magazine_index + 5, false);
			weapon_magazine_enter_reload_phase(state, weapon_index, magazine_index);
			weapon_play_effect(weapon_index, magazine_definition->reloading_effect, NONE, 0.0f, 0.0f);
			result = true;
		}
		break;
	}
	return result;
}

static inline s_weapon_barrel *weapon_barrel_get(long weapon_index, short barrel_index)
{
	s_weapon_barrel *result = NULL;

	if (barrel_index >= 0 && barrel_index < 2)
		result = &WEAPON_GET(weapon_index)->barrels[barrel_index];
	return result;
}

// Starts reloading a magazine and, if that works, returns all triggers to idle. The barrels are reset as
// well, except in a reload in several steps, which a shot may interrupt.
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
			s_weapon_header *headers = (s_weapon_header *)((s_record_pool volatile *)g_object_headers)->data;
			s_weapon *weapon = headers[weapon_index & 0xffff].weapon;
			weapon->triggers[(short)i].state = 0;
			weapon->triggers[(short)i].timer = 0;
		}
		for (i = 0; i < definition->barrel_count; i++)
		{
			if ((short)i >= 0 && (short)i < 2)
			{
				s_weapon_barrel *barrel = &WEAPON_GET(weapon_index)->barrels[(short)i];
				if (barrel->state != 1)
					barrel->has_dry_fired = false;
			}
			if (definition->reload_style != 1)
				weapon_barrel_reset(weapon_index, (short)i);
		}
	}
	return result;
}

// Clears the previous animation and looks up the new name in the weapon graph for the player's character.
// The lookup tries an overlay first. Returns false if no animation starts.
// @retail 0x105c20
bool __stdcall weapon_play_holder_animation(long weapon_index, long animation_name)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool result = false;

	weapon_animation_clear(weapon_index);
	if (weapon->unit_index != NONE)
	{
		long player_index = WEAPON_UNIT_GET(weapon->unit_index)->player_index;

		if (player_index != NONE)
		{
			long character_index = WEAPON_PLAYER_GET(player_index)->character_index;

			if (character_index >= 0 && character_index < definition->player_animation_count)
			{
				s_weapon_player_animation *player_animation = &definition->player_animations[character_index];

				if (player_animation->graph_index != NONE)
				{
					s_animation_state state;

					if (state.initialize(player_animation->graph_index, NONE, true))
					{
						c_animation_in_graph animation_id = state.overlay_or_animation_get(NONE, animation_name, NONE);

						if (animation_id.index != NONE)
						{
							long graph_index = player_animation->graph_index;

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

static inline bool unit_dual_wielding(long unit_index)
{
	s_weapon_unit *unit = WEAPON_UNIT_GET(unit_index);

	return unit->current_weapon_slot != NONE && unit->other_weapon_slot != NONE;
}

// Resets triggers and starts barrel recovery even if the state then refuses to stow. immediate bypasses
// that check. On success state_ticks blocks firing for the first person animation's duration.
// The object pool copies and unused comparison are written this way to match the original's code.
// @retail 0x100130
bool __stdcall weapon_begin_stow(long weapon_index, bool immediate)
{
	bool result = false;
	s_weapon *weapon = weapon_get_unchecked(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	long i;

	for (i = 0; i < definition->trigger_count; i++)
	{
		s_weapon *owner = WEAPON_GET(weapon_index);

		owner->triggers[(short)i].state = 0;
		owner->triggers[(short)i].timer = 0;
	}
	for (i = 0; i < definition->barrel_count; i++)
		weapon_barrel_begin_recovery(weapon_index, (short)i);

	s_record_pool *objects = g_object_headers;
	s_weapon *current = WEAPON_GET(weapon_index);

	object_wake_with_parents(weapon_index);
	if (immediate || weapon_state_replaceable(current->state, 10))
	{
		s_weapon *animated = ((s_weapon_header *)objects->data)[weapon_index & 0xffff].weapon;

		if (animated->animation_state_offset != NONE)
		{
			s_animation_state *animation = (s_animation_state *)((byte *)current + current->animation_state_offset);
			long weapon_class = 0x7000001;
			long unit_index = NONE;

			if (TEST_FIELD_BIT(animated->in_inventory) && animated->unit_index != NONE)
				unit_index = animated->unit_index;
			if (unit_index != NONE &&
				((s_weapon_unit_header *)objects->data)[unit_index & 0xffff].unit->current_weapon_slot != NONE &&
				((s_weapon_unit_header *)objects->data)[unit_index & 0xffff].unit->other_weapon_slot != NONE)
				weapon_class = 0x400054b;
			if (animation->animation_set(0x7000101, weapon_class, 0x7000001, 0x8000025, 0x82, 0x3f))
			{
				current->state = 10;
			}
			else if (weapon_class == 0x400054b &&
				animation->animation_set(0x7000101, 0x7000001, 0x7000001, 0x8000025, 0x82, 0x3f))
			{
				current->state = 10;
			}
		}

		s_record_pool *units = g_object_headers;
		s_weapon *put_away = WEAPON_GET(weapon_index);

		if (TEST_FIELD_BIT(put_away->in_inventory) && put_away->unit_index != NONE)
		{
			short slot = ((s_weapon_unit_header *)units->data)[put_away->unit_index & 0xffff].unit->current_weapon_slot;
			long current_weapon_index = NONE;

			if (slot != NONE)
				current_weapon_index = ((s_weapon_unit_header *)units->data)[put_away->unit_index & 0xffff].unit->weapon_indices[slot];
			volatile bool is_current = weapon_index == current_weapon_index;
		}
		weapon->state_ticks = first_person_weapon_animation_ticks(weapon_index, 0x8000025, 1);
		result = true;
	}
	return result;
}

// Checks the reported reserve before taking rounds from this weapon and then others of the same kind.
// Unlimited ammunition can make the check pass even when fewer rounds are taken. The extra unused
// ammunition check matches the original's code.
// @retail 0x100b80
bool weapon_consume_reserve_rounds(long magazine_index, long weapon_index, long count)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	long available = weapon_get_reserve_rounds(magazine_index, weapon_index, false);
	bool result = false;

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
			s_record_pool *pool = g_object_headers;
			s_weapon_unit *unit = ((s_weapon_unit_header *)pool->data)[weapon->unit_index & 0xffff].unit;

			for (long i = 0; i < 4; i++)
			{
				long other_index = unit->weapon_indices[i];

				if (other_index != NONE && other_index != weapon_index)
				{
					s_weapon *other = ((s_weapon_header *)pool->data)[other_index & 0xffff].weapon;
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

void simulation_weapon_mark_ammunition_changed(long weapon_index);

// Moves the rounds of one reload, or of one stage of it, from the reserve into the magazine. The reserve only
// shrinks if a player holds the weapon.
// @retail 0x102b90
void weapon_magazine_load_rounds(long weapon_index, short magazine_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
	s_weapon_magazine_definition *magazine_definition = &WEAPON_DEFINITION(weapon)->magazines[magazine_index];

	if (magazine_definition->flags & 1)
		magazine->rounds_loaded = 0;

	long available = weapon_get_reserve_rounds(magazine_index, weapon_index, false);
	long reloaded = magazine_definition->rounds_reloaded > available ? available : magazine_definition->rounds_reloaded;
	short rounds = (short)(magazine->rounds_loaded + reloaded);

	if (rounds > magazine_definition->rounds_loaded_maximum)
		rounds = magazine_definition->rounds_loaded_maximum;
	if (TEST_FIELD_BIT(((s_weapon_item_flags_view *)weapon)->is_held_by_player))
		weapon_consume_reserve_rounds(magazine_index, weapon_index, rounds - magazine->rounds_loaded);
	magazine->rounds_loaded = rounds;
	magazine->remaining_load_ticks = NONE;
	magazine->initial_load_ticks = NONE;
	simulation_weapon_mark_ammunition_changed(weapon_index);
}

void __stdcall weapon_clear_triggers_and_magazines(long weapon_index);

// On interruption, only single-stage reloads past halfway to the load event add rounds. The test also
// passes when both load timers are already NONE. All magazines and triggers then return to idle.
// @retail 0x1015a0
void weapon_finish_late_reloads(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	for (short i = 0; i < definition->magazine_count; i++)
	{
		s_weapon_magazine *magazine = &weapon->magazines[i];

		if (magazine->state == 1 && magazine->remaining_load_ticks * 2 < magazine->initial_load_ticks)
		{
			weapon_magazine_load_rounds(weapon_index, i);
			weapon_notify_player_view(weapon_index, 0);
			weapon_magazine_enter_reload_phase(5, weapon_index, i);
		}
	}
	weapon_clear_triggers_and_magazines(weapon_index);
}

// Starts chambering the next round, with its effect and animation, once the weapon is idle.
// @retail 0x102cc0
void weapon_magazine_begin_chambering(long weapon_index, short magazine_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	switch (weapon->magazines[magazine_index].state)
	{
	case 0:
	case 5:
		if ((byte)weapon_is_idle(weapon_index))
		{
			weapon_play_effect(weapon_index, WEAPON_DEFINITION(weapon)->magazines[magazine_index].chambering_effect_index, NONE, 0.0f, 0.0f);
			weapon_change_state_and_animation(weapon_index, magazine_index + 3, false);
			weapon_magazine_enter_reload_phase(6, weapon_index, magazine_index);
		}
		break;
	case 4:
		return;
	default:
		break;
	}
}

// Puts a trigger in the charged state for its time limit and plays the charged animation.
// @retail 0x102d60
void weapon_trigger_set_charged(long weapon_index, short trigger_index)
{
	s_weapon_definition *definition = WEAPON_DEFINITION(WEAPON_GET(weapon_index));
	long ticks = real_to_long(g_game_time_globals->ticks_per_second * definition->triggers[trigger_index].charged_hold_time);
	s_weapon *weapon = WEAPON_GET(weapon_index);
	weapon->triggers[trigger_index].state = 2;
	weapon->triggers[trigger_index].timer = (short)ticks;
	weapon_change_state_and_animation(weapon_index, trigger_index + 7, true);
	weapon_notify_player_view(weapon_index, 13);
}

// Keeps loaded rounds up to each requested total and puts the rest in reserve up to its limit.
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
		magazine->rounds_unloaded = (short)(unloaded > magazine_definition->rounds_total_maximum ? magazine_definition->rounds_total_maximum : unloaded);
	}
	simulation_weapon_mark_ammunition_changed(weapon_index);
	object_wake_with_parents(weapon_index);
}

// Clamps the fraction remaining to 0 through 1. Heat is one minus that fraction. For other weapons it
// sets the first magazine's loaded fraction and adjusts the reserve within its limits.
// @retail 0x101a10
void weapon_set_ammunition_fraction(long weapon_index, real fraction)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool heat = weapon_uses_heat(weapon_index);
	fraction = fraction < 0.0f ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);
	if (heat)
		weapon->heat = 1.0f - fraction;
	else if (definition->magazine_count > 0)
	{
		s_weapon_magazine_definition *magazine_definition = &definition->magazines[0];
		long loaded = real_to_long(magazine_definition->rounds_loaded_maximum * fraction);
		short unloaded = weapon->magazines[0].rounds_unloaded - (short)loaded + weapon->magazines[0].rounds_loaded;
		weapon->magazines[0].rounds_unloaded = unloaded < 0 ? 0 : (unloaded > magazine_definition->rounds_total_maximum ? magazine_definition->rounds_total_maximum : unloaded);
		weapon->magazines[0].rounds_loaded = (short)loaded;
	}
	object_wake_with_parents(weapon_index);
	simulation_weapon_mark_ammunition_changed(weapon_index);
}

// Advances the animation the weapon plays for its holder by one tick, and clears it when it ends. The result
// tells whether it still runs.
// @retail 0x105e80
bool weapon_animation_update(volatile long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	bool result = false;
	if (weapon->animation_graph_index != NONE && weapon->current_animation.index != NONE)
	{
		s_animation_state state;
		if (state.initialize(weapon->animation_graph_index, NONE, true))
		{
			c_animation_channel channel;
			if (state.channel_play(&channel, weapon->current_animation, 0x4201))
			{
				channel.set_frame_position(weapon->playback_time * 30.0f);
				state.channel_update(&channel, (animation_event_callback)weapon_animation_sound_event, weapon_index);
				weapon->playback_time = channel.frame_position * (1.0f / 30.0f);
				result = !((bool)((channel.status_flags >> 3) & 1));
			}
		}
		if (!result)
			weapon_animation_clear(weapon_index);
		state.channels_clear_partial();
	}
	return result;
}

// Mode 1 rotates each projectile into a fan with angular spacing in radians. Other modes do nothing.
// Only the parity of the projectile count in flags matters. For odd counts the first three positions
// coincide at the center. For even counts the first four share the two innermost positions.
// @retail 0x1055b0
void weapon_projectile_spread_direction(vector3f *direction, vector3f const *axis, short index, short mode, real spacing, short flags)
{
	real offset;
	if (flags & 1)
	{
		if (!index)
			offset = 0.0f;
		else
		{
			short value = index - 1;

			if (value & 1)
				value >>= 1;
			else
				value = -(value >> 1);
			offset = (real)value;
		}
	}
	else
	{
		offset = (real)(index >> 1) - 0.5f;
		if (index & 1)
			offset = -offset;
	}
	real cosine = (real)cos(offset * spacing);
	real sine = (real)sin(offset * spacing);
	switch (mode)
	{
	case 1:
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

#include "slot_handler.h"
static __forceinline long real_to_long(real value);

/* After the delay, a rise from pull_baseline below the threshold counts as a press. A larger or equal
   rise counts as a hold, as does any pull of at least 250. */
PRIVATE __forceinline void weapon_trigger_hold(s_weapon *weapon, long ticks, long threshold, bool *pressed, bool *held)
{
	long delta = weapon->trigger_pull - weapon->pull_baseline;
	weapon->trigger_hold_ticks = (char)MIN(weapon->trigger_hold_ticks + 1, 255);
	if (weapon->trigger_hold_ticks >= ticks)
	{
		if (delta < threshold && weapon->trigger_pull < 250)
			*pressed = true;
		else
			*held = true;
	}
}

// Reversing after a rise or fall of more than 20 on the 0 to 255 scale signals a press or release.
// Zero signals release unless this sample registered a press or hold. Either event prevents another
// press until release. A hold also prevents another hold, as does a press with definition bit 0 set.
// @retail 0x1027b0
void weapon_trigger_read_pull(long weapon_index, long trigger_index, bool *pressed, bool *held, bool *released)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_trigger *trigger = &weapon->triggers[trigger_index];
	s_weapon_trigger_definition *definition = &WEAPON_DEFINITION(weapon)->triggers[trigger_index];
	real duration = g_game_time_globals->ticks_per_second * definition->hold_detection_time;
	long ticks = real_to_long(duration);
	long threshold = (byte)(long)(definition->hold_pull_threshold * 255.0f);
	*pressed = false;
	*held = false;
	*released = false;
	if (weapon->trigger_pull < weapon->previous_trigger_pull)
	{
		if (weapon->pull_direction == 1)
		{
			if (weapon->previous_trigger_pull - weapon->pull_baseline > 20)
				*pressed = true;
			weapon->pull_direction = -1;
			weapon->pull_baseline = weapon->previous_trigger_pull;
			weapon->trigger_hold_ticks = 0;
		}
	}
	else if (weapon->trigger_pull == weapon->previous_trigger_pull)
	{
		if (weapon->pull_direction == 1)
			weapon_trigger_hold(weapon, ticks, threshold, pressed, held);
	}
	else if (weapon->pull_direction == -1)
	{
		if (weapon->pull_baseline - weapon->previous_trigger_pull > 20)
			*released = true;
		weapon->pull_baseline = weapon->previous_trigger_pull;
		weapon->pull_direction = 1;
		weapon->trigger_hold_ticks = 0;
	}
	else if (!weapon->pull_direction)
	{
		weapon->pull_baseline = 0;
		weapon->pull_direction = 1;
		weapon->trigger_hold_ticks = 0;
	}
	else
		weapon_trigger_hold(weapon, ticks, threshold, pressed, held);
	if (!weapon->trigger_pull && !*pressed && !*held)
		*released = true;
	else if (!*released)
	{
		if (*pressed && ((*(dword *)((byte *)trigger + 4)) & 0x18))
			*pressed = false;
		if (!*released && *held)
		{
			if (((*(dword *)((byte *)trigger + 4)) & 0x10) ||
				((*(byte *)definition & 1) && ((*(dword *)((byte *)trigger + 4)) & 8)))
				*held = false;
		}
	}
	weapon->previous_trigger_pull = weapon->trigger_pull;
	weapon->trigger_pull = 0;
}

point3f *object_get_world_position(long object_index, point3f *result);
bool location_point_is_submerged(s_location const *location, point3f const *point, short *zone_index);
real unit_get_boost_fraction(long object_index);

/* single bits of a unit (body_depleted) or a weapon (the others) */
struct s_weapon_status_bits
{
	byte unknown000[0x10a];
	word : 2;
	word body_depleted : 1;
	word : 13;
	byte unknown10c[0x16c - 0x10c];
	word : 1;
	word is_overheated : 1;
	word : 14;
	word : 6;
	word is_zoomed : 1;
	word : 9;
};

// Checks heat, damage, recovery, boosting and ammunition before accepting a fire request. Unless
// ignore_magazine_state is set, a busy magazine blocks firing except with reload style 1, which moves
// it to the wait for chambering even if the final underwater check rejects the shot.
// @retail 0x102540
bool weapon_barrel_can_fire(long weapon_index, short barrel_index, bool ignore_magazine_state)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	volatile bool result = false;
	if (barrel_index >= 0 && barrel_index < definition->barrel_count)
	{
		s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
		s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
		long unit_index = NONE;
		if (weapon->item_flags & 1)
			unit_index = weapon->unit_index;
		if (TEST_FIELD_BIT(definition->stops_at_full_heat) && weapon->heat >= 1.0f && barrel->has_dry_fired && !weapon_has_infinite_ammunition(weapon_index))
			goto done;
		if (TEST_FIELD_BIT(definition->blocks_on_parent_death) && weapon->parent_index != NONE &&
			TEST_FIELD_BIT(((s_weapon_status_bits *)WEAPON_GET(weapon->parent_index))->body_depleted))
			goto done;
		word flags = *(word *)((byte *)barrel + 4);
		if ((flags & 4) || barrel->state == 2)
			goto done;
		if (TEST_FIELD_BIT(definition->blocks_fire_while_boosting) && unit_index != NONE &&
			((1 << g_object_headers->data[(unit_index & 0xffff) * 12 + 3]) & 2) && unit_get_boost_fraction(unit_index) > 0.0f)
			goto done;
		if (TEST_FIELD_BIT(((s_weapon_status_bits *)weapon)->is_overheated))
			goto done;
		if (definition->trigger_count == 1 && definition->barrel_count == 2 && definition->triggers[0].behavior == 5 &&
			weapon->barrels[barrel_index == 0].state == 2)
			goto done;
		short magazine_index = barrel_definition->magazine_index;
		if (magazine_index != NONE)
		{
			s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
			if (magazine->rounds_loaded < barrel_definition->rounds_minimum && !TEST_FIELD_BIT(barrel_definition->allows_partial_shots) &&
				(definition->reload_style == 1 || (flags & 0x40)))
				goto done;
			if (magazine->rounds_loaded < barrel_definition->rounds_per_shot && (flags & 0x40))
				goto done;
			if (magazine->state && !ignore_magazine_state)
			{
				if (definition->reload_style != 1)
					goto done;
				weapon_notify_player_view(weapon_index, 0);
				weapon_magazine_enter_reload_phase(5, weapon_index, magazine_index);
			}
		}
		point3f point;
		result = true;
		if (location_point_is_submerged((s_location *)((byte *)weapon + 0x28), object_get_world_position(weapon_index, &point), NULL))
			result = false;
	done:;
	}
	return result;
}

#include <string.h>

/* the state of a weapon as weapon_get_status reports it for display */
struct s_weapon_status_magazine
{
	bool active;
	bool idle;
	short loaded;
	short loaded_maximum;
	short unloaded;
	short total_maximum;
};

struct s_weapon_status
{
	real value;
	real heat;
	bool is_overheated;
	bool is_trigger_pressed;
	byte unknown0a[2];
	real fraction;
	bool charging;
	bool target_available;
	bool target_charging;
	bool target_ready;
	real target_fraction;
	point3f target_position;
	short magazine_count;
	s_weapon_status_magazine magazines[2];
};

struct s_weapon_target_marker
{
	long name;
	byte unknown04[0x1c - 4];
};

struct s_weapon_target_model
{
	byte unknown00[0x68];
	long marker_count;
	s_weapon_target_marker *markers;
};

bool weapon_get_recent_target(long object_index, long *out_index, byte *out_entry);

// Fills in the weapon status for display: heat, rounds of each magazine, charge and target lock.
// @retail 0x100520
void weapon_get_status(long weapon_index, s_weapon_status *status)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	memset(status, 0, sizeof(*status));
	status->value = *(real *)((byte *)weapon + 0x180);
	status->heat = weapon->heat;
	status->fraction = (real)*((byte *)weapon + 0x175) * (1.0f / 255.0f);
	status->is_overheated = (bool)((*((byte *)weapon + 0x16c) >> 1) & 1);
	status->is_trigger_pressed = (bool)((((byte)weapon->input_commands) >> 1) & 1);
	status->magazine_count = (short)definition->magazine_count;
	for (short i = 0; i < definition->magazine_count; i++)
	{
		s_weapon_magazine *current_magazine = &weapon->magazines[i];
		s_weapon_magazine_definition *magazine = &definition->magazines[i];
		bool active = false;
		long state = WEAPON_GET(weapon_index)->magazines[i].state;
		if (state > 0 && state <= 6)
			active = true;
		status->magazines[i].active = active;
		status->magazines[i].idle = current_magazine->state == 0;
		status->magazines[i].loaded = WEAPON_GET(weapon_index)->magazines[i].rounds_loaded;
		status->magazines[i].loaded_maximum = magazine->rounds_loaded_maximum;
		status->magazines[i].unloaded = (short)weapon_get_reserve_rounds(i, weapon_index, false);
		status->magazines[i].total_maximum = magazine->rounds_total_maximum;
	}
	if (definition->trigger_count > 0 && definition->triggers[0].behavior == 5 && weapon->magazines[0].rounds_loaded > 0)
	{
		byte state = weapon->triggers[0].state;
		if (!state)
		{
			long index;
			byte entry;
			if (weapon_get_recent_target(weapon_index, &index, &entry))
				status->target_available = true;
		}
		else if (state == 5 || state == 6)
		{
			long index = weapon->target_object_index;
			if (index != NONE)
			{
				s_weapon *object = (s_weapon *)object_try_get(index, NONE);
				if (object && weapon->target_marker_index != NONE)
				{
					long model_index = WEAPON_DEFINITION(object)->model_index;
					if (model_index != NONE)
					{
						s_weapon_target_model *model = (s_weapon_target_model *)g_tag_instances[model_index & 0xffff].bytes;
						char entry = weapon->target_marker_index;
						if (entry >= 0 && entry < model->marker_count)
						{
							s_object_marker marker;
							long name = model->markers[entry].name;
							if (object_find_markers(index, name, &marker, 1, false) == 1)
								status->target_position = marker.matrix.position;
						}
					}
				}
			}
			if (weapon->triggers[0].state == 5)
			{
				real duration = g_game_time_globals->ticks_per_second * 0.5f;
				long ticks = real_to_long(duration);
				status->target_charging = true;
				status->target_fraction = 1.0f - (real)weapon->triggers[0].timer / ticks;
			}
			else
				status->target_ready = true;
		}
	}
	weapon = WEAPON_GET(weapon_index);
	definition = WEAPON_DEFINITION(weapon);
	if (definition->trigger_count > 0)
	{
		s_weapon_trigger_definition *trigger = definition->triggers;
		if (weapon->triggers[0].state == 2 && trigger->behavior == 2 && *(short *)((byte *)trigger + 0x18) == 1)
			status->charging = true;
	}
}

extern bool g_campaign_modifiers_active[16];
void __stdcall object_set_physics_at_rest(long object_index, bool disable);

/* the fields of a scenario's weapon that weapon_place_from_scenario reads */
struct s_scenario_weapon_view
{
	byte unknown00[0x4c];
	short rounds_total;
	short rounds_loaded;
	struct
	{
		dword at_rest : 1;
		dword unknown1 : 1;
		dword accelerates : 1;
		dword unknown3 : 29;
	} flags;
};

// Sets the first magazine's rounds, halving both counts in campaign when g_campaign_modifiers_active[4]
// is set. Applies the placement flags and raises weapons that do not start at rest by 0.05.
// @retail 0xfda00
long __stdcall weapon_place_from_scenario(long weapon_index, s_scenario_weapon_view *placement)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	if (definition->magazine_count > 0)
	{
		short loaded = placement->rounds_loaded;
		short total = placement->rounds_total;
		if (g_current_game_options->state == 1 && g_campaign_modifiers_active[4])
		{
			loaded /= 2;
			total /= 2;
		}
		weapon_magazine_set_rounds(weapon_index, loaded, 0, total);
	}
	object_set_physics_at_rest(weapon_index, TEST_FIELD_BIT(placement->flags.at_rest));
	dword *flags = (dword *)((byte *)weapon + 4);
	*flags |= 0x8000;
	if (!TEST_FIELD_BIT(placement->flags.accelerates))
		((s_weapon_item_flags_view *)weapon)->ignores_impulses = true;
	else
		((s_weapon_item_flags_view *)weapon)->ignores_impulses = false;
	if (!TEST_FIELD_BIT(placement->flags.at_rest))
		*(real *)((byte *)weapon + 0x6c) += 0.05f;
	return weapon_index;
}

// Starts idle without a target. Fills each magazine before its reserve, clears effect indices and
// starts the barrel timers at 127.
// @retail 0xfdad0
bool __stdcall weapon_initialize(long weapon_index, void *placement, bool *flag)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
    weapon->state = 0;
    weapon->target_object_index = NONE;
    *(long *)((byte *)weapon + 0x244) = NONE;
    *(real *)((byte *)weapon + 0x190) = 0.0f;
    *(real *)((byte *)weapon + 0x18c) = 0.0f;
    weapon_change_state_and_animation(weapon_index, 0, true);
    weapon->target_object_index = NONE;
    weapon->target_marker_index = NONE;
    weapon->last_target_time = 0;
    weapon->pull_direction = 0;
    weapon->trigger_hold_ticks = 0;
    weapon->pull_baseline = 0;
    weapon->previous_trigger_pull = 0;
    short magazine_index;
    short i;
    for (magazine_index = 0; magazine_index < definition->magazine_count; magazine_index++)
    {
        s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
        s_weapon_magazine_definition *magazine_definition = &definition->magazines[magazine_index];
        magazine->rounds_loaded = *(short *)((byte *)magazine_definition + 6) > magazine_definition->rounds_loaded_maximum ? magazine_definition->rounds_loaded_maximum : *(short *)((byte *)magazine_definition + 6);
        long remaining = *(short *)((byte *)magazine_definition + 6) - magazine->rounds_loaded;
        magazine->rounds_unloaded = remaining > magazine_definition->rounds_total_maximum ? magazine_definition->rounds_total_maximum : remaining;
    }
    for (i = 0; i < definition->trigger_count; i++)
        weapon->triggers[i].effect_index = NONE;
    for (i = 0; i < definition->barrel_count; i++)
    {
        s_weapon_barrel *barrel = &weapon->barrels[i];
        barrel->timer = 0x7f;
        *(long *)((byte *)barrel + 0x30) = NONE;
    }
    *(short *)((byte *)weapon + 0x17e) = NONE;
    weapon_animation_clear(weapon_index);
    return true;
}

// Asks the unit holding the weapon in either hand to reload one of its magazines. The requests are 0 and 1
// for the magazines of the first hand, and 10 and 11 for those of the second.
// @retail 0xfdc70
bool __stdcall weapon_request_unit_reload(long weapon_index, short magazine_index)
{
    long unit_index = NONE;
    s_record_pool *objects = g_object_headers;
    byte *volatile *headers = &objects->data;
    s_weapon *weapon = WEAPON_GET(weapon_index);
    if (TEST_FIELD_BIT(weapon->in_inventory))
        unit_index = weapon->unit_index;
    bool result = false;
    if (unit_index != NONE)
    {
        s_weapon_unit *unit = ((s_weapon_unit_header *)*headers)[unit_index & 0xffff].unit;
        short current_slot = unit->current_weapon_slot;
        long current_weapon = NONE;
        if (current_slot != NONE)
            current_weapon = unit->weapon_indices[current_slot];
        bool current = weapon_index == current_weapon;
        unit = ((s_weapon_unit_header *)*headers)[unit_index & 0xffff].unit;
        short other_slot = unit->other_weapon_slot;
        long other_weapon = NONE;
        if (other_slot != NONE)
            other_weapon = unit->weapon_indices[other_slot];
        if (current || weapon_index == other_weapon)
        {
            if (magazine_index == 0)
                result = unit_request_by_type(unit_index, current ? 0 : 10);
            if (magazine_index == 1)
                result = unit_request_by_type(unit_index, current ? 1 : 11);
        }
    }
    return result;
}

/* the input_commands of a weapon as bits */
struct s_weapon_control_bits
{
    word flag0 : 1;
    word is_primary_pressed : 1;
    word is_secondary_pressed : 1;
    word flag3 : 1;
    word flag4 : 1;
    word blocks_trigger_input : 1;
    word : 10;
};

// Advances a magazine by one tick: recharge, timers and the stages of reloading and chambering.
// @retail 0xfdd50
bool __stdcall weapon_magazine_update(long weapon_index, long magazine_index)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
    s_weapon_magazine_definition *definition = &WEAPON_DEFINITION(weapon)->magazines[magazine_index];
    bool result = false;
    if (*(short *)((byte *)definition + 4) > 0 && magazine->rounds_loaded < definition->rounds_loaded_maximum)
    {
        long recharge_divisor = g_game_time_globals->ticks_per_second;
        long rounds = *(short *)((byte *)definition + 4) / recharge_divisor;
        long remainder = *(short *)((byte *)definition + 4) % recharge_divisor;
        magazine->rounds_loaded += (short)rounds;
        magazine->rounds_fraction += (short)remainder;
        if (magazine->rounds_fraction >= g_game_time_globals->ticks_per_second)
        {
            magazine->rounds_loaded++;
            magazine->rounds_fraction -= g_game_time_globals->ticks_per_second;
        }
        if (magazine->rounds_loaded > definition->rounds_loaded_maximum)
            magazine->rounds_loaded = definition->rounds_loaded_maximum;
        simulation_weapon_mark_ammunition_changed(weapon_index);
        result = true;
    }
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
    if (magazine->state != 0)
        result = true;
    switch (magazine->state)
    {
    case 1:
    case 2:
    case 3:
        if (magazine->remaining_load_ticks > magazine->ticks)
            magazine->remaining_load_ticks = magazine->ticks;
        if (magazine->remaining_load_ticks == 0)
            weapon_magazine_load_rounds(weapon_index, (short)magazine_index);
        if (magazine->ticks == 0)
        {
            long reserve = weapon_get_reserve_rounds(magazine_index, weapon_index, false);
            if (magazine->state == 1)
                weapon_magazine_enter_reload_phase(0, weapon_index, (short)magazine_index);
            else
                weapon_magazine_enter_reload_phase(4, weapon_index, (short)magazine_index);
            bool first = TEST_FIELD_BIT(((s_weapon_control_bits const *)&weapon->input_commands)->is_primary_pressed) && weapon_barrel_can_fire(weapon_index, 0, true);
            bool second = TEST_FIELD_BIT(((s_weapon_control_bits const *)&weapon->input_commands)->is_secondary_pressed) && weapon_barrel_can_fire(weapon_index, 1, true);
            if (!(reserve > 0 && magazine->rounds_loaded < definition->rounds_loaded_maximum &&
                !(definition->flags & 1) && !first && !second && weapon_request_unit_reload(weapon_index, (short)magazine_index)))
                weapon_magazine_end_reload(weapon_index, (short)magazine_index, first | second);
        }
        break;
    case 4:
        break;
    case 5:
        weapon_magazine_begin_chambering(weapon_index, (short)magazine_index);
        break;
    case 6:
        if (magazine->ticks == 0)
            weapon_magazine_enter_reload_phase(0, weapon_index, (short)magazine_index);
        break;
    default:
        break;
    }
    return result;
}

struct s_object_list;
extern s_object_list *g_object_globals;
real weapon_trigger_get_charge_fraction(long object_index, short slot_index);
bool item_is_held_in_hand(long item_index);
bool game_engine_is_assault_bomb(long object_index);
real assault_bomb_get_arming_progress(long object_index);
bool __stdcall weapon_tick(long weapon_index);

// Gets a value of the weapon by its name, a string id, held between 0 and 1. active tells whether it is above
// zero. The result is false for a name the weapon does not know.
// @retail 0xff5f0
bool __stdcall weapon_get_function_value(long weapon_index, long name, real *value, bool *active)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	real result = 0.0f;
	long index;
	switch (name)
	{
	case 0x1d0007ba:
		/* the same value as 0x0c000569, but 0 while weapon_output_disabled of s_object_globals_view is set */
		if (((byte *)g_object_globals)[0x82])
			result = 0.0f;
		else
			return weapon_get_function_value(weapon_index, 0x0c000569, value, active);
		break;
	case 0x0c000569:
	{
		long i;
		for (i = 0; i < definition->barrel_count; i++)
			result = result > *(real *)((byte *)&weapon->barrels[i] + 0x18) ? result : *(real *)((byte *)&weapon->barrels[i] + 0x18);
		for (i = 0; i < definition->trigger_count; i++)
		{
			s_weapon_trigger_definition *trigger_entry = &definition->triggers[i];
			if (trigger_entry->charge_build_time > 0.0f)
			{
				real candidate = weapon_trigger_get_charge_fraction(weapon_index, (short)i) * *(real *)((byte *)trigger_entry + 0x28);
				result = result > candidate ? result : candidate;
			}
			if (weapon->triggers[i].state == 2)
			{
				real candidate = *(real *)((byte *)trigger_entry + 0x28) +
					(1.0f - *(real *)((byte *)trigger_entry + 0x28)) * *(real *)((byte *)weapon + 0x188);
				result = result > candidate ? result : candidate;
			}
		}
		real candidate = *(real *)((byte *)weapon + 0x180) * *(real *)((byte *)definition + 0x164);
		if (!(result > candidate)) result = candidate;
		break;
	}
	case 0x03000577: result = weapon->heat; break;
	case 0x04000567: result = *(real *)((byte *)weapon + 0x180); break;
	case 0x05000024:
		if (item_is_held_in_hand(weapon_index))
			result = 1.0f;
		break;
	case 0x05000081: result = *(real *)((byte *)weapon + 0x18c); break;
	case 0x09000568:
		if (!item_is_held_in_hand(weapon_index) || ((bool)(((dword)*(word *)((byte *)weapon + 0x16c) >> 5) & 1)))
		{
			if (weapon->heat < 1.0f)
				result = 1.0f;
		}
		break;
	case 0x0a000066:
		if (((bool)(((dword)*(word *)((byte *)weapon + 0x16c) >> 1) & 1)) && *(real *)((byte *)definition + 0x150) != 1.0f)
			result = (*(real *)((byte *)weapon + 0x180) - *(real *)((byte *)definition + 0x150)) /
				(1.0f - *(real *)((byte *)definition + 0x150));
		break;
	case 0x0b0005a9: result = (real)((byte *)weapon)[0x175] * (1.0f / 255.0f); break;
	case 0x0d0006e7:
	case 0x0e0006e6:
	case 0x0f0006e5:
		result = 0.0f; /* Both cases repeat the assignment to match the original's code. */
		if (g_current_game_options->state == 2 && *(short *)((byte *)weapon + 0x17e) != NONE && game_engine_is_assault_bomb(weapon_index))
		{
			real progress = assault_bomb_get_arming_progress(weapon_index);
			if (name == 0x0f0006e5)
			{
				if (progress == 0.0f)
					result = 1.0f;
			}
			else if (name == 0x0e0006e6)
			{
				if (progress > 0.0f && progress < 1.0f)
					result = 1.0f;
			}
			else if (name == 0x0d0006e7)
			{
				if (progress == 1.0f)
					result = 1.0f;
			}
		}
		break;
	case 0x120006e4:
		result = 0.0f;
		if (g_current_game_options->state == 2 && *(short *)((byte *)weapon + 0x17e) != NONE && game_engine_is_assault_bomb(weapon_index))
			result = assault_bomb_get_arming_progress(weapon_index);
		break;
	case 0x0e000572:
	case 0x10000573:
		index = name == 0x0e000572 ? 0 : 1;
		if (index < definition->barrel_count)
		{
			result = *(real *)((byte *)&weapon->barrels[index] + 0x10);
			if ((long)(g_game_time_globals->game_time - *(long *)((byte *)weapon + 0x248)) > 1)
				result = 0.0f;
		}
		break;
	case 0x0f000574:
	case 0x11000575:
		index = name == 0x0f000574 ? 0 : 1;
		if (index < definition->trigger_count)
			result = weapon_trigger_get_charge_fraction(weapon_index, (short)index);
		break;
	case 0x1200056a:
	case 0x1400056d:
		index = name == 0x1200056a ? 0 : 1;
		if (index < definition->magazine_count)
		{
			s_weapon_magazine_definition *magazine_definition = &definition->magazines[index];
			if (magazine_definition->rounds_loaded_maximum != 0)
				result = (real)weapon->magazines[index].rounds_loaded / (real)magazine_definition->rounds_loaded_maximum;
		}
		break;
	case 0x14000570:
	case 0x16000571:
		index = name == 0x14000570 ? 0 : 1;
		if (index < definition->barrel_count)
			result = *(real *)((byte *)&weapon->barrels[index] + 0x10);
		break;
	case 0x1500056e:
	case 0x1700056f:
		index = name == 0x1500056e ? 0 : 1;
		if (index < definition->barrel_count)
			result = weapon->barrels[index].shot_pulse;
		break;
	case 0x14000578:
		if (TEST_FIELD_BIT(((s_weapon_control_bits const *)&weapon->input_commands)->is_primary_pressed))
			result = 1.0f;
		break;
	case 0x16000579:
		if (TEST_FIELD_BIT(((s_weapon_control_bits const *)&weapon->input_commands)->is_secondary_pressed))
			result = 1.0f;
		break;
	case 0x1700056b:
		if (definition->magazine_count > 0)
			result = (real)(weapon->magazines[0].rounds_loaded % 10) * 0.1f;
		break;
	case 0x1700056c:
		if (definition->magazine_count > 0)
			result = (real)((weapon->magazines[0].rounds_loaded / 10) % 10) * 0.1f;
		break;
	default:
		return false;
	}
	if (result < 0.0f)
		result = 0.0f;
	else if (result > 1.0f)
		result = 1.0f;
	*value = result;
	*active = result > 0.0f;
	return true;
}

/* The definition of the object type "weapon": its name and sizes, its functions for the events of an object,
   and the types it is made up of, which are object, item and weapon. */
struct s_weapon_type_definition_view
{
	char const *name;
	dword group_tag;
	short datum_size;
	short unknown0a;
	short unknown0c;
	short scenario_size;
	void *unknown10[7];
	bool (__stdcall *create)(long, void *, bool *);
	long (__stdcall *place)(long, s_scenario_weapon_view *);
	void *unknown34[3];
	bool (__stdcall *update)(long);
	void *unknown44[2];
	bool (__stdcall *export_value)(long, long, real *, bool *);
	void *unknown50[13];
	void *types[3];
	byte unknown90[0xc8 - 0x90];
};

struct s_object_base_type_definition;
extern s_object_base_type_definition g_object_type_base;
struct s_item_type_definition;
extern s_item_type_definition g_object_type_item;
extern s_weapon_type_definition_view g_object_type_weapon;

s_weapon_type_definition_view g_object_type_weapon =
{
	"weapon", 'weap', 0x25c, 0x90, 0x98, 0x54,
	{ NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	weapon_initialize, weapon_place_from_scenario,
	{ NULL, NULL, NULL }, weapon_tick, { NULL, NULL }, weapon_get_function_value,
	{ NULL },
	{ &g_object_type_base, &g_object_type_item, &g_object_type_weapon }
};

// Returns true if the barrel needs a reload and has reserve rounds and room, even if the unit never
// accepts a request. If it needs a reload but lacks rounds or room, all triggers return to idle and
// firing barrels start recovery.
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
        if ((magazine->rounds_loaded < barrel_definition->rounds_minimum && !TEST_FIELD_BIT(barrel_definition->allows_partial_shots)) ||
            magazine->rounds_loaded < barrel_definition->rounds_per_shot || magazine->rounds_loaded == 0)
        {
            long magazine_index = barrel_definition->magazine_index;
            if (weapon_get_reserve_rounds(magazine_index, weapon_index, false) > 0 &&
                magazine->rounds_loaded < magazine_definition->rounds_loaded_maximum)
            {
                if (!TEST_FIELD_BIT(((s_weapon_control_bits const *)&weapon->input_commands)->blocks_trigger_input) && weapon->parent_index != NONE)
                    weapon_request_unit_reload(weapon_index, barrel_definition->magazine_index);
                result = true;
            }
            else
            {
                for (long i = 0; i < definition->trigger_count; ++i)
                {
                    s_weapon *current = WEAPON_GET(weapon_index);
                    current->triggers[(short)i].state = 0;
                    current->triggers[(short)i].timer = 0;
                }
                for (long i = 0; i < definition->barrel_count; ++i)
                    if (weapon->barrels[i].state == 1)
                        weapon_barrel_begin_recovery(weapon_index, (short)i);
            }
        }
    }
    return result;
}

void __stdcall object_request_deletion(long object_index);

// Plays the detonation effect of the weapon and deletes it, except on a network client.
// @retail 0x104030
void weapon_explode_and_delete(long weapon_index)
{
    if (g_current_game_options->mode != 4)
    {
        s_weapon *weapon = WEAPON_GET(weapon_index);
        s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
        weapon_play_effect(weapon_index, *(long *)((byte *)definition + 0x180), NONE, 0.0f, 0.0f);
        object_request_deletion(weapon_index);
    }
}

// Acts when a charge was held too long: destroys the weapon or fires the shot, by the definition.
// @retail 0x102f10
void weapon_trigger_charge_expired(long weapon_index, short trigger_index)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    s_weapon_trigger_definition *trigger = &WEAPON_DEFINITION(weapon)->triggers[trigger_index];
    switch (*(short *)((byte *)trigger + 0x24))
    {
    case 1: weapon_explode_and_delete(weapon_index); break;
    case 2: weapon_trigger_fire_charged_shot(weapon_index, trigger_index); break;
    }
}

void object_wake_with_parents(long object_index);
void simulation_entity_mark_changed(long index, dword mask);
long sound_play_nonspatial(real scale, long sound_index);
void simulation_event_send_pickup_ammunition(long player_index, long first_definition, long second_definition, long count);

/* the rounds a magazine gets from an object of another definition */
struct s_ammo_conversion_entry
{
    short count;
    byte unknown02[6];
    long definition_index;
};

// Fills reserves from a matching weapon or a conversion entry. Network clients take nothing and return
// false. For matching weapons the last magazine with room determines success. Only magazines that
// supplied rounds count when checking whether the source still has ammunition.
// @retail 0xffc60
bool __stdcall weapon_take_ammunition_from_object(long weapon_index, long other_index, long player_index, long event_index, short *rounds)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
    s_weapon *other = WEAPON_GET(other_index);
    s_weapon_definition *other_definition = WEAPON_DEFINITION(other);
    bool other_has_rounds = false;
    bool acquired = false;
    *rounds = 0;
    for (short i = 0; i < definition->magazine_count; ++i)
    {
        s_weapon_magazine *magazine = &weapon->magazines[i];
        s_weapon_magazine_definition *magazine_definition = &definition->magazines[i];
        short available = magazine_definition->rounds_total_maximum - magazine->rounds_unloaded;
        if (available > 0)
        {
            s_weapon_magazine *source = NULL;
            short transfer = 0;
            if (weapon->definition_index == other->definition_index)
            {
                source = &other->magazines[i];
                transfer = (short)MIN(source->rounds_unloaded + source->rounds_loaded, available);
                acquired = transfer > 0;
            }
            else
            {
                for (short j = 0; j < magazine_definition->conversion_count; ++j)
                {
                    s_ammo_conversion_entry *conversion = &magazine_definition->conversions[j];
                    if (conversion->definition_index == other->definition_index)
                    {
                        transfer = MIN(conversion->count, available);
                        acquired = true;
                        break;
                    }
                }
            }
            if (transfer > 0 && g_current_game_options->mode != 4)
            {
                if (source)
                {
                    short unloaded = MIN(source->rounds_unloaded, transfer);
                    long loaded = transfer - unloaded;
                    loaded = MIN(source->rounds_loaded, loaded);
                    source->rounds_unloaded -= unloaded;
                    source->rounds_loaded -= (short)loaded;
                    if (source->rounds_unloaded > 0 || source->rounds_loaded > 0)
                        other_has_rounds = true;
                }
                magazine->rounds_unloaded += transfer;
                *rounds += transfer;
            }
        }
    }
    if (acquired)
    {
        object_wake_with_parents(weapon_index);
        object_wake_with_parents(other_index);
        if (g_current_game_options->mode == 4)
        {
            acquired = false;
        }
        else
        {
            bool retained = ((bool)((((dword)1 << other_definition->object_type) >> 2) & 1)) ? weapon_can_dual_wield(other_index) : false;
            /* Dual-wieldable weapons survive pickup even when the source appears empty. */
            if (!other_has_rounds && !retained) object_request_deletion(other_index);
            if (event_index != NONE)
            {
                if ((1 << other_definition->object_type) & 4)
                {
                    if (*(long *)((byte *)definition + 0x268) != NONE)
                        sound_play_nonspatial(1.0f, *(long *)((byte *)definition + 0x268));
                }
                else
                {
                    byte *other_tag = (byte *)WEAPON_DEFINITION(other);
                    if (*(long *)(other_tag + 0x138) != NONE) sound_play_nonspatial(1.0f, *(long *)(other_tag + 0x138));
                }
            }
            simulation_event_send_pickup_ammunition(player_index, other->definition_index, weapon->definition_index, *rounds);
            simulation_weapon_mark_ammunition_changed(weapon_index);
            if ((1 << other_definition->object_type) & 4)
            {
                byte *other_object = (byte *)WEAPON_GET(other_index);
                if (*(long *)(other_object + 0xd4) != NONE) simulation_entity_mark_changed(*(long *)(other_object + 0xd4), 0x2000);
            }
        }
    }
    return acquired;
}

long weapon_find_operating_unit(long object_index);
void player_marker_set_activity(long player_index, char state);
void unit_camouflage_weaken(long unit_index, real amount, real limit);
void unit_report_weapon_noise(long unit_index, long value, long priority);
long unit_get_last_gunner(long unit_index);
void unit_apply_weapon_recoil_damage(long unit_index, long definition_index);
real curve_evaluate_transition(real value, short curve);
void __stdcall player_control_apply_look_delta(long player_index, real yaw_delta, real pitch_delta);
void effect_new_on_object_node(s_effect_owner const *owner, real scale_a, long tag_index, long object_index,
    short node_index, short marker_count, s_effect_marker *markers, real scale_b,
    point3f const *origin, vector3f const *direction, bool flag);

#define WEAPON_REAL_AT(base, offset) (*(real *)((byte *)(base) + (offset)))
#define WEAPON_SHORT_AT(base, offset) (*(short *)((byte *)(base) + (offset)))
#define WEAPON_LONG_AT(base, offset) (*(long *)((byte *)(base) + (offset)))
#define WEAPON_BYTE_AT(base, offset) (*((byte *)(base) + (offset)))
/* one bit of a long, written this way to match the original's code */
#define WEAPON_BIT_AT(base, offset, bit) ((bool)(((dword)WEAPON_LONG_AT(base, offset) >> (bit)) & 1))

#define WEAPON_WORD_AT_102FB0(base, offset) (*(word *)((byte *)(base) + (offset)))

long unit_get_player_index(long unit_index);

// Accounts for one or more shots, applies heat and recoil and queues successful shots for
// weapon_barrel_create_projectiles. A rejected attempt can still play a dry fire effect.
// barrel_offset and the object pool copy are written this way to match the original's code.
// @retail 0x102fb0
void __stdcall weapon_barrel_take_shot(long weapon_index, short barrel_index)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    long barrel_offset = barrel_index * (long)sizeof(s_weapon_barrel);
    s_weapon_barrel *barrel = (s_weapon_barrel *)((byte *)weapon->barrels + barrel_offset);
    s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
    s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
    long unit_index = weapon_get_owner_unit_index(weapon_index);
    long unit_tag_index = NONE, tag_index = NONE;
    real scale_a = 0.0f, scale_b = 0.0f;
    bool fired = false, failure = false;
    long rounds = barrel_definition->rounds_minimum;
    long burst = 0;
    object_wake_with_parents(weapon_index);
    if (WEAPON_REAL_AT(barrel, 0x24) >= 1.0f)
    {
        burst = (long)floor(WEAPON_REAL_AT(barrel, 0x24));
        rounds *= burst + 1;
    }
    if (barrel_definition->magazine_index != NONE)
    {
        s_weapon_magazine_definition *magazine_definition = &definition->magazines[barrel_definition->magazine_index];
        s_weapon_magazine *magazine = &weapon->magazines[barrel_definition->magazine_index];
        if (magazine->rounds_loaded < rounds && magazine->rounds_loaded >= barrel_definition->rounds_minimum)
        {
            burst = 0;
            rounds = barrel_definition->rounds_minimum;
        }
        if ((magazine->rounds_loaded >= rounds || TEST_FIELD_BIT(barrel_definition->allows_partial_shots)) &&
            (!TEST_FIELD_BIT(definition->stops_at_full_heat) || !(weapon->heat >= 1.0f) ||
                weapon_has_infinite_ammunition(weapon_index)) && magazine->rounds_loaded >= barrel_definition->rounds_per_shot &&
            (!TEST_FIELD_BIT(definition->blocks_fire_while_boosting) || unit_index == NONE ||
                !(((1 << ((byte *)g_object_headers->data)[(unit_index & 0xffff) * 12 + 3]) & 2)) ||
                !(unit_get_boost_fraction(unit_index) > 0.0f)) && !barrel->is_disabled)
        {
            if (TEST_FIELD_BIT(((s_weapon_item_flags_view *)weapon)->is_held_by_player)) magazine->rounds_loaded -= (short)rounds;
            if (magazine->rounds_loaded <= 0)
                magazine->rounds_loaded = 0;
            else if (magazine_definition->flags & 2)
                weapon_magazine_enter_reload_phase(5, weapon_index, barrel_definition->magazine_index);
            fired = true;
        }
    }
    else if (!TEST_FIELD_BIT(definition->stops_at_full_heat) || !(weapon->heat >= 1.0f))
    {
        fired = true;
    }
    if (fired)
        simulation_weapon_mark_ammunition_changed(weapon_index);

    if (barrel_definition->firing_effect_count > 0)
    {
        /* Each effect lasts for a fixed or random number of attempts. All entries are selected
           before the set of used effects is cleared. */
        if (WEAPON_SHORT_AT(barrel, 0xc) <= 0)
        {
            short original = WEAPON_SHORT_AT(barrel, 0xa);
            short effect_index = original;
            if (TEST_FIELD_BIT(barrel_definition->randomizes_firing_effects))
                effect_index = (short)((long)_random(&g_random_seeds->deterministic_seed, NULL, 0) % barrel_definition->firing_effect_count);
            do
            {
                if (WEAPON_WORD_AT_102FB0(barrel, 8) == ((1 << barrel_definition->firing_effect_count) - 1))
                    WEAPON_WORD_AT_102FB0(barrel, 8) = 0;
                do
                {
                    ++effect_index;
                    if (effect_index >= barrel_definition->firing_effect_count) effect_index = 0;
                } while (WEAPON_WORD_AT_102FB0(barrel, 8) & (1 << effect_index));
                byte *entry = (byte *)barrel_definition->firing_effects + effect_index * 0x34;
                WEAPON_SHORT_AT(barrel, 0xa) = effect_index;
                WEAPON_WORD_AT_102FB0(barrel, 8) |= (word)(1 << effect_index);
                short lower = WEAPON_SHORT_AT(entry, 0), upper = WEAPON_SHORT_AT(entry, 2);
                if (lower == upper)
                    WEAPON_SHORT_AT(barrel, 0xc) = lower;
                else
                    WEAPON_SHORT_AT(barrel, 0xc) = (short)(lower + ((_random(&g_random_seeds->deterministic_seed, NULL, 0) * (upper - lower)) >> 16));
            } while (WEAPON_SHORT_AT(barrel, 0xc) <= 0 && effect_index != original);
        }
        --WEAPON_SHORT_AT(barrel, 0xc);
        byte *entry = (byte *)((byte *)barrel_definition->firing_effects + WEAPON_SHORT_AT(barrel, 0xa) * 0x34);
        /* A failure from heat prevents projectile creation without refunding any rounds spent. */
        if (WEAPON_REAL_AT(definition, 0x25c) > 0.0f && WEAPON_REAL_AT(definition, 0x25c) < 1.0f && weapon->heat > WEAPON_REAL_AT(definition, 0x25c))
        {
            real chance = (weapon->heat - WEAPON_REAL_AT(definition, 0x25c)) * WEAPON_REAL_AT(definition, 0x260) / (1.0f - WEAPON_REAL_AT(definition, 0x25c));
            if (chance > random_next_real(&g_random_seeds->deterministic_seed, NULL, 0))
                failure = true;
        }
        short mode;
        if (!fired) {
            mode = 2;
            barrel->has_dry_fired = true;
            barrel->has_unreported_dry_fire = true;
            scale_b = 1.0f;
            scale_a = 0.0f;
        } else {
            scale_b = WEAPON_REAL_AT(barrel, 0x10);
            if (failure) {
                mode = 1;
                scale_a = 0.0f;
            } else {
                mode = 0;
                if (WEAPON_REAL_AT(definition, 0x154) == 0.0f)
                    scale_a = 0.0f;
                else
                    scale_a = WEAPON_REAL_AT(weapon, 0x180) / WEAPON_REAL_AT(definition, 0x154);
            }
        }
        tag_index = WEAPON_LONG_AT(entry, 8 + mode * 8);
        unit_tag_index = WEAPON_LONG_AT(entry, 0x20 + mode * 8);
    }

    if (fired)
    {
        if (burst) WEAPON_REAL_AT(barrel, 0x24) -= (real)burst;
        barrel->burst_shot_count += (short)(burst + 1);
        WEAPON_SHORT_AT(barrel, 0x2c) = (short)burst;
        ++WEAPON_BYTE_AT(barrel, 0x2e);
        WEAPON_LONG_AT(weapon, 0x248) = g_game_time_globals->game_time;
        weapon_notify_player_view(weapon_index, failure ? (barrel_index ? 4 : 3) : (barrel_index ? 2 : 1));
        s_weapon *updated = WEAPON_GET(weapon_index);
        s_record_pool *objects = g_object_headers;
        s_weapon_barrel_definition *updated_definition = &WEAPON_DEFINITION(updated)->barrels[barrel_index];
        if (updated_definition->shot_pulse_setting > 0.0f && !TEST_FIELD_BIT(updated_definition->pulses_on_chambering))
            ((s_weapon_barrel *)((byte *)updated->barrels + barrel_offset))->shot_pulse = 1.0f;
        if (WEAPON_REAL_AT(barrel_definition, 0xa0) > 0.0f) WEAPON_REAL_AT(barrel, 0x18) = 1.0f;
        if (g_current_game_options->state == 2)
        {
            long owner = weapon_find_operating_unit(weapon_index);
            if (owner != NONE)
            {
                s_weapon_unit *owner_unit = ((s_weapon_unit_header *)objects->data)[owner & 0xffff].unit;
                if (owner_unit->player_index != NONE) player_marker_set_activity(owner_unit->player_index, 1);
            }
        }
        if (unit_index != NONE && WEAPON_LONG_AT(((s_weapon_header *)objects->data)[unit_index & 0xffff].weapon, 0x13c) != NONE)
            unit_camouflage_weaken(unit_index, WEAPON_REAL_AT(definition, 0x27c), WEAPON_REAL_AT(definition, 0x280));
        WEAPON_REAL_AT(weapon, 0x180) += WEAPON_REAL_AT(barrel_definition, 0xa4);
        if (!TEST_FIELD_BIT(((s_weapon_item_flags_view *)weapon)->is_held_by_player) && WEAPON_REAL_AT(weapon, 0x180) > WEAPON_REAL_AT(definition, 0x154))
            WEAPON_REAL_AT(weapon, 0x180) = WEAPON_REAL_AT(definition, 0x154);
        else if (WEAPON_REAL_AT(weapon, 0x180) > 1.0f)
            WEAPON_REAL_AT(weapon, 0x180) = 1.0f;
        if (!TEST_FIELD_BIT(definition->heats_on_hit))
            weapon_add_heat(weapon_index, barrel_definition->heat_per_shot);
        weapon_change_state_and_animation(weapon_index, barrel_index ? 2 : 1, false);
        if (!failure)
        {
            barrel->has_pending_shot = true;
            weapon->status_flag0 = true;
            unit_report_weapon_noise(unit_index, WEAPON_SHORT_AT(barrel_definition, 0x36), true);
        }
        if (unit_index != NONE && unit_tag_index != NONE)
        {
            long redirected = unit_get_last_gunner(unit_index);
            long recoil_target = unit_index;
            if (redirected != NONE) recoil_target = redirected;
            unit_apply_weapon_recoil_damage(recoil_target, unit_tag_index);
        }
        if (definition->reload_style == 3 && barrel_index == 1) weapon->status_flag3 = true;
        if (unit_index != NONE)
        {
            if (unit_get_player_index(unit_index) != NONE)
            {
                long player_slot = *(short *)(g_player_records->data + (unit_get_player_index(unit_index) & 0xffff) * 0x21c + 0x28);
                if (player_slot != NONE)
                {
                    real value = curve_evaluate_transition(WEAPON_REAL_AT(barrel, 0x20), WEAPON_SHORT_AT(barrel_definition, 0xc0));
                    point2f kick = { 0.0f, WEAPON_REAL_AT(barrel_definition, 0xb0) +
                        (WEAPON_REAL_AT(barrel_definition, 0xb4) - WEAPON_REAL_AT(barrel_definition, 0xb0)) * value };
                    player_control_apply_look_delta(player_slot, kick.x, kick.y);
                }
            }
            unit_zoom_cancel(unit_index, true);
        }
    }

    if (WEAPON_REAL_AT(weapon, 0x180) > WEAPON_REAL_AT(definition, 0x158) &&
        WEAPON_REAL_AT(definition, 0x15c) > random_next_real(&g_random_seeds->deterministic_seed, NULL, 0))
        weapon_explode_and_delete(weapon_index);
    barrel->timer = 0;
    if (WEAPON_BIT_AT(barrel_definition, 0, 12))
    {
        s_object_marker markers[64];
        long marker_name = weapon_barrel_get_marker_name(weapon_index, barrel_index);
        long owner_index = weapon_get_visible_object(weapon_index);
        long count = object_find_markers(owner_index, marker_name, markers, 64, false);
        if (count >= 1)
        {
            long selected = WEAPON_BYTE_AT(barrel, 0x2e) % count;
            long visible_object_index = weapon_get_visible_object(weapon_index);
            s_effect_marker marker;
            marker.name = marker_name;
            marker.position = markers[selected].matrix.position;
            marker.forward = markers[selected].matrix.forward;
            effect_new_on_object_node(NULL, scale_b, tag_index, visible_object_index,
                markers[selected].node_index, 1, &marker, scale_a, NULL, NULL, false);
        }
    }
    else
        WEAPON_LONG_AT(barrel, 0x30) = weapon_play_effect(weapon_index, tag_index, WEAPON_LONG_AT(barrel, 0x30), scale_b, scale_a);
}

real unit_weapon_get_barrel_blend(long object_index, long child_index);
short first_person_weapon_animation_ticks(long weapon_index, long animation_name, short type);
void item_start_detonation(long item_index);
void effect_pause_or_finish(long effect_index, bool flag);
bool effect_finish(long effect_index);
bool weapon_barrel_shot_is_due(short barrel_index, long weapon_index, bool *finished, bool *blocked);
void __stdcall object_play_animation_event(long user, real frame, s_animation_frame_event const *event);
void __stdcall object_set_region_state_flag(long object_index, long region_index, long bit_index, long bit_mask);

PRIVATE __forceinline void weapon_clear_trigger(long weapon_index, short trigger_index)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    long offset = trigger_index * (long)sizeof(s_weapon_trigger);
    ((s_weapon_trigger *)(offset + (byte *)weapon->triggers))->state = 0;
    ((s_weapon_trigger *)(offset + (byte *)weapon->triggers))->timer = 0;
}

/* the object that shows the weapon: itself, or its parent if the weapon is hidden or has no model */
PRIVATE __forceinline long weapon_visible_model_owner(long weapon_index)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    s_weapon_header *header = &((s_weapon_header *)g_object_headers->data)[weapon_index & 0xffff];
    byte header_flags = header->flags;
    s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
    long result = weapon_index;
    bool hidden = (header_flags & 0x10) || (WEAPON_LONG_AT(weapon, 4) & 1);
    if (hidden || definition->model_index == NONE)
        if (weapon->parent_index != NONE) result = weapon->parent_index;
    return result;
}

PRIVATE __forceinline void weapon_trigger_barrel(long weapon_index, short barrel_index)
{
    s_weapon_barrel *barrel = &WEAPON_GET(weapon_index)->barrels[barrel_index];
    barrel->is_fire_requested = true;
}

// Updates a weapon each tick: its animations, its heat, its magazines, its triggers, which ask the barrels to
// fire, and at last the barrels. The result tells whether anything still changes, so that the weapon must
// stay awake.
// @retail 0xfdfb0
bool __stdcall weapon_tick(long weapon_index)
{
    s_weapon *weapon = weapon_get_unchecked(weapon_index);
    s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
    bool dual = weapon_is_dual_wielded(weapon_index);
    long unit_index = weapon_get_owner_unit_index(weapon_index);
    real scale = unit_weapon_get_barrel_blend(unit_index, weapon_index);
    bool blocked = false;
    long player_index = NONE;
    if (TEST_FIELD_BIT(definition->uses_dual_wield_spread)) scale = dual ? 1.0f : 0.0f;
    long owner_index = weapon_find_operating_unit(weapon_index);
    if (owner_index != NONE)
    {
        s_weapon_unit *owner = (s_weapon_unit *)WEAPON_GET(owner_index);
        if (owner->player_index != NONE)
            player_index = owner->player_index;
    }
    if (weapon->target_object_index != NONE && !object_try_get(weapon->target_object_index, NONE)) weapon->target_object_index = NONE;
    bool result = weapon_animation_update(weapon_index);
    if (WEAPON_GET(weapon_index)->animation_state_offset != NONE)
    {
        s_animation_state *state = (s_animation_state *)((byte *)weapon + weapon->animation_state_offset);
        s_animation *animation = state->channels[0].animation_channel_get_clip();
        state->update(object_play_animation_event, weapon_index, 0, NULL, NULL);
        long ch_flags = state->channels[0].status_flags;
        if (state->channels[0].triggered_events & 1) weapon_on_chambering_frame_event(weapon_index);
        else if ((ch_flags & 2) || (animation && WEAPON_SHORT_AT(animation, 0x14) == 1)) weapon_on_animation_finished(weapon_index);
        if (state->channels[0].graph_tag_index != NONE && state->channels[0].animation_id.index != NONE &&
            (state->channels[0].flags & 1) && !(state->channels[0].status_flags & 9) &&
            WEAPON_SHORT_AT(animation, 0x14) > 1) result = true;
    }
    /* the delay that weapon_begin_draw sets */
    if (!(bool)((weapon->status_flags >> 5) & 1))
    {
        --WEAPON_SHORT_AT(weapon, 0x19e);
        if (WEAPON_SHORT_AT(weapon, 0x19e) <= 0) WEAPON_BYTE_AT(weapon, 0x16c) |= 0x20;
        result = true;
    }
    if (TEST_FIELD_BIT(definition->detonates_when_loose) && weapon->parent_index == NONE &&
        WEAPON_BIT_AT(weapon, 4, 8)) item_start_detonation(weapon_index);
    if ((bool)(((word)weapon->input_commands >> 7) & 1)) weapon_play_first_firing_effect(weapon_index);
    /* the switch: the command turns the value at 0x190 to 1 or 0, and the one at 0x18c moves there in time */
    if (weapon->input_commands & 1)
    {
        if (WEAPON_REAL_AT(weapon, 0x190) == 0.0f)
        {
            weapon->status_flags &= ~0x10;
            WEAPON_REAL_AT(weapon, 0x190) = 1.0f;
        }
        else
        {
            weapon->status_flags &= ~0x10;
            WEAPON_REAL_AT(weapon, 0x190) = 0.0f;
        }
    }
    if (WEAPON_REAL_AT(weapon, 0x18c) != WEAPON_REAL_AT(weapon, 0x190))
    {
        bool increasing = WEAPON_REAL_AT(weapon, 0x190) > WEAPON_REAL_AT(weapon, 0x18c);
        if (!(bool)((weapon->status_flags >> 4) & 1))
        {
            long tag = increasing ? WEAPON_LONG_AT(definition, 0x248) : WEAPON_LONG_AT(definition, 0x250);
            if (tag != NONE) weapon_play_effect(weapon_index, tag, NONE, 0.0f, 0.0f);
            WEAPON_BYTE_AT(weapon, 0x16c) |= 0x10;
        }
        if (increasing)
        {
            WEAPON_REAL_AT(weapon, 0x18c) += WEAPON_REAL_AT(definition, 0x2d8) * g_game_time_globals->rate;
            WEAPON_REAL_AT(weapon, 0x18c) = WEAPON_REAL_AT(weapon, 0x18c) > WEAPON_REAL_AT(weapon, 0x190) ? WEAPON_REAL_AT(weapon, 0x190) : WEAPON_REAL_AT(weapon, 0x18c);
        }
        else
        {
            WEAPON_REAL_AT(weapon, 0x18c) -= WEAPON_REAL_AT(definition, 0x2dc) * g_game_time_globals->rate;
            WEAPON_REAL_AT(weapon, 0x18c) = WEAPON_REAL_AT(weapon, 0x18c) > WEAPON_REAL_AT(weapon, 0x190) ? WEAPON_REAL_AT(weapon, 0x18c) : WEAPON_REAL_AT(weapon, 0x190);
        }
        result = true;
    }
    /* overheating starts at the definition's value at 0x154 and ends below the one at 0x150 */
    if (WEAPON_REAL_AT(weapon, 0x180) > 0.0f)
    {
        if (WEAPON_REAL_AT(weapon, 0x180) >= WEAPON_REAL_AT(definition, 0x154) && !TEST_FIELD_BIT(weapon->is_overheated))
        {
            word *flags = &weapon->status_flags;
            *flags |= 2;
            long owner = weapon_get_inventory_owner(weapon_index);
            if (owner != NONE) unit_zoom_cancel(owner, false);
            if (definition->reload_style == 3 && (bool)((weapon->status_flags >> 3) & 1)) WEAPON_BYTE_AT(weapon, 0x16c) &= 0xf7;
            else weapon_notify_player_view(weapon_index, 14);
        }
        if (WEAPON_REAL_AT(weapon, 0x188) == 0.0f)
        {
            bool overheated = (bool)((weapon->status_flags >> 1) & 1);
            real rate;
            if (overheated && WEAPON_REAL_AT(definition, 0x168) > 0.0f) rate = WEAPON_REAL_AT(definition, 0x168);
            else rate = WEAPON_REAL_AT(definition, 0x160);
            real delta = g_game_time_globals->rate * rate;
            if (WEAPON_REAL_AT(definition, 0x254) > 0.0f) delta *= 1.0f - weapon->heat * WEAPON_REAL_AT(definition, 0x254);
            WEAPON_REAL_AT(weapon, 0x180) -= delta;
            if (WEAPON_REAL_AT(weapon, 0x180) < 0.0f) WEAPON_REAL_AT(weapon, 0x180) = 0.0f;
            if (overheated && !(bool)((weapon->status_flags >> 2) & 1))
            {
                short ticks = first_person_weapon_animation_ticks(weapon_index, 0x08000071, 1);
                if (ticks <= 1) ticks = 1;
                if ((WEAPON_REAL_AT(weapon, 0x180) - WEAPON_REAL_AT(definition, 0x150)) / delta <= (real)ticks)
                {
                    weapon->status_flags |= 4;
                    weapon_notify_player_view(weapon_index, 15);
                }
            }
        }
        if ((bool)((weapon->status_flags >> 1) & 1) && WEAPON_REAL_AT(definition, 0x150) > WEAPON_REAL_AT(weapon, 0x180))
            WEAPON_BYTE_AT(weapon, 0x16c) &= 0xf9;
        result = true;
    }
    /* Item flag 1 suppresses the attached effect even while the weapon is overheated. */
    long overheated_tag = WEAPON_LONG_AT(definition, 0x170);
    if (overheated_tag != NONE)
    {
        bool item_flag = TEST_FIELD_BIT(weapon->item_flag1);
        bool active = (bool)((weapon->status_flags >> 1) & 1) && !item_flag;
        long effect = WEAPON_LONG_AT(weapon, 0x244);
        bool has_effect = (effect != NONE);
        if (active != has_effect)
        {
            if (active) WEAPON_LONG_AT(weapon, 0x244) = weapon_attach_effect(weapon_index, overheated_tag);
            else
            {
                if (item_flag) effect_finish(effect);
                else effect_pause_or_finish(effect, true);
                WEAPON_LONG_AT(weapon, 0x244) = NONE;
            }
        }
    }
    WEAPON_REAL_AT(weapon, 0x188) = 0.0f;
    if (weapon->state_ticks > 0) { --weapon->state_ticks; result = true; }
    bool pressed[3], released[3];
    released[0] = (bool)(((word)weapon->input_commands >> 3) & 1);
    released[1] = (bool)(((word)weapon->input_commands >> 4) & 1);
    pressed[0] = (bool)(((word)weapon->input_commands >> 1) & 1);
    pressed[1] = (bool)(((word)weapon->input_commands >> 2) & 1);
    pressed[2] = (bool)(((word)weapon->input_commands >> 8) & 1);
    released[2] = false;
    s_weapon *updated = WEAPON_GET(weapon_index);
    if ((bool)(((word)updated->input_commands >> 5) & 1) || updated->state_ticks > 0 || (bool)((updated->status_flags >> 1) & 1))
    { weapon->trigger_hold_ticks = 0; blocked = true; result = true; }
    for (short i = 0; i < definition->magazine_count; ++i) result |= weapon_magazine_update(weapon_index, i);
    for (short i = 0; i < definition->trigger_count; ++i)
    {
        s_weapon_trigger *trigger = &weapon->triggers[i];
        s_weapon_trigger_definition *trigger_entry = &definition->triggers[i];
        bool down = false;
        bool up = false;
        if (trigger->timer > 0) { --trigger->timer; result = true; }
        if (!blocked)
        {
            long input = WEAPON_SHORT_AT(trigger_entry, 4);
            down = pressed[input];
            up = released[input];
            if (trigger->is_forced_down) down = true;
        }
        switch (trigger->state)
        {
        case 0:
            switch (trigger_entry->behavior)
            {
            case 0:
                if ((down || up) && WEAPON_SHORT_AT(trigger_entry, 8) != NONE && weapon_barrel_can_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8), false))
                { trigger->is_requesting_fire = true; weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); }
                else trigger->is_requesting_fire = false;
                if (!down || up) weapon_barrel_clear_dry_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8));
                break;
            case 1:
                if (down)
                {
                    if (trigger->is_rearmed && WEAPON_SHORT_AT(trigger_entry, 8) != NONE && weapon_barrel_can_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8), false))
                    { weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); trigger->is_rearmed = false; }
                }
                else { trigger->is_rearmed = true; weapon_barrel_clear_dry_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); }
                break;
            case 4:
                if (down)
                {
                    if (trigger->is_rearmed)
                    {
                        bool secondary = (bool)(((word)weapon->input_commands >> 6) & 1);
                        if (!secondary)
                        {
                            if (WEAPON_SHORT_AT(trigger_entry, 8) != NONE && weapon_barrel_can_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8), false))
                            { weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); trigger->is_rearmed = false; }
                        }
                        if (secondary)
                        {
                            if (WEAPON_SHORT_AT(trigger_entry, 0xa) != NONE && weapon_barrel_can_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa), false))
                            { weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); trigger->is_rearmed = false; }
                        }
                    }
                }
                else { trigger->is_rearmed = true; weapon_barrel_clear_dry_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); weapon_barrel_clear_dry_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); }
                break;
            case 5:
                if (down)
                {
                    if (trigger->is_rearmed && weapon_barrel_can_fire(weapon_index, 0, false))
                    {
                        if (player_index != NONE)
                        {
                            long target; byte target_entry;
                            if (weapon_get_recent_target(weapon_index, &target, &target_entry)) weapon_trigger_begin_lock_on(weapon_index, i);
                            else
                            {
                                if (WEAPON_SHORT_AT(trigger_entry, 8) != NONE && weapon_barrel_can_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8), false))
                                { weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); trigger->is_rearmed = false; }
                            }
                        }
                        else if (WEAPON_SHORT_AT(trigger_entry, 0xa) != NONE && weapon_barrel_can_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa), false))
                        { weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); trigger->is_rearmed = false; }
                    }
                }
                else { trigger->is_rearmed = true; weapon_barrel_clear_dry_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); weapon_barrel_clear_dry_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); }
                break;
            case 2:
                if (!blocked)
                {
                    if (weapon->trigger_pull > 0 || weapon->previous_trigger_pull > 0)
                    {
                        bool press, hold, release;
                        weapon_trigger_read_pull(weapon_index, i, &press, &hold, &release);
                        if (press)
                        {
                            trigger->has_detected_press = true;
                            switch (WEAPON_SHORT_AT(trigger_entry, 0x1a))
                            {
                            case 0: if (WEAPON_SHORT_AT(trigger_entry, 8) != NONE && weapon_barrel_can_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8), false)) weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); break;
                            case 3: if (WEAPON_SHORT_AT(trigger_entry, 0xa) != NONE && weapon_barrel_can_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa), false)) weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); break;
                            case 1: if (weapon_trigger_can_charge(weapon_index, i)) weapon_trigger_begin_charging(weapon_index, i); break;
                            case 2: weapon_trigger_begin_tracking(weapon_index, i); break;
                            }
                        }
                        if (hold)
                        {
                            trigger->has_detected_hold = true;
                            switch (WEAPON_SHORT_AT(trigger_entry, 0x18))
                            {
                            case 0: if (WEAPON_SHORT_AT(trigger_entry, 0xa) != NONE && weapon_barrel_can_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa), false)) weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); break;
                            case 3: if (WEAPON_SHORT_AT(trigger_entry, 8) != NONE && weapon_barrel_can_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8), false)) weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); break;
                            case 1: if (weapon_trigger_can_charge(weapon_index, i)) weapon_trigger_begin_charging(weapon_index, i); break;
                            case 2: if (player_index != NONE) weapon_trigger_begin_tracking(weapon_index, i); else weapon_trigger_lock_target(weapon_index, i); break;
                            }
                        }
                        if (release)
                        { trigger->has_detected_press = false; trigger->has_detected_hold = false; weapon_barrel_clear_dry_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); weapon_barrel_clear_dry_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); }
                    }
                    else
                    {
                        if (up)
                        {
                            if (WEAPON_SHORT_AT(trigger_entry, 0x18) == 1 && weapon_trigger_can_charge(weapon_index, i))
                            { weapon_trigger_begin_charging(weapon_index, i); trigger->is_replicated_charge = true; }
                        }
                        else
                        { trigger->has_detected_press = false; trigger->has_detected_hold = false; weapon_barrel_clear_dry_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); weapon_barrel_clear_dry_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); }
                    }
                }
                else { weapon->previous_trigger_pull = 0; weapon->trigger_pull = 0; weapon->pull_direction = 0; }
                break;
            case 3:
                if ((down || up) && weapon_trigger_can_charge(weapon_index, i))
                { if (up) trigger->is_replicated_charge = true; weapon_trigger_begin_charging(weapon_index, i); }
                else weapon_barrel_clear_dry_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8));
                break;
            }
            break;
        case 1:
            if (trigger->timer)
            {
                if (!down && !up)
                {
                    if (trigger->is_replicated_charge) trigger->is_replicated_charge = false;
                    else if (WEAPON_SHORT_AT(trigger_entry, 8) != NONE) weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8));
                    weapon_clear_trigger(weapon_index, i);
                    if (trigger->effect_index != NONE) { effect_pause_or_finish(trigger->effect_index, true); trigger->effect_index = NONE; }
                }
            }
            else weapon_trigger_set_charged(weapon_index, i);
            break;
        case 2:
            if (!trigger->is_replicated_charge)
            {
                if (!down && !blocked) weapon_trigger_fire_charged_shot(weapon_index, i);
                if (!trigger->timer) weapon_trigger_charge_expired(weapon_index, i);
            }
            else if (!up)
            {
                weapon_clear_trigger(weapon_index, i);
                if (trigger->effect_index != NONE) { effect_pause_or_finish(trigger->effect_index, true); trigger->effect_index = NONE; }
                trigger->is_replicated_charge = false;
            }
            break;
        case 3:
        case 7:
            if (!down && !blocked)
            {
                if (trigger->state != 7)
                {
                    if (WEAPON_SHORT_AT(trigger_entry, 8) != NONE && weapon_barrel_can_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8), false))
                    { weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); trigger->is_rearmed = false; }
                }
                weapon_clear_trigger(weapon_index, i);
            }
            else
            { long target; byte target_entry; if (weapon_get_recent_target(weapon_index, &target, &target_entry)) weapon_trigger_begin_lock_on(weapon_index, i); }
            break;
        case 5:
            if (!down && !blocked)
            {
                if (WEAPON_SHORT_AT(trigger_entry, 8) != NONE && weapon_barrel_can_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8), false))
                { weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); trigger->is_rearmed = false; }
                weapon_clear_trigger(weapon_index, i);
            }
            else
            {
                long target; byte target_entry;
                if (weapon_get_recent_target(weapon_index, &target, &target_entry))
                {
                    if (weapon->target_object_index == target)
                    { weapon->target_marker_index = target_entry; if (!trigger->timer) weapon_trigger_lock_target(weapon_index, i); }
                    else { weapon_trigger_begin_lock_on(weapon_index, i); weapon->target_object_index = target; weapon->target_marker_index = target_entry; }
                }
                else weapon_trigger_lose_target(weapon_index, i);
            }
            break;
        case 6:
            if (!down && !blocked)
            { if (WEAPON_SHORT_AT(trigger_entry, 0xa) != NONE && weapon_barrel_can_fire(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa), false)) weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); weapon_clear_trigger(weapon_index, i); }
            else
            {
                long target; byte target_entry;
                long owner = weapon_get_owner_unit_index(weapon_index);
                if (unit_get_lock_on_target(owner, &target, &target_entry) && weapon->target_object_index == target) weapon_trigger_lock_target(weapon_index, i);
                if (!trigger->timer && player_index != NONE) weapon_trigger_lose_target(weapon_index, i);
            }
            break;
        case 4: break;
        }
        if (trigger->state || down || up) result = true;
    }
    for (short i = 0; i < definition->barrel_count; ++i)
    {
        s_weapon_barrel *barrel = &weapon->barrels[i];
        s_weapon_barrel_definition *barrel_definition = &definition->barrels[i];
        bool active = false;
        if (barrel->shot_pulse > 0.0f)
        { barrel->shot_pulse -= WEAPON_REAL_AT(barrel_definition, 0xd0) * g_game_time_globals->rate; if (barrel->shot_pulse <= 0.0f) barrel->shot_pulse = 0.0f; result = true; }
        if (WEAPON_REAL_AT(barrel, 0x18) > 0.0f)
        { WEAPON_REAL_AT(barrel, 0x18) -= WEAPON_REAL_AT(barrel_definition, 0xcc) * g_game_time_globals->rate; if (WEAPON_REAL_AT(barrel, 0x18) <= 0.0f) WEAPON_REAL_AT(barrel, 0x18) = 0.0f; result = true; }
        if (barrel->ticks > 0) { --barrel->ticks; result = true; }
        switch (barrel->state)
        {
        case 0:
            if (blocked) barrel->is_fire_requested = false;
            else if (barrel->is_fire_requested)
            {
                bool wait = false;
                if ((TEST_FIELD_BIT(barrel_definition->waits_for_burst_end) || TEST_FIELD_BIT(barrel_definition->waits_for_recovery_end)) && definition->barrel_count > 1)
                {
                    s_weapon_barrel *other = &weapon->barrels[i == 0];
                    if (other->state == 1 && TEST_FIELD_BIT(barrel_definition->waits_for_burst_end)) wait = true;
                    if (other->state == 3 && TEST_FIELD_BIT(barrel_definition->waits_for_recovery_end)) wait = true;
                }
                if (!wait) barrel->state = 1;
                result = true;
            }
            else if (weapon_barrel_reload_if_empty(weapon_index, i)) result = true;
            if (barrel->state != 1) break;
        case 1:
            {
                bool finished = false, stopped = false;
                if (blocked) weapon_barrel_begin_recovery(weapon_index, i);
                else if (weapon_barrel_shot_is_due(i, weapon_index, &finished, &stopped))
                {
                    if (finished && !barrel->is_fire_requested) weapon_barrel_begin_recovery(weapon_index, i);
                    else { barrel->is_fire_requested = false; active = true; weapon_barrel_take_shot(weapon_index, i); }
                }
                else if (stopped) weapon_barrel_begin_recovery(weapon_index, i);
                else if (finished && !barrel->is_fire_requested) weapon_barrel_begin_recovery(weapon_index, i);
                else
                { active = true; long ticks = barrel->timer + 1; barrel->timer = (char)(ticks > 127 ? 127 : ticks); }
            }
            break;
        case 2: if (!barrel->ticks) weapon_barrel_begin_late_recovery(weapon_index, i); break;
        case 3: if (!barrel->ticks) weapon_barrel_reset(weapon_index, i); break;
        }
        if (barrel->state || barrel->ticks > 0) result = true;
        if (active)
        {
            WEAPON_REAL_AT(barrel, 0x10) += WEAPON_REAL_AT(barrel_definition, 0xd4) * g_game_time_globals->rate;
            if (WEAPON_REAL_AT(barrel, 0x10) > 1.0f) WEAPON_REAL_AT(barrel, 0x10) = 1.0f;
            if (WEAPON_REAL_AT(barrel_definition, 0x18) != 0.0f && !barrel->uses_firing_permutation && WEAPON_REAL_AT(barrel, 0x10) > WEAPON_REAL_AT(barrel_definition, 0x18))
            { object_set_region_state_flag(weapon_visible_model_owner(weapon_index), NONE, 0, NONE); barrel->uses_firing_permutation = true; }
        }
        else
        {
            if (WEAPON_REAL_AT(barrel, 0x10) > 0.0f)
            {
                WEAPON_REAL_AT(barrel, 0x10) -= WEAPON_REAL_AT(barrel_definition, 0xd8) * g_game_time_globals->rate;
                if (WEAPON_REAL_AT(barrel, 0x10) < 0.0f) WEAPON_REAL_AT(barrel, 0x10) = 0.0f;
                result = true;
            }
            if (barrel->uses_firing_permutation && WEAPON_REAL_AT(barrel_definition, 0x18) > WEAPON_REAL_AT(barrel, 0x10))
            { object_set_region_state_flag(weapon_visible_model_owner(weapon_index), NONE, 0, 0); barrel->uses_firing_permutation = false; }
        }
        if (WEAPON_REAL_AT(barrel, 0x10) > 0.0f)
        {
            real old = (real)WEAPON_BYTE_AT(weapon, 0x175) * (1.0f / 255.0f);
            real increment = WEAPON_REAL_AT(barrel, 0x10) * (1.0f / 7.0f);
            if (WEAPON_REAL_AT(barrel_definition, 0x14) > 0.0f)
                increment = (WEAPON_REAL_AT(barrel, 0x10) * (1.0f / 7.0f)) * WEAPON_REAL_AT(barrel_definition, 0x14);
            WEAPON_BYTE_AT(weapon, 0x175) = (byte)(long)((increment + old) * 255.0f);
        }
        if (active)
        {
            WEAPON_REAL_AT(barrel, 0x20) += WEAPON_REAL_AT(barrel_definition, 0xc4) * g_game_time_globals->rate;
            WEAPON_REAL_AT(barrel, 0x20) = (real)(WEAPON_REAL_AT(barrel, 0x20) > 1.0 ? 1.0 : WEAPON_REAL_AT(barrel, 0x20));
            WEAPON_REAL_AT(barrel, 0x1c) += ((1.0f - scale) * WEAPON_REAL_AT(barrel_definition, 0xdc) + scale * WEAPON_REAL_AT(barrel_definition, 0x50)) * g_game_time_globals->rate;
            WEAPON_REAL_AT(barrel, 0x1c) = WEAPON_REAL_AT(barrel, 0x1c) > 1.0f ? 1.0f : WEAPON_REAL_AT(barrel, 0x1c);
            result = true;
        }
        else if (WEAPON_REAL_AT(barrel, 0x1c) > 0.0f)
        {
            WEAPON_REAL_AT(barrel, 0x20) -= WEAPON_REAL_AT(barrel_definition, 0xc8) * g_game_time_globals->rate;
            WEAPON_REAL_AT(barrel, 0x20) = (real)(WEAPON_REAL_AT(barrel, 0x20) > 0.0 ? WEAPON_REAL_AT(barrel, 0x20) : 0.0);
            WEAPON_REAL_AT(barrel, 0x1c) -= ((1.0f - scale) * WEAPON_REAL_AT(barrel_definition, 0xe0) + scale * WEAPON_REAL_AT(barrel_definition, 0x54)) * g_game_time_globals->rate;
            WEAPON_REAL_AT(barrel, 0x1c) = WEAPON_REAL_AT(barrel, 0x1c) > 0.0f ? WEAPON_REAL_AT(barrel, 0x1c) : 0.0f;
            result = true;
        }
    }
    return result;
}

void __stdcall weapon_barrel_create_projectiles(long weapon_index, short barrel_index);

struct s_entry_pair { long object_index; short entry_index; };
struct s_damage_owner;
struct s_damage_event;
struct s_location;
void __stdcall unit_get_aim_origin(long unit_index, point3f *point, vector3f *aim, vector3f *velocity,
    real const *offsets, bool project, bool use_aim, bool clip);
bool object_get_platform_velocity(long object_index, vector3f *velocity, bool required);
void unit_get_eye_position(long unit_index, point3f *position);
long object_get_controlling_parent(long object_index);
bool collision_move_point_until_blocked(point3f const *from, point3f const *to, long ignore_object_index,
    long ignore_unit_index, point3f *clipped);
bool weapon_has_charged_shot(long object_index, bool flag);
bool weapon_charged_shot_can_track(s_entry_pair *pair);
bool player_adjust_shot_direction(long player_index, s_entry_pair *pair, bool primary, point3f *point, vector3f *direction);
bool actor_get_shot_aim(long actor_index, point3f const *origin, vector3f *direction,
    real *out_speed, real *spread, long *out_object);
short player_shot_log_add(long player_index, byte code);
bool game_is_distributed_client();
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall object_new_from_placement(void *data);
void random_vector_in_cone(dword *seed, vector3f const *forward, real min_angle, real max_angle, vector3f *result);
vector3f *vector3f_get_any_perpendicular(vector3f const *v, vector3f *out);
void __stdcall simulation_object_create_entities(long object_index);
void projectile_apply_initial_drift(long projectile_index);
transform4x3f *object_nodes_get(long object_index, long *node_count);
point3f *object_get_world_position(long object_index, point3f *point);
void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
point3f *transform4x3f_apply_point(transform4x3f const *matrix, point3f const *point, point3f *out);
s_location *object_get_root_location(long object_index, s_location *location);
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner);
long __stdcall damage_apply_in_radius(s_damage_event *data, long ignore_object_index);
void simulation_event_send_weapon_fire(long index, long group, long target, long node, point3f const *point);
extern short g_surface_material_none;
extern short g_scenario_loaded_structure;

union u_weapon_mark_code
{
    byte raw;
    struct
    {
        byte type : 6;
        byte flag6 : 1;
        byte flag7 : 1;
    };
};

/* The placement of a new projectile: object_placement_set_defaults fills it in and object_new_from_placement
   makes the projectile from it. */
struct s_weapon_projectile_creation
{
	byte unknown00[0x18];
	dword flags;
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	byte unknown4c[0xc4 - 0x4c];
};

// For each selected muzzle, uses the marker or the controlling unit to aim and place the projectiles.
// The barrel can also deal damage around the shot origin, even without a projectile.
// @retail 0x104150
void __stdcall weapon_barrel_create_projectiles(long weapon_index, short barrel_index)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
    s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
    byte *barrel_definition = (byte *)&definition->barrels[barrel_index];
    long unit_index = weapon_get_owner_unit_index(weapon_index);
    long owner_index = weapon_find_operating_unit(weapon_index);
    dword seed = (dword)weapon_index;
    long special_marker = NONE;
    bool create_projectile = true;
    bool network_projectile = false;
    bool synchronize = false;
    short projectile_code = NONE;
    bool dual = weapon_is_dual_wielded(weapon_index);
    real scale = unit_weapon_get_barrel_blend(unit_index, weapon_index);
    long synchronized_target = NONE;
    short synchronized_node = NONE;
    point3f synchronized_point = { 0.0f };
    if (TEST_FIELD_BIT(definition->uses_dual_wield_spread)) scale = dual ? 1.0f : 0.0f;
    long mode = g_current_game_options->mode;
    /* In distributed games the setting at 0x34 selects local projectiles without a fire event (1),
       local projectiles with an event (2), or host-created projectiles with an event (all other values). */
    if (mode >= 4 && mode <= 5)
    {
        switch (WEAPON_SHORT_AT(barrel_definition, 0x34))
        {
        case 1:
            break;
        case 2:
            synchronize = true;
            break;
        default:
            synchronize = true;
            network_projectile = true;
            create_projectile = !game_is_distributed_client();
            break;
        }
    }
    s_object_marker markers[64];
    long marker_name = weapon_barrel_get_marker_name(weapon_index, barrel_index);
    long marker_object_index = weapon_get_visible_object(weapon_index);
    short marker_count = object_find_markers(marker_object_index, marker_name, markers, 64, false);
    if (!marker_count) marker_count = 1;
    if (!WEAPON_BIT_AT(barrel_definition, 0, 3)) marker_count = 1;
    point3f average;
    if (WEAPON_BIT_AT(barrel_definition, 0, 8))
    {
        average = *g_real_math_origin3d;
        for (short i = 0; i < marker_count; ++i)
        {
            point3f const *pos = &markers[i].matrix.position;
            vector3f_add((vector3f const *)pos, (vector3f const *)&average, (vector3f *)&average);
        }
        vector3f_scale((vector3f *)&average, 1.0f / (real)marker_count, (vector3f *)&average);
    }
    /* The weapon index seeds the choice of damaged marker. Only shots using that marker deflect. */
    if (WEAPON_BYTE_AT(barrel, 4) & 0x20)
    {
        special_marker = (long)_random(&seed, NULL, 0) % marker_count;
    }
    long projectile_tag = WEAPON_LONG_AT(barrel_definition, 0x90);
    if (projectile_tag != NONE && owner_index != NONE)
    {
        byte const *owner = (byte const *)WEAPON_GET(owner_index);
        if (WEAPON_LONG_AT(owner, 0x13c) != NONE)
        {
            byte const *projectile_bytes = g_tag_instances[projectile_tag & 0xffff].bytes;
            u_weapon_mark_code code;
            code.type = WEAPON_BYTE_AT(projectile_bytes, 0x128);
            projectile_code = player_shot_log_add(WEAPON_LONG_AT(owner, 0x13c), code.raw & 0x3f);
        }
    }
    vector3f repeated_direction;
    for (short marker_index = 0; marker_index < marker_count; ++marker_index)
    {
        vector3f motion = *g_real_math_zero_vector3d;
        vector3f unit_velocity;
        bool has_motion = false;
        real inherited_speed = 0.0f;
        real spread = 0.0f;
        real actor_speed = 0.0f;
        bool player_controlled = false;
        /* bit 12: the shots take the markers in turn */
        bool selected = true;
        if (marker_count > 1 && WEAPON_BIT_AT(barrel_definition, 0, 12))
        {
            long next_marker = WEAPON_BYTE_AT(barrel, 0x2e) % marker_count;
            selected = next_marker == marker_index;
        }
        if (!selected) continue;
        s_entry_pair target;
        target.object_index = NONE;
        target.entry_index = NONE;
        point3f origin = markers[marker_index].matrix.position;
        vector3f direction = markers[marker_index].matrix.forward;
        if (!(TEST_FIELD_BIT(((s_weapon_barrel_definition *)barrel_definition)->uses_marker_aim)) && unit_index != NONE)
        {
            byte *unit = (byte *)WEAPON_GET(unit_index);
            if (!TEST_FIELD_BIT(((s_weapon_status_bits *)unit)->body_depleted))
            {
                long player_index = WEAPON_LONG_AT(unit, 0x13c);
                long actor_index = WEAPON_LONG_AT(unit, 0x12c);
                s_entry_pair *aim = (s_entry_pair *)(unit + 0x1c8);
                s_unit_definition const *unit_tag = (s_unit_definition const *)g_tag_instances[WEAPON_LONG_AT(unit, 0) & 0xffff].bytes;
                bool project = (bool)((unit_tag->unit.flags >> 3) & 1);
                long active_index = unit_index;
                bool use_aim = true;
                if (player_index != NONE) player_controlled = true;
                /* a unit with a driver (+0x24c) is aimed by that driver */
                byte *holder = unit;
                long const *parent = (long const *)(unit + 0x24c);
                while (WEAPON_LONG_AT(holder, 0x24c) != NONE)
                {
                    active_index = *parent;
                    holder = (byte *)WEAPON_GET(active_index);
                    actor_index = WEAPON_LONG_AT(holder, 0x12c);
                    player_index = WEAPON_LONG_AT(holder, 0x13c);
                    aim = (s_entry_pair *)(holder + 0x1c8);
                    parent = (long const *)(holder + 0x24c);
                }
                if (actor_index != NONE)
                {
                    bool combat_state_four = WEAPON_SHORT_AT(g_actors->data + (actor_index & 0xffff) * 0x888, 0x6fe) == 4;
                    if (combat_state_four) use_aim = false;
                }
                if (WEAPON_LONG_AT(unit, 0x24c) != NONE) use_aim = false;
                unit_get_aim_origin(active_index, &origin, &direction, &motion,
                    player_index != NONE ? (real *)(barrel_definition + 0x7c) : NULL, project, use_aim, true);
                has_motion = object_get_platform_velocity(active_index, &unit_velocity, true);
                inherited_speed = dot3f(&motion, &direction);
                if (inherited_speed < 0.0f) inherited_speed = 0.0f;
                if (WEAPON_BIT_AT(barrel_definition, 0, 3))
                {
                    origin = markers[marker_index].matrix.position;
                    point3f center, clipped;
                    unit_get_eye_position(unit_index, &center);
                    long ignore_index = object_get_controlling_parent(unit_index);
                    if (collision_move_point_until_blocked(&center, &origin, ignore_index, NONE, &clipped)) origin = clipped;
                }
                if (player_index != NONE)
                {
                    bool primary = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index) == weapon_index;
                    if ((WEAPON_BYTE_AT(barrel_definition, 0) & 1) && aim->object_index != NONE &&
                        WEAPON_REAL_AT(aim, 0x1c) > 0.0f)
                    {
                        if (!(weapon_has_charged_shot(weapon_index, true) && barrel_index == 1 && !weapon_charged_shot_can_track(aim)))
                            { target.object_index = aim->object_index; target.entry_index = aim->entry_index; }
                    }
                    else if (WEAPON_BIT_AT(barrel_definition, 0, 13) && weapon->target_object_index != NONE)
                    {
                        target.object_index = weapon->target_object_index;
                        target.entry_index = weapon->target_marker_index;
                    }
                    else player_adjust_shot_direction(player_index, aim, primary, &origin, &direction);
                }
                else if (actor_index != NONE)
                {
                    bool aimed;
                    if (WEAPON_BIT_AT(barrel_definition, 0, 8))
                        aimed = actor_get_shot_aim(actor_index, &average, &direction, &actor_speed, &spread, &target.object_index);
                    else
                        aimed = actor_get_shot_aim(actor_index, &origin, &direction, &actor_speed, &spread, &target.object_index);
                    if (WEAPON_BIT_AT(barrel_definition, 0, 13) && target.object_index != NONE)
                    {
                        byte *header = (byte *)g_object_headers->data + (target.object_index & 0xffff) * 12;
                        long type = header[3];
                        if (!((type == 0 && WEAPON_SHORT_AT(WEAPON_GET(target.object_index), 0x1fc) != NONE) || type == 1))
                        {
                            target.object_index = NONE;
                            target.entry_index = NONE;
                        }
                    }
                    if (!aimed) continue;
                }
            }
        }
        if ((WEAPON_BYTE_AT(barrel, 4) & 0x20) && marker_index == special_marker)
        {
            vector3f axis = markers[marker_index].matrix.up;
            real lower = WEAPON_REAL_AT(barrel_definition, 0x40) * 0.01745329238474369f;
            real upper = WEAPON_REAL_AT(barrel_definition, 0x44) * 0.01745329238474369f;
            real angle = random_real_between(&seed, NULL, 0, lower, upper);
            real turn = random_real_between(&seed, NULL, 0, 0.0f, 6.2831854820251465f);
            vector3f_rotate_about_axis(&axis, &direction, (real)sin(turn), (real)cos(turn));
            vector3f_rotate_about_axis(&direction, &axis, (real)sin(angle), (real)cos(angle));
        }
        long projectile_index;
        short projectile_count;
        /* A positive count at 0x1a2 makes the first barrel use the second barrel's projectile
           for this marker and multiplies the number to create. */
        if (barrel_index == 0 && WEAPON_SHORT_AT(weapon, 0x1a2) > 0)
        {
            byte const *second_barrel = (byte const *)&definition->barrels[1];
            projectile_index = WEAPON_LONG_AT(second_barrel, 0x90);
            projectile_count = WEAPON_SHORT_AT(barrel_definition, 0x6a) * WEAPON_SHORT_AT(weapon, 0x1a2);
            WEAPON_SHORT_AT(weapon, 0x1a2) = 0;
        }
        else
        {
            projectile_index = WEAPON_LONG_AT(barrel_definition, 0x90);
            projectile_count = WEAPON_SHORT_AT(barrel_definition, 0x6a);
        }
        /* Only the first marker to reach this point gets the extra shots for the tick. */
        word delayed = (word)WEAPON_SHORT_AT(barrel, 0x2c);
        if (delayed > 0) { projectile_count = (short)(projectile_count * (delayed + 1)); WEAPON_SHORT_AT(barrel, 0x2c) = 0; }
        if (projectile_index != NONE)
        {
            long projectile_owner_index = weapon_find_operating_unit(weapon_index);
            for (short i = 0; i < projectile_count; ++i)
            {
                bool tracer = false;
                s_effect_owner owner;
                if (projectile_owner_index != NONE)
                {
                    byte *owner_obj = (byte *)WEAPON_GET(projectile_owner_index);
                    owner.object_index = projectile_owner_index;
                    owner.player_index = WEAPON_LONG_AT(owner_obj, 0x13c);
                    owner.team = WEAPON_SHORT_AT(owner_obj, 0x138);
                }
                else
                {
                    owner.object_index = NONE;
                    owner.player_index = NONE;
                    owner.team = NONE;
                }
                s_weapon_projectile_creation creation;
                object_placement_set_defaults(&creation, projectile_index, projectile_owner_index, &owner);
                creation.position = origin;
                creation.forward = direction;
                if (player_controlled) creation.flags |= 4;
                /* At zero firing level every projectile qualifies as a tracer. Otherwise the count at
                   0xe is tested before incrementing, so the limit at 0x2e counts intervening projectiles. */
                if (WEAPON_REAL_AT(barrel, 0x10) == 0.0f ||
                    WEAPON_SHORT_AT(barrel, 0xe)++ >= WEAPON_SHORT_AT(barrel_definition, 0x2e))
                {
                    tracer = true;
                    WEAPON_SHORT_AT(barrel, 0xe) = 0;
                }
                if (spread == 0.0f)
                {
                    real fraction = WEAPON_REAL_AT(barrel, 0x1c);
                    real low = WEAPON_REAL_AT(barrel_definition, 0x5c) == 0.0f ?
                        WEAPON_REAL_AT(barrel_definition, 0x74) : WEAPON_REAL_AT(barrel_definition, 0x5c);
                    real high = WEAPON_REAL_AT(barrel_definition, 0x60) == 0.0f ?
                        WEAPON_REAL_AT(barrel_definition, 0x78) : WEAPON_REAL_AT(barrel_definition, 0x60);
                    low = low * scale + WEAPON_REAL_AT(barrel_definition, 0x74) * (1.0f - scale);
                    high = high * scale + WEAPON_REAL_AT(barrel_definition, 0x78) * (1.0f - scale);
                    spread = low + (high - low) * fraction;
                }
                if (!(WEAPON_BIT_AT(barrel_definition, 0, 5) && TEST_FIELD_BIT(((s_weapon_status_bits *)weapon)->is_zoomed)))
                {
                    real minimum = WEAPON_REAL_AT(barrel_definition, 0x58) * scale +
                        WEAPON_REAL_AT(barrel_definition, 0x70) * (1.0f - scale);
                    random_vector_in_cone(&g_random_seeds->deterministic_seed, &creation.forward, minimum, spread, &creation.forward);
                }
                if (WEAPON_BIT_AT(barrel_definition, 0, 7))
                {
                    if (!i) repeated_direction = creation.forward;
                    else creation.forward = repeated_direction;
                }
                vector3f_get_any_perpendicular(&creation.forward, &creation.up);
                normalize_inline(&creation.up);
                weapon_projectile_spread_direction(&creation.forward, &creation.up, i, WEAPON_SHORT_AT(barrel_definition, 0x68),
                    WEAPON_REAL_AT(barrel_definition, 0x6c), projectile_count);
                vector3f_scale(&creation.forward, inherited_speed, &creation.linear_velocity);
                if (has_motion)
                {
                    vector3f parallel, perpendicular;
                    vector3f_scale(&creation.forward, dot3f(&creation.forward, &unit_velocity), &parallel);
                    vector3d_from_points3d((point3f *)&parallel, (point3f *)&unit_velocity, &perpendicular);
                    vector3f_add(&creation.linear_velocity, &perpendicular, &creation.linear_velocity);
                }
                if (actor_speed > 0.0f)
                {
                    byte const *projectile_bytes = g_tag_instances[WEAPON_LONG_AT(barrel_definition, 0x90) & 0xffff].bytes;
                    if (WEAPON_REAL_AT(projectile_bytes, 0x17c) > actor_speed)
                        vector3f_add_scaled(&creation.linear_velocity, &creation.forward,
                            actor_speed - WEAPON_REAL_AT(projectile_bytes, 0x17c), &creation.linear_velocity);
                }
                if (create_projectile)
                {
                    long index = object_new_from_placement(&creation);
                    if (index != NONE)
                    {
                        byte *projectile = (byte *)WEAPON_GET(index);
                        WEAPON_REAL_AT(projectile, 0x188) = (1.0f - scale) + WEAPON_REAL_AT(barrel_definition, 0x64) * scale;
                        WEAPON_SHORT_AT(projectile, 0x1a8) = projectile_code;
                        if (actor_speed > 0) WEAPON_LONG_AT(projectile, 0x12c) |= 0x100;
                        *(s_entry_pair *)((byte *)WEAPON_GET(index) + 0x144) = target;
                        if (!tracer) bit_vector_set((dword *)((byte *)WEAPON_GET(index) + 0x12c), 1, false);
                        if (network_projectile) simulation_object_create_entities(index);
                        WEAPON_LONG_AT(projectile, 0x1a4) = weapon->definition_index;
                        projectile_apply_initial_drift(index);
                        byte *projectile_tag_bytes = g_tag_instances[WEAPON_LONG_AT(projectile, 0) & 0xffff].bytes;
                        if (synchronize && WEAPON_SHORT_AT(barrel_definition, 0x34) == 2 && WEAPON_BIT_AT(projectile, 0x12c, 11) &&
                            WEAPON_BIT_AT(projectile_tag_bytes, 0xbc, 5) && WEAPON_BIT_AT(projectile, 0x12c, 13))
                        {
                            /* Report an immediate attachment in the target node's local coordinates. */
                            long parent_index = WEAPON_LONG_AT(projectile, 0x150);
                            byte const *parent_weapon = (byte const *)WEAPON_GET(parent_index);
                            if (WEAPON_LONG_AT(parent_weapon, 0xd4) != NONE)
                            {
                                long node_count = 0;
                                transform4x3f *matrices = object_nodes_get(parent_index, &node_count);
                                short node = WEAPON_SHORT_AT(projectile, 0x154);
                                if (node >= 0 && node < node_count)
                                {
                                    point3f point;
                                    transform4x3f inverse;
                                    object_get_world_position(index, &point);
                                    matrix4x3_invert(&matrices[node], &inverse);
                                    transform4x3f_apply_point(&inverse, &point, &synchronized_point);
                                    synchronized_node = node;
                                    synchronized_target = parent_index;
                                }
                            }
                        }
                    }
                }
            }
        }
        long loop_mode = g_current_game_options->mode;
        if (loop_mode != 4)
        {
            long damage_tag = WEAPON_LONG_AT(barrel_definition, 0x98);
            if (damage_tag != NONE)
            {
                /* the damage event: the defaults of damage_event_initialize, then what the barrel sets */
                byte damage[0x88];
                memset(damage, 0, sizeof(damage));
                WEAPON_LONG_AT(damage, 0) = damage_tag;
                WEAPON_SHORT_AT(damage, 0x7c) = g_surface_material_none;
                WEAPON_LONG_AT(damage, 0xc) = NONE;
                WEAPON_LONG_AT(damage, 8) = NONE;
                WEAPON_SHORT_AT(damage, 0x10) = NONE;
                WEAPON_LONG_AT(damage, 0x14) = NONE;
                WEAPON_LONG_AT(damage, 0x1c) = NONE;
                WEAPON_SHORT_AT(damage, 0x20) = NONE;
                WEAPON_SHORT_AT(damage, 0x22) = g_scenario_loaded_structure;
                WEAPON_REAL_AT(damage, 0x58) = 1.0f;
                WEAPON_REAL_AT(damage, 0x5c) = 1.0f;
                WEAPON_SHORT_AT(damage, 0x7e) = NONE;
                WEAPON_LONG_AT(damage, 4) |= 8;
                WEAPON_REAL_AT(damage, 0x54) = 1.0f;
                *(point3f *)(damage + 0x24) = origin;
                *(point3f *)(damage + 0x30) = origin;
                *(vector3f *)(damage + 0x6c) = direction;
                WEAPON_LONG_AT(damage, 0x18) = unit_index;
                damage[0x84] = barrel_definition[0x88] & 0x3f;
                object_get_root_location(weapon_index, (s_location *)(damage + 0x1c));
                if (unit_index != NONE) object_get_damage_owner(unit_index, (s_damage_owner *)(damage + 8));
                damage_apply_in_radius((s_damage_event *)damage, unit_index);
            }
        }
    }
    if (synchronize) simulation_event_send_weapon_fire(weapon_index, barrel_index,
        synchronized_target, synchronized_node, &synchronized_point);
}

// Makes the projectiles of each barrel that has a shot waiting, then clears the marks. The references are
// written this way to match the original's code.
// @retail 0xfd980
void __stdcall weapon_fire_pending_barrels(long weapon_index)
{
    long const *index_reference = &weapon_index;
    s_weapon *weapon = WEAPON_GET(weapon_index);
    s_weapon *const *weapon_reference = &weapon;
    s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
    for (long i = 0; i < definition->barrel_count; ++i)
    {
        s_weapon_barrel *barrel = &weapon->barrels[i];
        if (*(byte *)((byte *)barrel + 4) & 2)
        {
            weapon_barrel_create_projectiles(*index_reference, (short)i);
            *(byte *)((byte *)barrel + 4) &= 0xfd;
        }
    }
    struct s_flag_view { word enabled : 1; word other : 15; };
    s_flag_view *flag = (s_flag_view *)((byte *)*weapon_reference + 0x16c);
    flag->enabled = false;
}

#include "object_iterator.h"

// Makes the projectiles of the shots that wait in the active weapons, after the objects have updated.
// @retail 0xfd910
void weapons_fire_pending_shots()
{
    struct
    {
        s_weapon *weapon;
        s_object_table_cursor iterator;
    } state;
    state.iterator.signature = 0x86868686;
    state.iterator.type_mask = 4;
    state.iterator.flags = 2;
    state.iterator.index = 0;
    state.iterator.object_index = NONE;
    while ((state.weapon = (s_weapon *)object_advance_walk(&state.iterator)) != NULL)
        if (WEAPON_BYTE_AT(state.weapon, 0x16c) & 1)
            weapon_fire_pending_barrels(state.iterator.object_index);
}
