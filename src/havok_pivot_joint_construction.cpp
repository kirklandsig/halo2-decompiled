// @flags /O2 /Ob1 /GL- /GX
// Ball sockets, springs and prismatic joints take their initial settings from joint descriptions.
#include "havok_joint_types.h"

// Builds a ball socket from the two body-local pivots in the description.
// The solver results initialize before the constructor copies the pivots.
// @retail 0x314270
c_havok_ball_socket::c_havok_ball_socket(s_havok_ball_socket_description const *description)
	: c_havok_rigid_constraint(description)
{
	pivot_a = description->pivot_a;
	pivot_b = description->pivot_b;
}

// Copies both spring anchors and the distance between them at rest.
// @retail 0x314b00
c_havok_spring::c_havok_spring(s_havok_spring_description const *description)
	: c_havok_rigid_constraint(description)
{
	pivot_a = description->pivot_a;
	pivot_b = description->pivot_b;
	rest_length = description->rest_length;
}

// Builds a slider with the axes, travel limits and friction from the description.
// @retail 0x314ef0
c_havok_prismatic::c_havok_prismatic(s_havok_prismatic_description const *description)
	: c_havok_rigid_constraint(description)
{
	import_fields(description);
}

// Leaves cleanup to the common constraint base. Its destructor removes the constraint
// from each attached body's listeners and releases the body's reference.
// @retail 0x314b40
c_havok_rigid_constraint::~c_havok_rigid_constraint() {}

// @retail 0x3142c0 deleting c_havok_ball_socket
// @retail 0x314f90 adjustor c_havok_prismatic 8
