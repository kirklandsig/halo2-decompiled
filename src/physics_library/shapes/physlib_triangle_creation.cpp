// @flags /O2 /GL- /GX
// The physics library builds triangle collision shapes at run time from a description that holds
// three corners, a collision radius and a user value.
#include <new>
#include "physlib_shape_descriptions.h"
#include "physlib_shape_base.h"
#include "physlib_triangle_creation.h"
#include "layout_checks.h"

#include "physlib_shape_method_bodies.h"
#include "port_differences.h"

// A triangle description with its default values. The base constructors set the user value and the radius.
// The export fills the same layout through s_physlib_triangle_description, where it copies the radius as a word.
// In both records the corners start at byte 16.
struct s_physlib_default_triangle_info : s_physlib_radius_description
{
	__m128 corners[3];

	s_physlib_default_triangle_info()
	{
		corners[0] = _mm_setzero_ps();
		corners[1] = _mm_setzero_ps();
		corners[2] = _mm_setzero_ps();
	}
};

// Initializes a triangle description in 64 bytes of caller-supplied storage.
// All three corners start at the origin. The user value starts at zero and the convex radius
// defaults to 0.05.
// @retail 0x2fca80
void __cdecl physlib_triangle_type_init_description(void *memory)
{
	new (memory) s_physlib_default_triangle_info;
}

// The creation callback reads the same three corners as first and second in the base
// settings and third here.
struct s_physlib_triangle_creation_info : s_physlib_rounded_primitive_settings
{
	__m128 third;
};

CHECK_OFFSET(s_physlib_default_triangle_info, corners, 0x10);
CHECK_SIZE(s_physlib_default_triangle_info, 0x40);
CHECK_SIZE(s_physlib_triangle_creation_info, 0x40);

// A triangle built at run time has the same layout as c_triangle_shape.
class c_physlib_allocated_triangle : public c_physlib_rounded_shape_base
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_shape_memory_tag)

	__m128 corners[3];

	c_physlib_allocated_triangle(s_physlib_triangle_creation_info const &info) : c_physlib_rounded_shape_base(info)
	{
		corners[0] = info.first;
		corners[1] = info.second;
		corners[2] = info.third;
	}
	// The PC build forwards queries to c_triangle_shape. In the matching build the constructor
	// uses the virtual table only to store its address, so a placeholder for copy_name suffices.
	PORT_ONLY(PHYSLIB_TRIANGLE_METHODS(c_physlib_allocated_triangle))
	CONSOLE_ONLY(virtual void copy_name_slot() {})
};

// Builds a triangle shape from a filled description.
// @retail 0x2fcaf0
c_physlib_allocated_triangle *__cdecl physlib_triangle_type_create(s_physlib_triangle_creation_info const &info)
{
	return new c_physlib_allocated_triangle(info);
}
