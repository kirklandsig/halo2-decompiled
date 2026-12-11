// @flags /O2 /GL-
// Havok (third-party physics library): an object placed by a transform with
// an array of its own, empty when built.
#include "placed_shape_312800.h"
#include "unknown_1efac0.h"

// @retail 0x30bb50
c_contact_query_transform_volume::c_contact_query_transform_volume(c_contact_query_transform_info const *info)
	: placed_shape_312800(info)
{
}

unsigned int c_contact_query_transform_volume::v1(char *buffer, unsigned int size)
{
	return ((c_a *)this)->c_a::v1(buffer, size);
}

void c_contact_query_transform_volume::v2(char const *name)
{
	((c_a *)this)->c_a::v2(name);
}

void c_contact_query_transform_volume::v4(unsigned long unused)
{
	((c_a *)this)->c_a::v4(unused);
}

void c_contact_query_transform_volume::get_bounds(__m128 *out) const
{
	placed_shape_312800::function_312760((bounds_312800 *)out);
}

void function_175f40();

void c_contact_query_transform_volume::slot_9()
{
	function_175f40();
}

void c_contact_query_transform_volume::set_shape(shape_312800 *shape)
{
	placed_shape_312800::function_30b780(shape);
}
