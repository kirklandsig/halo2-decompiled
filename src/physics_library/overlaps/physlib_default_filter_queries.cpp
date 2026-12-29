// @flags /O2 /GL-
// The default filter allows every collision and ray hit. Each query writes its answer through the first
// argument and ignores the objects and shapes under test.
#include "physlib_default_filter.h"

// @retail 0x30d200
void c_physlib_default_collision_filter::accept_collection_collision(bool *result, long query, long body, long collection_body, long collection, long child_key)
{
	*result = true;
}

// @retail 0x30d210
void c_physlib_default_collision_filter::accept_collection_ray(bool *result, long ray, long collection, long child_key)
{
	*result = true;
}

// Accept every body pair by writing true to result.
// Ray tests against whole objects call this method for the same answer.
// @retail 0x30d220
void c_physlib_default_collision_filter::accept_body_pair(bool *result, long first_body, long second_body)
{
	*result = true;
}

void c_physlib_default_collision_filter::accept_ray(bool *result, long ray, long body)
{
	c_physlib_default_collision_filter::accept_body_pair(result, ray, body);
}
