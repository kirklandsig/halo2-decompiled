// @flags /O2 /GL-
// The shared deactivator returns false for both deactivation checks.
// Each check writes a one-byte result through a hidden return pointer.
#include "havok_shared_deactivator.h"

// @retail 0x3192a0
s_havok_deactivation_result c_havok_shared_deactivator::query(void const *) const
{
	return false;
}

s_havok_deactivation_result c_havok_shared_deactivator::slot_6(void const *context) const
{
	return c_havok_shared_deactivator::query(context);
}

void *__cdecl havok_shared_deactivator_get_class();

void *c_havok_shared_deactivator::v3()
{
	return havok_shared_deactivator_get_class();
}
