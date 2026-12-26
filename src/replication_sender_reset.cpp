// @flags /O2 /Ob1 /Gr
// Clears outstanding packets and queued events for every attached event sender.

#include "base_definitions.h"
#include "replication_sender_reset.h"
#include "replication_entity_channel.h"

struct s_sender_tables
{
	byte unknown00[0xc];
	s_sender *tables[k_replication_entity_channel_count];
};

// @retail 0x89dc0
void replication_table_clear_senders(s_sender_tables *senders)
{
	for (long i = 0; i < k_replication_entity_channel_count; i++)
	{
		if (senders->tables[i])
			replication_event_channel_clear(senders->tables[i]);
	}
}
