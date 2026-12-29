// @flags /O2 /arch:SSE /Gr
/* An instance places a reusable mesh in the level. When the physics engine casts a ray through a cluster's
   tree of instances, the collection makes a marker for each candidate. The marker has no geometry of its own.
   It passes the node to a callback that tests the ray against the instance's geometry. */

#include "collision_instance_markers.h"
#include "shape_user_value.h"
#include <new>

// What the marker reports as its hit. Only the fraction is set. The callback gets the instance index from the node.
struct __declspec(align(16)) s_collision_marker_hit
{
	byte unknown00[0x14];
	real fraction;
	byte unknown18[8];
};

// The marker's view of c_query_callback in physlib_contact_queries.h, the callback of a physics query. It is no second
// kind of callback: the trace passes a c_collision_instance_query (collision_cluster_trace.cpp).
class c_collision_marker_callback
{
public:
	virtual void query(s_node const *node, s_collision_marker_hit const *hit)
	{
	}
};

// Returns the descriptor of the base type of all shapes.
void *c_marker_collection::c_marker_object::get_type_descriptor()
{
	return ((c_physlib_shape_user_value *)this)->physlib_shape_get_base_type();
}

// Passes the node to the callback as a hit at the very end of the ray, without a test of its own.
// The callback reads the instance index from the node (query_node.h) and tests the line against the
// instance's geometry. The ray goes unused.
// @retail 0x244be0
void c_marker_collection::c_marker_object::collision_marker_report_hit(void const *ray, s_node const *node,
	c_collision_marker_callback *callback)
{
	s_collision_marker_hit hit;
	hit.fraction = 1.0f;
	callback->query(node, &hit);
}

// @retail 0x244930 deleting c_marker_collection

// Builds the marker of one instance of the level's geometry in the caller's memory and returns it.
// @retail 0x244bb0
c_marker_collection::c_marker_object *c_marker_collection::create(dword instance_index, void *memory)
{
	return new (memory) c_marker_object(instance_index, level_section);
}
