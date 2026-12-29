// @flags /O2 /GL-
// A new query volume description inherits the world object defaults, including broad phase type 1, an entity.
// The broad phase is the coarse search for objects whose boxes overlap. The box and placed shape constructors
// give the volume itself type 2, a query volume.

#include "physlib_world_object_descriptions.h"

// @retail 0x315b80
s_physlib_query_volume_description::s_physlib_query_volume_description()
{
}
