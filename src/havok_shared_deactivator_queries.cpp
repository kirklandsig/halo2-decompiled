// @flags /O2 /GL-
// A deactivator decides when a body that has come to rest can sleep. The shared one stands in for the bodies' own
// motion deactivators while their island, a group of bodies, sleeps. It votes against sleep in both tests.
// It also supplies its type descriptor.
// Each test writes a one-byte result through a hidden return pointer.
#include "havok_shared_deactivator.h"
#include "havok_shared_deactivator_descriptor.h"

// @retail 0x3192a0
s_havok_deactivation_result c_havok_shared_deactivator::strict_sleep_test(void const *) const
{
	return false;
}

s_havok_deactivation_result c_havok_shared_deactivator::relaxed_sleep_test(void const *body) const
{
	return c_havok_shared_deactivator::strict_sleep_test(body);
}

void *c_havok_shared_deactivator::get_type_descriptor()
{
	return havok_shared_deactivator_get_class();
}
