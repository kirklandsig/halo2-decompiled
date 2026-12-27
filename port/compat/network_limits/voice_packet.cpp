// The voices of other players. The packet says how many talkers follow and does not have to hold them all.

#include "../../../src/network_voice.cpp"
#include "limits.h"

static void port_test(void)
{
	long const size = k_voice_header_size + k_voice_channel_header_size + k_voice_entry_size;
	byte *packet = memory_before_a_wall(size);
	static s_voice_channels channels;

	/* A return proves the reader did not cross the guard page. It does not tell us how many bytes it read. */
	channels.initialized = true;
	((s_voice_wire_header *)packet)->channel_count = 1;
	packet[k_voice_header_size + offsetof(s_voice_channel_header, entry_count)] = 1;
	voice_channels_read_packet(&channels, packet, size);
	limit_check(true, "a packet with one talker is read to its end");
	((s_voice_wire_header *)packet)->channel_count = 2;
	voice_channels_read_packet(&channels, packet, size);
	limit_check(true, "one that promises a second talker is not read on past its end");
	((s_voice_wire_header *)packet)->channel_count = 15;
	voice_channels_read_packet(&channels, packet, size);
	limit_check(true, "nor one that promises 15");
}
