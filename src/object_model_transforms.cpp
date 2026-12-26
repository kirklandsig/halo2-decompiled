// @flags /O2 /Gr /arch:SSE

#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include "object_datum.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_transforms.h"
#include "object_model_transforms.h"

// Bind the physics model to the object's current pose and region permutations.
// A body with no node uses the root matrix. The node matrices and permutations
// point into the live object. The crate view types physics_model_data as a body table.
struct s_physics_node_matrices
{
	long object_index;
	long havok_component_index;
	transform4x3f root_matrix;
	long model_index;
	long physics_model_index;
	s_model_tag_view *model;
	byte *physics_model_data;
	byte *region_permutations;
	transform4x3f *bone_transforms;
};
CHECK_OFFSET(s_physics_node_matrices, root_matrix, 0x8);
CHECK_OFFSET(s_physics_node_matrices, model_index, 0x3c);
CHECK_OFFSET(s_physics_node_matrices, physics_model_index, 0x40);
CHECK_OFFSET(s_physics_node_matrices, model, 0x44);
CHECK_OFFSET(s_physics_node_matrices, physics_model_data, 0x48);
CHECK_OFFSET(s_physics_node_matrices, region_permutations, 0x4c);
CHECK_OFFSET(s_physics_node_matrices, bone_transforms, 0x50);
CHECK_SIZE(s_physics_node_matrices, 0x54);

// Leave the output untouched if either tag reference is missing.
// @retail 0x20a9a0
bool object_model_bind_transforms(s_physics_node_matrices *matrices, long object_index)
{
	bool result = false;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	// The address of the definition pointer is taken to match the original's code.
	// The model index is read again after the world transform is computed.
	(void)&definition;
	long model_index = definition->model_tag_index;
	if (model_index != NONE)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & 0xffff].bytes;
		long physics_model_index = model->physics_model_index;
		if (physics_model_index != NONE)
		{
			byte *physics_model_data = g_tag_instances[physics_model_index & 0xffff].bytes;
			byte *region_permutations = (byte *)object + object->region_permutations_offset;
			byte *node_matrices = (byte *)object + object->node_matrices_offset;
			matrices->object_index = object_index;
			matrices->havok_component_index = object->havok_component_index;
			object_compute_world_transform(object_index, &matrices->root_matrix);
			matrices->model_index = definition->model_tag_index;
			matrices->physics_model_index = model->physics_model_index;
			matrices->model = model;
			matrices->physics_model_data = physics_model_data;
			matrices->region_permutations = region_permutations;
			matrices->bone_transforms = (transform4x3f *)node_matrices;
			result = true;
		}
	}
	return result;
}
