// Check that destroying a capsule or sphere clears its registered name. Use the complete class definitions
// visible to the shape factories.

#include "physics_part_tables.h"
#include "../../../src/physics_library/shapes/physlib_capsule_type_create.cpp"
#include "../../../src/physics_library/shapes/physlib_sphere_type_create.cpp"
#include "../../../src/physics_library/shapes/physlib_allocated_capsule.cpp"
#include "../../../src/physics_library/shapes/physlib_allocated_sphere.cpp"
#include "check.h"

static int removed;
/* Count requests to clear a shape's registered name. Both destructors pass a null pointer
   to set_name when the shape has a name. */
void c_named_tag_shape::set_name(char const *name) { removed += !name; }

static void port_test(void)
{
	s_physlib_rounded_primitive_settings info = {};

	/* The flag 0x8000 marks a named shape. Each scope ends with a call to its shape's destructor. */

	{
		c_physlib_allocated_capsule capsule(info);
		capsule.size_and_flags = 0x8000 | sizeof(capsule);
	}
	port_check(removed == 1, "the capsule gives up its name");
	removed = 0;
	{
		c_physlib_allocated_sphere sphere(info);
		sphere.size_and_flags = 0x8000 | sizeof(sphere);
	}
	port_check(removed == 1, "the sphere gives up its name");
}
