// A group of 32 surfaces that can break, such as the panes of a window. A map has room for eight groups, and the
// message names one by a number of 16 bits, which can also lie below zero.
// @with src/bitstream_reading_and_writing.cpp

#include "../../../src/simulation_unit_events.cpp"
#include "limits.h"

/* Tells whether the game accepts this breakable surface group number and reads it back unchanged. */
static bool takes(long group)
{
	static byte packet[16];
	static long definition[16];
	short read = 0;
	s_bitstream stream;

	*(short *)packet = (short)group;
	stream_set_buffer(&stream, packet, sizeof(packet));
	bitstream_begin_reading(&stream);
	return ((c_breakable_surface_group_entity_definition *)definition)->c_breakable_surface_group_entity_definition::read_creation_data(
		sizeof(read), &read, &stream) && read == group;
}

static void port_test(void)
{
	long const groups = s_breakable_surface_slot_tables::k_surface_group_count;

	limit_check(takes(0) && takes(groups - 1), "the first group and the last are taken");
	limit_check(!takes(groups) && !takes(0x7fff), "one after the last is refused");
	limit_check(!takes(-2) && !takes(-0x8000), "one below zero is refused");
}
