// @flags /O2 /arch:SSE /Gr
// Tells whether the game treats a shape as convex, by its kind. Collision surfaces count too.
// When building a swept shape, it uses this test to decide whether to sweep a child directly
// or descend into its tree. The contact filter for the level geometry (BSP) excludes
// surfaces before using this check to decide whether to read a material pointer.

#include "base_definitions.h"
#include "havok_shape_type_names.h"
#include "havok_convex_shape_test.h"

class hkShape
{
public:
	// Only kind_code is called here. The first five names mark inherited virtual table positions.
	virtual void destroy(void) {}
	virtual void copy_name(void) {}
	virtual void set_name(void) {}
	virtual void get_type_descriptor(void) {}
	virtual void add_referenced_object(void) {}
	virtual long kind_code(void) const { return 0; }
};

// @retail 0x182180
bool havok_shape_is_convex(hkShape const *shape)
{
	bool result = false;

	switch (shape->kind_code())
	{
	case _havok_shape_type_convex:
	case _havok_shape_type_sphere:
	case _havok_shape_type_triangle:
	case _havok_shape_type_box:
	case _havok_shape_type_capsule:
	case _havok_shape_type_convex_hull:
	case _havok_shape_type_surface:
		result = true;
		break;
	}
	return result;
}
