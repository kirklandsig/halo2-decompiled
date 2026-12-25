// @flags /O2 /Gr

#include "havok_body_motion_control.h"

// Requests activation before setting the velocity if the body's island is asleep.
// @retail 0x1d8e40
void s_havok_body_motion_control::havok_body_set_linear_velocity(hkVector4 const &velocity)
{
	if (!body_is_simulating().m_bool && m_simulation_island)
		activate();
	m_motion->setLinearVelocity(velocity);
}

// Requests activation before applying the impulse if the body's island is asleep.
// @retail 0x1d8ec0
void s_havok_body_motion_control::havok_body_apply_point_impulse(hkVector4 const &impulse, hkVector4 const &point)
{
	if (!body_is_simulating().m_bool && m_simulation_island)
		activate();
	m_motion->applyPointImpulse(impulse, point);
}
