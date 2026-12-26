// @flags /O2 /GL-
// Havok (third-party physics library): the destructor of the default collision filter. It takes down the
// reference-counted base and the two filter interfaces that have destructors.
#include "counted_reference_objects.h"
#include "pair_filter_class.h"
#include "havok_collision_filter_destruction.h"

class c_havok_referenced_query_filter : public c_reference_object
{
public:
	long body_pair_filter_vtable; // The body pair test has no virtual destructor.
};

typedef pair_collection_filter c_havok_child_collision_filter;
typedef pair_ray_collection_filter c_havok_child_ray_filter;

class c_havok_collision_filter_bases : public c_havok_referenced_query_filter, public c_havok_child_collision_filter, public c_havok_child_ray_filter
{
};

// Destroys the bases of the filter, the last one first. The filter itself has nothing to clean up.
// havok_default_filter_destroy calls this and frees the memory if bit 0 of its flags is set.
// @retail 0x30d280
void __fastcall havok_collision_filter_destroy_bases(c_havok_collision_filter_bases *filter)
{
	static_cast<c_havok_child_ray_filter *>(filter)->c_havok_child_ray_filter::~c_havok_child_ray_filter();
	static_cast<c_havok_child_collision_filter *>(filter)->c_havok_child_collision_filter::~c_havok_child_collision_filter();
	static_cast<c_reference_object *>(filter)->c_reference_object::~c_reference_object();
}
