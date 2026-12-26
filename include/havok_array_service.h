/* A reference-counted physics service keeps a growable list of eight-byte entries. */

#ifndef HAVOK_ARRAY_SERVICE_H
#define HAVOK_ARRAY_SERVICE_H

#include "havok_referenced_objects.h"
#include "layout_checks.h"

#ifndef k_havok_array_unowned_flag
#define k_havok_array_unowned_flag 0x80000000
#endif
#ifndef k_havok_array_capacity_mask
#define k_havok_array_capacity_mask 0x7fffffff
#endif

/* The service starts with an empty list. Only owned storage goes back to the allocator. */
struct s_havok_service_array
{
	enum { k_havok_service_element_size = 8, _havok_memory_tag_array = 0x12 };

	void *data;
	long count;
	unsigned long capacity_and_flags;

	s_havok_service_array() : data(0), count(0), capacity_and_flags(k_havok_array_unowned_flag) {}

	~s_havok_service_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * k_havok_service_element_size,
				_havok_memory_tag_array);
		}
	}
};

/* The caller of havok_array_service_make owns the initial reference. */
class c_havok_array_service : public c_havok_referenced_object
{
public:
	enum { _havok_memory_tag_service = 0x13 };
	HAVOK_REFERENCED_NEW(_havok_memory_tag_service)

	s_havok_service_array items;
};

CHECK_SIZE(c_havok_array_service, 0x14);

#endif
