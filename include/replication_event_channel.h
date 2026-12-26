/* Replication events, simulation entities and stream fragments share the network heap.
   simulation_event_dispatch_and_controls.h declares the event channel itself. */

#ifndef REPLICATION_EVENT_CHANNEL_H
#define REPLICATION_EVENT_CHANNEL_H

/* Requests size bytes. On failure, compacts the heap and retries once. Returns NULL if the block still does not
   fit. */
void *__fastcall network_heap_allocate(long size);

#endif
