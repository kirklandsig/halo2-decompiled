// @flags /O2 /arch:SSE /Gr
// The game wraps a child shape to account for its owning body's motion in collision queries.
// physlib_component_shape_sweeps.cpp calls this function for the shapes of a body.
// The factory that creates a swept shape from a description is in physlib_swept_shape_create.cpp.
#include "base_definitions.h"
#include "globals.h"
#include "physics_allocator.h"
#include <new>
#include "physlib_swept_shape_creation.h"
#include "physlib_shape_descriptions.h"
#include "counted_reference_objects.h"

#define k_physlib_initial_sweep_speed_threshold 10.0f
#define k_physlib_sweep_reduction_fraction 0.25f

// This view of c_physlib_swept_shape is a plain block, whose size the game writes before it constructs the shape
// in place, to match the original's code.
#define c_physlib_swept_shape_block_view c_physlib_swept_shape
class c_physlib_swept_shape_block_view
{
public:
	byte virtual_table_storage[4];
	word size_and_flags;
	byte reference_count_and_shape_fields[0x3a];

	c_physlib_swept_shape_block_view(long wrapped_shape, void *owner, real speed_threshold);
	void physlib_swept_shape_set_settings(s_physlib_sweep_settings const *settings);
};
#undef c_physlib_swept_shape_block_view

// Returns a new swept shape that retains the child at wrapped_shape and records owner as its body.
// The settings replace the initial threshold of 10 with the requested speed threshold
// and set the reduction to one quarter of that speed.
// @retail 0x1d7390
c_physlib_swept_shape *physlib_shape_create_swept_child(long wrapped_shape, void *owner, real requested_threshold)
{
	// Taking both addresses keeps the owner and threshold in stack slots.
	(void)&owner;
	(void)&requested_threshold;
	c_physlib_swept_shape *swept_shape = (c_physlib_swept_shape *)
		((c_physlib_allocator *)g_physlib_memory_allocator)->allocate_block((long)sizeof(c_physlib_swept_shape), k_physlib_shape_memory_tag);
	swept_shape->size_and_flags = (word)sizeof(c_physlib_swept_shape);
	swept_shape = new (swept_shape) c_physlib_swept_shape(wrapped_shape, owner,
		k_physlib_initial_sweep_speed_threshold);

	// The constructor already retained the child. Applying the settings leaves that reference alone.
	s_physlib_sweep_settings settings;
	settings.speed_threshold = requested_threshold;
	settings.child = wrapped_shape;
	settings.speed_reduction = requested_threshold * k_physlib_sweep_reduction_fraction;
	swept_shape->physlib_swept_shape_set_settings(&settings);
	return swept_shape;
}
