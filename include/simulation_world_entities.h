/* SIMULATION_WORLD_ENTITIES.H: the simulation world's entity database, as
   src/simulation_objects.cpp (an entity's object) and src/simulation_relevance.cpp
   (an entity's relevance to the observers) see it */

#ifndef SIMULATION_WORLD_ENTITIES_H
#define SIMULATION_WORLD_ENTITIES_H

#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"

/* the entity definitions (g_simulation_definition_registry, src/simulation_setup.cpp): a count, then
   one definition per entity type */
extern long g_simulation_definition_registry;

struct s_entity_definitions
{
	long count;
	c_object_type_definition *definitions[1];
};

/* an entity in the database (0x20 bytes) */
struct s_simulation_entity
{
	long identifier;
	short type;
	bool field_6;
	byte unknown07;
	long object_index;
	byte unknown0c[0x14];
};

struct s_simulation_entity_table
{
	byte unknown00[0x14];
	s_simulation_entity entities[0x400];
};

struct s_simulation_entity_database
{
	byte unknown00[0x2098];
	s_simulation_entity_table table;
};

struct s_simulation_world_view
{
	byte unknown00[4];
	s_simulation_entity_database *database;
};

/* the entity an index stands for, or none when its salt is stale
   (src/simulation_objects.cpp) */
s_simulation_entity *simulation_entity_try_get(s_simulation_entity_table *table, long entity_index);

#endif
