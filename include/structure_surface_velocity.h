/* Conveyor surfaces move against the scroll of their material shader. */

#ifndef STRUCTURE_SURFACE_VELOCITY_H
#define STRUCTURE_SURFACE_VELOCITY_H

union vector3f;

/* Try shader scroll speeds for slots 0 then 1. Return true and write velocity along the material axes
   on success. Missing axes or speeds leave result untouched and return false. */
bool __fastcall structure_get_surface_velocity(long material_index, vector3f *result);

#endif
