#ifndef HAVOK_TRANSFORM_QUERY_VOLUME_H
#define HAVOK_TRANSFORM_QUERY_VOLUME_H
// Havok (third-party physics library): the transform contact-query volume as
// Havok's own code sees it, a reference-counted object of 0xd0 bytes that its
// allocator hands out with tag 0x2c, over the listened object (0x315950).
#include "contact_volume_slots.h"
#include "observed_query_volume.h"

struct c_contact_query_transform_info;

// The transform has no extra base-owned resources. Its unwind entry at
// 0x460090 destroys this layer before the listener and its two arrays.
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
