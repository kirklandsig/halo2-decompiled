// Contact managers and other physics objects share a reference count and a record of their block size.

#ifndef HAVOK_REFERENCE_BASE_H
#define HAVOK_REFERENCE_BASE_H
#include "havok_sized_reference.h"

// Derived destructors call the out-of-line destructor to restore the base virtual table.
// The deleting destructor returns the recorded block size to the allocator under tag 0x10.
class c_havok_reference_base : public c_sized_reference_base
{
public:
	// Ordinary objects start with one reference.
	c_havok_reference_base() {}

	// The contact manager created by havok_simple_contact_manager_create leaves the count untouched.
	enum e_havok_preserve_reference_count { count_untouched };
	explicit c_havok_reference_base(e_havok_preserve_reference_count)
		: c_sized_reference_base(c_havok_referenced_object::preserve_reference()) {}

	virtual ~c_havok_reference_base();
};

#endif
