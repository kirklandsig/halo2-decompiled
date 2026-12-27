// The weapons that a unit is to hold, which the host sends. Each hand's slot comes in three bits, which reach 6, and a unit
// has four.
// @with src/bitstream_reading_and_writing.cpp

#include "../../../src/simulation_unit_entity_update.cpp"
#include "limits.h"

bool simulation_object_read_update(dword *, long, s_bitstream *, c_object_type_definition const *) { return true; }

/* takes returns true if the game accepts the update and reads both weapon slots back unchanged.
   The last bit says whether a camouflage update follows. If whole is true, the message ends just
   after that bit. Otherwise it ends just before it. */
enum { BEFORE_THE_WEAPONS = 3, BEHIND_THEM = 2 * k_unit_weapon_slot_count + 1, BYTES = 8 };
static s_unit_entity_update update;

static bool takes(long primary, long secondary, bool whole)
{
	static long definition[16];
	unsigned char *packet = memory_before_a_wall(BYTES);
	long const bits = BEFORE_THE_WEAPONS + 1 + k_unit_weapon_set_bits + 2 * k_unit_weapon_slot_bits + BEHIND_THEM;
	long const start = BYTES * k_stream_bits_per_byte - bits - whole;
	dword flags = 0;
	s_bitstream stream;

	stream_set_buffer(&stream, packet, BYTES);
	stream.mode = _bitstream_mode_writing;
	stream.bit_position = start + BEFORE_THE_WEAPONS;
	bitstream_write_number(&stream, 1, 1);
	bitstream_write_number(&stream, 0, k_unit_weapon_set_bits);
	bitstream_write_number(&stream, primary + 1, k_unit_weapon_slot_bits);
	bitstream_write_number(&stream, secondary + 1, k_unit_weapon_slot_bits);
	stream.mode = _bitstream_mode_reading;
	stream.bit_position = start;
	return ((c_unit_type *)definition)->c_unit_type::read_update(0, &flags, sizeof(update), (long)&update, &stream) &&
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
