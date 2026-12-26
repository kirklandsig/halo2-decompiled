/* Physics uses the live object's pose and region permutations to place the bodies in its model. */

#ifndef OBJECT_MODEL_TRANSFORMS_H
#define OBJECT_MODEL_TRANSFORMS_H

struct s_physics_node_matrices;

/* Stores the world transform and references to the model, physics model, node matrices and permutations.
   The node matrices and permutations point into the live object and can move when it grows.
   Returns false without touching the output if either model is missing. */
bool __fastcall object_model_bind_transforms(s_physics_node_matrices *matrices, long object_index);

#endif
