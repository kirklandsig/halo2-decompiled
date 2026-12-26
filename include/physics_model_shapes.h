/* Collision shapes built in the physics model tag and the materials a hit on a body uses. */

#ifndef PHYSICS_MODEL_SHAPES_H
#define PHYSICS_MODEL_SHAPES_H

/* Uses the first child of a collection. Returns zero if the shape has no model material.
   Otherwise prefers the material's second key if it names a global material, falling back to the first.
   Always writes the separate surface material index to material_index. */
long __fastcall physics_model_get_body_material(long tag_index, long body_index, short *material_index);

/* Builds shapes in tag memory and replaces body and child keys with pointers. With restore set,
   runs the constructors again without resolving keys and resets the phantom listeners' material indices. */
void __fastcall physics_model_construct_shapes(long tag_index, bool restore);

#endif
