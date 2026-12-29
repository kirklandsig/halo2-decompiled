// @flags /O2 /arch:SSE /Gr
/* Calls the object's types base first for creation, updates, removal, queries and network entities.
   Start at object_dispatch_create to see how the walk skips missing callbacks.
   See object_dispatch_test_cluster_visibility for a query that stops at the first answer.
   Keep the separate index and entry pointer in the loops that use both to match the original's code.
   The sse in the file name is the /arch:SSE flag above. object_dispatch.cpp is built without it and has the calls
   for movement, animation, sound and physics. This file also handles scenario placement.
   object_type_linking.cpp handles placement adjustment and map structures. */

#include "object_dispatch.h"
#include "object_dispatch_sse.h"

// Runs the creation callbacks of the object's types and returns true if all succeed.
// The first failure stops further calls and returns false so the caller can undo creation.
// The last argument lets a type report a memory shortage separately.
// @retail 0x108a90
bool object_dispatch_create(long object_index, long placement, long out_of_memory_address)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	bool result = true;
	short i = 0;
	s_object_type_definition **entry = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *entry;
		if (type->create)
		{
			result = result && type->create(object_index, placement, out_of_memory_address);
		}
		i++;
		entry = &definition->type_hierarchy[i];
	}
	return result;
}

// Lets each of the object's types read its placement entry in the scenario.
// @retail 0x108b10
void object_dispatch_place(long object_index, long scenario_datum)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	short i = 0;
	s_object_type_definition **entry = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *entry;
		if (type->place)
		{
			type->place(object_index, scenario_datum);
		}
		i++;
		entry = &definition->type_hierarchy[i];
	}
}

// Lets each of the object's types finish setting up the new object after it enters the physics world.
// @retail 0x108b80
void object_dispatch_finish_creation(long object_index)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	short i = 0;
	s_object_type_definition **entry = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *entry;
		if (type->finish_creation)
		{
			type->finish_creation(object_index);
		}
		i++;
		entry = &definition->type_hierarchy[i];
	}
}

// Lets each of the object's types release what it holds for the object before the object is freed.
// @retail 0x108bf0
void object_dispatch_remove(long object_index)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	short i = 0;
	s_object_type_definition **entry = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *entry;
		if (type->remove_object)
		{
			type->remove_object(object_index);
		}
		i++;
		entry = &definition->type_hierarchy[i];
	}
}

/* Updates each of the object's types for this tick and returns true if any keeps the object awake. */
// @retail 0x108c60
bool object_dispatch_update(long object_index)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	bool result = false;
	short i = 0;
	s_object_type_definition **entry = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *entry;
		if (type->update)
		{
			result |= type->update(object_index);
		}
		i++;
		entry = &definition->type_hierarchy[i];
	}
	return result;
}

// Runs the second update of the tick in each of the object's types, after physics.
// @retail 0x108cd0
void object_dispatch_late_update(long object_index)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	long i = 0;
	s_object_type_definition **entry = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *entry;
		if (type->late_update)
		{
			type->late_update(object_index);
		}
		i++;
		entry = &definition->type_hierarchy[i];
	}
}

/* Returns true if a type answers whether the object is in any of the given clusters.
   Clusters are regions of the level joined by portals. clusters points to a bit vector with one bit per cluster.
   The answer goes in the flag at visible, which the caller initializes to false.
   A machine with portals can set it for either side of a portal. */
// @retail 0x108d30
bool object_dispatch_test_cluster_visibility(long object_index, long clusters, long visible)
{
	struct
	{
		s_object_type_definition *definition;
		bool answered;
		s_object_type_definition **entry;
	} iterator;
	iterator.definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	iterator.answered = false;
	iterator.entry = iterator.definition->type_hierarchy;
	while (!iterator.answered && *iterator.entry)
	{
		s_object_type_definition *type = *iterator.entry;
		if (type->test_cluster_visibility)
		{
			iterator.answered = type->test_cluster_visibility(object_index, clusters, visible);
		}
		iterator.entry++;
	}
	return iterator.answered;
}

// Gets the object's named function value and returns true if a type recognizes the name.
// The first answer wins even if the value is off. An unknown name leaves the value at zero and enabled false.
// @retail 0x108d90
bool object_dispatch_query_function_value(long object_index, long name, real *value, bool *enabled)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	bool found = false;
	*value = 0.0f;
	*enabled = false;
	s_object_type_definition **entry = definition->type_hierarchy;
	while (!found && *entry)
	{
		s_object_type_definition *type = *entry;
		if (type->query_function_value)
		{
			found = type->query_function_value(object_index, name, value, enabled);
		}
		entry++;
	}
	if (!found)
	{
		*value = 0.0f;
		*enabled = found;
	}
	return found;
}

// Tells each of the object's types that the object got a network entity, the record that shares its state with the
// other machines.
// @retail 0x108e10
void object_dispatch_attach_simulation_entity(long object_index)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	short i = 0;
	s_object_type_definition **entry = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *entry;
		if (type->attach_simulation_entity)
		{
			type->attach_simulation_entity(object_index);
		}
		i++;
		entry = &definition->type_hierarchy[i];
	}
}

// Tells each of the object's types that the object loses its network entity.
// @retail 0x108e80
void object_dispatch_detach_simulation_entity(long object_index)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	short i = 0;
	s_object_type_definition **entry = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *entry;
		if (type->detach_simulation_entity)
		{
			type->detach_simulation_entity(object_index);
		}
		i++;
		entry = &definition->type_hierarchy[i];
	}
}

// Lets each of the object's types drop references to the object being removed.
// @retail 0x108ef0
void object_dispatch_object_removed(long object_index, long deleted_object_index)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	short i = 0;
	s_object_type_definition **entry = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *entry;
		if (type->on_object_removed)
		{
			type->on_object_removed(object_index, deleted_object_index);
		}
		i++;
		entry = &definition->type_hierarchy[i];
	}
}

// Tells each of the object's types that a player is being removed, so that it can drop its references to the player.
// @retail 0x108f60
void object_dispatch_player_removed(long object_index, long player_index)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	short i = 0;
	s_object_type_definition **entry = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *entry;
		if (type->on_player_removed)
		{
			type->on_player_removed(object_index, player_index);
		}
		i++;
		entry = &definition->type_hierarchy[i];
	}
}
