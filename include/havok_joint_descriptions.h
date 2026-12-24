// Hinge and ragdoll snapshots use the corresponding joint description layouts.
// Their constructors supply the default pivots, axes and limits.

#ifndef HAVOK_JOINT_DESCRIPTIONS_H
#define HAVOK_JOINT_DESCRIPTIONS_H
#include "havok_constraint_types.h"

struct c_component_joint_snapshot_0 : s_havok_hinge_description
{
	c_component_joint_snapshot_0();
};
struct c_component_joint_snapshot_1 : s_havok_limited_hinge_description
{
	c_component_joint_snapshot_1();
};
struct c_component_joint_snapshot_2 : s_havok_ragdoll_description
{
	c_component_joint_snapshot_2();
};
#endif
