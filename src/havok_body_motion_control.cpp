// @flags /O2 /Gr

#include "havok_body_motion_control.h"

// Sets a rigid body's linear velocity for the contact speed limiter or applies a point impulse for a conveyor.
// Both operations first request activation if the body's island is asleep.
// A body outside an island still receives the velocity or impulse without an activation request.
// @retail 0x1d8e40
void s_havok_body_motion_control::havok_body_set_linear_velocity(hkVector4 const &velocity)
{
	if (!body_is_simulating().m_bool && m_simulation_island)
		activate();
	m_motion->setLinearVelocity(velocity);
}

// Applies an impulse to the body at a point in world coordinates.
// The point's offset from the center of mass determines the angular impulse.
// Fixed and keyframed bodies ignore the impulse.
// @retail 0x1d8ec0
void s_havok_body_motion_control::havok_body_apply_point_impulse(hkVector4 const &impulse, hkVector4 const &point)
{
	if (!body_is_simulating().m_bool && m_simulation_island)
		activate();
	m_motion->applyPointImpulse(impulse, point);
}
