// @flags /O2 /GL- /GX
// The callback in g_physlib_child_wrapper_callback_table that constructs the default description of the shape that
// wraps one other shape.
#include <new>
#include "physlib_shape_descriptions.h"
#include "physlib_child_wrapper_defaults.h"

struct s_physlib_empty_wrapper_info : s_physlib_shape_description
{
	long child;

	s_physlib_empty_wrapper_info() : child(0) {}
};

// Constructs a wrapper description in the memory given, with a zero user value and no child.
// physlib_child_wrapper_create requires a child and takes a reference to it.
// @retail 0x2fbff0
void __cdecl physlib_child_wrapper_initialize_info(void *memory)
{
	new (memory) s_physlib_empty_wrapper_info();
}
