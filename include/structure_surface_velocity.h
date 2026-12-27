/* Conveyor surfaces move against the scroll of their material shader. */

#ifndef STRUCTURE_SURFACE_VELOCITY_H
#define STRUCTURE_SURFACE_VELOCITY_H

union vector3f;

/* Return true and write the surface velocity along the material axes if the material has usable axes
   and a U or V offset curve. Use the first bitmap slot with either curve, trying slot 0 before slot 1.
   A missing curve contributes zero speed. Both speeds can be zero even on success.
   Without usable axes or any offset curve, return false and leave result untouched. */
bool __fastcall structure_get_surface_velocity(long material_index, vector3f *result);

#endif
