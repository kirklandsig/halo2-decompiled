// Tests that the reader accepts only breakable surface groups 0 through 7.
// Each group holds 32 surfaces, such as window panes. A map has room for eight groups.
// The message uses a signed 16-bit number, so it can also name a negative group.
// @with src/base/bitstream_reading_and_writing.cpp

#include "../../../src/network/simulation/simulation_unit_events.cpp"
#include "limits.h"
#include <stdint.h>

/* Tells whether the game accepts this breakable surface group number and reads it back unchanged. */
static bool takes(long group)
{
	alignas(short) static byte packet[16];
	static c_breakable_surface_group_entity_definition definition;
	short read = 0;
	s_bitstream stream;

	*(short *)packet = (short)group;
	stream_set_buffer(&stream, packet, sizeof(packet));
	bitstream_begin_reading(&stream);
	return definition.read_creation_data(sizeof(read), &read, &stream) && read == group;
}

static void port_test(void)
{
	long const groups = s_breakable_surface_slot_tables::k_surface_group_count;

	limit_check(takes(0) && takes(groups - 1), "the first group and the last are taken");
	limit_check(!takes(groups) && !takes(INT16_MAX), "one after the last is refused");
	limit_check(!takes(-2) && !takes(INT16_MIN), "less than minus one is refused");
}
