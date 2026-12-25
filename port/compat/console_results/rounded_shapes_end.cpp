// port/compat/console_results/rounded_shapes_end.cpp: the physics library's capsule and sphere give up their names as
// they end; the files that make them know the whole classes (src/havok_capsule_type_create.cpp,
// src/havok_sphere_type_create.cpp).

#include "physics_part_tables.h"
#include "../../../src/havok_capsule_type_create.cpp"
#include "../../../src/havok_sphere_type_create.cpp"
#include "check.h"

/* each shape is made with the class that its factory sees */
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

	{
		c_havok_allocated_capsule capsule(info);
		capsule.memory_size = 0x8000 | sizeof(capsule);
	}
	port_check(removed == 1, "the capsule gives up its name");
	removed = 0;
	{
		c_havok_allocated_sphere sphere(info);
		sphere.memory_size = 0x8000 | sizeof(sphere);
	}
	port_check(removed == 1, "the sphere gives up its name");
}
