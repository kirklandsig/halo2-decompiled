/* This base class gives each contact manager or other physics service its own reference count and block size. */

#ifndef HAVOK_REFERENCE_BASE_H
#define HAVOK_REFERENCE_BASE_H

#include "havok_sized_reference.h"

/* Services start with one reference by default. Passing count_untouched skips that initialization. */
class c_havok_reference_base : public c_sized_reference_base
{
public:
	c_havok_reference_base() {}

	/* Embedded contact managers can leave the count untouched. */
	enum e_havok_preserve_reference_count { count_untouched };
	explicit c_havok_reference_base(e_havok_preserve_reference_count)
		: c_sized_reference_base(c_havok_referenced_object::preserve_reference()) {}

	virtual ~c_havok_reference_base();
};

#endif
