// @flags /O2 /Ob1 /Gr
// Clears outstanding packets and queued events for every attached event sender.

#include "base_definitions.h"
#include "replication_sender_reset.h"

struct s_sender;
void replication_event_channel_clear(s_sender *self);

struct s_sender_tables
{
	byte unknown00[0xc];
	s_sender *tables[15];
};

// @retail 0x89dc0
void replication_table_clear_senders(s_sender_tables *senders)
{
	for (long i = 0; i < 15; i++)
	{
		if (senders->tables[i])
			replication_event_channel_clear(senders->tables[i]);
	}
}
