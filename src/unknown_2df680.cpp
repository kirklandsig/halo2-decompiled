// @flags /O2 /GL- /GX
// Havok (third-party physics library): the destructor of a shape reference
// that also holds a counted object, dropping one reference to it.
#include "unknown_1eb350.h"

class class_3009c0
{
public:
	void drop_one_reference();
};

// @retail 0x2df680
c_shape_library_base_a::~c_shape_library_base_a()
{
	counted->drop_one_reference();
}
