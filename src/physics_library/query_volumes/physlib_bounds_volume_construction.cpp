// @flags /O2 /GL-
// Builds the axis-aligned box volume that contact queries add to the physics world, and gives access to its name. A new
// volume has no shape, the corners and the filter of its description, and an empty list of bodies.
#include "physlib_bounds_volume.h"
#include "physlib_object_base.h"

// @retail 0x30b480
c_contact_query_bounds_volume::c_contact_query_bounds_volume(c_contact_query_bounds_info const *info)
{
	lower = info->bounds.minimum;
	upper = info->bounds.maximum;
	collidable.info.collision_filter = info->collision_filter;
}

// Copies the volume's registered name into the buffer and returns its full length.
// An unnamed volume returns zero and leaves the buffer untouched.
// A name of size bytes or more leaves no terminator.
unsigned int c_contact_query_bounds_volume::copy_name(char *buffer, unsigned int size)
{
	return ((c_physlib_object_base *)this)->c_physlib_object_base::copy_name(buffer, size);
}

// Sets the registered name. A null name takes the volume out of the name registry.
void c_contact_query_bounds_volume::set_name(char const *name)
{
	((c_physlib_object_base *)this)->c_physlib_object_base::set_name(name);
}
