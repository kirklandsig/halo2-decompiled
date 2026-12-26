/* Resets the events waiting to reach other machines when the simulation clears the world. */

#ifndef REPLICATION_SENDER_RESET_H
#define REPLICATION_SENDER_RESET_H

struct s_replication_event_queue;

/* Drops queued and in-flight events and releases their holds on entities. Senders stay attached.
   Each sender's event counts return to zero, but its packet count stays unchanged. */
void __fastcall replication_table_clear_senders(s_replication_event_queue *queue);

#endif
