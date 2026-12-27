// Tests which groups the game accepts for multiplayer events such as a kill or a captured flag.
// Nine groups have text and sound responses. Their numbers run from 0 through 10 with gaps at 5 and 7.
// The four bits in the message can name any number from 0 through 15.
// @with src/bitstream_reading_and_writing.cpp

#include "../../../src/simulation_item_events.cpp"
#include "limits.h"

/* Tells whether the game accepts an event of this group and reads back the same group. */
static bool takes(long group)
{
	static byte packet[64];
	static long definition[16];
	s_event event;
	s_bitstream stream;

	/* Bits that are set after the group and the kind of event stand for no player, no team and no count. */
	memset(packet, 0xff, sizeof(packet));
	packet[0] = (byte)(0xf0 | group);
	stream_set_buffer(&stream, packet, sizeof(packet));
	bitstream_begin_reading(&stream);
	stream.error = false;
	return ((c_game_engine_event *)definition)->c_game_engine_event::decode(sizeof(event), &event, &stream) && event.type == group;
}

static void port_test(void)
{
	bool known = true, unknown = false;
	for (long group = 0; group < 1 << k_event_type_bits; group++)
	{
		if (group == 5 || group == 7 || group >= k_game_event_group_count)
			unknown = unknown || takes(group);
		else
			known = known && takes(group);
	}
	limit_check(known, "an event of a group that the game knows is taken");
	limit_check(!unknown, "one of any other group is refused");
}
