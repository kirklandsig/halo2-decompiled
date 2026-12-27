// @flags /O2 /arch:SSE /Gr
/* The shapes that stand for the instances of the level's geometry when the physics engine casts a ray through a
   cluster's tree of instances: the collection of all of them, which makes a marker for one instance at a time, and
   that marker. */

#include "collision_instance_markers.h"
#include "shape_user_value.h"
#include <new>

// Only the fraction is set. The callback obtains the instance index from the node.
struct __declspec(align(16)) s_collision_marker_hit
{
	byte unknown00[0x14];
	real fraction;
	byte unknown18[8];
};

class c_collision_marker_callback
{
public:
	virtual void query(void const *context, s_collision_marker_hit const *result)
	{
	}
};

// Returns the descriptor of the base type of all shapes.
void *c_marker_collection::c_marker_object::get_type_descriptor()
{
	return ((c_havok_shape_user_value *)this)->havok_shape_get_base_type();
}

// Passes the query node (context) to the callback as a hit at the very end of the ray, without a test of its
// own. The callback (c_collision_instance_query) reads the instance index from that node and tests the line
// against the instance's geometry. query goes unused.
// @retail 0x244be0
void c_marker_collection::c_marker_object::collision_marker_report_hit(void const *query, void const *context,
	c_collision_marker_callback *callback)
{
	s_collision_marker_hit result;
	result.fraction = 1.0f;
	callback->query(context, &result);
}

// @retail 0x244930 deleting c_marker_collection

// Builds the marker of an instance of geometry in the caller's memory.
// @retail 0x244bb0
c_marker_collection::c_marker_object *c_marker_collection::create(dword instance_index, void *memory)
{
	return new (memory) c_marker_object(instance_index, level_section);
}
