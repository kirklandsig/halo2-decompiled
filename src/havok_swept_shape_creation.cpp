// @flags /O2 /arch:SSE /Gr
// The game wraps a child shape to account for its owning body's motion in collision queries.
// havok_component_shape_sweeps.cpp calls this function for the shapes of a body.
// The factory that creates a swept shape from a description is in havok_swept_shape_create.cpp.
#include "base_definitions.h"
#include "globals.h"
#include "physics_allocator.h"
#include <new>
#include "havok_swept_shape_creation.h"
#include "havok_shape_descriptions.h"
#include "counted_reference_objects.h"

#define k_havok_initial_sweep_speed_threshold 10.0f
#define k_havok_sweep_reduction_fraction 0.25f

// This view of c_havok_swept_shape is a plain block, whose size the game writes before it constructs the shape
// in place, to match the original's code.
#define c_havok_swept_shape_block_view c_havok_swept_shape
class c_havok_swept_shape_block_view
{
public:
	byte virtual_table_storage[4];
	word size_and_flags;
	byte reference_count_and_shape_fields[0x3a];

	c_havok_swept_shape_block_view(long wrapped_shape, void *owner, real speed_threshold);
	void havok_swept_shape_set_settings(s_havok_sweep_settings const *settings);
};
#undef c_havok_swept_shape_block_view

// Returns a new swept shape that retains the child at wrapped_shape and records owner as its body.
// The settings replace the initial threshold of 10 with the requested speed threshold
// and set the reduction to one quarter of that speed.
// @retail 0x1d7390
c_havok_swept_shape *havok_shape_create_swept_child(long wrapped_shape, void *owner, real requested_threshold)
{
	// Taking both addresses keeps the owner and threshold in stack slots.
	(void)&owner;
	(void)&requested_threshold;
	c_havok_swept_shape *swept_shape = (c_havok_swept_shape *)
		((c_havok_allocator *)g_havok_memory_allocator)->allocate_block((long)sizeof(c_havok_swept_shape), k_havok_shape_memory_tag);
	swept_shape->size_and_flags = (word)sizeof(c_havok_swept_shape);
	swept_shape = new (swept_shape) c_havok_swept_shape(wrapped_shape, owner, k_havok_initial_sweep_speed_threshold);

	// The constructor already retained the child. Applying the settings leaves that reference alone.
	s_havok_sweep_settings settings;
	settings.speed_threshold = requested_threshold;
	settings.child = wrapped_shape;
	settings.speed_reduction = requested_threshold * k_havok_sweep_reduction_fraction;
	swept_shape->havok_swept_shape_set_settings(&settings);
	return swept_shape;
}
