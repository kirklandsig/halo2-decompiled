/* Finds a unit's viewpoint and the center of mass of an object's topmost parent.
   The viewpoint follows the unit's eye height, its seat or the body carrying it. */

#ifndef UNIT_EYE_POSITION_H
#define UNIT_EYE_POSITION_H

union point3f;

/* Tells whether a fast melee lunge has crouched the biped, which keeps its camera at standing height.
   Returns true when physics_mode is _biped_physics_lunge and both is_fast_lunge and
   is_lunge_crouched are set. */
bool __fastcall biped_is_lunge_crouched(long unit_index);

/* Returns result with the center of mass of the root object's main body in world space.
   Without that body, uses the original object's world position. */
point3f *__fastcall object_get_center_of_mass(long object_index, point3f *result);

/* Finds the eye in world space. A living biped on foot adjusts for crouch, pitch and walls.
   Other unattached units use the gunner's seat marker or the head. Attached units start at the center of
   mass of the topmost parent's main body, or at their own parent's position if there is no such body.
   Riders use the seat camera marker unless the parent is a vehicle and its seat names no camera marker. */
void __fastcall unit_get_eye_position(long unit_index, point3f *position);

#endif
