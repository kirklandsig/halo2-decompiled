/* Sends queued events to one machine and dispatches received events. */

#ifndef REPLICATION_EVENT_CHANNEL_H
#define REPLICATION_EVENT_CHANNEL_H

/* Allocates a block from the network heap, compacting the heap and trying again when there is no room. */
void *__fastcall network_heap_allocate(long size);

#endif
