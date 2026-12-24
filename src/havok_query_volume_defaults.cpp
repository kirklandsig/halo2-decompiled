// @flags /O2 /GL-
// Box and placed shape queries inherit the world object defaults unchanged. A new description
// has no shape, a zero filter, broad phase type 1 and an empty property list.

#include "havok_world_object_descriptions.h"

// @retail 0x315b80
s_havok_query_volume_description::s_havok_query_volume_description()
{
}
