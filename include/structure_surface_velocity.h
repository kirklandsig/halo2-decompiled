/* Gives the velocity of level surfaces like conveyor belts. They move against the scroll of their material's
   shader. */

#ifndef STRUCTURE_SURFACE_VELOCITY_H
#define STRUCTURE_SURFACE_VELOCITY_H

union vector3f;

/* Return true and write the surface velocity along the material axes if the material has usable axes
   and a U or V offset curve. The axes are the directions on the surface in which the texture coordinates
   U and V scroll. They are usable if scroll_axes_index names an entry of the BSP. An offset curve is the
   shader's curve that shifts a texture along U or V over time.
   Use the first bitmap slot with either curve, trying slot 0 before slot 1.
   A missing curve contributes zero speed. Both speeds can be zero even on success.
   Without usable axes or any offset curve, return false and leave result untouched. */
bool __fastcall structure_get_surface_velocity(long material_index, vector3f *result);

#endif
