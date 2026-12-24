// @flags /O2 /GL- /GX
// Havok (third-party physics library): the destructor of a shape reference
// that also holds a counted object, dropping one reference to it.
#include "havok_tree_shape.h"

class c_havok_counted_tree
{
public:
	void drop_one_reference();
};

// @retail 0x2df680
c_shape_library_base_a::~c_shape_library_base_a()
{
	tree_reference->drop_one_reference();
}
