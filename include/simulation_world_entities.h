/* The entities of the simulation world, the things that a distributed game keeps alike on all machines. This
   is what the code that goes from an entity to its object needs of them: the database with its 1024 entities
   and the registry of their definitions. */

#ifndef SIMULATION_WORLD_ENTITIES_H
#define SIMULATION_WORLD_ENTITIES_H

#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"

/* the address of the registry (s_entity_definitions): a count, then one definition for each entity type */
extern long g_simulation_definition_registry;

struct s_entity_definitions
{
	long count;
	c_object_type_definition *definitions[1];
};

/* An entity in the database (0x20 bytes). The low 10 bits of the identifier are its place in the table;
   object_index is its object in the game, or NONE. */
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

/* Gets the entity with this index, or null if its place in the table now belongs to another entity. */
s_simulation_entity *simulation_entity_try_get(s_simulation_entity_table *table, long entity_index);

#endif
