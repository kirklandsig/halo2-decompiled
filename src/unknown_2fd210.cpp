// @flags /O2 /GL-
// Havok (third-party physics library): an accessor that returns a small
// descriptor by value (hidden return pointer).

#include "allocated_primitive_shapes.h"

struct descriptor_2fd210
{
    union { void *data; long count; };
    bool valid;
    long stride;

    descriptor_2fd210(descriptor_2fcb50 const &box) : count(box.kind), valid(box.flag), stride(box.stride) {}

    descriptor_2fd210(void *data_, long stride_)
    {
        data = data_;
        stride = stride_;
        valid = true;
    }
};

// @retail 0x2fd210
descriptor_2fd210 c_shape_array_members::get_descriptor() const
{
    return descriptor_2fd210(data, 0x10);
}

float c_shape_array_members::reach(__m128 const *direction) const
{
	return ((c_convex_shape const *)this)->c_convex_shape::reach(direction);
}

void c_shape_array_members::collect_hit(void const *query, body_2df110 const *body, collector_2df110 *collector) const
{
	((c_convex_shape const *)this)->c_convex_shape::collect_hit(query, body, collector);
}

class class_2fd230
{
public:
	char unknown0[0x30];
	s_2fd230_source *source;

	void get(s_2fd230 *out) const;
};

void c_shape_array_members::get_first_vertex(s_2fd230 *out) const
{
	((class_2fd230 const *)this)->get(out);
}

descriptor_2fd210 c_shape_arrays::get_descriptor() const
{
	return ((c_shape_array_members const *)this)->c_shape_array_members::get_descriptor();
}

descriptor_2fd210 box_2fe6d0::get_descriptor() const
{
	return ((c_box_shape const *)this)->c_box_shape::get_descriptor();
}
