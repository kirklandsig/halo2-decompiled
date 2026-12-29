// @flags /O2 /Gr /arch:SSE

// Gathers what physics needs to place an object's bodies: its pose, its models and the chosen version
// (permutation) of each model region.

#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include "object_datum.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_transforms.h"
#include "object_model_transforms.h"

// Fills the physics transforms and returns true if the object has both a model and a physics model.
// Stores the world transform and references to both models, the node matrices and the permutations.
// The node matrices and permutations point into the live object and can move when it grows.
// Returns false and leaves the output untouched if either model reference is missing.
// @retail 0x20a9a0
bool object_model_bind_transforms(s_physics_node_matrices *matrices, long object_index)
{
	bool result = false;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	// The address of the definition pointer is taken to match the original's code.
	// The model index is read again after the world transform is computed.
	(void)&definition;
	long model_index = definition->model_tag_index;
	if (model_index != NONE)
	{
		s_model_tag_view *model =
			(s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
		long physics_model_index = model->physics_model_index;
		if (physics_model_index != NONE)
		{
			s_physics_model_tag *physics_model_data =
				(s_physics_model_tag *)g_tag_instances[physics_model_index & k_tag_index_mask].bytes;
			// Both arrays live at byte offsets from the start of this object.
			byte *region_permutations = (byte *)object + object->region_permutations_offset;
			byte *node_matrices = (byte *)object + object->node_matrices_offset;
			matrices->object_index = object_index;
			matrices->physlib_component_index = object->physlib_component_index;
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
