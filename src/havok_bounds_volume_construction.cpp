// @flags /O2 /GL-
// Havok (third-party physics library): builds the axis-aligned box volume that contact queries add to the
// physics world, and gives access to its name. A new volume has no shape, the corners and the filter of its
// description, and an empty list of bodies.
#include "havok_bounds_volume.h"
#include "havok_bsp_surface_keys.h"

// @retail 0x30b480
c_contact_query_bounds_volume::c_contact_query_bounds_volume(c_contact_query_bounds_info const *info)
{
	lower = info->lower;
	upper = info->upper;
	collidable.info.filter = info->filter;
}

// Copies the volume's registered name into the buffer. A volume without a name returns zero.
unsigned int c_contact_query_bounds_volume::v1(char *buffer, unsigned int size)
{
	return ((c_a *)this)->c_a::v1(buffer, size);
}

// Sets the registered name. A null name takes the volume out of the name registry.
void c_contact_query_bounds_volume::v2(char const *name)
{
	((c_a *)this)->c_a::v2(name);
}
