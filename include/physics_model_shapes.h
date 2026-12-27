/* Collision shapes built in the physics model tag and the materials a hit on a body uses. */

#ifndef PHYSICS_MODEL_SHAPES_H
#define PHYSICS_MODEL_SHAPES_H

/* Finds the material of a rigid body in the physics model tag through the first shape it is made of.
   Follows a tree to its collection, takes the first child of a collection, follows a phantom (a volume
   that tracks what overlaps it) to its bounds shape and removes any transform.
   Returns the global material key, or zero if the model material index is NONE. The second key
   takes precedence if it names a global material. Otherwise the first key wins.
   Always writes the separate surface material index to surface_material_index. */
long __fastcall physics_model_get_body_material(long tag_index, long body_index, short *surface_material_index);

/* Builds shapes in tag memory and replaces body and child keys with pointers. With restore set,
   runs the constructors again without resolving keys. This clears the tag element pointers that the
   material lookup reads on spheres, sphere sets, capsules, boxes, triangles and convex hulls, and sets
   the phantom listeners' material indices to zero. */
void __fastcall physics_model_construct_shapes(long tag_index, bool restore);

#endif
