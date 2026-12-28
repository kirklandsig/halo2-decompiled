// @flags /O2 /Gr
/* The game divides its memory anew for each kind of game. Each division is a stage (e_game_memory_stage).
   network_memory_dispose releases the network's connections and heap allocator when a stage ends.
   simulation_view_allocate takes a view, the simulation's record of one other machine, from the stage's pools.
   simulation_definitions_register fills the tables of entity and event types, which outlast the stages. */

#include "simulation_types.h"
#include "layout_checks.h"
#include "base_definitions.h"
#include "globals.h"
#include "session_channel_observer.h"
#include "network_lifecycle.h"
#include "network_memory_dispose.h"
#include "record_pool.h"
#include "simulation_view_construct.h"
#include "game_engine_entity_definitions.h"
#include "simulation_unit_events.h"
#include "simulation_object_entities.h"
#include "simulation_vehicle_entity.h"
#include "simulation_item_events.h"

#include "simulation_entity_table.h"
#include "simulation_event_dispatch_and_controls.h"
#include "port_differences.h"
#include <new>

/* Disposal restores the virtual tables of the two objects built by s_simulation_distribution_storage.
   The running world uses the full s_simulation_distribution. */
struct s_simulation_distribution_dispatchers
{
	byte unknown0000[offsetof(s_simulation_distribution, replicated_entries)];
	void *entity_table_vtable;
	byte unknown209c[offsetof(s_simulation_distribution, events) -
		offsetof(s_simulation_distribution, replicated_entries) - sizeof(void *)];
	void *event_dispatcher_vtable;
};
CHECK_OFFSET(s_simulation_distribution_dispatchers, entity_table_vtable, offsetof(s_simulation_distribution, replicated_entries));
CHECK_OFFSET(s_simulation_distribution_dispatchers, event_dispatcher_vtable, offsetof(s_simulation_distribution, events));

CONSOLE_ONLY(byte g_simulation_event_dispatcher_stub_table[sizeof(void *)];) /* for the table's address alone */
CONSOLE_ONLY(byte g_simulation_entity_stub_table[sizeof(void *)];)
s_simulation_distribution_dispatchers *g_simulation_distribution;
s_record_pool *g_simulation_distributed_views;
s_record_pool *g_simulation_views;
void *g_link_connections;
void *g_network_acknowledgement_streams;
void *g_network_message_streams;
void *g_network_heap_memory;
long g_link_connection_capacity;
long g_simulation_view_capacity;
byte g_simulation_distribution_available;
long g_network_memory_size;
long g_network_memory_start;
long g_network_memory_end;

// Releases what network_memory_initialize set up for the stage.
// Connections close before the view pools become invalid. The physical memory stage
// reclaims the blocks for the pools, connections, streams and heap together.
// @retail 0x81f80
void network_memory_dispose(void)
{
	network_observer_dispose_connections(&g_network_runtime_objects.observer);

	// Put back the virtual tables of the two base classes, as destructors would, before dropping the distribution
	// and its views. network_memory_initialize.cpp built the objects as classes derived from them.
	if (g_simulation_distribution)
	{
		// Virtual calls need the tables of the two classes. The matching build stores addresses that stand for them.
		PORT_ONLY(new (&g_simulation_distribution->event_dispatcher_vtable) c_simulation_event_dispatcher();)
		PORT_ONLY(new (&g_simulation_distribution->entity_table_vtable) c_simulation_entity_database();)
		CONSOLE_ONLY(g_simulation_distribution->event_dispatcher_vtable = g_simulation_event_dispatcher_stub_table;)
		CONSOLE_ONLY(g_simulation_distribution->entity_table_vtable = g_simulation_entity_stub_table;)
		g_simulation_distribution = 0;
	}
	if (g_simulation_distributed_views)
	{
		g_simulation_distributed_views->valid = false;
		g_simulation_distributed_views = 0;
	}
	if (g_simulation_views)
	{
		g_simulation_views->valid = false;
		g_simulation_views = 0;
	}

	// The stage owns the buffers. Only the heap allocator needs a delete.
	if (g_link_connections)
	{
		g_link_connections = 0;
	}
	if (g_network_acknowledgement_streams)
	{
		g_network_acknowledgement_streams = 0;
	}
	if (g_network_message_streams)
	{
		g_network_message_streams = 0;
	}
	if (g_network_heap.allocator)
	{
		delete g_network_heap.allocator;
		g_network_heap.allocator = 0;
	}
	if (g_network_heap_memory)
	{
		g_network_heap_memory = 0;
	}
	g_link_connection_capacity = 0;
	g_simulation_view_capacity = 0;
	g_simulation_distribution_available = 0;
	g_network_memory_size = 0;
	g_network_memory_start = 0;
	g_network_memory_end = 0;
}

// Construct the simulation view in the slot just allocated.
// The wrapper keeps the constructor call out of line to match the original code.
#pragma inline_depth(0)
static __forceinline void simulation_view_construct_allocated(s_simulation_view_initial_fields *fields)
{
	simulation_view_construct(fields);
}
#pragma inline_depth(8)

// Allocates a view of another machine and returns its index, or NONE if the view pool is full.
// The index holds the slot in its low 16 bits and a salt in the high 16, which tells one use of the slot from
// the next. When replication is available, the second pool allocates the view's replication data under the
// same index.
// @retail 0x821c0
long simulation_view_allocate(void **allocated_view, c_replication_view_storage **out_storage)
{
	s_record_pool *views = g_simulation_views;
	void *view = 0;
	c_replication_view_storage *storage = 0;
	long index = record_pool_allocate(views);
	if (index != NONE)
	{
		view = views->data + (index & k_record_pool_index_mask) * (long)sizeof(c_simulation_view);
		if (view)
			simulation_view_construct_allocated((s_simulation_view_initial_fields *)view);
		if (g_simulation_distribution_available)
		{
			s_record_pool *replication_views = g_simulation_distributed_views;
			long storage_index = datum_new_at_index_with_salt(replication_views, index);
			// The pool reserves a full slot even though the class describes only part of it.
			storage = (c_replication_view_storage *)(replication_views->data +
				(storage_index & k_record_pool_index_mask) * k_simulation_distributed_view_size);
			if (storage)
				new (storage) c_replication_view_storage;
		}
	}
	*allocated_view = view;
	*out_storage = storage;
	return index;
}

// Fills the registry's tables with the definitions of 17 entity types and 26 event types.
// Writes the two counts through entity_count and event_count for the caller to store in the registry.
// A definition's slot is its type number. The simulation uses the same numbers to look up priorities and
// timeouts in the network configuration.
// @retail 0x82240
void __stdcall simulation_definitions_register(s_simulation_definition_registry *registry,
	long *entity_count, long *event_count)
{
	void **entities = registry->entities;
	entities[_simulation_entity_slayer_globals] = &g_simulation_entity_slayer_globals;
	entities[_simulation_entity_ctf_globals] = &g_simulation_entity_ctf_globals;
	entities[_simulation_entity_oddball_globals] = &g_simulation_entity_oddball_globals;
	entities[_simulation_entity_king_globals] = &g_simulation_entity_king_globals;
	entities[_simulation_entity_territories_globals] = &g_simulation_entity_territories_globals;
	entities[_simulation_entity_juggernaut_globals] = &g_simulation_entity_juggernaut_globals;
	entities[_simulation_entity_game_engine_player] = &g_simulation_entity_game_engine_player;
	entities[_simulation_entity_statborg] = &g_simulation_entity_statborg;
	entities[_simulation_entity_breakable_surface_group] = &g_simulation_entity_breakable_surface_group;
	entities[_simulation_entity_unit] = &g_simulation_entity_unit;
	entities[_simulation_entity_item] = &g_simulation_entity_item;
	entities[_simulation_entity_generic] = &g_simulation_entity_generic;
	entities[_simulation_entity_vehicle] = &g_simulation_entity_vehicle;
	entities[_simulation_entity_projectile] = &g_simulation_entity_projectile;
	entities[_simulation_entity_weapon] = &g_simulation_entity_weapon;
	entities[_simulation_entity_turret] = &g_simulation_entity_turret;
	entities[_simulation_entity_device] = &g_simulation_entity_device;

	void **events = registry->events;
	events[_simulation_event_damage_aftermath] = &g_simulation_event_damage_aftermath;
	events[_simulation_event_section_damage] = &g_simulation_event_damage_section_response;
	events[_simulation_event_projectile_attached] = &g_simulation_event_projectile_attached;
	events[_simulation_event_projectile_effect] = &g_simulation_event_projectile_effect;
	events[_simulation_event_projectile_impact] = &g_simulation_event_projectile_impact_effect;
	events[_simulation_event_projectile_object_impact] = &g_simulation_event_projectile_object_impact_effect;
	events[_simulation_event_game_engine] = &g_simulation_event_game_engine;
	events[_simulation_event_vehicle_board] = &g_simulation_event_unit_board_vehicle;
	events[_simulation_event_pickup] = &g_simulation_event_unit_pickup;
	events[_simulation_event_surface_damage] = &g_simulation_event_breakable_surface_damage;
	events[_simulation_event_weapon_effect] = &g_simulation_event_weapon_effect;
	events[_simulation_event_vehicle_exit] = &g_simulation_event_unit_exit_vehicle;
	events[_simulation_event_weapon_fire] = &g_simulation_event_weapon_fire;
	events[_simulation_event_weapon_reload] = &g_simulation_event_weapon_reload;
	events[_simulation_event_grenade_start] = &g_simulation_event_unit_grenade_initiate;
	events[_simulation_event_melee_start] = &g_simulation_event_unit_melee_initiate;
	events[_simulation_event_weapon_pickup] = &g_simulation_event_weapon_pickup;
	events[_simulation_event_weapon_put_away] = &g_simulation_event_weapon_put_away;
	events[_simulation_event_weapon_drop] = &g_simulation_event_weapon_drop;
	events[_simulation_event_vehicle_flip] = &g_simulation_event_vehicle_flip;
	events[_simulation_event_vehicle_trick] = &g_simulation_event_vehicle_trick;
	events[_simulation_event_device_touch] = &g_simulation_event_device_touch;
	events[_simulation_event_grenade_release] = &g_simulation_event_unit_grenade_release;
	events[_simulation_event_melee_damage] = &g_simulation_event_unit_melee_damage;
	events[_simulation_event_vehicle_entry] = &g_simulation_event_unit_enter_vehicle;
	events[_simulation_event_player_boot] = &g_simulation_event_boot_player_request;
	*entity_count = number_of_simulation_entity_types;
	*event_count = number_of_simulation_events;
}
