/* Network memory for a stage (e_game_memory_stage, the game's memory division for one kind of game):
   connections, heap and simulation views. A view is the simulation's record of one other machine.
   This header also declares simulation_definitions_register, which fills the registry's tables of entity and
   event types. The type numbers are the same on every machine, and the tables outlast the stages. */

#ifndef NETWORK_MEMORY_DISPOSE_H
#define NETWORK_MEMORY_DISPOSE_H

#include "base_definitions.h"

/* Bytes reserved in the replication pool for each simulation view. */
enum { k_simulation_distributed_view_size = 0xad30 };

class c_replication_view_storage;
struct s_simulation_definition_registry;
struct s_simulation_distribution_dispatchers;
struct s_record_pool;

/* g_simulation_views holds the views for this stage. When g_simulation_distribution_available is set,
   g_simulation_distributed_views holds their replication data and g_simulation_distribution holds the
   entity table and event dispatcher. Both pools use the same view indices and capacity. */
extern s_simulation_distribution_dispatchers *g_simulation_distribution;
extern s_record_pool *g_simulation_distributed_views;
extern s_record_pool *g_simulation_views;
extern void *g_network_heap_memory;
extern long g_simulation_view_capacity;
extern byte g_simulation_distribution_available;
extern long g_network_memory_size;  /* requested bytes before page rounding */
extern long g_network_memory_start;
extern long g_network_memory_end;  /* first address past the highest allocation */

/* Release what network_memory_initialize set up for the stage. Connections close before the view pools become
   invalid. The physical memory stage reclaims the blocks for the pools, connections, streams and heap together. */
void __fastcall network_memory_dispose(void);

/* Allocate a view and return its index, which holds a slot and a salt that tells one use of the slot from the
   next (record_pool.h). A full pool gives NONE and two null pointers. Replication storage uses the same index,
   or stays null in stages without replication. */
long __fastcall simulation_view_allocate(void **allocated_view, c_replication_view_storage **out_storage);

/* Fill the registry's tables with 17 entity and 26 event definitions. The two counts go only to the output
   pointers, and the caller stores them in the registry. A definition's slot is its type number, which also
   finds its priorities and timeouts in the network configuration. */
void __stdcall simulation_definitions_register(
	s_simulation_definition_registry *registry, long *entity_count, long *event_count);

#endif
