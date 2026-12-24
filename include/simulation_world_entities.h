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

/* Each entry takes 0x20 bytes. The low 10 bits of the identifier select the slot in the table.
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
