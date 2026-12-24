// @flags /O2 /Ob1 /GL-
#include "havok_joint_descriptions.h"
#include <stddef.h>

typedef char ragdoll_runtime_size[sizeof(c_havok_ragdoll) == 0xe0 ? 1 : -1];
typedef char ragdoll_result_offset[offsetof(c_havok_ragdoll, results) == 0x98 ? 1 : -1];

// @retail 0x312d50
c_havok_ragdoll::c_havok_ragdoll(s_havok_ragdoll_description const *description)
	: havok_rigid_constraint(description)
{
	import_fields(description);
}
