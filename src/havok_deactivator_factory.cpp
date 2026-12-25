// @flags /O2 /GL- /GX
// Havok creates a motion deactivator from saved motion limits and a cached squared radius.

#include "havok_motion_deactivator.h"
#include "havok_deactivator_factory.h"

// @retail 0x314380
c_havok_motion_deactivator *__cdecl havok_deactivator_create(s_havok_deactivation_settings const *description)
{
	return new c_havok_motion_deactivator(description);
}
