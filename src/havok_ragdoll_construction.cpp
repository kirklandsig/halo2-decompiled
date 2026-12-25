// @flags /O2 /Ob1 /GL-
// A new ragdoll joint takes its shared constraint settings and its joint limits from the same description.

#include "havok_joint_descriptions.h"
#include "layout_checks.h"

CHECK_SIZE(c_havok_ragdoll, 0xe0);
CHECK_OFFSET(c_havok_ragdoll, results, 0x98);

// @retail 0x312d50
c_havok_ragdoll::c_havok_ragdoll(s_havok_ragdoll_description const *description)
	: c_havok_rigid_constraint(description)
{
	import_fields(description);
}
