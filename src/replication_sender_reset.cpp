// @flags /O2 /Ob1 /Gr
// Clears outstanding packets and queued events for every attached event sender.

#include "base_definitions.h"
#include "replication_sender_reset.h"
#include "replication_entity_channel.h"
#include "simulation_event_dispatch_and_controls.h"

// @retail 0x89dc0
void replication_table_clear_senders(s_replication_event_queue *queue)
{
	for (long i = 0; i < k_event_channel_count; i++)
	{
		if (queue->senders[i])
			replication_event_channel_clear(queue->senders[i]);
	}
}
