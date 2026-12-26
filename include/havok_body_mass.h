/* Both mass queries return the reciprocal of inverse mass, or zero for a body with zero inverse mass. */

#ifndef HAVOK_BODY_MASS_H
#define HAVOK_BODY_MASS_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The fourth component of the local centre holds inverse mass. */
struct s_mass_holder
{
	byte unknown00[0x14];
	real linear_damping;
	real angular_damping;
	byte unknown1c[4];
	real local_center_of_mass[3];
	real inverse_mass;

	real get_body_mass() const;
};
CHECK_OFFSET(s_mass_holder, inverse_mass, 0x2c);

/* A rigid body reaches its mass through its current motion. */
struct s_mass_owner
{
	byte unknown00[0x3c];
	s_mass_holder *motion;

	real get_body_mass() const;
};
CHECK_OFFSET(s_mass_owner, motion, 0x3c);

#endif
