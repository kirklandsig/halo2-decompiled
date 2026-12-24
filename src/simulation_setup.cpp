// @flags /O2 /Gr
/* SIMULATION_SETUP.CPP: lifecycle callbacks (entry 23) */

#include "base_definitions.h"
#include "globals.h"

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

#include <string.h>
#include "simulation_view_records.h"
#include "network_lifecycle.h"


void __stdcall simulation_definitions_register(s_simulation_definition_registry *registry,
	long *entity_count, long *event_count);

// The three pointer globals are written and read through their addresses, with their real
// types: retail treats them as address-taken (it stores them ahead of the clears and reloads the
// registry pointer on both sides of the call), and the registry is cleared through that pointer.
// @retail 0x67e30
void simulation_initialize(void)
{
	*(s_simulation_definition_registry **)&g_simulation_definition_registry = &g_network_runtime_objects.registry;
	*(c_simulation_world_state **)&g_simulation_shared_game = &g_network_runtime_objects.world;
	*(s_simulation_world_owner **)&g_simulation_session_tracker = (s_simulation_world_owner *)&g_network_runtime_objects.watcher;
	s_simulation_definition_registry *registry = *(s_simulation_definition_registry *const *)&g_simulation_definition_registry;
	registry->entity_count = NONE;
	memset(registry->entities, 0, sizeof(registry->entities));
	registry->event_count = NONE;
	memset(registry->events, 0, sizeof(registry->events));
	long entity_count;
	long event_count;
	simulation_definitions_register(*(s_simulation_definition_registry *const *)&g_simulation_definition_registry, &entity_count, &event_count);
	registry = *(s_simulation_definition_registry *const *)&g_simulation_definition_registry;
	registry->entity_count = entity_count;
	registry->event_count = event_count;
	g_simulation_initialized = true;
}
