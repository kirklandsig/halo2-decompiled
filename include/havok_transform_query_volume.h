// The transform query volume tracks overlapping bodies and inherits its listeners from the observed volume.
// The allocator uses tag 0x2c for this 0xd0-byte volume.

#ifndef HAVOK_TRANSFORM_QUERY_VOLUME_H
#define HAVOK_TRANSFORM_QUERY_VOLUME_H
#include "contact_volume_slots.h"
#include "observed_query_volume.h"

struct c_contact_query_transform_info;

// This layer owns no resources. During unwinding it is destroyed before the observed volume
// notifies its listeners and releases its two arrays.
class c_havok_transform_volume_base : public c_havok_observed_query_volume
{
};

class c_contact_query_transform_volume : public c_havok_transform_volume_base
{
public:
	c_contact_query_transform_volume(c_contact_query_transform_info const *info);
	virtual ~c_contact_query_transform_volume();
	CONTACT_VOLUME_SLOTS

	REFERENCED_NEW_WITH_RELEASE(0x2c, s_havok_volume_allocation_header, havok_query_volume_free_block)

	char unknown54[0xc0 - 0x54];
	havok_volume_words bodies;
	char unknowncc[0xd0 - 0xcc];
};

typedef char assert_transform_volume_size[(sizeof(c_contact_query_transform_volume) == 0xd0) ? 1 : -1];
typedef char assert_transform_volume_bodies[(offsetof(c_contact_query_transform_volume, bodies) == 0xc0) ? 1 : -1];

#endif
