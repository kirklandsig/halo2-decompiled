// @flags /O2 /arch:SSE /Gr
// The game uses the shape kind to decide which shapes support direct convex collision tests.

#include "base_definitions.h"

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
