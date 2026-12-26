/* Resets the events waiting to reach other machines when the simulation clears the world. */

#ifndef REPLICATION_SENDER_RESET_H
#define REPLICATION_SENDER_RESET_H

struct s_replication_event_queue;

/* Drops queued and in-flight events and releases their holds on entities. Senders stay attached. */
void __fastcall replication_table_clear_senders(s_replication_event_queue *queue);

#endif
