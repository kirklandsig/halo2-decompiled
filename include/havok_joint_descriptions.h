/* The game fills in pivots and axes on these hinge and ragdoll descriptions before creating a joint. */

#ifndef HAVOK_JOINT_DESCRIPTIONS_H
#define HAVOK_JOINT_DESCRIPTIONS_H
#include "havok_constraint_types.h"

/* Both pivots and all three directions start at zero. On body A, axle_a and perpendicular_a
   hold the two directions perpendicular to the hinge axle. */
struct s_havok_hinge_defaults : s_havok_hinge_description
{
	s_havok_hinge_defaults();
};

/* A limited hinge starts frictionless, with angles from minus pi to pi radians. */
struct s_havok_limited_hinge_defaults : s_havok_limited_hinge_description
{
	s_havok_limited_hinge_defaults();
};

/* The cone limit starts at cosine one, the plane limits at sines +/-0.025 and twist at +/-0.5236 radians. */
struct s_havok_ragdoll_defaults : s_havok_ragdoll_description
{
	s_havok_ragdoll_defaults();
};

#endif
