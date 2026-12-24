// @flags /O2 /GL- /GX
#include "constraint_helpers_314090.h"

// Allocate a motion-limit object with the serialized limits and radius.
// @retail 0x314380
c_havok_motion_deactivator *__cdecl havok_deactivator_create(s_havok_deactivation_settings const *description)
{
	return new c_havok_motion_deactivator(description);
}
