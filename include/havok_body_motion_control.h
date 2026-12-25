#ifndef HAVOK_BODY_MOTION_CONTROL_H
#define HAVOK_BODY_MOTION_CONTROL_H

#include "havok_components.h"

struct s_havok_body_motion_control : hkRigidBody
{
	void havok_body_set_linear_velocity(hkVector4 const &velocity);
	void havok_body_apply_point_impulse(hkVector4 const &impulse, hkVector4 const &point);
};

#endif
