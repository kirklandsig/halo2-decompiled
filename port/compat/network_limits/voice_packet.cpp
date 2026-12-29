// Tests that the reader of voice packets stays inside a packet that promises more talkers than it holds.
// A packet carries the voices of other players. It says how many talkers follow and does not have to hold them all.

#include "../../../src/sound/network_voice.cpp"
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
	check_talkers(packet, 1, "the reader returns from a packet with one talker without a read past its end");
	check_talkers(packet, 2, "and from one that promises a second talker");
	check_talkers(packet, k_voice_player_slots - 1, "and from one that promises 15");
}
