// @flags /O2 /Gr
/* Starts and stops the simulation, which keeps the objects and events of a network game the same on all
   machines: it sets the shared pointers to its parts and fills the tables of entity and event definitions.
   The parts are three:
   - the world (g_simulation_shared_game) holds the players, the actors and the connections to the other machines
   - the watcher (g_simulation_session_tracker) follows the machines and players of the network session for the world
   - the registry (g_simulation_definition_registry) lists the kinds of entity, a thing whose state is kept the same
     on all machines, such as a vehicle or the score, and of event, something that happens once, such as a shot */

#include "base_definitions.h"
#include "globals.h"
#include "simulation_setup.h"
#include "network_memory_dispose.h"
#include "simulation_view_records.h"
#include "network_lifecycle.h"
#include <string.h>

// The address of the registry, an s_simulation_definition_registry, kept as a long.
long g_simulation_definition_registry;

// Clears the pointers to the world, the watcher and the definitions and marks the simulation unused.
// @retail 0x67eb0
void simulation_dispose(void)
{
	if (g_simulation_initialized)
	{
		g_simulation_shared_game = 0;
		g_simulation_session_tracker = 0;
		g_simulation_definition_registry = 0;
		g_simulation_initialized = false;
	}
}

// Points the simulation globals at the network's world, watcher and definition registry and registers
// the entity and event definitions. The globals are read and written through their addresses to match
// the original's code.
// @retail 0x67e30
void simulation_initialize(void)
{
	*(s_simulation_definition_registry **)&g_simulation_definition_registry = &g_network_runtime_objects.registry;
	*(c_simulation_world_state **)&g_simulation_shared_game = &g_network_runtime_objects.world;
	// The network constructs the watcher as a c_lifecycle_watcher, which has the layout of s_simulation_world_owner.
	*(s_simulation_world_owner **)&g_simulation_session_tracker = (s_simulation_world_owner *)&g_network_runtime_objects.watcher;
	s_simulation_definition_registry *registry = *(s_simulation_definition_registry *const *)&g_simulation_definition_registry;

	// Both counts stay unset until every definition has a slot.
	registry->entity_count = NONE;
	memset(registry->entities, 0, sizeof(registry->entities));
	registry->event_count = NONE;
	memset(registry->events, 0, sizeof(registry->events));
	long entity_count;
	long event_count;
	simulation_definitions_register(*(s_simulation_definition_registry *const *)&g_simulation_definition_registry,
		&entity_count, &event_count);
	registry = *(s_simulation_definition_registry *const *)&g_simulation_definition_registry;
	registry->entity_count = entity_count;
	registry->event_count = event_count;
	g_simulation_initialized = true;
}
