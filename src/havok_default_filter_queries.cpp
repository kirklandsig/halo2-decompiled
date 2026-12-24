// @flags /O2 /GL-
// Havok (third-party physics library): three methods that report success
// through their first argument; the other arguments are unused.

#include "havok_default_filter.h"

// Allows any body to collide with any child shape in a collection.
// @retail 0x30d200
void c_havok_default_collision_filter::havok_default_accept_collection_collision(bool *result, long arg_1, long arg_2, long arg_3, long arg_4, long arg_5)
{
    *result = true;
}

// Allows a ray to hit any child shape in a collection.
// @retail 0x30d210
void c_havok_default_collision_filter::havok_default_accept_collection_ray(bool *result, long arg_1, long arg_2, long arg_3)
{
    *result = true;
}

// Accepts every body pair and supplies the same answer for rays tested against whole objects.
// @retail 0x30d220
void c_havok_default_collision_filter::havok_default_accept_body_pair(bool *result, long arg_1, long arg_2)
{
    *result = true;
}

void c_havok_default_collision_filter::accept_ray(bool *result, long a, long b)
{
	c_havok_default_collision_filter::havok_default_accept_body_pair(result, a, b);
}
