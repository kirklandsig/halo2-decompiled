/* A distributed game looks up an entity in the world's table. The entity's type selects a definition
   in the registry that tells whether the entity has a live object. */

#ifndef SIMULATION_WORLD_ENTITIES_H
#define SIMULATION_WORLD_ENTITIES_H

#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"
#include "simulation_view_records.h"
#include "layout_checks.h"

/* Prefix of s_simulation_definition_registry. The single entry stands for the start of the table. */
struct s_entity_definitions
{
	long count;
	c_object_type_definition *definitions[1];
};

/* The world keeps its replicated entries after the replication slot table and event queue. */
struct s_simulation_distribution_view
{
	byte entity_table_and_event_queue[offsetof(s_simulation_distribution, replicated_entries)];
	c_simulation_entity_database table;
};

/* The first two addresses in c_simulation_world_state point to the watcher and distribution. */
struct s_simulation_world_view
{
	byte owner_address[sizeof(void *)];
	s_simulation_distribution_view *distribution;
};

/* Address of the network's s_simulation_definition_registry, or zero after simulation disposal. */
extern long g_simulation_definition_registry;

#endif
