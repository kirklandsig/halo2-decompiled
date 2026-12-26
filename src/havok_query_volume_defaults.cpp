// @flags /O2 /GL-
// A new query volume description inherits the world object defaults, including broad phase
// type 1. The box and placed shape constructors give the volume itself type 2.

#include "havok_world_object_descriptions.h"

// @retail 0x315b80
s_havok_query_volume_description::s_havok_query_volume_description()
{
}
