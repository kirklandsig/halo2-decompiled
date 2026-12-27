/* Views of a rigid body and its motion for reading the body's mass. Both queries return the reciprocal of
   inverse mass, or zero when inverse mass is zero. */

#ifndef HAVOK_BODY_MASS_H
#define HAVOK_BODY_MASS_H

#include "base_definitions.h"
#include "layout_checks.h"

/* View of a rigid body's motion. The fourth component of its local center of mass holds inverse mass. */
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
