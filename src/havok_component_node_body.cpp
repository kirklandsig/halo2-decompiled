// @flags /O2 /arch:SSE /Gr

#include "base_definitions.h"
#include "globals.h"
#include "havok_component_node_body.h"

// Selects a simulated body for a hit on a model node. manager_index is the object's
// Havok component index. Each simulated body can represent several model bodies.
struct s_component_object
{
	long definition_index;
	byte unknown04[0xb0];
	long manager_index;
};

struct s_component_object_header
{
	byte unknown00[8];
	s_component_object *object;
};

struct s_object_definition_data
{
	byte unknown00[0x38];
	long model_index;
};

struct s_model_data
{
	byte unknown00[0x24];
	long physics_model_index;
};

/* a rigid body of the physics model; node_index is the node it carries, or NONE */
struct s_surface_rigid_body_view
{
	short node_index;
	byte unknown02[0x8e];
};

struct s_surface_physics_model_view
{
	byte unknown00[0x3c];
	s_surface_rigid_body_view *rigid_bodies;
};

struct s_manager_node
{
	byte unknown00[0x48];
	signed char *record_indices;
	long record_index_count;
	byte unknown50[0x10];
};

/* An element (0xa0 bytes) of g_havok_components, the physics of an object. nodes are its rigid bodies, and
   record_indices the bodies of the physics model that each of them stands for. */
struct s_manager_entry
{
	byte unknown00[0x70];
	s_manager_node *nodes;
	long node_count;
	byte unknown78[0x28];
};

// Starts with the body of the first valid node. Only a higher node index at or below maximum_node_index
// can replace it, so a first node above the limit always wins. Returns NONE if maximum_node_index is NONE
// or no body has a valid node.
// @retail 0x183c60
long havok_component_find_node_body(
	long object_index,
	long maximum_node_index)
{
	long best_node_index = NONE;
	long best_body_index = NONE;

	if (maximum_node_index != NONE)
	{
		s_component_object *object = ((s_component_object_header *)g_object_headers->data)[object_index & 0xFFFF].object;
		s_object_definition_data *definition = (s_object_definition_data *)g_tag_instances[object->definition_index & 0xFFFF].bytes;
		s_model_data *model = (s_model_data *)g_tag_instances[definition->model_index & 0xFFFF].bytes;
		s_surface_physics_model_view *physics_model =
			(s_surface_physics_model_view *)g_tag_instances[model->physics_model_index & 0xFFFF].bytes;
		s_manager_entry *component = &((s_manager_entry *)g_havok_components->data)[object->manager_index & 0xFFFF];

		for (long body_index = 0; body_index < component->node_count; body_index++)
		{
			s_manager_node *component_body = &component->nodes[body_index];

			for (long member_index = 0; member_index < component_body->record_index_count; member_index++)
			{
				s_surface_rigid_body_view *rigid_body = &physics_model->rigid_bodies[component_body->record_indices[member_index]];

				if (rigid_body->node_index != NONE &&
					(best_node_index == NONE ||
						(rigid_body->node_index <= maximum_node_index && rigid_body->node_index > best_node_index)))
				{
					best_node_index = rigid_body->node_index;
					best_body_index = body_index;
				}
			}
		}
	}

	return best_body_index;
}
