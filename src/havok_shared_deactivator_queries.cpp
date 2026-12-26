// @flags /O2 /GL-
// The shared deactivator returns false for both deactivation checks.
// Each check writes a one-byte result through a hidden return pointer.
#include "havok_shared_deactivator.h"
#include "havok_shared_deactivator_descriptor.h"

// @retail 0x3192a0
s_havok_deactivation_result c_havok_shared_deactivator::strict_sleep_test(void const *) const
{
	return false;
}

s_havok_deactivation_result c_havok_shared_deactivator::relaxed_sleep_test(void const *context) const
{
	return c_havok_shared_deactivator::strict_sleep_test(context);
}

void *c_havok_shared_deactivator::get_type_descriptor()
{
	return havok_shared_deactivator_get_class();
}
