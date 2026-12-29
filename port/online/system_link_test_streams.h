/* Checks that the whole-game join and game tests see at least one active
   message stream and that every active stream points to the game's message
   type table. network_message_stream_allocate at 0x82150 stores the address
   of g_network_runtime_objects.known_message_types in each stream's codec_table.
   Loading a map rebuilds the streams if the memory stage changes.
   system_link_test.cpp starts to look at the streams marked m_active once the
   network's memory is set up, system_link_game_test_run.h once the main menu
   is loaded. Both look before each frame's network update.
   The join test checks the totals at the end on the host. The client
   checks them only if it starts the join.
   The game test checks the running totals after the timed frames in each map. */
#ifndef PORT_ONLINE_SYSTEM_LINK_TEST_STREAMS_H
#define PORT_ONLINE_SYSTEM_LINK_TEST_STREAMS_H

#include "link_connection.h"
#include "network_configuration_records.h"
#include "network_lifecycle.h"
#include "test_checks.h"

static long streams_active_most;           /* at once */
static long streams_other_frames;          /* the frames that found one naming anything else */

static void look_at_streams(void)
{
	long active = 0, other = 0;
	for (long i = 0; i < g_link_connection_capacity; i++)
	{
		s_network_stream_header *stream = network_message_stream_get(i);
		if (!stream->m_active)
			continue;
		active++;
		if (stream->codec_table != &g_network_runtime_objects.known_message_types)
		{
			if (!other && !streams_other_frames)
				printf("%sstream %ld names the message types at %p, not g_network_runtime_objects.known_message_types at %p\n",
					who, i, stream->codec_table, (void *)&g_network_runtime_objects.known_message_types);
			other++;
		}
	}
	if (active > streams_active_most)
		streams_active_most = active;
	if (other)
		streams_other_frames++;
}

static void check_streams(void)
{
	printf("%sthe streams: %ld active at most; %ld frame(s) found one naming other message types\n", who,
		streams_active_most, streams_other_frames);
	check(streams_active_most > 0 && streams_other_frames == 0,
		"each stream network_message_stream_allocate 0x82150 hands out names the message types g_network_runtime_objects.known_message_types by its address");
}

#endif
