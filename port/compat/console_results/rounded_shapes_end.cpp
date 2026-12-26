// Check that destroying a capsule or sphere clears its registered name. Use the complete class definitions
// visible to the shape factories.

#include "physics_part_tables.h"
#include "../../../src/havok_capsule_type_create.cpp"
#include "../../../src/havok_sphere_type_create.cpp"
#include "check.h"

/* Constructs each test shape with the class definition its factory sees.
   The capsule clears its name directly. The sphere calls the part registry. The test counts both calls. */
c_havok_allocated_capsule::c_havok_allocated_capsule(s_havok_rounded_primitive_settings const &info)
	: c_havok_rounded_shape_base(info) {}
c_havok_allocated_sphere::c_havok_allocated_sphere(s_havok_rounded_primitive_settings const &info)
	: c_havok_rounded_shape_base(info) {}

static int removed;
void c_havok_allocated_capsule::set_name(char const *name) { removed += !name; }
void c_part_registry::set_name(char const *name) { removed += !name; }

static void port_test(void)
{
	s_havok_rounded_primitive_settings info = {};

	/* Bit 0x8000 marks a named shape. Each scope ends with a call to its shape's destructor. */

	{
		c_havok_allocated_capsule capsule(info);
		capsule.size_and_flags = 0x8000 | sizeof(capsule);
	}
	port_check(removed == 1, "the capsule gives up its name");
	removed = 0;
	{
		c_havok_allocated_sphere sphere(info);
		sphere.size_and_flags = 0x8000 | sizeof(sphere);
	}
	port_check(removed == 1, "the sphere gives up its name");
}
