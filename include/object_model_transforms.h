#ifndef OBJECT_MODEL_TRANSFORMS_H
#define OBJECT_MODEL_TRANSFORMS_H

struct s_physics_node_matrices;

/* Gets the root transform, node matrices and model references of an object; false when it has no physics
   model. */
bool __fastcall object_model_bind_transforms(s_physics_node_matrices *matrices, long object_index);

#endif
