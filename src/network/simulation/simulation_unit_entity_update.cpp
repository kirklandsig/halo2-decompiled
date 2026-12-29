// @flags /O2 /arch:SSE /Gr
/* c_unit_type creates bipeds and keeps them in sync over the network. Each creation message carries
   s_unit_creation_data with the appearance and an optional team. The host can resend a lost creation.
   s_simulation_unit_state has the state that changes later. An update is such a
   record whose flags tell which groups of fields arrive. A weapon type change also uses the stored weapon selection,
   ammunition and battery state. Without a scenario placement, place_object also takes available position,
   orientation, scale and velocities from the initial update.
   collect_object_changes in simulation_unit_events.cpp finds changes to send. The host, which owns the entity,
   calls write_update. Other machines call read_update and apply_fields_to_object. A bit tells whether each
   group of fields follows, including controls, seating, aim, equipment and camouflage. */

#include "tag_groups.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "object_tag_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "unit_player_and_surface_entities.h"
#include "bitstream.h"
#include "flags_writer.h"
#include <math.h>
#include <string.h>

#include "network_session_codecs.h"
#include "object_transforms.h"
#include "game_engine_player_colors.h"
#include "unit_object_type.h"
#include "simulation_entity_object.h"
#include "simulation_entity_identifier.h"
#include "object_creation.h"
#include "bitstream_vectors.h"
#include "simulation_player_control_encoding.h"
#include "bitstream_reading_and_writing.h"
#include "map_tags_and_load_progress.h"
#include "unit_accessors.h"
#include "unit_active_camouflage.h"
#include "simulation_entity_create.h"
#include "object_placement_data.h"
#include "game_engine_shared_rules.h"
#include "simulation_event_dispatch_and_controls.h"
#include "port_differences.h"
#include <limits.h>

enum
{
	k_unit_team_bits = 4,
	k_unit_controller_bits = 4,
	k_unit_controller_slot_count = 1 << k_unit_controller_bits,
	k_unit_seat_count = 1 << k_unit_seat_bits,
	k_unit_objective_bits = 4,
	k_grenade_counts_bits = k_unit_grenade_type_count * CHAR_BIT,
	k_camouflage_bits = 6,
	k_camouflage_maximum = 62,
	k_unit_color_mask = (1 << k_appearance_colors) - 1
};

// Camouflage strength and fade rate run from 0 to 1 and travel as whole numbers from 0 to 62. A step is 1/62.
#define k_camouflage_scale 62.0f
#define k_camouflage_step 0.016129032f
// The initial fade rate is a change in strength per second. The end rate is a factor that
// unit_end_active_camouflage multiplies by k_unit_camouflage_fade_rate, 0.25 per second.
#define k_initial_camouflage_fade_rate 0.25f
#define k_camouflage_end_rate 1.0f

// Returns true if motion, scale, vitality, aim, weapon battery use, camouflage strength and fade rate
// agree at network precision. After the shared object comparison, checks quantized aim and allows
// differences below one step for weapon battery use (1/126 in 7 bits) and camouflage strength
// and fade rate (1/62 in 6 bits).
// Clears the compared fields and the smoothing data in both states even on a mismatch.
// Other unit fields, including whether camouflage is active, stay intact and do not affect the result.
// Nothing in the game's source calls this method.
// @retail 0x9eac0
bool c_unit_type::compare_states(long first_state, long second_state, long unused)
{
	s_simulation_unit_state *first_update = (s_simulation_unit_state *)first_state;
	s_simulation_unit_state *second_update = (s_simulation_unit_state *)second_state;
	bool result = simulation_object_states_match(first_state, second_state, this) &&
		first_update->desired_aim_direction.quantized_equal(&second_update->desired_aim_direction);
	second_update->desired_aim_direction = *g_real_math_zero_vector3d;
	first_update->desired_aim_direction = *g_real_math_zero_vector3d;
	long slot_index = 0;
	do
	{
		result = result && fabs(second_update->weapons[slot_index].battery_used_fraction -
			first_update->weapons[slot_index].battery_used_fraction) < k_battery_fraction_step;
		second_update->weapons[slot_index].battery_used_fraction = 0.0f;
		first_update->weapons[slot_index].battery_used_fraction = 0.0f;
		++slot_index;
	} while (slot_index < k_unit_weapon_slot_count);
	result = result && fabs(second_update->camouflage_strength - first_update->camouflage_strength) < k_camouflage_step;
	second_update->camouflage_strength = 0.0f;
	first_update->camouflage_strength = 0.0f;
	result = result && fabs(second_update->camouflage_fade_rate - first_update->camouflage_fade_rate) < k_camouflage_step;
	second_update->camouflage_fade_rate = 0.0f;
	first_update->camouflage_fade_rate = 0.0f;
	return result;
}

// Reads the object placement, player appearance and optional team and returns true if the stream
// contains all the data and both the object and appearance checks pass.
// @retail 0x9de20
bool c_unit_type::read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream)
{
	bool is_object_valid = simulation_object_read_creation(info, stream, this);
	bool is_appearance_valid = player_appearance_decode(stream, &((s_unit_creation_data *)info)->appearance);
	short *team_index = &((s_unit_creation_data *)info)->team_index;
	if (bitstream_read_flag(stream))
		*team_index = (short)bitstream_read_number(stream, k_unit_team_bits);
	else
		*team_index = NONE;
	if (stream->bit_position > stream->size_in_bytes * CHAR_BIT || !is_object_valid || !is_appearance_valid)
		return false;
	return true;
}

// Writes the creation data that read_creation_data reads. The team follows a bit that tells whether there is one.
// @retail 0x9dd70
void c_unit_type::write_creation_data(long data_size, s_entity_info *info, long observers, s_bitstream *stream)
{
	simulation_object_write_creation(info, stream, this);
	player_appearance_encode(stream, &((s_unit_creation_data const *)info)->appearance);
	if ((stream->size_in_bytes << k_bits_per_byte_shift) - stream->bit_position >= 1 &&
		((s_unit_creation_data const *)info)->team_index != NONE)
		stream->data[stream->bit_position / CHAR_BIT] |= (byte)(1 << (stream->bit_position % CHAR_BIT));
	stream->bit_position++;
	short team_index = ((s_unit_creation_data const *)info)->team_index;
	if (team_index != NONE)
		stream_write_checked(stream, team_index, k_unit_team_bits);
}

// Builds the initial state of a unit and returns true if the shared object state initializes successfully.
// The unit starts unarmed and on foot, aims forward and gets grenades from its definition
// if the grenade type is valid and the count is nonnegative.
// @retail 0x9d360
bool c_unit_type::initialize_state(long data_size, long info, long state_size, s_simulation_object_entity_state *state)
{
	bool result = false;
	s_simulation_unit_state *update = (s_simulation_unit_state *)state;
	memset(update, 0, sizeof(*update));
	if (simulation_object_build_initial_state((s_entity_info const *)info, (s_simulation_object_state *)state, this))
	{
		update->controlling_player_index = NONE;
		update->desired_aim_direction = update->forward;
		update->actor_slot_index = NONE;
		update->vehicle_entity_index = NONE;
		update->seat_index = NONE;
		update->weapon_selection_version = NONE;
		update->desired_primary_slot = NONE;
		update->desired_secondary_slot = NONE;
		long slot_index = 0;
		do
		{
			update->weapons[slot_index].definition_index = NONE;
			update->weapons[slot_index].objective_index = NONE;
			++slot_index;
		} while (slot_index < k_unit_weapon_slot_count);
		long unit_definition_index = ((s_entity_info const *)info)->definition_index;
		if (unit_definition_index != NONE)
		{
			s_unit_definition const *definition = (s_unit_definition const *)g_tag_instances[unit_definition_index & k_tag_index_mask].bytes;
			short grenade_type = definition->unit.grenade_type;
			// The update carries only the low byte of the tag's grenade count.
			if (grenade_type >= 0 && grenade_type < k_unit_grenade_type_count && definition->unit.grenade_count >= 0)
				update->grenade_counts[grenade_type] = (byte)definition->unit.grenade_count;
		}
		result = true;
	}
	return result;
}

// Creates the remote unit from its scenario placement if it has one. Otherwise the new placement
// uses the player's colors when available. Strips the weapons so updates can supply them.
// Clears the update flags used for placement. Returns the unit index or NONE.
// @retail 0x9d890
long c_unit_type::place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state)
{
	s_object_placement_data placement;
	color3f colors[k_appearance_colors];
	long unit_index;
	object_placement_set_defaults(&placement, info->definition_index, NONE, 0);
	simulation_object_fill_placement(&placement, info, flags, state, this);
	if (game_engine_get_player_colors(&((s_unit_creation_data const *)info)->appearance,
		((s_unit_creation_data const *)info)->team_index, colors))
	{
		placement.tint_mask |= k_unit_color_mask;
		memcpy(placement.tint_colors, colors, sizeof(colors));
	}
	if (info->placement_index != NONE)
		unit_index = simulation_object_create_from_scenario(info);
	else
		unit_index = object_new_from_placement(&placement);
	if (unit_index != NONE)
	{
		s_object_view *unit = ((s_simulation_object_header *)g_object_headers->data)[unit_index & k_object_pool_index_mask].object;
		unit->map_item_index = info->map_item_index;
		unit_strip_weapons(unit_index);
	}
	return unit_index;
}

// Reads the definition of a weapon, sent as a position in the scenario's list of definitions, and returns its tag index.
// Returns NONE if the list is missing, the position is out of range or the stream specifies no weapon.
// The stream carries the position plus one in 9 bits. Zero means no weapon.
// apply_fields_to_object checks that the definition names a weapon before replacing it.
static __forceinline long unit_update_read_weapon_definition(s_bitstream *stream)
{
	long result = NONE;
	long list_index = bitstream_read_number(stream, k_scenario_definition_index_bits) - 1;
	if (list_index != NONE)
	{
		s_scenario_definition_list *scenario = (s_scenario_definition_list *)g_scenario;
		result = NONE;
		if (scenario && scenario->definition_count > 0)
			if ((list_index < 0 ? 0 : (list_index > scenario->definition_count - 1 ?
				scenario->definition_count - 1 : list_index)) == list_index)
				result = scenario->definition_indices[list_index];
	}
	return result;
}

inline bool vector3f_is_unit_length(vector3f const *vector);

// Reads the update and returns true if the stream contains all its fields and they pass the checks.
// Sets each group's bit in read_flags as it reads the group, even if a later check fails.
// Checks the seat against the encoded range here. apply_fields_to_object checks whether the vehicle
// actually has that seat. Both hands may be empty, but they cannot select the same weapon slot.
// @retail 0x9e520
bool c_unit_type::read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream)
{
	bool is_valid = simulation_object_read_update(read_flags, state, stream, this) != 0;
	dword *flags = read_flags;
	s_simulation_unit_state *update = (s_simulation_unit_state *)state;

	// A control update may name a player or an actor, never both.
	if (bitstream_read_flag(stream))
	{
		if (bitstream_read_flag(stream))
		{
			update->controlling_player_index = (short)bitstream_read_number(stream, k_unit_controller_bits);
			is_valid = is_valid && update->controlling_player_index >= 0 &&
				update->controlling_player_index <= k_unit_controller_slot_count;
		}
		else
			update->controlling_player_index = NONE;
		if (bitstream_read_flag(stream))
		{
			update->actor_slot_index = (short)bitstream_read_number(stream, k_unit_controller_bits);
			is_valid = is_valid && update->actor_slot_index >= 0 && update->actor_slot_index <= k_unit_controller_slot_count;
		}
		else
			update->actor_slot_index = NONE;
		is_valid = is_valid && (update->controlling_player_index == NONE || update->actor_slot_index == NONE);
		*flags |= k_unit_control_flag;
	}

	if (bitstream_read_flag(stream))
	{
		if (bitstream_read_flag(stream))
		{
			// The parent identifier combines a slot index with a salt that distinguishes successive uses of the slot.
			long entity_index = bitstream_read_number(stream, k_entity_index_bits);
			update->vehicle_entity_index =
				((byte)bitstream_read_number(stream, k_entity_salt_bits) << k_entity_salt_shift) | entity_index;
			update->seat_index = (short)bitstream_read_number(stream, k_unit_seat_bits);
		}
		else
		{
			update->vehicle_entity_index = NONE;
			update->seat_index = NONE;
		}
		*flags |= k_unit_vehicle_flag;
		if (update->vehicle_entity_index == NONE)
			is_valid = is_valid && update->seat_index == NONE;
		else
			is_valid = is_valid && update->seat_index >= 0 && update->seat_index < k_unit_seat_count;
	}

	if (bitstream_read_flag(stream))
	{
		// Reject an aim direction that fails to unpack to a unit vector.
		long packed_direction = bitstream_read_number(stream, k_direction_bits);
		direction_unpack_unit_vector(packed_direction, &update->desired_aim_direction);
		*flags |= k_unit_aim_flag;
		is_valid = is_valid && vector3f_is_unit_length(&update->desired_aim_direction);
	}

	if (bitstream_read_flag(stream))
	{
		// Each number travels plus one, so zero gives NONE. The host advances the version when the unit's
		// weapons change. Each slot is the weapon wanted in that hand.
		update->weapon_selection_version = (short)(bitstream_read_number(stream, k_unit_weapon_set_bits) - 1);
		update->desired_primary_slot = (byte)(bitstream_read_number(stream, k_unit_weapon_slot_bits) - 1);
		update->desired_secondary_slot = (byte)(bitstream_read_number(stream, k_unit_weapon_slot_bits) - 1);
		*flags |= k_unit_update_weapon_set;
		if (update->desired_primary_slot != NONE && update->desired_primary_slot == update->desired_secondary_slot)
			is_valid = false;
		// Three bits encode NONE and slots 0 through 6. A unit has only slots 0 through 3.
		// The console accepts slots 4 through 6 if the hands select different slots. The port rejects them to prevent
		// reads past the array.
		PORT_SET_IF(update->desired_primary_slot >= k_unit_weapon_slot_count ||
			update->desired_secondary_slot >= k_unit_weapon_slot_count, is_valid, false);
	}

	// Each slot can carry a new weapon, new ammunition or both.
	long slot_index = 0;
	do
	{
		if (stream_read_bit(stream))
		{
			update->weapons[slot_index].definition_index = unit_update_read_weapon_definition(stream);
			update->weapons[slot_index].objective_index = (short)(bitstream_read_number(stream, k_unit_objective_bits) - 1);
			*flags |= 1 << (slot_index + k_unit_first_weapon_type_field);
			is_valid = is_valid && (update->weapons[slot_index].objective_index == NONE ||
				(update->weapons[slot_index].objective_index >= 0 &&
				update->weapons[slot_index].objective_index < k_objective_slot_count));
		}
		if (stream_read_bit(stream))
		{
			update->weapons[slot_index].loaded_round_count = (short)bitstream_read_number(stream, k_loaded_round_bits);
			update->weapons[slot_index].reserve_round_count = (short)bitstream_read_number(stream, k_reserve_round_bits);
			update->weapons[slot_index].battery_used_fraction = event_dequantize_real(
				bitstream_read_number(stream, k_seven_bit_fraction_bits), k_seven_bit_fraction_maximum, 0.0f, 1.0f);
			*flags |= 1 << (slot_index + k_unit_first_weapon_state_field);
		}
		++slot_index;
	} while (slot_index < k_unit_weapon_slot_count);

	// Both grenade counts travel together as bytes.
	if (stream_read_bit(stream))
	{
		bitstream_read_buffer(stream, update->grenade_counts, k_grenade_counts_bits);
		*flags |= k_unit_update_grenades;
		long grenade_type = 0;
		do
		{
			is_valid = is_valid && (char)update->grenade_counts[grenade_type] >= 0;
			++grenade_type;
		} while (grenade_type < k_unit_grenade_type_count);
	}

	// Camouflage has a presence bit and a separate on/off bit.
	// The next two bits are read in place to match the original's code.
	// On the console a read right at capacity takes a bit past the end before the final check fails (STREAM_HOLDS_BIT).
	long capacity = stream->size_in_bytes;
	capacity <<= k_bits_per_byte_shift;
	long position = stream->bit_position;
	bool has_camouflage_update = false;
	if (STREAM_HOLDS_BIT(position, capacity))
		has_camouflage_update = (stream->data[position / CHAR_BIT] & (1 << (position % CHAR_BIT))) != 0;
	stream->bit_position = position + 1;
	if (has_camouflage_update)
	{
		long next_position = stream->bit_position;
		bool active = false;
		if (STREAM_HOLDS_BIT(next_position, capacity))
			active = (stream->data[next_position / CHAR_BIT] & (1 << (next_position % CHAR_BIT))) != 0;
		stream->bit_position = next_position + 1;
		update->has_active_camouflage = active;
		update->camouflage_strength = event_dequantize_real(
			bitstream_read_number(stream, k_camouflage_bits), k_camouflage_maximum, 0.0f, 1.0f);
		update->camouflage_fade_rate = event_dequantize_real(
			bitstream_read_number(stream, k_camouflage_bits), k_camouflage_maximum, 0.0f, 1.0f);
		*flags |= k_unit_update_camouflage;
	}

	if (is_valid && stream->bit_position <= stream->size_in_bytes * CHAR_BIT)
		return true;
	return false;
}

// Writes a value times a scale, rounded to a whole number.
static __forceinline void stream_write_scaled_real(s_bitstream *stream, real value, real scale, long bits)
{
	real scaled_value = value * scale;
	long rounded_value;
	__asm
	{
		fld scaled_value
		fistp rounded_value
	}
	bitstream_write_number(stream, rounded_value, bits);
}

// Returns true if the receiving machine knows the entity identified by handle.
// This declaration keeps the call in write_update out of line to match the original's code.
__declspec(noinline) bool replication_entity_is_known_to_peer(c_replication_entity_channel *channel, long handle);

// Writes a value in the given number of bits. Oversized values still reach bitstream_write_number
// after a warning is formatted but never displayed. This helper and stream_append_bit copy
// stream_write_checked and stream_write_bit to match the original's code.
static __forceinline void unit_update_write_checked(s_bitstream *stream, dword value, long bits)
{
	if (bits < (long)sizeof(dword) * CHAR_BIT && value >= (dword)(1 << bits))
	{
		char message[k_stream_warning_buffer_bytes];
		message[0] = 0;
		csprintf_256(message, "%u exceeds max value of %u", value, 1 << bits);
	}
	bitstream_write_number(stream, value, bits);
}

// Writes a flag if there is room for it. The buffer must start cleared because a false flag
// leaves the bit untouched. The position advances even if there is no room.
static __forceinline void stream_append_bit(s_bitstream *stream, bool value)
{
	if ((stream->size_in_bytes << k_bits_per_byte_shift) - stream->bit_position >= 1 && value)
		stream->data[stream->bit_position / CHAR_BIT] |= (byte)(1 << (stream->bit_position % CHAR_BIT));
	stream->bit_position++;
}

// The limit on inlining matches the original's code.
#pragma inline_depth(1)

// Writes the unit update and returns true if the common object update succeeds and there is room
// for the unit's presence bits and the reserved bits. Writes the common object fields first.
// Adds to written_flags only the groups that fit and were not taken back. Can succeed without writing any
// requested group. observers is the address of the receiving machine's s_replication_observer_set, or zero.
// With observers, defers the seat assignment until that machine knows the vehicle entity.
// @retail 0x9dfc0
bool c_unit_type::write_update(long is_creation, long requested_flags, dword *written_flags, long state_size,
	long state, long observers, long output_stream, long reserved_bits)
{
	bool result = false;
	long object_reserved_bits = reserved_bits + k_unit_extra_field_count;
	if (simulation_object_write_update(is_creation, requested_flags & k_object_update_mask, written_flags,
		state, output_stream, should_keep_position_inside_world(), object_reserved_bits))
	{
		s_flags_writer writer;
		s_bitstream *stream = (s_bitstream *)output_stream;
		s_simulation_unit_state const *update = (s_simulation_unit_state const *)state;
		flags_writer_initialize(&writer, stream, k_object_update_field_count, k_unit_extra_field_count,
			requested_flags & k_unit_extra_fields_mask, reserved_bits);
		long slot_index;
		if (writer.space)
		{
			// The player and actor share a group but have separate presence bits.
			if (flags_writer_begin(&writer, k_unit_control_field, "control-exists"))
			{
				bitstream_write_flag(stream, update->controlling_player_index != NONE);
				if (update->controlling_player_index != NONE)
					unit_update_write_checked(stream, update->controlling_player_index, k_unit_controller_bits);
				bitstream_write_flag(stream, update->actor_slot_index != NONE);
				if (update->actor_slot_index != NONE)
					unit_update_write_checked(stream, update->actor_slot_index, k_unit_controller_bits);
			}
			flags_writer_end(&writer);

			// With observers, omit the seat assignment if the receiver does not know the vehicle.
			if (flags_writer_begin(&writer, k_unit_vehicle_field, "parent-vehicle-exists"))
			{
				long vehicle_identifier = update->vehicle_entity_index;
				bool vehicle_known = true;
				// The entity channel belongs to the view of the machine that gets the update.
				if (vehicle_identifier != NONE && observers)
					vehicle_known = replication_entity_is_known_to_peer(
						OBSERVERS_ENTITY_CHANNEL(observers),
						vehicle_identifier);
				if (vehicle_known)
				{
					bitstream_write_flag(stream, vehicle_identifier != NONE);
					if (update->vehicle_entity_index != NONE)
					{
						simulation_write_entity_identifier(update->vehicle_entity_index, stream);
						bitstream_write_number_checked(stream, update->seat_index, k_unit_seat_bits);
					}
				}
				else
					writer.discarded = (1 << writer.index) | writer.discarded;
			}
			flags_writer_end(&writer);

			// Send the desired aim and the requested weapon for each hand.
			if (flags_writer_begin(&writer, k_unit_aim_field, "desired-aiming-vector-exists"))
				bitstream_write_direction(stream, &update->desired_aim_direction);
			flags_writer_end(&writer);
			if (flags_writer_begin(&writer, k_unit_weapon_set_field, "desired-weapon-set-exists"))
			{
				unit_update_write_checked(stream, update->weapon_selection_version + 1, k_unit_weapon_set_bits);
				unit_update_write_checked(stream, update->desired_primary_slot + 1, k_unit_weapon_slot_bits);
				unit_update_write_checked(stream, update->desired_secondary_slot + 1, k_unit_weapon_slot_bits);
			}
			flags_writer_end(&writer);

			// The mask groups all four definitions before all four ammunition states.
			// The stream interleaves them by slot, with a separate presence bit for each.
			slot_index = 0;
			do
			{
				// The loaded count immediately precedes the reserve count. This pointer into the record
				// keeps the original address calculation for the loaded rounds.
				short const *round_counts = &update->weapons[slot_index].loaded_round_count;
				if (flags_writer_begin(&writer, slot_index + k_unit_first_weapon_type_field, "weapon-type-exists"))
				{
					scenario_definition_index_encode(update->weapons[slot_index].definition_index, stream);
					unit_update_write_checked(stream, update->weapons[slot_index].objective_index + 1, k_unit_objective_bits);
				}
				flags_writer_end(&writer);
				if (flags_writer_begin(&writer, slot_index + k_unit_first_weapon_state_field, "weapon-state-exists"))
				{
					unit_update_write_checked(stream, round_counts[0], k_loaded_round_bits);
					// This form stands to match the original's code.
					unit_update_write_checked(stream, round_counts[1], k_reserve_round_bits);
					stream_write_scaled_real(stream, update->weapons[slot_index].battery_used_fraction,
						k_seven_bit_fraction_scale, k_seven_bit_fraction_bits);
				}
				flags_writer_end(&writer);
				++slot_index;
			} while (slot_index < k_unit_weapon_slot_count);

			// Finish with grenade counts and the camouflage fade.
			if (flags_writer_begin(&writer, k_unit_grenades_field, "grenade-counts-exists"))
				bitstream_write_buffer(stream, update->grenade_counts, k_grenade_counts_bits);
			flags_writer_end(&writer);
			if (flags_writer_begin(&writer, k_unit_camouflage_field, "active-camo-exists"))
			{
				stream_append_bit(stream, update->has_active_camouflage != 0);
				stream_write_scaled_real(stream, update->camouflage_strength, k_camouflage_scale, k_camouflage_bits);
				stream_write_scaled_real(stream, update->camouflage_fade_rate, k_camouflage_scale, k_camouflage_bits);
			}
			flags_writer_end(&writer);

			// Report only the groups that fit and were kept.
			*written_flags |= writer.written;
			result = true;
		}
	}
	return result;
}
#pragma inline_depth(255)

// Applies the received fields to the unit. Only a distributed client tries to follow
// the recorded controller and seat assignments.
// @retail 0x9d950
void c_unit_type::apply_fields_to_object(long object_index, long flags, long state_size, long state)
{
	dword update_flags = flags;
	s_simulation_unit_state *update = (s_simulation_unit_state *)state;
	if (update_flags & k_object_update_mask)
		simulation_object_apply_state(this, update_flags & k_object_update_mask, object_index, state);

	// Resolve the player slot to a live player or NONE before switching controllers.
	if (update_flags & k_unit_control_flag)
	{
		long player_handle = NONE;
		if (datum_get_absolute_inlined(g_player_records, update->controlling_player_index))
			player_handle = data_datum_index(g_player_records, update->controlling_player_index);
		long actor_slot_index = update->actor_slot_index;
		s_unit_record *controlled_unit = (s_unit_record *)OBJECT_DATUM_AT(object_index);
		controlled_unit->replicated_player_index = player_handle;
		controlled_unit->replicated_actor_slot_index = actor_slot_index;
		unit_follow_network_controller(object_index);
	}

	// Check the parent and seat together before moving the rider.
	if (update_flags & k_unit_vehicle_flag)
	{
		long vehicle_index = simulation_entity_get_object(update->vehicle_entity_index);
		short vehicle_seat_index = update->seat_index;
		if (vehicle_index != NONE)
		{
			s_unit_record *vehicle = (s_unit_record *)OBJECT_DATUM_AT(vehicle_index);
			// Clear the seat assignment if the parent is not a unit or lacks this seat.
			if (!((1 << vehicle->object_type) & k_object_unit_mask) || vehicle_seat_index < 0 ||
				vehicle_seat_index >=
					((s_unit_definition *)g_tag_instances[vehicle->definition_index & k_tag_index_mask].bytes)->unit.seats.count)
			{
				vehicle_index = NONE;
				vehicle_seat_index = NONE;
			}
		}
		else if (vehicle_seat_index != NONE)
			vehicle_seat_index = NONE;
		s_unit_record *seated_unit = (s_unit_record *)OBJECT_DATUM_AT(object_index);
		seated_unit->replicated_parent_index = vehicle_index;
		seated_unit->replicated_seat_index = vehicle_seat_index;
		unit_follow_network_seat(object_index);
	}

	// Apply aim and record the weapon selection before replacing any weapons.
	if (update_flags & k_unit_aim_flag)
		unit_set_aim_and_look(object_index, &update->desired_aim_direction);
	if (update_flags & k_unit_update_weapon_set)
	{
		s_unit_record *armed_unit = (s_unit_record *)OBJECT_DATUM_AT(object_index);
		long weapon_selection = update->desired_weapon_set;
		armed_unit->desired_weapon_set = weapon_selection;
		armed_unit->weapon_set_version = armed_unit->weapon_selection_version;
	}

	// Accept an empty slot or a valid weapon definition. The replacement takes the weapon set
	// version and the selected slot for each hand together in one dword.
	long slot_index = 0;
	dword definition_flag;
	do
	{
		s_simulation_unit_weapon_state const *weapon = &update->weapons[slot_index];
		definition_flag = update_flags & (1 << (slot_index + k_unit_first_weapon_type_field));
		if (definition_flag)
		{
			long weapon_definition_index = weapon->definition_index;
			if (weapon_definition_index == NONE || cache_tag_get_in_group(_tag_code_weapon, weapon_definition_index))
				unit_replace_slot_weapon(object_index, slot_index, weapon->definition_index,
					weapon->objective_index, (dword const *)&update->desired_weapon_set);
		}
		// A weapon type update also tries to apply ammunition and battery use without a weapon state update.
		// If the slot is empty after replacement, the ammunition helper does nothing.
		if ((update_flags & (1 << (slot_index + k_unit_first_weapon_type_field))) ||
			(update_flags & (1 << (slot_index + k_unit_first_weapon_state_field))))
			unit_update_weapon_ammunition(object_index, weapon->loaded_round_count, weapon->reserve_round_count,
				weapon->battery_used_fraction, slot_index);
		++slot_index;
	} while ((dword)slot_index < k_unit_weapon_slot_count);

	// The two grenade counts arrive as unsigned bytes. The unit stores them in a char array.
	if (update_flags & k_unit_update_grenades)
	{
		s_unit_record *grenade_carrier = (s_unit_record *)OBJECT_DATUM_AT(object_index);
		long grenade_type = 0;
		do
		{
			((byte *)grenade_carrier->grenade_counts)[grenade_type] = update->grenade_counts[grenade_type];
			++grenade_type;
		} while (grenade_type < k_unit_grenade_type_count);
	}

	// Start or end camouflage before applying the received fade rate.
	if (update_flags & k_unit_update_camouflage)
	{
		s_unit_record *unit = (s_unit_record *)OBJECT_DATUM_AT(object_index);
		// The first store sets unit->camouflage_strength to the received strength. On activation the second
		// sets camouflaged_unit->camouflage_fade_rate to k_initial_camouflage_fade_rate until the final store.
		// These byte-based stores keep the object table reloads between changes.
		*(real *)((byte *)unit + offsetof(s_unit_record, camouflage_strength)) = update->camouflage_strength;
		if (update->has_active_camouflage)
		{
			s_unit_record *camouflaged_unit = (s_unit_record *)OBJECT_DATUM_AT(object_index);
			camouflaged_unit->state_flags |= k_unit_camouflage_active;
			*(real *)((byte *)camouflaged_unit + offsetof(s_unit_record, camouflage_fade_rate)) =
				k_initial_camouflage_fade_rate;
			s_unit_record *replicated_unit = (s_unit_record *)OBJECT_DATUM_AT(object_index);
			if (replicated_unit->replication_entity_index != NONE)
				simulation_entity_mark_changed(replicated_unit->replication_entity_index, k_unit_update_camouflage);
		}
		else
			unit_end_active_camouflage(object_index, k_camouflage_end_rate);
		// The received rate replaces the one that was set just above.
		unit->camouflage_fade_rate = update->camouflage_fade_rate;
	}
}
