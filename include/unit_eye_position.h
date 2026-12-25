/* Finds a unit's viewpoint and the center of mass of an object's root. */

#ifndef UNIT_EYE_POSITION_H
#define UNIT_EYE_POSITION_H

union point3f;

/* Tests for a fast melee lunge (physics mode 6) that has crouched the biped. */
bool __fastcall biped_is_lunge_crouched(long unit_index);

/* Gets the center of the main physics body of an object's topmost parent. If there is no such body, the
   result is the position of the object itself, not of the parent. */
point3f *__fastcall object_get_center_of_mass(long object_index, point3f *result);

/* A living biped without a parent uses its eyes. Other units without parents use a seat or head marker. A
   unit with a parent starts at the parent's center of mass and may use a seat camera marker. */
void __fastcall unit_get_eye_position(long unit_index, point3f *position);

#endif
