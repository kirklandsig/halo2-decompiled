// @flags /O2 /GL-
// The default filter allows every collision and ray hit. Each query writes its answer through the first
// argument and ignores the objects and shapes under test.
#include "havok_default_filter.h"

// @retail 0x30d200
void c_havok_default_collision_filter::havok_default_accept_collection_collision(bool *result, long query, long body, long collection_body, long collection, long child_key)
{
    *result = true;
}

// @retail 0x30d210
void c_havok_default_collision_filter::havok_default_accept_collection_ray(bool *result, long ray, long collection, long child_key)
{
    *result = true;
}

// Ray tests against whole objects use the same answer as body pairs.
// @retail 0x30d220
void c_havok_default_collision_filter::havok_default_accept_body_pair(bool *result, long first_body, long second_body)
{
    *result = true;
}

void c_havok_default_collision_filter::accept_ray(bool *result, long a, long b)
{
	c_havok_default_collision_filter::havok_default_accept_body_pair(result, a, b);
}
