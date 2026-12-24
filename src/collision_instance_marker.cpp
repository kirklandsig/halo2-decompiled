#include "unknown_244980.h"
#include "word_holder_2df1f0.h"

// @flags /O2 /arch:SSE /Gr

struct __declspec(align(16)) s_query_result_244be0
{
	byte field_00[0x14];
	real field_14;
	byte field_18[8];
};

class c_query_callback_244be0
{
public:
	virtual void v0(void const *context, s_query_result_244be0 const *result) {}
};

void *c_marker_collection::c_marker_object::v3()
{
	return ((class_2df1f0 *)this)->function_2df1f0();
}

// @retail 0x244be0
void c_marker_collection::c_marker_object::function_244be0(void const *query, void const *context, c_query_callback_244be0 *callback)
{
	s_query_result_244be0 result;
	result.field_14 = 1.0f;
	callback->v0(context, &result);
}
