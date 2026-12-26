/* Havok moves a rigid body towards a target pose by setting its velocities for one step. */

#ifndef HAVOK_BODY_DRIVE_TO_POSE_H
#define HAVOK_BODY_DRIVE_TO_POSE_H

#include "base_definitions.h"

struct hkVector4;
class c_component_rotation;
class hkRigidBody;

/* Sets the linear and angular velocities that take the body to the target pose in one tick.
   position is the target world position of the body's origin and rotation the target quaternion. The centre
   of mass, which the velocity moves, goes to position plus its own offset in the body turned by rotation.
   frequency is ticks per second. Turns below 0.001 radians give zero angular velocity. A sleeping body
   requests activation. */
void __cdecl havok_body_set_velocities_to_reach(
	hkVector4 const *position, c_component_rotation const *rotation, real frequency, hkRigidBody *body);

#endif
