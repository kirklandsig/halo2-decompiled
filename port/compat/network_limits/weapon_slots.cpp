// Tests that the reader rejects a weapon slot the unit lacks and an update missing its last bit.
// The host sends three bits for each hand. They can name slot 6, but a unit has only four slots.
// The last bit says whether a camouflage update follows.
// @with src/base/bitstream_reading_and_writing.cpp

#include "../../../src/network/simulation/simulation_unit_entity_update.cpp"
#include "limits.h"

bool simulation_object_read_update(dword *, long, s_bitstream *, c_object_type_definition const *) { return true; }

enum
{
	BYTES = 8,
	CONTROL_FLAG_BITS = 1,
	SEAT_FLAG_BITS = 1,
	DIRECTION_FLAG_BITS = 1,
	WEAPON_SET_FLAG_BITS = 1,
	WEAPON_AND_OBJECTIVE_FLAG_BITS = 1,
	AMMUNITION_FLAG_BITS = 1,
	GRENADE_FLAG_BITS = 1,
	BEFORE_WEAPON_SET = CONTROL_FLAG_BITS + SEAT_FLAG_BITS + DIRECTION_FLAG_BITS,
	WEAPON_SET_BITS = WEAPON_SET_FLAG_BITS + k_unit_weapon_set_bits + 2 * k_unit_weapon_slot_bits,
	FLAGS_PER_SLOT = WEAPON_AND_OBJECTIVE_FLAG_BITS + AMMUNITION_FLAG_BITS,
	AFTER_WEAPON_SET = k_unit_weapon_slot_count * FLAGS_PER_SLOT + GRENADE_FLAG_BITS
};

static s_simulation_unit_state update;

/* Returns true if the game accepts the update and reads both weapon slots back unchanged.
   The last bit says whether a camouflage update follows. If whole is true, the message ends just
   after that bit. Otherwise it ends just before it. */
static bool takes(long primary, long secondary, bool whole)
{
	static c_unit_type definition;
	unsigned char *packet = memory_before_a_wall(BYTES);
	long const bits = BEFORE_WEAPON_SET + WEAPON_SET_BITS + AFTER_WEAPON_SET;
	long const start = BYTES * k_stream_bits_per_byte - bits - whole;
	dword flags = 0;
	s_bitstream stream;

	stream_set_buffer(&stream, packet, BYTES);
	stream.mode = _bitstream_mode_writing;
	stream.bit_position = start + BEFORE_WEAPON_SET;
	bitstream_write_number(&stream, 1, WEAPON_SET_FLAG_BITS);
	bitstream_write_number(&stream, 0, k_unit_weapon_set_bits);
	bitstream_write_number(&stream, primary + 1, k_unit_weapon_slot_bits);
	bitstream_write_number(&stream, secondary + 1, k_unit_weapon_slot_bits);
	stream.mode = _bitstream_mode_reading;
	stream.bit_position = start;
	return definition.read_update(0, &flags, sizeof(update), (long)&update, &stream) &&
		update.desired_primary_slot == primary && update.desired_secondary_slot == secondary;
}

static void port_test(void)
{
	limit_check(takes(0, NONE, true) && takes(NONE, NONE, true) && takes(2, k_unit_weapon_slot_count - 1, true),
		"slots that a unit has, or none, are taken");
	limit_check(!takes(k_unit_weapon_slot_count, NONE, true) && !takes(6, NONE, true), "a fifth slot for the first hand is refused");
	limit_check(!takes(0, k_unit_weapon_slot_count, true) && !takes(NONE, 6, true), "and for the second");
	limit_check(!takes(0, NONE, false), "a message that lacks its last bit is refused");
}
