/* Each network memory stage owns the connections, heap and simulation views.
   The simulation assigns the same entity and event numbers on every machine. */

#ifndef NETWORK_MEMORY_DISPOSE_H
#define NETWORK_MEMORY_DISPOSE_H

#include "base_definitions.h"

/* Bytes reserved in the replication pool for each simulation view. */
enum { k_simulation_distributed_view_size = 0xad30 };

class c_replication_view_storage;
struct s_simulation_definition_registry;
struct s_simulation_distribution_dispatchers;
struct s_record_pool;

extern s_simulation_distribution_dispatchers *g_simulation_distribution;
extern s_record_pool *g_simulation_distributed_views;
extern s_record_pool *g_simulation_views;
extern void *g_network_heap_memory;
extern long g_simulation_view_capacity;
extern byte g_simulation_distribution_available;
extern long g_network_memory_size;  /* requested bytes before page rounding */
extern long g_network_memory_start;
extern long g_network_memory_end;  /* first address past the highest allocation */

/* Connections close before the view pools become invalid. The physical memory stage reclaims the blocks
   for the pools, connections, streams and heap together. */
void __fastcall network_memory_dispose(void);

/* Allocate a view and return its index. A full pool gives NONE and two null pointers. Replication storage
   uses the same index and salt, or stays null in stages without replication. */
long __fastcall simulation_view_allocate(void **allocated_view, c_replication_view_storage **out_storage);

/* The slots assign type numbers to 17 entities and 26 events. The simulation uses the same numbers to look
   up their priorities and timeouts in the network configuration. */
void __stdcall simulation_definitions_register(
	s_simulation_definition_registry *registry, long *entity_count, long *event_count);

#endif
