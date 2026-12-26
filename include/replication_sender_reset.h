/* Clears outstanding packets and queued events for every attached event sender. */

#ifndef REPLICATION_SENDER_RESET_H
#define REPLICATION_SENDER_RESET_H

struct s_replication_event_queue;

void __fastcall replication_table_clear_senders(s_replication_event_queue *queue);

#endif
