// @flags /O2 /arch:SSE /Gr
/* Finds the object that a simulation entity stands for. An entity's identifier is made of its slot in the table
   and a salt that tells successive entities in one slot apart. */

#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"
#include "simulation_world_entities.h"
#include "simulation_entity_object.h"
#include "simulation_entity_identifier.h"

// Returns the entity with this identifier or null if its slot holds another. This is simulation_entity_try_get,
// repeated here to match the original's code.
static __forceinline s_simulation_entity *entity_try_get(c_simulation_entity_database *table, long entity_identifier)
{
	s_simulation_entity *result = 0;
	if (table->entries[entity_identifier & k_entity_index_mask].identifier == entity_identifier)
		result = &table->entries[entity_identifier & k_entity_index_mask];
	return result;
}

/* Returns the local object index for a simulation entity. Returns NONE if the identifier is NONE
   or differs from the one in the slot, if the entity has no object, or if its definition says
   that it has no live object. */
// @retail 0xa58d0 standard
long simulation_entity_get_object(long entity_identifier)
{
	long object_index = NONE;
	if (entity_identifier != NONE)
	{
		c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
		s_simulation_entity *entity = entity_try_get(&world->distribution->entity_store, entity_identifier);
		if (entity)
		{
			long type = entity->entity_type;
			s_entity_definitions *definitions = (s_entity_definitions *)g_simulation_definition_registry;
			c_object_type_definition *definition = definitions->definitions[type];
			if (definition->has_live_object(entity) && entity->object_index != NONE)
				object_index = entity->object_index;
		}
	}
	return object_index;
}
