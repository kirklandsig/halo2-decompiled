/* Havok combines the volume, mass, centre of mass and inertia of parts in a common frame.
   When the game groups rigid bodies, each part's transform takes it into the first body's node frame. */

#ifndef HAVOK_MASS_AND_INERTIA_H
#define HAVOK_MASS_AND_INERTIA_H

#include "havok_components.h"

/* The mass properties of one part or of several together. */
struct s_physics_mass
{
	real volume;
	real mass;
	byte unknown08[8];
	hkVector4 center;
	hkRotation inertia;
};

/* Each transform places a part in the frame of the group's first body. */
struct s_physics_mass_entry
{
	s_physics_mass mass;
	hkTransform transform;
};

/* The parts to add up. The fields are those of s_havok_growable_array. */
struct s_physics_mass_array
{
	s_physics_mass_entry *data;
	long size;
	long capacity_and_flags;
};

CHECK_SIZE(s_physics_mass, 0x50);
CHECK_OFFSET(s_physics_mass_entry, transform, 0x50);
CHECK_SIZE(s_physics_mass_entry, 0x90);
CHECK_SIZE(s_physics_mass_array, 0xc);

/* Find the mass-weighted centre, then rotate each tensor and shift it to that centre.
   Return zero on success. If the total mass is zero or negative, return one and leave result untouched. */
long __cdecl havok_parts_sum_mass_and_inertia(s_physics_mass_array const *array, s_physics_mass *result);

#endif
