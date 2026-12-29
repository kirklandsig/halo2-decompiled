// @flags /O2 /Ob1 /GL-
// A new ragdoll joint takes its shared constraint settings and its joint limits from the same description.

#include "physlib_joint_descriptions.h"
#include "layout_checks.h"

CHECK_SIZE(c_physlib_ragdoll, 0xe0);
CHECK_OFFSET(c_physlib_ragdoll, results, 0x98);

// @retail 0x312d50
c_physlib_ragdoll::c_physlib_ragdoll(s_physlib_ragdoll_description const *description)
	: c_physlib_rigid_constraint(description)
{
	import_fields(description);
}
