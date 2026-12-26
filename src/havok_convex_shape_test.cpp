// @flags /O2 /arch:SSE /Gr
// When building a swept shape, the game uses the shape kind to decide whether to sweep a child
// directly or descend into its tree. The BSP contact filter excludes surfaces before using this
// check to decide whether to read a material pointer.

#include "base_definitions.h"
#include "havok_shape_type_names.h"
#include "havok_convex_shape_test.h"

class hkShape
{
public:
	virtual void slot00(void) {}
	virtual void slot01(void) {}
	virtual void slot02(void) {}
	virtual void slot03(void) {}
	virtual void slot04(void) {}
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
