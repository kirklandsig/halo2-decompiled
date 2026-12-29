/* The physics library moves a rigid body towards a target pose by setting its velocities for one step. */

#ifndef PHYSLIB_BODY_DRIVE_TO_POSE_H
#define PHYSLIB_BODY_DRIVE_TO_POSE_H

#include "base_definitions.h"

struct s_physlib_vector4;
class c_component_rotation;
class c_physlib_rigid_body_view;

/* Sets the linear and angular velocities to move the body toward the target pose over one tick.
   position is the target world position of the body's origin and rotation the target quaternion. The center
   of mass, which the velocity moves, goes to position plus its own offset in the body turned by rotation.
   frequency is ticks per second. Turns below 0.001 radians give zero angular velocity. A sleeping body
   requests activation. */
void __cdecl physlib_body_set_velocities_to_reach(
	s_physlib_vector4 const *position, c_component_rotation const *rotation, real frequency,
	c_physlib_rigid_body_view *body);

#endif
