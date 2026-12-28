// The voices of other players. The packet says how many talkers follow and does not have to hold them all.

#include "../../../src/network_voice.cpp"
#include "limits.h"

static s_voice_channels channels;

/* Check that the reader returns without crossing the guard page after the packet.
   A return does not tell us how many bytes it read. */
static void check_talkers(byte *packet, byte count, char const *what)
{
	((s_voice_wire_header *)packet)->channel_count = count;
	voice_channels_read_packet(&channels, packet, k_smallest_voice_packet_size);
	limit_check(true, what);
}

static void port_test(void)
{
	byte *packet = memory_before_a_wall(k_smallest_voice_packet_size);

	channels.initialized = true;
	packet[k_voice_header_size + offsetof(s_voice_channel_header, entry_count)] = 1;
	check_talkers(packet, 1, "a packet with one talker is read to its end");
	check_talkers(packet, 2, "one that promises a second talker is not read on past its end");
	check_talkers(packet, k_voice_player_slots - 1, "nor one that promises 15");
}
