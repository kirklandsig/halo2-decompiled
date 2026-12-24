// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"
#include <new>

class c_havok_block_allocator
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void *havok_shape_create_swept_child(long arg_0, long arg_1) = 0;
};

struct s_havok_sweep_settings
{
	byte field_0[8];
	long wrapped_target;
	real speed_threshold;
	real speed_reduction;
	s_havok_sweep_settings();
};

class c_havok_swept_shape
{
public:
	byte field_0[4];
	word memory_size;
	byte field_6[0x3a];
	c_havok_swept_shape(long arg_0, void *arg_1, real arg_2);
	void havok_swept_shape_set_settings(s_havok_sweep_settings const *arg_0);
};

// Wraps a shape for a moving body and sets sweep distances to the given value and one quarter of it.
// @retail 0x1d7390
c_havok_swept_shape *havok_shape_create_swept_child(long arg_0, void *arg_1, real arg_2)
{
	(void)&arg_1;
	(void)&arg_2;
	c_havok_swept_shape *local_0 = (c_havok_swept_shape *)((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0x40, 0x22);
	local_0->memory_size = 0x40;
	local_0 = new (local_0) c_havok_swept_shape(arg_0, arg_1, 10.0f);
	s_havok_sweep_settings local_1;
	local_1.speed_threshold = arg_2;
	local_1.wrapped_target = arg_0;
	local_1.speed_reduction = arg_2 * 0.25f;
	local_0->havok_swept_shape_set_settings(&local_1);
	return local_0;
}
