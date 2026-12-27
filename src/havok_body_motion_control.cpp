// @flags /O2 /Gr
// Havok sets a rigid body's linear velocity or applies an impulse at a point.
// Both operations request activation if the body's simulation island is asleep.
// An island is a group of bodies that wake and sleep together. Havok is a third-party physics library.

#include "havok_body_motion_control.h"

// Sets a rigid body's linear velocity for the contact speed limiter.
// This operation and the point impulse below first request activation if the body's island is asleep.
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
// Fixed bodies and keyframed bodies (which follow a prescribed motion) ignore the impulse.
// @retail 0x1d8ec0
void s_havok_body_motion_control::havok_body_apply_point_impulse(hkVector4 const &impulse, hkVector4 const &point)
{
	if (!body_is_simulating().m_bool && m_simulation_island)
		activate();
	m_motion->applyPointImpulse(impulse, point);
}
