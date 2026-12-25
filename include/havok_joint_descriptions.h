// Hinge and ragdoll snapshots use the corresponding joint description layouts.
// Their constructors supply the default pivots, axes and limits.

#ifndef HAVOK_JOINT_DESCRIPTIONS_H
#define HAVOK_JOINT_DESCRIPTIONS_H
#include "havok_constraint_types.h"

struct s_havok_hinge_defaults : s_havok_hinge_description
{
	s_havok_hinge_defaults();
};
struct s_havok_limited_hinge_defaults : s_havok_limited_hinge_description
{
	s_havok_limited_hinge_defaults();
};
struct s_havok_ragdoll_defaults : s_havok_ragdoll_description
{
	s_havok_ragdoll_defaults();
};
#endif
