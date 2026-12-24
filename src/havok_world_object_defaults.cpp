// @flags /O2 /GL-
// Havok (third-party physics library): a description built with no owner, an
// empty array that owns nothing and its flag set.
#include "havok_world_object_descriptions.h"

// Describes the shape, broadphase type, collision filter and properties of a world object.
// @retail 0x315b50
s_havok_world_object_description::s_havok_world_object_description()
{
	pairs.data = 0;
	pairs.size = 0;
	pairs.capacity_and_flags = 0x80000000;
	collision_filter = 0;
	collision_shape = 0;
	broadphase_type = 1;
}
