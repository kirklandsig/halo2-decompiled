// @flags /O2 /Gr
/* SIMULATION_SETUP.CPP: lifecycle callbacks (entry 23) */

#include "base_definitions.h"
#include "globals.h"

long g_4cf784;

// Clears the pointers to the world, the watcher and the definitions and marks the simulation unused.
// @retail 0x67eb0
void simulation_dispose(void)
{
	if (g_4cf770)
	{
		g_4cf77c = 0;
		g_4cf780 = 0;
		g_4cf784 = 0;
		g_4cf770 = false;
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
	*(s_simulation_definition_registry **)&g_4cf784 = &g_528000.registry;
	*(c_simulation_world_state **)&g_4cf77c = &g_528000.world;
	*(s_simulation_world_owner **)&g_4cf780 = (s_simulation_world_owner *)&g_528000.watcher;
	s_simulation_definition_registry *registry = *(s_simulation_definition_registry *const *)&g_4cf784;
	registry->entity_count = NONE;
	memset(registry->entities, 0, sizeof(registry->entities));
	registry->event_count = NONE;
	memset(registry->events, 0, sizeof(registry->events));
	long entity_count;
	long event_count;
	simulation_definitions_register(*(s_simulation_definition_registry *const *)&g_4cf784, &entity_count, &event_count);
	registry = *(s_simulation_definition_registry *const *)&g_4cf784;
	registry->entity_count = entity_count;
	registry->event_count = event_count;
	g_4cf770 = true;
}
