/* Declares the function that allocates from the network heap (g_network_heap in globals.h). Events and entities that
   the machines of a game send each other share this heap with the fragments of network streams. The function is in
   replication_event_channel.cpp. replication_entity_channel.h has network_heap_allocate_inline, which does the same. */

#ifndef NETWORK_HEAP_H
#define NETWORK_HEAP_H

/* Allocates size bytes from the network heap and returns the block. If there is no room, compacts the heap and tries
   once more. Returns NULL if the block still does not fit. */
void *__fastcall network_heap_allocate(long size);

#endif
