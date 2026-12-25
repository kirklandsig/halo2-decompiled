/* Constructs the collision shapes that lie inside a physics model's tag data and connects them to each
   other, finds the material of a rigid body, and reports what enters and leaves the model's phantom
   shapes. */

#ifndef PHYSICS_MODEL_SHAPES_H
#define PHYSICS_MODEL_SHAPES_H

/* Returns the body's global material key, or zero if the material index at +4 is NONE. The second key
   takes precedence if it names a global material. material_index receives the separate short at +6. */
long __fastcall physics_model_get_body_material(long tag_index, long body_index, short *material_index);

/* Builds collision shapes in tag memory and replaces body and child keys with shape pointers. */
void __fastcall physics_model_construct_shapes(long tag_index, bool restore);

#endif
