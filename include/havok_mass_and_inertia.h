/* Havok combines the volume, mass, centre of mass and inertia of parts in a common frame.
   When the game groups rigid bodies, each part's transform takes it into the first body's node frame. */

#ifndef HAVOK_MASS_AND_INERTIA_H
#define HAVOK_MASS_AND_INERTIA_H

struct s_physics_mass_array;
struct s_physics_mass;

/* Find the mass-weighted centre, then rotate each tensor and shift it to that centre.
   Return zero on success. If the total mass is zero or negative, return one and leave result untouched. */
long __cdecl havok_parts_sum_mass_and_inertia(s_physics_mass_array const *array, s_physics_mass *result);

#endif
