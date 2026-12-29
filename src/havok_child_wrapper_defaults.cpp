// @flags /O2 /GL- /GX
// Havok (third-party physics library): the callback in g_havok_child_wrapper_callback_table that constructs
// the default description of the shape that wraps one other shape.
#include <new>
#include "havok_shape_descriptions.h"
#include "havok_child_wrapper_defaults.h"

struct s_havok_empty_wrapper_info : s_havok_shape_description
{
	long child;

	s_havok_empty_wrapper_info() : child(0) {}
};

// Constructs a wrapper description in the memory given, with a zero user value and no child.
// havok_child_wrapper_create requires a child and takes a reference to it.
// @retail 0x2fbff0
void __cdecl havok_child_wrapper_initialize_info(void *memory)
{
	new (memory) s_havok_empty_wrapper_info();
}
