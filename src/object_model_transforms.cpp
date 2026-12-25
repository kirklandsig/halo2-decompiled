// @flags /O2 /Gr /arch:SSE

#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_transforms.h"
#include "object_model_transforms.h"

/* An object's transforms and the tags of its model. owner_indices holds the object's index and that of its
   physics component, model_references the indices of the model and physics model tags and the model tag's
   data. node_indices points to the physics model tag's data. */
struct s_physics_node_matrices
{
	byte owner_indices[8];
	transform4x3f root_matrix;
	byte model_references[0x48 - 0x3c];
	short *node_indices;
	byte region_permutations[4];
	transform4x3f *bone_transforms;
};

// Gets the root transform, node matrices and model references of an object; false when it has no physics
// model.
// @retail 0x20a9a0
bool object_model_bind_transforms(s_physics_node_matrices *matrices, long object_index)
{
	bool result = false;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	(void)&definition;
	long model_index = definition->model_tag_index;
	if (model_index != NONE)
	{
		byte *model = g_tag_instances[model_index & 0xffff].bytes;
		long nodes_index = *(long *)(model + 0x24);
		if (nodes_index != NONE)
		{
			byte *nodes = g_tag_instances[nodes_index & 0xffff].bytes;
			byte *indices = (byte *)object + object->region_permutations_offset;
			byte *transforms = (byte *)object + object->node_matrices_offset;
			*(long *)&matrices->owner_indices[0] = object_index;
			*(long *)&matrices->owner_indices[4] = object->havok_component_index;
			object_compute_world_transform(object_index, &matrices->root_matrix);
			*(long *)&matrices->model_references[0] = definition->model_tag_index;
			*(long *)&matrices->model_references[4] = *(long *)(model + 0x24);
			*(byte **)&matrices->model_references[8] = model;
			matrices->node_indices = (short *)nodes;
			*(byte **)&matrices->region_permutations[0] = indices;
			matrices->bone_transforms = (transform4x3f *)transforms;
			result = true;
		}
	}
	return result;
}
