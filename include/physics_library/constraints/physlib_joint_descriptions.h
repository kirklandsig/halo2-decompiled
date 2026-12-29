/* The game fills in pivots and axes on these hinge and ragdoll descriptions before creating a joint. */

#ifndef PHYSLIB_JOINT_DESCRIPTIONS_H
#define PHYSLIB_JOINT_DESCRIPTIONS_H
#include "physlib_constraint_types.h"

/* Both pivots and all three directions start at zero. */
struct s_physlib_hinge_defaults : s_physlib_hinge_description
{
	s_physlib_hinge_defaults();
};

/* A limited hinge starts frictionless, with angles from minus pi to pi radians. */
struct s_physlib_limited_hinge_defaults : s_physlib_limited_hinge_description
{
	s_physlib_limited_hinge_defaults();
};

/* The cone starts with no swing. Its stored limit is 1, the cosine of zero.
   The stored sines of the plane limits are -0.025 and +0.025. Twist allows +/-0.5236 radians. */
struct s_physlib_ragdoll_defaults : s_physlib_ragdoll_description
{
	s_physlib_ragdoll_defaults();
};

#endif
