// @flags /O2 /arch:SSE /Gr
// When building a swept shape, the game uses the shape kind to decide whether to sweep a child
// directly or descend into its tree. Contact tests also use this check before reading material data.

#include "base_definitions.h"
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
	case 1:
	case 4:
	case 5:
	case 6:
	case 7:
	case 8:
	case 24:
		result = true;
		break;
	}
	return result;
}
