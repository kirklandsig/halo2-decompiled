// @flags /O2 /GL- /GX
// The physics library creates a motion deactivator from saved motion limits and a cached squared radius.

#include "physlib_motion_deactivator.h"
#include "physlib_deactivator_factory.h"

// @retail 0x314380
c_physlib_motion_deactivator *__cdecl physlib_deactivator_create(s_physlib_deactivation_settings const *description)
{
	return new c_physlib_motion_deactivator(description);
}
