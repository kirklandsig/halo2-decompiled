/* A reference-counted physics service keeps a growable list of eight-byte entries. */

#ifndef PHYSLIB_ARRAY_SERVICE_H
#define PHYSLIB_ARRAY_SERVICE_H

#include "physlib_referenced_objects.h"
#include "layout_checks.h"

/* The service starts with an empty list. Only owned storage goes back to the allocator. */
struct s_physlib_service_array
{
	enum { k_physlib_service_element_size = 8 };

	void *data;
	long count;
	unsigned long capacity_and_flags;

	s_physlib_service_array() : data(0), count(0), capacity_and_flags(k_physlib_array_unowned_flag) {}

	~s_physlib_service_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * k_physlib_service_element_size,
				k_physlib_array_block_tag);
		}
	}
};

/* The caller of physlib_array_service_make owns the initial reference. */
class c_physlib_array_service : public c_physlib_referenced_object
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_service_memory_class)

	s_physlib_service_array items;
};

CHECK_SIZE(c_physlib_array_service, 0x14);

#endif
