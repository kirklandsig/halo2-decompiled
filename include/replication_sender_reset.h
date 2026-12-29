/* Drops the events that still have to reach the other machines, before a distributed game starts again
   (simulation_world_reset_replication). In a distributed game the host sends the others events and entities. */

#ifndef REPLICATION_SENDER_RESET_H
#define REPLICATION_SENDER_RESET_H

struct s_replication_event_queue;

/* Drops queued and in-flight events and releases their holds, which can keep entities from deletion.
   The senders, one event channel for each other machine, stay attached to the queue.
   Each sender's event counts return to zero, but its packet count stays unchanged. */
void __fastcall replication_event_queue_clear_events(s_replication_event_queue *queue);

#endif
