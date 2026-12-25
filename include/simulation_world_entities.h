/* A distributed game uses the entity database to find the game object for an entity.
   The database has 1024 slots. The registry supplies the definition for each entity type. */

#ifndef SIMULATION_WORLD_ENTITIES_H
#define SIMULATION_WORLD_ENTITIES_H

#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"

/* The registry starts with a count followed by one definition pointer per entity type. */
extern long g_simulation_definition_registry;

struct s_entity_definitions
{
	long count;
	c_object_type_definition *definitions[1];
};

#include "simulation_entity_table.h"

struct s_simulation_distribution_view
{
	byte unknown00[0x2098];
	c_simulation_entity_database table;
};

struct s_simulation_world_view
{
	byte unknown00[4];
	s_simulation_distribution_view *database;
};

#endif
