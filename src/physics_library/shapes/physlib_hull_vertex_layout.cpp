// @flags /O2 /GL-
// How the vertices of a hull or a box can be read: get_descriptor returns their count, a flag for caller-supplied
// storage and a stride in bytes. The hull passes its point count through the data field, which shares storage with
// point_count. Each unpacked vertex occupies 16 bytes.
// The other methods hand the call on to another class. The hull's reach, collect_hit and get_first_vertex go to
// c_convex_shape and c_physlib_hull_first_vertex. The hull and the box built during play,
// c_shape_arrays and c_physlib_allocated_box, take get_descriptor from the ones stored in a physics model.

#include "allocated_primitive_shapes.h"

struct s_physlib_hull_vertex_layout
{
	union { void *data; long count; };
	bool uses_caller_storage;
	long stride;

	s_physlib_hull_vertex_layout(s_physlib_shape_vertex_layout const &box) : count(box.count), uses_caller_storage(box.uses_caller_storage), stride(box.stride)
	{
	}

	s_physlib_hull_vertex_layout(void *data_, long stride_)
	{
		data = data_;
		stride = stride_;
		uses_caller_storage = true;
	}
};

// Report the hull's point count and the stride of each unpacked vertex vector.
// @retail 0x2fd210
s_physlib_hull_vertex_layout c_model_hull_shape::get_descriptor() const
{
	return s_physlib_hull_vertex_layout(data, (long)sizeof(__m128));
}

// Return the largest vertex projection along the direction plus the hull radius.
// These methods forward each call to the class that implements it.
// The method names stay the same except that get_first_vertex calls get.
float c_model_hull_shape::reach(__m128 const *direction) const
{
	return ((c_convex_shape const *)this)->c_convex_shape::reach(direction);
}

void c_model_hull_shape::collect_hit(void const *query, s_physlib_hit_body_view const *body, c_physlib_ray_hit_collector *collector) const
{
	((c_convex_shape const *)this)->c_convex_shape::collect_hit(query, body, collector);
}

void c_model_hull_shape::get_first_vertex(s_physlib_first_shape_vertex *out) const
{
	((c_physlib_hull_first_vertex const *)this)->get(out);
}

s_physlib_hull_vertex_layout c_shape_arrays::get_descriptor() const
{
	return ((c_model_hull_shape const *)this)->c_model_hull_shape::get_descriptor();
}

s_physlib_hull_vertex_layout c_physlib_allocated_box::get_descriptor() const
{
	return ((c_box_shape const *)this)->c_box_shape::get_descriptor();
}
