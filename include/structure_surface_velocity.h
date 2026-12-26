/* Conveyor surfaces move against the scroll of their material shader. */

#ifndef STRUCTURE_SURFACE_VELOCITY_H
#define STRUCTURE_SURFACE_VELOCITY_H

union vector3f;

/* Use the first bitmap slot (0 then 1) with a U or V offset curve. A missing curve contributes zero
   speed. Return true and write the velocity along the material axes even if both speeds are zero.
   Without usable axes or any offset curve, return false and leave result untouched. */
bool __fastcall structure_get_surface_velocity(long material_index, vector3f *result);

#endif
