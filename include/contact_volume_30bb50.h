#ifndef CONTACT_VOLUME_30BB50_H
#define CONTACT_VOLUME_30BB50_H
// Havok (third-party physics library): the transform contact-query volume as
// Havok's own code sees it, a reference-counted object of 0xd0 bytes that its
// allocator hands out with tag 0x2c, over the listened object (0x315950).
#include "contact_volume_slots.h"
#include "listened_object_315950.h"

struct c_contact_query_transform_info;

// The transform has no extra base-owned resources. Its unwind entry at
// 0x460090 destroys this layer before the listener and its two arrays.
class class_30b700 : public class_315950
{
};

class c_contact_query_transform_volume : public class_30b700
{
public:
	c_contact_query_transform_volume(c_contact_query_transform_info const *info);
	virtual ~c_contact_query_transform_volume();
	CONTACT_VOLUME_SLOTS

	REFERENCED_NEW_WITH_RELEASE(0x2c, s_30b620, function_30b620)

	char unknown54[0xc0 - 0x54];
	words_315950 bodies;
	char unknowncc[0xd0 - 0xcc];
};

typedef char assert_transform_volume_size[(sizeof(c_contact_query_transform_volume) == 0xd0) ? 1 : -1];
typedef char assert_transform_volume_bodies[(offsetof(c_contact_query_transform_volume, bodies) == 0xc0) ? 1 : -1];

#endif
