// @flags /O2 /GL-
// Creates a transform query volume: a collision shape, placed by a transform, that keeps a list of the bodies
// whose bounds overlap its search box. The methods here also manage the volume's name, compute its bounds and
// replace its shape.

#include "placed_query_shape.h"
#include "physlib_object_base.h"
#include "game_subsystem_callbacks.h"

// Creates a volume with the shape, collision filter and transform from info. It starts outside the world and
// its list of bodies starts empty.
// @retail 0x30bb50
c_contact_query_transform_volume::c_contact_query_transform_volume(c_contact_query_transform_info const *info)
	: c_physlib_placed_query_volume(info)
{
}

// Copies the volume's registered name into the buffer and returns its full length.
// A full buffer has no terminator. An unnamed volume returns zero and leaves the buffer untouched.
unsigned int c_contact_query_transform_volume::copy_name(char *buffer, unsigned int size)
{
	return ((c_physlib_object_base *)this)->c_physlib_object_base::copy_name(buffer, size);
}

// Sets the volume's registered name. A null name removes the volume from the name registry.
void c_contact_query_transform_volume::set_name(char const *name)
{
	((c_physlib_object_base *)this)->c_physlib_object_base::set_name(name);
}

// Ignores the request. The base method adds no reference.
void c_contact_query_transform_volume::add_referenced_object(unsigned long unused)
{
	((c_physlib_object_base *)this)->c_physlib_object_base::add_referenced_object(unused);
}

// Writes the minimum and maximum corners of the volume's bounds.
// The volume must belong to a world. The world's collision tolerance expands the bounds on each side.
void c_contact_query_transform_volume::get_bounds(__m128 *out) const
{
	c_physlib_placed_query_volume::physlib_query_shape_get_bounds((s_physlib_query_volume_bounds *)out);
}

// Does nothing for a transform volume. This entry is slot 9 of the virtual table.
// The call comes after removals and before additions when the world rechecks overlaps against the collision filter.
void c_contact_query_transform_volume::on_overlap_refilter()
{
	callback_empty();
}

// Replaces the volume's collision shape.
// If the volume belongs to a world, it also updates the bounds and overlaps.
void c_contact_query_transform_volume::set_shape(c_physlib_query_volume_shape *shape)
{
	c_physlib_placed_query_volume::physlib_placed_shape_replace(shape);
}
