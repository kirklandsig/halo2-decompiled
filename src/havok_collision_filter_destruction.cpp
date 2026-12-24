// @flags /O2 /GL-
// Havok (third-party physics library): the destructor of an object built on
// the reference object and two interfaces; it does nothing of its own.
#include "counted_reference_objects.h"
#include "pair_filter_class.h"

class c_havok_referenced_query_filter : public c_reference_object
{
public:
	long field_8;
};

typedef pair_collection_filter c_havok_child_collision_filter;
typedef pair_ray_collection_filter c_havok_child_ray_filter;

class c_havok_collision_filter_bases : public c_havok_referenced_query_filter, public c_havok_child_collision_filter, public c_havok_child_ray_filter
{
};

// runs the destructors of the object's bases one by one, without its own
// @retail 0x30d280
void __fastcall havok_collision_filter_destroy_bases(c_havok_collision_filter_bases *object)
{
	static_cast<c_havok_child_ray_filter *>(object)->c_havok_child_ray_filter::~c_havok_child_ray_filter();
	static_cast<c_havok_child_collision_filter *>(object)->c_havok_child_collision_filter::~c_havok_child_collision_filter();
	static_cast<c_reference_object *>(object)->c_reference_object::~c_reference_object();
}
