// @flags /O2 /Gr
/* The network releases its connections and heap allocator when a memory stage ends.
   The simulation uses the stage's pools for views and a shared registry for entity and event types. */

#include "simulation_types.h"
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

#if GAME_BUILD // The PC game uses the class constructors to restore both virtual tables.
#include <new.h>
#include "simulation_entity_table.h"
#include "simulation_event_dispatch_and_controls.h"
#endif

struct s_simulation_distribution_dispatchers
{
	byte unknown00[0x2098];
	void *entity_table_vtable;
	byte unknown209c[0xa0ac - 0x209c];
	void *event_dispatcher_vtable;
};

struct s_flagged
{
	byte unknown00[0x29];
	bool is_valid;
};

#if !GAME_BUILD // These arrays supply table addresses only. They contain no callable entries.
byte g_simulation_event_dispatcher_stub_table[4];
byte g_simulation_entity_stub_table[4];
#endif
s_simulation_distribution_dispatchers *g_simulation_distribution;
s_flagged *g_simulation_distributed_views;
s_flagged *g_simulation_views;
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

// Connections close before the view pools become invalid. The physical memory stage
// reclaims the blocks for the pools, connections, streams and heap together.
// @retail 0x81f80
void network_memory_dispose(void)
{
	network_observer_dispose_connections(&g_network_runtime_objects.observer);

	if (g_simulation_distribution)
	{
#if GAME_BUILD
		// Virtual calls in the PC game need the tables of the event dispatcher and entity table.
		new (&g_simulation_distribution->event_dispatcher_vtable) c_simulation_event_dispatcher();
		new (&g_simulation_distribution->entity_table_vtable) c_simulation_entity_database();
#else
		g_simulation_distribution->event_dispatcher_vtable = g_simulation_event_dispatcher_stub_table;
		g_simulation_distribution->entity_table_vtable = g_simulation_entity_stub_table;
#endif
		g_simulation_distribution = 0;
	}
	if (g_simulation_distributed_views)
	{
		g_simulation_distributed_views->is_valid = false;
		g_simulation_distributed_views = 0;
	}
	if (g_simulation_views)
	{
		g_simulation_views->is_valid = false;
		g_simulation_views = 0;
	}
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

#include "simulation_event_dispatch_and_controls.h"
#include <new>

// The wrapper keeps the constructor call out of line to match the original code.
#pragma inline_depth(0)
static __forceinline void simulation_view_construct_allocated(s_simulation_view_initial_fields *fields)
{
 simulation_view_construct(fields);
}
#pragma inline_depth(8)

// The result is a view index or NONE if the view pool is full. When replication is available,
// the second pool uses the same slot and salt for the view's replication data.
// @retail 0x821c0
long simulation_view_allocate(void **allocated_view, c_replication_view_storage **out_storage)
{
	s_record_pool *views = (s_record_pool *)g_simulation_views;
	void *view = 0;
	c_replication_view_storage *storage = 0;
	long index = record_pool_allocate(views);
	if (index != NONE)
	{
		view = views->data + (index & 0xffff) * 0xb4;
		if (view)
			simulation_view_construct_allocated((s_simulation_view_initial_fields *)view);
		if (g_simulation_distribution_available)
		{
			s_record_pool *data = (s_record_pool *)g_simulation_distributed_views;
			long storage_index = datum_new_at_index_with_salt(data, index);
			storage = (c_replication_view_storage *)(data->data + (storage_index & 0xffff) * 0xad30);
			if (storage)
				new (storage) c_replication_view_storage;
		}
	}
	*allocated_view = view;
	*out_storage = storage;
	return index;
}

class c_game_engine_player_entity_definition;
class c_game_engine_statborg_entity_definition;
class c_breakable_surface_group_entity_definition;
class c_damage_section_response_event_definition;
class c_breakable_surface_damage_event_definition;
class c_unit_exit_vehicle_event_definition;
class c_unit_melee_damage_event_definition;
class c_vehicle_flip_event_definition;
class c_vehicle_trick_event_definition;
class c_item_type;
class c_projectile_type;
class c_projectile_attached_event;
class c_projectile_effect_event;
class c_projectile_impact_effect_event;
class c_weapon_type;
class c_weapon_fire_event;
class c_weapon_pickup_event;
class c_weapon_put_away_event;
class c_weapon_drop_event;
class c_weapon_effect_event;
class c_device_type;
class c_device_touch_event;
class c_game_engine_event;
class c_game_engine_request_boot_player_event;
class c_damage_aftermath_event_definition;
class c_unit_type;
class c_unit_enter_vehicle_event_definition;
class c_unit_board_vehicle_event_definition;
class c_unit_grenade_initiate_event_definition;
class c_unit_grenade_release_event_definition;
class c_unit_melee_initiate_event_definition;
class c_unit_pickup_event_definition;
class c_generic_type;
class c_vehicle_type;
class c_projectile_object_impact_effect_event;
class c_weapon_reload_event;
class c_turret_entity_definition;
class c_slayer_globals_entity_definition;
class c_ctf_globals_entity_definition;
class c_oddball_globals_entity_definition;
class c_king_globals_entity_definition;
class c_territories_globals_entity_definition;

// The slots assign type numbers to 17 entities and 26 events. The simulation uses the same
// numbers to look up their priorities and timeouts in the network configuration.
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
