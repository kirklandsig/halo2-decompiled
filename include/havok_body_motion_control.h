/* Moving a rigid body by setting its velocity or pushing it at a contact point. */

#ifndef HAVOK_BODY_MOTION_CONTROL_H
#define HAVOK_BODY_MOTION_CONTROL_H

#include "havok_components.h"

/* Both calls request activation first if the body belongs to a sleeping island. */
struct s_havok_body_motion_control : hkRigidBody
{
	void havok_body_set_linear_velocity(hkVector4 const &velocity);

	/* Apply the impulse at a point in world space. */
	void havok_body_apply_point_impulse(hkVector4 const &impulse, hkVector4 const &point);
};

#endif
