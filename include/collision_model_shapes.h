/* Builds the physics shapes of a collision model. map_construct_physics_shapes calls it for each one. */

#ifndef COLLISION_MODEL_SHAPES_H
#define COLLISION_MODEL_SHAPES_H

/* Builds the shapes of every BSP in every region and permutation of a collision model. */
void __fastcall collision_model_construct_shapes(long tag_index);

#endif
