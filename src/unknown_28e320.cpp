#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_2551c0.h"
// @flags /O2 /Ob0 /Gr

struct s_28e320
{
	byte field_0[4];
	long field_4;
	byte field_8[0xc];
	short field_14;
	byte field_16[2];
	long field_18;
	byte field_1c[0x18];
};

struct s_28e324
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

void function_118fe0(long arg_0, bool arg_1);

// @retail 0x28e320
bool function_28e320(long arg_0, long arg_1)
{
	bool local_2 = false;
	byte *local_4 = g_5044c8->data;
	long local_5 = (arg_0 & 0xffff) * sizeof(s_28e320);
	s_28e320 *local_0 = (s_28e320 *)(local_4 + local_5);
	s_handler_object_view *local_1 = handler_object_get(arg_1);
	s_28e324 *local_3;
	if (!local_1->flags134 && (local_3 = (s_28e324 *)((byte *)local_1 + local_1->ai_offset)) != NULL && local_3->field_8 == NONE)
	{
		local_3->field_c = local_0->field_18;
		local_0->field_18 = arg_1;
		local_3->field_8 = arg_0;
		local_3->field_4 = local_0->field_4;
		function_118fe0(arg_1, true);
		local_0->field_14++;
		local_2 = true;
	}
	return local_2;
}

/* a record's sort type from its definition's two flag bits; retail calls it out of
   line from both callers (0x413e1 in 0x41040, 0x415c9 in 0x41490) and both spill
   their delta vector around the call, so it is built here without inlining */
// @retail 0x40e10
inline long function_40e10(bool first, bool second)
{
	long result = 3;
	if (first)
		result = second ? 0 : 1;
	else if (second)
		result = 2;
	return result;
}
