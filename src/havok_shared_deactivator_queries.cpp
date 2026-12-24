// @flags /O2 /GL-
// A one-byte query result returned through MSVC's hidden result pointer.
#include "kind_object_3192b0.h"

// @retail 0x3192a0
s_query_result_3192a0 kind_object_3192b0::query(void const *) const
{
	return false;
}

s_query_result_3192a0 kind_object_3192b0::slot_6(void const *context) const
{
	return kind_object_3192b0::query(context);
}

void *__cdecl function_31c4a0();

void *kind_object_3192b0::v3()
{
	return function_31c4a0();
}
