/* Moving a rigid body by setting its velocity or pushing it at a contact point. */

#ifndef PHYSLIB_BODY_MOTION_CONTROL_H
#define PHYSLIB_BODY_MOTION_CONTROL_H

#include "physlib_components.h"

/* Both calls request activation first if the body belongs to a sleeping island (a group of bodies that wake
   and sleep together). */
struct s_physlib_body_motion_control : c_physlib_rigid_body_view
{
	/* Set the velocity of the center of mass in world units per second. */
	void physlib_body_set_linear_velocity(s_physlib_vector4 const &velocity);

	/* Apply the impulse at a point in world space. Fixed motions and keyframed motions (which follow a
	   prescribed motion) ignore the impulse. */
	void physlib_body_apply_point_impulse(s_physlib_vector4 const &impulse, s_physlib_vector4 const &point);
};

#endif
