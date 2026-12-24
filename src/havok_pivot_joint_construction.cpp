// @flags /O2 /Ob1 /GL- /GX
#include "constraint_helpers_314090.h"

// Result-array elements initialize themselves before the description fields.
// @retail 0x314270
c_havok_ball_socket::c_havok_ball_socket(c_component_joint_snapshot_4 const *description)
	: havok_rigid_constraint(description)
{
	pivot_a = description->pivot_a;
	pivot_b = description->pivot_b;
}
// @retail 0x314b00
c_havok_spring::c_havok_spring(c_component_joint_snapshot_3 const *description)
	: havok_rigid_constraint(description)
{
	pivot_a = description->pivot_a;
	pivot_b = description->pivot_b;
	length = description->length;
}
// @retail 0x314ef0
c_havok_prismatic::c_havok_prismatic(c_component_joint_snapshot_5 const *description)
	: havok_rigid_constraint(description)
{
	import_fields(description);
}
// These concrete joints add no teardown beyond their common constraint base.
// @retail 0x314b40
havok_rigid_constraint::~havok_rigid_constraint() {}
// @retail 0x3142c0 deleting c_havok_ball_socket
// @retail 0x314f90 adjustor c_havok_prismatic 8
