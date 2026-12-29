// @flags /O2 /Ob1 /Gr
// Drops the events waiting to reach other machines. A sender is the event channel to one other machine
// (c_replication_event_channel). The senders of a world share one event queue.

#include "base_definitions.h"
#include "replication_sender_reset.h"
#include "replication_entity_channel.h"
#include "simulation_event_dispatch_and_controls.h"

// Clears queued and in-flight events for every sender, leaving the senders attached to the world's queue.
// Each sender keeps its packet count.
// @retail 0x89dc0
void replication_event_queue_clear_events(s_replication_event_queue *queue)
{
	for (long view_index = 0; view_index < k_event_channel_count; view_index++)
	{
		if (queue->senders[view_index])
			replication_event_channel_clear(queue->senders[view_index]);
	}
}
