// @flags /O2 /GL- /GX
// Havok (third-party physics library): builds an object with a cleared
// second field in place.
#include <new>

struct s_havok_shape_description
{
	long field_0;

	s_havok_shape_description();
};

struct s_havok_empty_wrapper_info : s_havok_shape_description
{
	long field_4;

	s_havok_empty_wrapper_info() : field_4(0) {}
};

// Constructs a child wrapper description with a zero user value and a null child.
// @retail 0x2fbff0
void __cdecl havok_child_wrapper_initialize_info(void *memory)
{
	new (memory) s_havok_empty_wrapper_info();
}
