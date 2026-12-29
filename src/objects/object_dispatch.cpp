// @flags /O2 /Gr
/* Calls each type in the object's hierarchy, base first, for movement, animation, sound,
   physics detachment and destruction of the parent. The calls for creation, scenario placement, updates,
   removal, queries and network entities are in object_dispatch_sse.cpp, which is built with /arch:SSE.
   The calls for placement adjustment and map structures are in object_type_linking.cpp.
   Keep the separate index and entry
   pointer in the loops that use both to match the original's code. */

#include "object_dispatch.h"

// Tells the object's types that its parent was destroyed and returns true if any callback handles the notice.
// Every type with a callback gets the notice. A true result tells the caller to skip this object's children.
// @retail 0x108fd0
bool object_dispatch_parent_destroyed(long object_index)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	bool handled = false;
	short i = 0;
	s_object_type_definition **entry = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *entry;
		if (type->on_parent_destroyed)
		{
			if (type->on_parent_destroyed(object_index))
			{
				handled = true;
			}
		}
		i++;
		entry = &definition->type_hierarchy[i];
	}
	return handled;
}

// Lets each of the object's types adjust the sampled node orientations before pose blending.
// node_mask points to a bit vector that selects nodes, or is zero for all nodes.
// orientations points to the array of node orientations.
// @retail 0x109050
void object_dispatch_adjust_node_orientations(long object_index, long node_mask, long node_count, long orientations)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	short i = 0;
	s_object_type_definition **entry = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *entry;
		if (type->adjust_node_orientations)
		{
			type->adjust_node_orientations(object_index, node_mask, node_count, orientations);
		}
		i++;
		entry = &definition->type_hierarchy[i];
	}
}

// Lets each type adjust the root matrix before the game builds the other node matrices.
// matrices is the address of the array. The root is its first entry.
// @retail 0x1090d0
void object_dispatch_adjust_root_matrix(long object_index, long matrices)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	short i = 0;
	s_object_type_definition **entry = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *entry;
		if (type->adjust_root_matrix)
		{
			type->adjust_root_matrix(object_index, matrices);
		}
		i++;
		entry = &definition->type_hierarchy[i];
	}
}

// Lets each type adjust the finished node matrices. nodes is the address of an array
// of node_count transforms.
// @retail 0x109140
void object_dispatch_adjust_node_matrices(long object_index, long node_count, long nodes)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	short i = 0;
	s_object_type_definition **entry = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *entry;
		if (type->adjust_node_matrices)
		{
			type->adjust_node_matrices(object_index, node_count, nodes);
		}
		i++;
		entry = &definition->type_hierarchy[i];
	}
}

// @retail 0x1091b0
void object_dispatch_physics_detached(long object_index)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	short i = 0;
	s_object_type_definition **entry = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *entry;
		if (type->on_physics_detached)
		{
			type->on_physics_detached(object_index);
		}
		i++;
		entry = &definition->type_hierarchy[i];
	}
}

// @retail 0x109220
void object_dispatch_sound_started(long object_index, long sound_tag_index, long sound_index)
{
	s_object_type_definition *definition = OBJECT_TYPE_DEFINITION_FOR(object_index);
	short i = 0;
	s_object_type_definition **entry = &definition->type_hierarchy[0];
	while (definition->type_hierarchy[i])
	{
		s_object_type_definition *type = *entry;
		if (type->on_sound_started)
		{
			type->on_sound_started(object_index, sound_tag_index, sound_index);
		}
		i++;
		entry = &definition->type_hierarchy[i];
	}
}

// @retail 0x109290
void object_dispatch_adjust_move(long object_index, long position, long forward, long up)
{
	// The caller passes addresses of the proposed position and axes, or zero for omitted vectors.
	// A type can adjust them before the move.
	s_object_type_definition **hierarchy = OBJECT_TYPE_DEFINITION_FOR(object_index)->type_hierarchy;

	for (long i = 0; hierarchy[i]; i++)
	{
		s_object_type_definition *type = hierarchy[i];

		if (type->adjust_move)
		{
			type->adjust_move(object_index, position, forward, up);
		}
	}
}
