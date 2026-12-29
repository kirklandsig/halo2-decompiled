/* Views of a rigid body and its motion for reading the body's mass. Both queries return the reciprocal of
   inverse mass, or zero when inverse mass is zero. */

#ifndef PHYSLIB_BODY_MASS_H
#define PHYSLIB_BODY_MASS_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The part of a rigid body's motion that gives its mass. In memory the inverse mass is the fourth component of
   the local center of mass. */
struct s_motion_mass_view
{
	byte unknown00[0x14];
	real linear_damping;
	real angular_damping;
	byte unknown1c[4];
	real local_center_of_mass[3];
	real inverse_mass;

	real get_body_mass() const;
};
CHECK_OFFSET(s_motion_mass_view, inverse_mass, 0x2c);

/* The part of a rigid body that gives its mass: the pointer to its current motion. */
struct s_body_mass_view
{
	byte unknown00[0x3c];
	s_motion_mass_view *motion;

	real get_body_mass() const;
};
CHECK_OFFSET(s_body_mass_view, motion, 0x3c);

#endif
