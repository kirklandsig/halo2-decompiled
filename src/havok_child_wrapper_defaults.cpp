// @flags /O2 /GL- /GX
// Havok (third-party physics library): the default description of the shape that wraps one other shape. It is
// one of the callbacks in g_havok_child_wrapper_callback_table.
#include <new>
#include "havok_child_wrapper_defaults.h"

// the start of every shape's description: the user value, which the constructor sets to 0
struct s_havok_shape_description
{
	long user_value;

	s_havok_shape_description();
};

struct s_havok_empty_wrapper_info : s_havok_shape_description
{
	long child;

	s_havok_empty_wrapper_info() : child(0) {}
};

// The default description has user value 0 and no child. Supply a child before calling
// havok_child_wrapper_create, which takes a reference to it.
// @retail 0x2fbff0
void __cdecl havok_child_wrapper_initialize_info(void *memory)
{
	new (memory) s_havok_empty_wrapper_info();
}
