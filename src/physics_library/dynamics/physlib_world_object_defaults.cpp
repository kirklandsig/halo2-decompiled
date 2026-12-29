// @flags /O2 /GL-
// Entity and query volume descriptions share these defaults for the collision shape,
// filter, broad phase type and property list.
#include "physlib_world_object_descriptions.h"

// Initializes a world object description with no shape, an empty property list and the entity
// broad phase type. Query volumes select their own type when constructed.
// The high bit of the capacity marks the property list as having no storage to free.
// @retail 0x315b50
s_physlib_world_object_description::s_physlib_world_object_description()
{
	properties.data = 0;
	properties.size = 0;
	properties.capacity_and_flags = 0x80000000;
	collision_filter = 0;
	collision_shape = 0;
	broadphase_type = 1;
}
