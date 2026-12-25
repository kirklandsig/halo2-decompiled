/* Havok moves a rigid body towards a target pose by setting its velocities for one step. */

#ifndef HAVOK_BODY_DRIVE_TO_POSE_H
#define HAVOK_BODY_DRIVE_TO_POSE_H

#include "base_definitions.h"

struct hkVector4;
class c_component_rotation;
class hkRigidBody;

/* Sets the velocities that bring the body to the target pose in 1 / frequency seconds. */
void __cdecl havok_body_set_velocities_to_reach(
	hkVector4 const *position, c_component_rotation const *rotation, real frequency, hkRigidBody *body);

#endif
