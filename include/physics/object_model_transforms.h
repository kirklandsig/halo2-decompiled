/* Gathers what physics needs to place an object's bodies: the live object's pose, its models and the
   selected version of each model part.
   A model part is a region. A version of that part is a permutation. */

#ifndef OBJECT_MODEL_TRANSFORMS_H
#define OBJECT_MODEL_TRANSFORMS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

struct s_model_tag_view;
struct s_physics_model_tag;

// One object's physics model with its current pose and region permutations, filled by
// object_model_bind_transforms. A body with no node uses the root matrix. The node matrices
// and permutations point into the live object.
struct s_physics_node_matrices
{
	long object_index;
	long physlib_component_index;
	transform4x3f root_matrix;
	long model_index;
	long physics_model_index;
	s_model_tag_view *model;
	s_physics_model_tag *physics_model_data;  /* the physics model tag (physics_model_blocks.h) */
	byte *region_permutations;
	transform4x3f *bone_transforms;  /* the object's node matrices */
};
CHECK_OFFSET(s_physics_node_matrices, root_matrix, 0x8);
CHECK_OFFSET(s_physics_node_matrices, model_index, 0x3c);
CHECK_OFFSET(s_physics_node_matrices, physics_model_index, 0x40);
CHECK_OFFSET(s_physics_node_matrices, model, 0x44);
CHECK_OFFSET(s_physics_node_matrices, physics_model_data, 0x48);
CHECK_OFFSET(s_physics_node_matrices, region_permutations, 0x4c);
CHECK_OFFSET(s_physics_node_matrices, bone_transforms, 0x50);
CHECK_SIZE(s_physics_node_matrices, 0x54);

/* Fills the physics transforms and returns true if the object has both a model and a physics model.
   Stores the world transform and references to both models, the node matrices and the permutations.
   The node matrices and permutations point into the live object and can move when it grows.
   Returns false without touching the output if either model is missing. */
bool __fastcall object_model_bind_transforms(s_physics_node_matrices *matrices, long object_index);

#endif
