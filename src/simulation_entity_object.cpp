// @flags /O2 /arch:SSE /Gr
/* Finds the object that a simulation entity stands for. */

#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"
#include "simulation_world_entities.h"

/* Gets the entity with an identifier, or null if the salt is old because another entity has the slot now.
   This is simulation_entity_try_get, repeated here to match the original's code. */
static __forceinline s_simulation_entity *entity_try_get(s_simulation_entity_table *table, long entity_index)
{
	s_simulation_entity *result = 0;
	if (table->entities[entity_index & 0x3ff].identifier == entity_index)
		result = &table->entities[entity_index & 0x3ff];
	return result;
}

/* Gets the object of an entity. The result is NONE if the identifier is NONE or old, if the entity has no
   object, or if its definition says that it has no live object (v7). */
// @retail 0xa58d0 standard
long simulation_entity_get_object(long entity_index)
{
	long object_index = NONE;
	if (entity_index != NONE)
	{
		s_simulation_world_view *world = (s_simulation_world_view *)g_simulation_shared_game;
		s_simulation_entity *entity = entity_try_get(&world->database->table, entity_index);
		if (entity)
		{
			long type = entity->type;
			s_entity_definitions *definitions = (s_entity_definitions *)g_simulation_definition_registry;
			c_object_type_definition *definition = definitions->definitions[type];
			if (definition->v7((s_entity *)entity) && entity->object_index != NONE)
				object_index = entity->object_index;
		}
	}
	return object_index;
}
