// @flags /O2 /GL- /GX
#include "lane_a_motion_leaves.h"
// @retail 0x3193c0
class_3193c0::class_3193c0(void const *position,void const *orientation)
	: c_motion_dispatch(position,orientation), source(0)
{
	field_10=0;
	function_319740(0.0f);
	field_70.m128_f32[3]=1.0f;
}
