// @flags /O2 /GL-
// Hull and box queries return a vertex count, a flag for caller-supplied storage and a stride in bytes.
// The hull passes its point count through the data field, which shares storage with point_count.
// Each unpacked vertex occupies 16 bytes.

#include "allocated_primitive_shapes.h"

struct s_havok_hull_vertex_layout
{
	union { void *data; long count; };
	bool valid;
	long stride;

	s_havok_hull_vertex_layout(s_havok_shape_vertex_layout const &box) : count(box.count), valid(box.valid), stride(box.stride)
	{
	}

	s_havok_hull_vertex_layout(void *data_, long stride_)
	{
		data = data_;
		stride = stride_;
		valid = true;
	}
};

// Report the hull's point count and the stride of each unpacked vertex vector.
// @retail 0x2fd210
s_havok_hull_vertex_layout c_shape_array_members::get_descriptor() const
{
	return s_havok_hull_vertex_layout(data, (long)sizeof(__m128));
}

float c_shape_array_members::reach(__m128 const *direction) const
{
	return ((c_convex_shape const *)this)->c_convex_shape::reach(direction);
}

void c_shape_array_members::collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
{
	((c_convex_shape const *)this)->c_convex_shape::collect_hit(query, body, collector);
}

class c_havok_hull_first_vertex
{
public:
	char unknown0[0x30];
	s_havok_hull_coordinate_rows *source;

	void get(s_havok_first_shape_vertex *out) const;
};

void c_shape_array_members::get_first_vertex(s_havok_first_shape_vertex *out) const
{
	((c_havok_hull_first_vertex const *)this)->get(out);
}

s_havok_hull_vertex_layout c_shape_arrays::get_descriptor() const
{
	return ((c_shape_array_members const *)this)->c_shape_array_members::get_descriptor();
}

s_havok_hull_vertex_layout c_havok_allocated_box::get_descriptor() const
{
	return ((c_box_shape const *)this)->c_box_shape::get_descriptor();
}
