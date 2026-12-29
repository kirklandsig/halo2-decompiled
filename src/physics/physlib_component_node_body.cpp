// @flags /O2 /arch:SSE /Gr
// Finds which body of an object's physics component stands for a node of its model.

#include "base_definitions.h"
#include "globals.h"
#include "model_tag.h"
#include "tag_links.h"
#include "object_datum.h"
#include "object_tag_definitions.h"
#include "physlib_components.h"
#include "physics_model_body_assembly.h"
#include "physlib_component_node_body.h"

// Returns the index of the component body that a hit on a model node pushes: among the nodes that carry a
// body, the highest one at or below maximum_node_index. A component body can stand for several bodies of the
// physics model. The search takes the component bodies in order and the model bodies of each in order.
// The first node found is kept even if it lies above the limit, and then no other one can replace it.
// Returns NONE if maximum_node_index is NONE or no body has a node.
// @retail 0x183c60
long physlib_component_find_node_body(
	long object_index,
	long maximum_node_index)
{
	long best_node_index = NONE;
	long best_body_index = NONE;

	if (maximum_node_index != NONE)
	{
		s_object_common_datum *object = ((s_object_header_datum *)g_object_headers->data)[object_index & k_record_pool_index_mask].object;
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
		s_physics_model_tag *physics_model =
			(s_physics_model_tag *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
		s_physlib_component *component = &((s_physlib_component *)g_physlib_components->data)[object->physlib_component_index & k_record_pool_index_mask];

		for (long body_index = 0; body_index < component->rigid_bodies.size; body_index++)
		{
			s_physlib_component_rigid_body *component_body = &component->rigid_bodies.data[body_index];

			for (long member_index = 0; member_index < component_body->model_body_count; member_index++)
			{
				s_physics_rigid_body *model_body = &physics_model->rigid_bodies[component_body->model_body_indices[member_index]];

				if (model_body->node_index != NONE &&
					(best_node_index == NONE ||
						(model_body->node_index <= maximum_node_index && model_body->node_index > best_node_index)))
				{
					best_node_index = model_body->node_index;
					best_body_index = body_index;
				}
			}
		}
	}

	return best_body_index;
}
