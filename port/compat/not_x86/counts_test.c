/* Copies the native drawing counters into the game-side graphics tests' outputs.
   The drawing code uses eight-byte longs and the tests use four-byte longs,
   whether the caller supplies an array or separate pointers. */
#include "../../graphics/graphics.h"

#define COUNTS(name, size) \
void test_##name(unsigned *out) \
{ \
	unsigned long values[size]; \
	name(values); \
	for (unsigned i = 0; i < size; i++) \
		out[i] = values[i]; \
}

#define TWO(name) \
void test_##name(unsigned *a, unsigned *b) \
{ \
	unsigned long x, y; \
	name(&x, &y); \
	*a = x; \
	*b = y; \
}

#define THREE(name) \
void test_##name(unsigned *a, unsigned *b, unsigned *c) \
{ \
	unsigned long x, y, z; \
	name(&x, &y, &z); \
	*a = x; \
	*b = y; \
	*c = z; \
}

TWO(port_program_four_counts)
TWO(port_program_wide_counts)
THREE(port_stream_counts)
THREE(port_stream_reuse_counts)
THREE(port_stream_plan_counts)
THREE(port_stream_rows_counts)

COUNTS(port_program_code_counts, 6)
COUNTS(port_backend_counts, 8)
COUNTS(port_backend_depth_counts, 5)
COUNTS(port_backend_draw_counts, 10)
COUNTS(port_pixel_kind_counts, 7)
COUNTS(port_eye_counts, 2)
COUNTS(port_swizzled_counts, 7)
COUNTS(port_queued_copy_counts, 4)
COUNTS(port_resource_wait_counts, 3)
COUNTS(port_vulkan_shader_counts, 3)
COUNTS(port_vulkan_pixel_counts, PORT_VULKAN_PIXEL_COUNTS)
COUNTS(port_vulkan_carry_counts, 7)
COUNTS(port_vulkan_depth_colour_counts, 2)
COUNTS(port_vulkan_shadow_raw_counts, 4)
COUNTS(port_vulkan_texture_compare_counts, 4)
COUNTS(port_target_places_counts, 5)
COUNTS(port_vulkan_shapes_counts, 5)
COUNTS(port_visibility_counts, PORT_VISIBILITY_COUNTS)

void test_port_swizzled_shape_counts(DWORD width, DWORD height, unsigned *out)
{
	unsigned long values[2];
	port_swizzled_shape_counts(width, height, values);
	out[0] = values[0];
	out[1] = values[1];
}
