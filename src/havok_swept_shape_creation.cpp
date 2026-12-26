// @flags /O2 /arch:SSE /Gr
// The game wraps a child shape to account for its owning body's motion in collision queries.
#include "base_definitions.h"
#include "globals.h"
#include <new>
#include "havok_swept_shape_creation.h"
#include "havok_sweep_settings.h"
#include "counted_reference_objects.h"

class c_havok_block_allocator
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void *allocate_block(long size, long tag) = 0;
};

// This view of c_havok_swept_shape has no virtual functions before placement construction to match the original's code.
class c_havok_swept_shape_block_view
{
public:
	byte field_0[4];
	word size_and_flags;
	byte field_6[0x3a];
};

#define HAVOK_SWEPT_SHAPE_CREATION_VIEW c_havok_swept_shape_block_view
#include "havok_swept_shape.h"
#undef HAVOK_SWEPT_SHAPE_CREATION_VIEW

// The settings replace the initial threshold of 10 with the requested speed threshold
// and set the reduction to one quarter of that speed.
// @retail 0x1d7390
c_havok_swept_shape *havok_shape_create_swept_child(long wrapped_shape, void *owner, real requested_threshold)
{
	// Taking both addresses keeps the owner and threshold in stack slots.
	(void)&owner;
	(void)&requested_threshold;
	c_havok_swept_shape *swept_shape = (c_havok_swept_shape *)
		((c_havok_block_allocator *)g_havok_memory_allocator)->allocate_block(0x40, k_havok_shape_memory_tag);
	swept_shape->size_and_flags = 0x40;
	swept_shape = new (swept_shape) c_havok_swept_shape(wrapped_shape, owner, 10.0f);

	// The constructor already retained the child. Applying the settings leaves that reference alone.
	s_havok_sweep_settings settings;
	settings.speed_threshold = requested_threshold;
	settings.child = wrapped_shape;
	settings.speed_reduction = requested_threshold * 0.25f;
	swept_shape->havok_swept_shape_set_settings(&settings);
	return swept_shape;
}
