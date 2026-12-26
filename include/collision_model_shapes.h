/* Builds the physics shapes of a collision model. map_construct_physics_shapes calls it for each one. */

#ifndef COLLISION_MODEL_SHAPES_H
#define COLLISION_MODEL_SHAPES_H

/* Visits every region and permutation. For each BSP tree with surfaces, builds the surface
   collection, tree and wrapper in the tag's own storage. */
void __fastcall collision_model_construct_shapes(long tag_index);

#endif
