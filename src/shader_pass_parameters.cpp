// @flags /O2 /arch:SSE /Gr
// Each shader pass combines fixed material values, inputs from the scene and animated parameters.
// A pass sets up one draw. Its variant selects the programs that process vertices and color pixels.
// Change masks track which inputs need a fresh value and which constants to send to the graphics device.
// Start at shader_pass_apply, whose calls give the order of the work.
// The renderer also sets its clip distances, screen rectangle, safe area and split-screen view bounds here.
// render_is_widescreen and frame_mode_omits_screen_effects answer display and frame-mode questions.
// real_floored_to_long rounds a real down to an integer.

#include "tag_groups.h"
#include "angles.h"
#include "shader_pass_state.h"
#include "shader_pass_records.h"
#include "geometry_materials.h"
#include "tag_function_data.h"
#include "shader_input_state.h"
#include "timed_effect.h"
#include "base_definitions.h"
#include "bit_vector.h"
#include "packed_shader_alpha.h"
#include "globals.h"
#include "game_loop.h"
#include <xmmintrin.h>
#include <string.h>
#include <math.h>
#include "effects.h"
#include "sampler_state.h"
#include "render_filters_and_visibility.h"
#include "render_device.h"
#include "main_frame_timing.h"
#include "shader_external_vector.h"
#include "tag_function.h"
#include "color_conversion.h"
#include "color_packing.h"
#include "bitmap_pixels.h"
#include "render_lights_shadows_sky.h"
#include "render_visibility_lists.h"
#include "view_projection_and_weather.h"
#include "camera_storage.h"
#include "value_limits.h"
#include "particle_tag_interface.h"

#define k_shader_default_inverse_scale 100000.0f /* for a nonpositive screen scale */
#define k_shader_minimum_rotation 0.0001f /* turns */

// A range of a shader table (SHADER_RANGE_FIRST in shader_pass_records.h). Some of the functions below read it
// through this struct, whose types match the original's code.
struct s_packed_shader_range
{
	word packed;
	__forceinline dword count() const { return SHADER_RANGE_COUNT((dword)packed); }
	__forceinline long index() const { return SHADER_RANGE_FIRST(packed); }
};

// Tells which changes make a shader input out of date. Scalars, vectors and switches each number their keys from zero.
// Each dependency sets a bit for that key in the corresponding change mask.
struct s_shader_input_dependency
{
	byte type;  /* e_shader_input_type */
	signed char key;
	byte unknown2[5];
	byte depends_on_shader : 1;
	byte depends_on_object : 1;
	byte depends_on_light : 1;
	byte uses_object_lighting : 1;
	byte depends_on_view : 1;
	byte flags_pad : 3;
	byte extra;
	byte unknown9[3];
};

enum { k_shader_input_dependency_count = 0x5e };

// Each row starts with the input type and its key within that type.
// Look up scalar keys in shader_input_get_scalar in render_lights_shadows_sky.cpp,
// vector keys in e_shader_external_vector in shader_external_vector.cpp,
// and switch keys in shader_external_index_get in render_visibility_lists.cpp.
// The table includes keys that the input readers do not handle.
// The numbers after the first braces give the flags for shader, object, light,
// object lighting and view, followed by padding and extra.
// Nothing reads the bytes in braces. The first row has key -1 and sets no bits.
s_shader_input_dependency g_shader_input_dependency_table[k_shader_input_dependency_count] =
{
	{ _shader_input_scalar, -1, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x01 } },
	{ _shader_input_vector, 0, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 1, { 0x00, 0x00, 0x02 } },
	{ _shader_input_vector, 1, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 1, { 0x00, 0x00, 0x03 } },
	{ _shader_input_vector, 2, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 1, { 0x00, 0x00, 0x04 } },
	{ _shader_input_vector, 3, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x05 } },
	{ _shader_input_vector, 4, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x06 } },
	{ _shader_input_scalar, 0, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x07 } },
	{ _shader_input_vector, 5, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x08 } },
	{ _shader_input_vector, 6, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x09 } },
	{ _shader_input_vector, 7, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 1, { 0x00, 0x00, 0x0a } },
	{ _shader_input_vector, 8, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 1, { 0x00, 0x00, 0x0b } },
	{ _shader_input_vector, 9, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 1, { 0x00, 0x00, 0x0c } },
	{ _shader_input_vector, 10, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 1, { 0x00, 0x00, 0x0d } },
	{ _shader_input_vector, 11, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 1, { 0x00, 0x00, 0x0e } },
	{ _shader_input_vector, 12, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 1, { 0x00, 0x00, 0x0f } },
	{ _shader_input_scalar, 1, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x10 } },
	{ _shader_input_vector, 13, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x11 } },
	{ _shader_input_scalar, 2, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 1, 0, 0, 0, { 0x00, 0x00, 0x12 } },
	{ _shader_input_vector, 14, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 1, 0, 0, 1, { 0x00, 0x00, 0x13 } },
	{ _shader_input_vector, 15, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 1, 0, 0, 0, { 0x00, 0x00, 0x14 } },
	{ _shader_input_vector, 16, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 1, 0, 0, 1, { 0x00, 0x00, 0x15 } },
	{ _shader_input_vector, 17, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 1, 0, 0, 0, { 0x00, 0x00, 0x16 } },
	{ _shader_input_vector, 18, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x17 } },
	{ _shader_input_scalar, 10, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x18 } },
	{ _shader_input_vector, 19, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x19 } },
	{ _shader_input_scalar, 3, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x1a } },
	{ _shader_input_scalar, 4, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x1b } },
	{ _shader_input_scalar, 5, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x1c } },
	{ _shader_input_scalar, 6, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x1d } },
	{ _shader_input_vector, 20, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x1e } },
	{ _shader_input_scalar, 7, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x1f } },
	{ _shader_input_scalar, 8, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x20 } },
	{ _shader_input_scalar, 9, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x21 } },
	{ _shader_input_switch, 0, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x22 } },
	{ _shader_input_switch, 1, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x23 } },
	{ _shader_input_switch, 2, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x24 } },
	{ _shader_input_switch, 3, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x25 } },
	{ _shader_input_switch, 4, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 1, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x26 } },
	{ _shader_input_scalar, 11, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x27 } },
	{ _shader_input_scalar, 12, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x28 } },
	{ _shader_input_scalar, 13, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x29 } },
	{ _shader_input_scalar, 14, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x2a } },
	{ _shader_input_scalar, 15, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x2b } },
	{ _shader_input_scalar, 16, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x2c } },
	{ _shader_input_scalar, 17, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x2d } },
	{ _shader_input_scalar, 18, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x2e } },
	{ _shader_input_scalar, 19, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x2f } },
	{ _shader_input_scalar, 20, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x30 } },
	{ _shader_input_vector, 21, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x31 } },
	{ _shader_input_vector, 22, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x32 } },
	{ _shader_input_vector, 23, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 1, 0, 0, 1, 0, 0, 0, { 0x00, 0x00, 0x33 } },
	{ _shader_input_switch, 5, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 1, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x34 } },
	{ _shader_input_vector, 24, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 1, 0, 0, 1, 0, 0, 0, { 0x00, 0x00, 0x35 } },
	{ _shader_input_scalar, 21, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 1, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x36 } },
	{ _shader_input_scalar, 22, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 1, 0, 0, 0, { 0x00, 0x00, 0x37 } },
	{ _shader_input_scalar, 23, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 1, 0, 0, 0, { 0x00, 0x00, 0x38 } },
	{ _shader_input_scalar, 24, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x39 } },
	{ _shader_input_vector, 25, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x3a } },
	{ _shader_input_vector, 26, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x3b } },
	{ _shader_input_scalar, 25, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x3c } },
	{ _shader_input_scalar, 26, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x3d } },
	{ _shader_input_scalar, 27, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x3e } },
	{ _shader_input_scalar, 28, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x3f } },
	{ _shader_input_vector, 27, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x40 } },
	{ _shader_input_vector, 28, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x41 } },
	{ _shader_input_scalar, 29, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x42 } },
	{ _shader_input_scalar, 30, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x43 } },
	{ _shader_input_scalar, 31, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x44 } },
	{ _shader_input_scalar, 32, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x45 } },
	{ _shader_input_vector, 29, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x46 } },
	{ _shader_input_vector, 30, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x47 } },
	{ _shader_input_scalar, 33, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x48 } },
	{ _shader_input_vector, 31, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x49 } },
	{ _shader_input_vector, 32, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x4a } },
	{ _shader_input_scalar, 34, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x4b } },
	{ _shader_input_scalar, 35, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x4c } },
	{ _shader_input_scalar, 36, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x4d } },
	{ _shader_input_vector, 33, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x4e } },
	{ _shader_input_vector, 34, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x4f } },
	{ _shader_input_vector, 35, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 1, 0, 0, 1, 0, 0, 0, { 0x00, 0x00, 0x50 } },
	{ _shader_input_switch, 6, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x51 } },
	{ _shader_input_switch, 7, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x52 } },
	{ _shader_input_scalar, 37, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x53 } },
	{ _shader_input_scalar, 38, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x54 } },
	{ _shader_input_vector, 36, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x55 } },
	{ _shader_input_vector, 37, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x56 } },
	{ _shader_input_vector, 38, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x57 } },
	{ _shader_input_vector, 39, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x58 } },
	{ _shader_input_vector, 40, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x59 } },
	{ _shader_input_vector, 41, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 1, { 0x00, 0x00, 0x5a } },
	{ _shader_input_scalar, 39, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x5b } },
	{ _shader_input_scalar, 40, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x5c } },
	{ _shader_input_scalar, 41, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x5d } },
	{ _shader_input_scalar, 42, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x00 } }
};

// Each bit selects an input key. extra_vector_mask marks the vector keys with extra set in the table, and
// nothing reads it.
struct s_shader_input_change_masks
{
	dword view_switch_mask, shader_switch_mask, object_lighting_switch_mask, light_switch_mask, object_switch_mask;
	dword shader_scalar_mask[k_shader_input_mask_words];
	dword view_scalar_mask[k_shader_input_mask_words];
	dword object_lighting_scalar_mask[k_shader_input_mask_words];
	dword light_scalar_mask[k_shader_input_mask_words];
	dword object_scalar_mask[k_shader_input_mask_words];
	dword extra_vector_mask[k_shader_input_mask_words];
	dword shader_vector_mask[k_shader_input_mask_words];
	dword view_vector_mask[k_shader_input_mask_words];
	dword object_lighting_vector_mask[k_shader_input_mask_words];
	dword light_vector_mask[k_shader_input_mask_words];
	dword object_vector_mask[k_shader_input_mask_words];
};

s_shader_input_change_masks g_shader_input_change_masks;

void shader_load_fixed_vertex_values(s_render_reset_state *shader, word const *range);
void shader_load_fixed_pixel_colors(s_render_reset_state *shader, word const *range);
void shader_pass_animate_textures(s_render_reset_state *shader, long group, long stage, long pass, long variant);
void shader_pass_apply_animations(s_render_reset_state *shader, long group, long stage, long pass, long variant);
void shader_inputs_refresh(s_render_reset_state *shader);
void __stdcall shader_load_input_vertex_values(s_render_reset_state *shader, word const *range);
void shader_load_input_pixel_colors(s_render_reset_state *shader, word const *range);
void __stdcall shader_apply_input_render_states(s_render_reset_state *shader, s_packed_shader_range const *range);
void __stdcall shader_apply_input_sampler_states(s_render_reset_state *shader, s_packed_shader_range const *range);
void __stdcall shader_submit_changed_pixel_constants(s_render_reset_state *shader);

// Gives the data of a material's shader. A particle tag of either kind supplies it through the particle interface.
PRIVATE inline s_material_shader_data const *material_get_data(long tag)
{
	// The group_tag of the tag's entry, read as a dword of the table: the named field makes other code.
	dword group = ((dword *)g_tag_instances)[(short)tag * (long)(sizeof(s_tag_instance) / sizeof(dword))];
	if (group == _tag_code_particle_model || group == _tag_code_particle)
		return (s_material_shader_data const *)particle_get_tag_interface(tag)->shader_reference();
	return ((s_material_shader *)g_tag_instances[tag & k_tag_index_mask].bytes)->data;
}

// Prepares a draw by updating the shader's values, textures and device states and sending them to the device.
// The four indices select a detail group of the material, a stage, a pass and a variant in that order.
// A change of material tag, pass definition or variant reloads the fixed values.
// A switch can change the pixel program within the same pass.
// @retail 0x16b90
void __stdcall shader_pass_apply(s_render_reset_state *shader, long tag, long group, long stage,
	long pass_index, long variant, real scale)
{
	// Find the pass and its variant in the tables of the material's shader.
	s_material_shader_data const *material = material_get_data(tag);
	s_material_shader_template *definition = (s_material_shader_template *)g_tag_instances[material->template_index & k_tag_index_mask].bytes;
	s_shader_pass_tables *tables = definition->tables;
	s_shader_stage_group *entry = TABLE_ENTRY(s_shader_stage_group, tables->groups, group);
	word packed = entry->stage_range;
	word pass_range = tables->stage_ranges[SHADER_RANGE_FIRST(packed) + stage];
	s_shader_pass_entry *pass = TABLE_ENTRY(s_shader_pass_entry, tables->passes, SHADER_RANGE_FIRST(pass_range) + pass_index);
	s_shader_pass_tag *pass_tag = (s_shader_pass_tag *)g_tag_instances[pass->pass_tag & k_tag_index_mask].bytes;
	s_shader_pass_definition *pass_definition = pass_tag->definition;
	s_shader_pass_program_view *record = TABLE_ENTRY(s_shader_pass_program_view, pass_definition->variants, variant);
	bool changed = record != shader->variant || pass_definition != shader->pass_definition;
	long previous = shader->index;
	bool different_tag = tag != previous;
	shader->previous_index = previous;
	shader->index = tag;
	// The texture detail bias uses the logarithm of the reciprocal scale.
	real inverse;
	if (scale > 0.0f)
		inverse = 1.0f / scale;
	else
		inverse = k_shader_default_inverse_scale;
	shader->inverse_scale = inverse;
	shader->scale_bias = (real)log((double)inverse) * k_natural_log_of_two;
	memset(&shader->changed_switches, 0, sizeof(dword));
	shader->program_changed = false;
	shader->changed_constants0 = 0;
	shader->changed_constants1 = 0;
	// Reload the fixed values when the material tag, pass definition or variant changes.
	if (changed || different_tag)
	{
		material = material_get_data(tag);
		// Written this way to match the original's code.
		*(s_material_shader_data const **)((byte *)shader + offsetof(s_render_reset_state, material)) = material;
		definition = (s_material_shader_template *)g_tag_instances[material->template_index & k_tag_index_mask].bytes;
		tables = definition->tables;
		shader->tables = tables;
		shader->stage_group = TABLE_ENTRY(s_shader_stage_group, shader->tables->groups, group);
		packed = shader->stage_group->stage_range;
		pass_range = shader->tables->stage_ranges[SHADER_RANGE_FIRST(packed) + stage];
		pass = TABLE_ENTRY(s_shader_pass_entry, shader->tables->passes, SHADER_RANGE_FIRST(pass_range) + pass_index);
		shader->pass = pass;
		s_shader_fixed_value_ranges *&range = shader->fixed_values;
		range = TABLE_ENTRY(s_shader_fixed_value_ranges, shader->tables->variants, SHADER_RANGE_FIRST(pass->variant_range) + variant);
		for (long word_index = 0; word_index < k_shader_input_mask_words; ++word_index)
			shader->dirty_scalar_mask[word_index] |= g_shader_input_change_masks.shader_scalar_mask[word_index];
		for (long mask_index = 0; mask_index < k_shader_input_mask_words; ++mask_index)
			shader->dirty_vector_mask[mask_index] |= g_shader_input_change_masks.shader_vector_mask[mask_index];
		shader->dirty_switch_mask |= g_shader_input_change_masks.shader_switch_mask;
		shader_state_load_bitmaps(shader, &range->texture_range);
		shader_load_fixed_vertex_values(shader, &range->vertex_value_range);
		if (changed)
		{
			// Apply the old pass's closing render states before the new pass takes over.
			s_shader_pass_program_view *old = shader->variant;
			if (old && shader->pass_definition)
				shader_state_apply_render_states(shader, &old->closing_render_state_range);
			shader->variant = record;
			shader->pass_definition = pass_definition;
			shader->scalar_mask[0] = shader->variant->scalar_mask[0];
			shader->scalar_mask[1] = shader->variant->scalar_mask[1];
			shader->vector_mask[0] = shader->variant->vector_mask[0];
			shader->vector_mask[1] = shader->variant->vector_mask[1];
			shader->switch_mask = shader->variant->switch_mask;
			shader_state_apply_render_states(shader, &shader->variant->render_state_range);
			shader_state_apply_samplers(shader, &shader->variant->sampler_state_range);
		}
	}
	// Bring the inputs up to date. A switch selects a block within a part of the pixel program.
	shader_inputs_refresh(shader);
	if (changed || (shader->changed_switches & shader->switch_mask))
	{
		record = shader->variant;
		shader->program_changed = true;
		// Build the program from parts if the count is nonzero.
		// The upper seven bits of the high byte hold the count. Its low bit belongs to the first index.
		if (!(((byte const *)&record->combiner_part_range)[k_shader_range_high_byte] & k_shader_range_count_high_byte_mask))
			memcpy(&shader->program, record->pixel_program, sizeof(shader->program));
		else
			shader_state_build_combiners(shader);
	}
	if (changed || different_tag || (shader->changed_switches & shader->switch_mask))
		shader_load_fixed_pixel_colors(shader, &shader->fixed_values->pixel_color_range);
	// Texture animation selects the bitmap frame before the pass assigns textures to stages.
	shader_pass_animate_textures(shader, group, stage, pass_index, variant);
	s_shader_pass_program_view *const &shader_record = shader->variant;
	shader_load_textures(shader, &shader_record->texture_range);
	// The values from the inputs come next, then the animated ones, which can replace them.
	shader_load_input_vertex_values(shader, &shader_record->input_vertex_value_range);
	shader_load_input_pixel_colors(shader, &shader_record->input_pixel_color_range);
	shader_apply_input_render_states(shader, (s_packed_shader_range const *)&shader_record->input_render_state_range);
	shader_apply_input_sampler_states(shader, (s_packed_shader_range const *)&shader_record->input_sampler_state_range);
	shader_pass_apply_animations(shader, group, stage, pass_index, variant);
	// Send the results to the graphics device.
	shader_state_apply_vertex_attributes(shader);
	shader_state_apply_vertex_constants(shader);
	shader_state_bind_textures(shader);
	texture_stages_apply();
	if (shader->program_changed)
		shader_state_apply_pixel_program(shader);
	else
		shader_submit_changed_pixel_constants(shader);
}

// Columns of the dependency table built below, in the order of the flags in s_shader_input_dependency.
enum
{
	_shader_column_shader,
	_shader_column_object,
	_shader_column_light,
	_shader_column_object_lighting,
	_shader_column_view,
	k_shader_dependency_column_count
};

// Collects the inputs that depend on the shader, view, light, object or object lighting in a mask for each.
// A change of one of these can then mark all affected inputs without walking the table again.
// @retail 0x167a0
void shader_inputs_build_change_masks()
{
	// A row for each type of input, a column for each source that an input can depend on.
	dword *tables[_shader_input_switch + 1][k_shader_dependency_column_count] = {
		{ 0, 0, 0, 0, 0 },
		{
			g_shader_input_change_masks.shader_scalar_mask,
			g_shader_input_change_masks.object_scalar_mask,
			g_shader_input_change_masks.light_scalar_mask,
			g_shader_input_change_masks.object_lighting_scalar_mask,
			g_shader_input_change_masks.view_scalar_mask
		},
		{
			g_shader_input_change_masks.shader_vector_mask,
			g_shader_input_change_masks.object_vector_mask,
			g_shader_input_change_masks.light_vector_mask,
			g_shader_input_change_masks.object_lighting_vector_mask,
			g_shader_input_change_masks.view_vector_mask
		},
		{
			&g_shader_input_change_masks.shader_switch_mask,
			&g_shader_input_change_masks.object_switch_mask,
			&g_shader_input_change_masks.light_switch_mask,
			&g_shader_input_change_masks.object_lighting_switch_mask,
			&g_shader_input_change_masks.view_switch_mask
		},
	};

	memset(g_shader_input_change_masks.object_vector_mask, 0, sizeof(g_shader_input_change_masks.object_vector_mask));
	memset(g_shader_input_change_masks.light_vector_mask, 0, sizeof(g_shader_input_change_masks.light_vector_mask));
	memset(g_shader_input_change_masks.object_lighting_vector_mask, 0, sizeof(g_shader_input_change_masks.object_lighting_vector_mask));
	memset(g_shader_input_change_masks.view_vector_mask, 0, sizeof(g_shader_input_change_masks.view_vector_mask));
	memset(g_shader_input_change_masks.shader_vector_mask, 0, sizeof(g_shader_input_change_masks.shader_vector_mask));
	memset(g_shader_input_change_masks.extra_vector_mask, 0, sizeof(g_shader_input_change_masks.extra_vector_mask));
	memset(g_shader_input_change_masks.object_scalar_mask, 0, sizeof(g_shader_input_change_masks.object_scalar_mask));
	memset(g_shader_input_change_masks.light_scalar_mask, 0, sizeof(g_shader_input_change_masks.light_scalar_mask));
	memset(g_shader_input_change_masks.object_lighting_scalar_mask, 0, sizeof(g_shader_input_change_masks.object_lighting_scalar_mask));
	memset(g_shader_input_change_masks.view_scalar_mask, 0, sizeof(g_shader_input_change_masks.view_scalar_mask));
	memset(g_shader_input_change_masks.shader_scalar_mask, 0, sizeof(g_shader_input_change_masks.shader_scalar_mask));
	g_shader_input_change_masks.object_switch_mask = 0;
	g_shader_input_change_masks.light_switch_mask = 0;
	g_shader_input_change_masks.object_lighting_switch_mask = 0;
	g_shader_input_change_masks.view_switch_mask = 0;
	g_shader_input_change_masks.shader_switch_mask = 0;

	// Each dependency sets the input's bit in every column that can change its value.
	s_shader_input_dependency *entry = g_shader_input_dependency_table;
	for (long i = k_shader_input_dependency_count; i > 0; i--, entry++)
	{
		if (entry->depends_on_shader)
			tables[entry->type][_shader_column_shader][entry->key >> k_bit_vector_dword_shift] |=
				1 << (entry->key & k_bit_vector_dword_mask);
		if (entry->depends_on_object)
			tables[entry->type][_shader_column_object][entry->key >> k_bit_vector_dword_shift] |=
				1 << (entry->key & k_bit_vector_dword_mask);
		if (entry->depends_on_light)
			tables[entry->type][_shader_column_light][entry->key >> k_bit_vector_dword_shift] |=
				1 << (entry->key & k_bit_vector_dword_mask);
		if (entry->uses_object_lighting)
			tables[entry->type][_shader_column_object_lighting][entry->key >> k_bit_vector_dword_shift] |=
				1 << (entry->key & k_bit_vector_dword_mask);
		if (entry->depends_on_view)
			tables[entry->type][_shader_column_view][entry->key >> k_bit_vector_dword_shift] |=
				1 << (entry->key & k_bit_vector_dword_mask);
		if (entry->extra && entry->type == _shader_input_vector)
			g_shader_input_change_masks.extra_vector_mask[entry->key >> k_bit_vector_dword_shift] |= 1 << (entry->key & k_bit_vector_dword_mask);
	}
}

// The bits of the reals 1 / 64 and 1024.
dword g_render_default_near_clip = 0x3c800000, g_render_default_far_clip = 0x44800000;
__int64 g_render_frame_count;

__declspec(noinline) void render_globals_set_defaults();

// Sets the state that rendering starts with: frame one and clip distances of 1/64 and 1024 units.
// A display with no known refresh rate defaults to 60 Hz.
// @retail 0x169f0
void render_globals_set_defaults()
{
	g_render_frame_count = 1;
	*(dword *)&g_render_clip_distances.lo = g_render_default_near_clip;
	*(dword *)&g_render_clip_distances.hi = g_render_default_far_clip;
	if (g_video_refresh_rate == 0)
		g_video_refresh_rate = k_default_video_refresh_rate;
}

s_display_setup g_render_display_setup;

// Copies the material's fixed values to parts of vertex attributes and constants. The target says which one, whether
// it is an attribute or a constant, and which components to copy (e_shader_value_component).
// @retail 0x17000
void shader_load_fixed_vertex_values(s_render_reset_state *shader, word const *range)
{
	// The places are added up in bytes to match the original's code.
	struct { dword *banks[2]; dword *masks[2]; } outputs = {
		{ (dword *)((byte *)shader + offsetof(s_render_reset_state, values)),
			(dword *)((byte *)shader + offsetof(s_render_reset_state, constants)) },
		{ (dword *)((byte *)shader + offsetof(s_render_reset_state, changed_attributes)),
			(dword *)((byte *)shader + offsetof(s_render_reset_state, changed_constants)) }
	};

	s_material_shader_data const *material = shader->material;
	s_shader_pass_tables *tables = shader->tables;
	dword *values = material->vertex_values;
	s_shader_value_target *target = TABLE_ENTRY(s_shader_value_target, tables->fixed_value_targets, SHADER_RANGE_FIRST(*range));
	for (long i = 0; i < SHADER_RANGE_COUNT(*range); ++target, ++i)
	{
		word packed = target->destination;
		// Bit zero now selects the bank. The component and texture bits remain above it.
		long destination_from_bank_bit = packed >> k_shader_vertex_value_constant_bit;
		long slot = SHADER_VERTEX_VALUE_INDEX(packed);
		dword *base = outputs.banks[destination_from_bank_bit & 1];
		dword *out = base + slot * (long)k_shader_vertex_slot_components;
		dword *source = values + target->source * (long)k_shader_vertex_slot_components;
		// Even a single component marks the whole slot for upload.
		dword *mask = outputs.masks[destination_from_bank_bit & 1];
		*mask |= 1 << slot;
		switch (SHADER_VERTEX_VALUE_COMPONENT((dword)target->destination))
		{
		case _shader_value_x: case _shader_value_scale_u_in_x: out[0] = source[0]; break;
		case _shader_value_y: case _shader_value_scale_u_in_y: out[1] = source[1]; break;
		case _shader_value_z: case _shader_value_scale_u_in_z: out[2] = source[2]; break;
		case _shader_value_w: case _shader_value_scale_u_in_w: out[3] = source[3]; break;
		case _shader_value_color: case _shader_value_scale_uvw: case _shader_value_offset_uvw:
			out[0] = source[0];
			out[1] = source[1];
			out[2] = source[2];
			break;
		case _shader_value_scale_uv_in_xy: case _shader_value_offset_uv_in_xy:
			out[0] = source[0];
			out[1] = source[1];
			break;
		case _shader_value_scale_uv_in_zw: case _shader_value_offset_uv_in_zw:
			out[2] = source[2];
			out[3] = source[3];
			break;
		case _shader_value_scale_and_offset_uv:
		case _shader_value_volume_row_u: case _shader_value_volume_row_v: case _shader_value_volume_row_w:
			out[0] = source[0];
			out[1] = source[1];
			out[2] = source[2];
			out[3] = source[3];
			break;
		case _shader_value_row_u: case _shader_value_row_v:
			out[0] = source[0];
			out[1] = source[1];
			out[3] = source[3];
			break;
		}
	}
}

const real g_render_screen_base_height = 480.0f, g_render_screen_base_width = 640.0f;

/* The pixels that a view keeps free along each split of the screen */
enum { k_split_screen_margin = 4 };

// Computes the outer and inner rectangles of a split-screen view.
// Each view spans one or more cells of the safe area. Its outer rectangle extends to the screen
// edges it touches. Its inner rectangle leaves a four-pixel margin along each split.
// @retail 0x2f6b0
void split_screen_get_view_bounds(s_view_grid_point const *position, s_view_grid_point const *grid,
	s_view_grid_point const *span, short_rectangle2d *outer, short_rectangle2d *inner)
{
	short_rectangle2d full = g_render_display_setup.screen_rectangles.display;
	short_rectangle2d bounds = g_render_display_setup.screen_rectangles.safe_area;
	s_view_grid_point step;
	step.x = (bounds.right - bounds.left) / grid->x;
	step.y = (bounds.bottom - bounds.top) / grid->y;
	short_rectangle2d cell;
	cell.left = bounds.left + position->x * step.x;
	cell.right = bounds.left + (span->x + position->x) * step.x;
	cell.top = bounds.top + position->y * step.y;
	cell.bottom = bounds.top + (span->y + position->y) * step.y;
	*outer = cell;
	*inner = cell;
	if (position->x == 0)
		outer->left = full.left;
	else
		inner->left += k_split_screen_margin;
	if (position->x + span->x >= grid->x)
		outer->right = full.right;
	else
		inner->right -= k_split_screen_margin;
	if (position->y == 0)
		outer->top = full.top;
	else
		inner->top += k_split_screen_margin;
	if (position->y + span->y >= grid->y)
		outer->bottom = full.bottom;
	else
		inner->bottom -= k_split_screen_margin;
}

__declspec(noinline) void render_set_screen_bounds(real scale, long horizontal_margin, long vertical_margin);

// Sets the display's rectangle to the scaled 640 by 480 screen and the safe area to what the horizontal and
// vertical margins, in pixels, leave of it.
// @retail 0x16a30
void render_set_screen_bounds(real scale, long horizontal_margin, long vertical_margin)
{
	g_render_display_setup.screen_rectangles.display.left = 0;
	g_render_display_setup.screen_rectangles.display.top = 0;
	g_render_display_setup.screen_rectangles.display.right = (short)(scale * g_render_screen_base_width);
	g_render_display_setup.screen_rectangles.display.bottom = (short)(scale * g_render_screen_base_height);
	g_render_display_setup.screen_rectangles.safe_area.right = g_render_display_setup.screen_rectangles.display.right - horizontal_margin;
	g_render_display_setup.screen_rectangles.safe_area.left = horizontal_margin;
	g_render_display_setup.screen_rectangles.safe_area.top = vertical_margin;
	g_render_display_setup.screen_rectangles.safe_area.bottom = g_render_display_setup.screen_rectangles.display.bottom - vertical_margin;
}

byte g_video_widescreen_enabled;

// Returns whether the renderer uses widescreen. The main menu uses the standard aspect ratio while its map is
// active and has a loaded BSP (level geometry).
// @retail 0x16a90
byte render_is_widescreen()
{
	s_current_game *game = g_current_game;
	if (game && game->map_active && game->active_bsp_index != NONE && game->game_type == _game_loop_state_main_menu)
		return false;
	return g_video_widescreen_enabled;
}

// Tells whether the frame mode skips screen effects such as depth blur, as modes 5 through 7 do.
// @retail 0x16ac0
bool frame_mode_omits_screen_effects()
{
	return g_frame_parameters.mode >= k_first_frame_mode_without_screen_effects && g_frame_parameters.mode <= k_last_unused_frame_mode;
}

// Returns the greatest integer that does not exceed the value.
// This declaration keeps the rounding operation out of line to match the original code.
inline __declspec(noinline) long real_floored_to_long(real value);

// Returns the greatest integer that is not above the value.
// Truncation rounds toward zero, so a negative value with a fractional part needs one more step down.
// @retail 0x16ae0
long real_floored_to_long(real value)
{
	__asm {
		movss xmm0, value
		cvttss2si eax, xmm0
		cvtsi2ss xmm1, eax
		cmpneqss xmm1, xmm0
		cmpltss xmm0, g_math_real_zero
		andps xmm0, xmm1
		movmskps ecx, xmm0
		sub eax, ecx
	}
}

// Marks the shader inputs that need fresh values for the new view, including the camera and fog.
// The input_masks in g_shader_input_state cover dirty_scalar_mask, dirty_vector_mask and dirty_switch_mask
// in s_render_reset_state.
// @retail 0x1bdf0
void shader_inputs_mark_view_changed(void)
{
	g_shader_input_state.input_masks[_shader_input_mask_scalar_low] |= g_shader_input_change_masks.view_scalar_mask[0];
	g_shader_input_state.input_masks[_shader_input_mask_scalar_high] |= g_shader_input_change_masks.view_scalar_mask[1];
	g_shader_input_state.input_masks[_shader_input_mask_vector_low] |= g_shader_input_change_masks.view_vector_mask[0];
	g_shader_input_state.input_masks[_shader_input_mask_vector_high] |= g_shader_input_change_masks.view_vector_mask[1];
	g_shader_input_state.input_masks[_shader_input_mask_switches] |= g_shader_input_change_masks.view_switch_mask;
}

// Marks the shader inputs that need fresh values for the new light. A pass reads them again when it next uses them.
// HUD widgets also use these masks to refresh their colors between draws.
// @retail 0x1be50
void shader_inputs_mark_light_changed(void)
{
	g_shader_input_state.input_masks[_shader_input_mask_scalar_low] |= g_shader_input_change_masks.light_scalar_mask[0];
	g_shader_input_state.input_masks[_shader_input_mask_scalar_high] |= g_shader_input_change_masks.light_scalar_mask[1];
	g_shader_input_state.input_masks[_shader_input_mask_vector_low] |= g_shader_input_change_masks.light_vector_mask[0];
	g_shader_input_state.input_masks[_shader_input_mask_vector_high] |= g_shader_input_change_masks.light_vector_mask[1];
	g_shader_input_state.input_masks[_shader_input_mask_switches] |= g_shader_input_change_masks.light_switch_mask;
}

// Selects the context that supplies function values and lighting to the shader.
// The HUD and particles can supply their own contexts. Changing the context marks both sets of inputs
// for refresh. Clearing it always marks them, even when the context was already empty.
// @retail 0x1bd50
void shader_inputs_set_context(void *context)
{
	if (g_shader_input_context != context || !context)
	{
		g_shader_input_context = (s_shader_input_context *)context;
		g_shader_input_state.input_masks[_shader_input_mask_scalar_low] |= g_shader_input_change_masks.object_scalar_mask[0];
		g_shader_input_state.input_masks[_shader_input_mask_scalar_high] |= g_shader_input_change_masks.object_scalar_mask[1];
		g_shader_input_state.input_masks[_shader_input_mask_vector_low] |= g_shader_input_change_masks.object_vector_mask[0];
		g_shader_input_state.input_masks[_shader_input_mask_vector_high] |= g_shader_input_change_masks.object_vector_mask[1];
		g_shader_input_state.input_masks[_shader_input_mask_switches] |= g_shader_input_change_masks.object_switch_mask;
		g_shader_input_state.input_masks[_shader_input_mask_scalar_low] |= g_shader_input_change_masks.object_lighting_scalar_mask[0];
		g_shader_input_state.input_masks[_shader_input_mask_scalar_high] |= g_shader_input_change_masks.object_lighting_scalar_mask[1];
		g_shader_input_state.input_masks[_shader_input_mask_vector_low] |= g_shader_input_change_masks.object_lighting_vector_mask[0];
		g_shader_input_state.input_masks[_shader_input_mask_vector_high] |= g_shader_input_change_masks.object_lighting_vector_mask[1];
		g_shader_input_state.input_masks[_shader_input_mask_switches] |= g_shader_input_change_masks.object_lighting_switch_mask;
	}
}

// Returns the animation curve's fraction from 0 to 1. The caller maps it to a scalar range or selects a color.
// The two names are string handles. input_name selects an input from the context.
// With input_name zero, frame time divided by the period replaces the sampled input.
// range_name selects the blend between the two ranges of a curve that has both.
// Time inputs need a curve header. Only periodic curves keep the whole cycles of the time input.
// @retail 0x1b230
real shader_function_evaluate(s_function_data const *definition, long input_name, long range_name, real period)
{
	// Taking the parameter addresses here and below matches the original's code.
	(void)&range_name;
	(void)&period;
	real input = 0.0f;
	real range = 0.0f;
	s_shader_input_context *state = g_shader_input_context;
	if (state && state->read_function_value)
	{
		input = state->read_function_value(state->object_index, input_name);
		range = g_shader_input_context->read_function_value(g_shader_input_context->object_index, range_name);
	}
	if (!input_name)
	{
		input = (real)(g_frame_parameters.time / period);
		if (definition->header->type != _function_periodic)
			input = (real)fmod((double)input, 1.0);
	}
	return tag_function_evaluate_fraction(definition, input, range);
}

CHECK_LAYOUT(k_shader_texture_value_count == _shader_texture_rotation + 1);

// Writes the present values of the texture animations: the bitmap frame, scale, offset and rotation of each texture.
// Separate curves can drive several of these values for one texture.
// @retail 0x17550
void shader_animate_texture_values(s_render_reset_state *shader, word const *range)
{
	word const *const *range_reference = &range;
	if (SHADER_RANGE_COUNT((dword)*range) > 0)
	{
		s_material_shader_data const *material = shader->material;
		s_shader_value_target *target = TABLE_ENTRY(s_shader_value_target, material->animated_targets, SHADER_RANGE_FIRST(*range));
		for (long i = 0; i < SHADER_RANGE_COUNT(**range_reference); ++target, ++i)
		{
			material = shader->material;
			word const *curve_range = material->curve_ranges + target->source;
			s_shader_curve_reference const *reference = TABLE_ENTRY(s_shader_curve_reference, material->curves, SHADER_RANGE_FIRST(*curve_range));
			for (long j = 0; j < SHADER_RANGE_COUNT(*curve_range); ++reference, ++j)
			{
				s_shader_animated_parameter *parameter = TABLE_ENTRY(s_shader_animated_parameter, shader->material->animated_parameters, reference->parameter_index);
				s_function_data const *curve = &parameter->function;
				real value = shader_function_evaluate(curve, parameter->input_name, parameter->range_name, parameter->period);
				s_function_header *header = curve->header;
				if (!(header->flags & k_function_output_kind_mask))
				{
					real lower = header->minimum;
					real upper = header->maximum;
					if (0.0f > value)
						value = 0.0f;
					else if (value > 1.0f)
						value = 1.0f;
					value = (upper - lower) * value + lower;
				}
				// This sets textures[target->texture].animated_values[reference->texture_value].
				// The original counts in reals from the first frame. Selecting the texture first
				// changes the address calculation.
				((real *)((byte *)shader->textures + (long)offsetof(s_shader_texture_slot, animated_values)))
					[target->texture * k_shader_texture_slot_reals + reference->texture_value] = value;
			}
		}
	}
}

// Applies the texture animations of the selected group, stage, pass and variant, if they have any.
// The group mask determines which stages have animations. The first of the five ranges in
// each animation record controls textures.
// @retail 0x174d0
void shader_pass_animate_textures(s_render_reset_state *shader, long group, long stage, long pass, long variant)
{
	s_render_reset_state *const *shader_reference = &shader;
	s_material_shader_data const *material = (*shader_reference)->material;
	if (group < material->animation_group_count)
	{
		s_shader_animation_group *record = TABLE_ENTRY(s_shader_animation_group, material->animation_groups, group);
		if (record->stage_mask & (1 << stage))
		{
			word range = record->stage_range;
			if (stage < SHADER_RANGE_COUNT(range))
			{
				// The separate range pointers match the original's code.
				word *stage_range = material->animation_stages + SHADER_RANGE_FIRST(range) + stage;
				word *const *stage_range_reference = &stage_range;
				range = **stage_range_reference;
				if (pass < SHADER_RANGE_COUNT(range))
				{
					word *pass_range = material->animation_passes + SHADER_RANGE_FIRST(range) + pass;
					word *const *pass_range_reference = &pass_range;
					range = **pass_range_reference;
					if (variant < SHADER_RANGE_COUNT(range))
					{
						word const *selected = &TABLE_ENTRY(s_shader_animated_value_ranges, material->animation_variants, SHADER_RANGE_FIRST(range) + variant)->texture_range;
						shader_animate_texture_values(*shader_reference, selected);
					}
				}
			}
		}
	}
}

// Writes the requested parts of the texture coordinate transform into a vertex value and always returns true.
// Rotation is in turns about the center of the texture.
// @retail 0x1b790
bool shader_texture_transform_get_components(s_render_reset_state const *shader, long material_texture_index, real *out, long component)
{
	s_shader_texture_slot const *texture = SHADER_STATE_TEXTURE_SLOT(shader, material_texture_index);
	real sine = 0.0f;
	real cosine = 1.0f;
	real scale_u = texture->scale_u;
	real scale_v = texture->scale_v;
	transform4x3f matrix;
	memset(&matrix, 0, sizeof(matrix));
	// The shader ignores rotations under 0.0001 turns.
	if (!(fabs(texture->rotation) < k_shader_minimum_rotation))
	{
		sine = sinf(texture->rotation * k_radians_per_turn);
		cosine = cosf(texture->rotation * k_radians_per_turn);
	}
	// The transform of the texture coordinates; it turns about the point 0.5, 0.5.
	matrix.forward.i = scale_u * cosine;
	matrix.forward.j = 0.0f - scale_u * sine;
	matrix.position.x = (1.0f - cosine + sine) * scale_u * 0.5f + texture->offset_u;
	matrix.left.i = scale_v * sine;
	matrix.left.j = scale_v * cosine;
	matrix.position.y = (1.0f - cosine - sine) * scale_v * 0.5f + texture->offset_v;
	matrix.up.k = texture->scale_w;
	matrix.position.z = texture->offset_w;
	// The part of it that the vertex value asks for
	switch (component)
	{
	case _shader_value_scale_u_in_x: case _shader_value_scale_u_in_y:
	case _shader_value_scale_u_in_z: case _shader_value_scale_u_in_w:
		out[component - _shader_value_scale_u_in_x] = matrix.forward.i;
		break;
	case _shader_value_scale_uv_in_xy:
		out[0] = matrix.forward.i;
		out[1] = matrix.left.j;
		break;
	case _shader_value_scale_uv_in_zw:
		out[2] = matrix.forward.i;
		out[3] = matrix.left.j;
		break;
	case _shader_value_offset_uv_in_xy:
		out[0] = matrix.position.x;
		out[1] = matrix.position.y;
		break;
	case _shader_value_offset_uv_in_zw:
		out[2] = matrix.position.x;
		out[3] = matrix.position.y;
		break;
	case _shader_value_scale_and_offset_uv:
		out[0] = matrix.forward.i;
		out[1] = matrix.left.j;
		out[2] = matrix.position.x;
		out[3] = matrix.position.y;
		break;
	case _shader_value_row_u:
		out[0] = matrix.forward.i;
		out[1] = matrix.forward.j;
		out[2] = 0.0f;
		out[3] = matrix.position.x;
		break;
	case _shader_value_row_v:
		out[0] = matrix.left.i;
		out[1] = matrix.left.j;
		out[2] = 0.0f;
		out[3] = matrix.position.y;
		break;
	case _shader_value_scale_uvw:
		out[0] = matrix.forward.i;
		out[1] = matrix.left.j;
		out[2] = matrix.up.k;
		break;
	case _shader_value_offset_uvw:
		out[0] = matrix.position.x;
		out[1] = matrix.position.y;
		out[2] = matrix.position.z;
		break;
	case _shader_value_volume_row_u:
		out[0] = matrix.forward.i;
		out[1] = matrix.forward.j;
		out[2] = matrix.up.i;
		out[3] = matrix.position.x;
		break;
	case _shader_value_volume_row_v:
		out[0] = matrix.left.i;
		out[1] = matrix.left.j;
		out[2] = matrix.up.j;
		out[3] = matrix.position.y;
		break;
	case _shader_value_volume_row_w:
		out[0] = matrix.forward.k;
		out[1] = matrix.left.k;
		out[2] = matrix.up.k;
		out[3] = matrix.position.z;
		break;
	default: __assume(0);
	}
	return true;
}

/* Returns the fraction mapped into the scalar curve's range or unchanged for a color curve.
   For a scalar curve, first limit the fraction to the range from 0 to 1.
   A color curve uses the fraction directly to select a color. */
PRIVATE __forceinline real shader_curve_remap(s_function_data const *curve, real value)
{
	s_function_header const *header = curve->header;
	if (!(header->flags & k_function_output_kind_mask))
	{
		real low = header->minimum;
		real high = header->maximum;
		value = PIN(value, 0.0f, 1.0f);
		return (high - low) * value + low;
	}
	return value;
}

// Writes the current value of an animation curve to out and always returns true.
// The caller supplies four components. For a scalar, component must be 0 through 3.
// The selected wave applies to the scalar before it goes into out[component].
// A component of _shader_value_color fills RGB.
// The color lookup defaults to white for missing data. Scalar targets and time inputs need a curve header.
// @retail 0x1b580
bool shader_animated_parameter_evaluate(long unused_shader_address, s_shader_animated_parameter const *parameter,
	long component, long wave, real *out)
{
	// Taking the address of the unused argument matches the original's code.
	long const *unused_reference = &unused_shader_address;
	(void)unused_reference;
	s_function_data const *curve = &parameter->function;
	real sample = shader_function_evaluate(curve, parameter->input_name, parameter->range_name, parameter->period);
	if (component != _shader_value_color)
	{
		real value = shader_curve_remap(curve, sample);
		switch (wave)
		{
		case _shader_wave_inverted: value = 1.0f - value; break;
		case _shader_wave_cosine:
			value = PIN((real)((cos(value * k_radians_per_turn) + 1.0f) * 0.5f), 0.0f, 1.0f);
			break;
		case _shader_wave_inverted_cosine:
			value = PIN((real)(0.5f - cos(value * k_radians_per_turn) * 0.5f), 0.0f, 1.0f);
			break;
		case _shader_wave_sine:
			value = PIN((real)((sin(value * k_radians_per_turn) + 1.0f) * 0.5f), 0.0f, 1.0f);
			break;
		case _shader_wave_inverted_sine:
			value = PIN((real)(0.5f - sin(value * k_radians_per_turn) * 0.5f), 0.0f, 1.0f);
			break;
		}
		out[component] = value;
	}
	else
	{
		color3f color;
		if (curve->header && curve->size > 0)
			unpack_color3f(tag_function_get_packed_color((s_tag_data const *)curve, sample), &color);
		else
			color = g_color_argb_white->rgb;
		out[0] = color.red;
		out[1] = color.green;
		out[2] = color.blue;
	}
	return true;
}

/* An animated vertex target. Bits 10 to 12 select a material texture, counted from zero.
   The loop looks up the curve even for a texture transform, but only samples it for x, y, z, w or color. */
struct s_shader_value_entry
{
	word output : 4;
	word is_constant : 1;
	word component : 5;
	word material_texture_index : 3;
	word unused : 3;
	byte unused_channels;
	byte curve_range;
};
CHECK_SIZE(s_shader_value_entry, sizeof(s_shader_value_target));
CHECK_OFFSET(s_shader_value_entry, unused_channels, offsetof(s_shader_value_target, channels));
CHECK_OFFSET(s_shader_value_entry, curve_range, offsetof(s_shader_value_target, source));

// Fills vertex attributes and constants from animation curves or animated texture transforms.
// Components from x through _shader_value_color sample a curve. The others use the texture transform.
// Each write marks the whole vertex value for upload.
// @retail 0x17960
void __stdcall shader_load_animated_vertex_values(s_render_reset_state *shader, word const *range)
{
	dword initial_range = *range;
	s_packed_shader_range const *range_view = (s_packed_shader_range const *)range;
	if (range_view->count() > 0)
	{
		s_material_shader_data const *material = shader->material;
		s_shader_value_entry const *entry = TABLE_ENTRY(s_shader_value_entry, material->animated_targets, SHADER_RANGE_FIRST(initial_range));
		real *outputs[2] = { shader->values[0], shader->constants[0] };
		dword *changed[2] = { &shader->changed_attributes, &shader->changed_constants };
		for (long i = 0; i < SHADER_RANGE_COUNT(*range); ++i)
		{
			material = shader->material;
			long curve_index = SHADER_RANGE_FIRST(((word const *)material->curve_ranges)[entry->curve_range]);
			long index = material->curves[curve_index].parameter_index;
			s_shader_animated_parameter const *parameter = TABLE_ENTRY(s_shader_animated_parameter, material->animated_parameters, index);
			real *out = outputs[entry->is_constant] + entry->output * (long)k_shader_vertex_slot_components;
			// The bound is written this way to match the original's code.
			if (entry->component < (long)_shader_value_color + 1)
			{
				s_function_data const *curve = &parameter->function;
				long component = entry->component;
				real value = shader_function_evaluate(curve, parameter->input_name,
					parameter->range_name, parameter->period);
				if (component != _shader_value_color)
				{
					out[component] = shader_curve_remap(curve, value);
				}
				else
				{
					color3f color;
					if (curve->header && curve->size > 0)
						unpack_color3f(tag_function_get_packed_color((s_tag_data const *)curve, value), &color);
					else
						color = g_color_argb_white->rgb;
					out[0] = color.red;
					out[1] = color.green;
					out[2] = color.blue;
				}
			}
			else
				shader_texture_transform_get_components(shader, entry->material_texture_index, out, entry->component);
			*changed[entry->is_constant] |= 1 << entry->output;
			++entry;
		}
	}
}

/* How a number becomes the value of a device state */
enum e_shader_state_value_type
{
	_shader_state_value_alpha = 0,  /* replaces only the alpha byte of a color */
	_shader_state_value_real,       /* passed on as the bits of a real */
	_shader_state_value_integer,    /* rounded to an integer */
};

// A state of the graphics device or of a texture stage that shaders can set. value_type is for numbers. A
// color always leaves the alpha byte as it is.
struct s_shader_device_state_parameter
{
	word state;
	byte index;
	byte value_type;
};

s_shader_device_state_parameter g_shader_render_state_parameter_table[7] = {
	{ D3DRS_BLENDCOLOR, 0, _shader_state_value_alpha },
	{ D3DRS_BLENDCOLOR, 1, _shader_state_value_alpha },
	{ D3DRS_ALPHAREF, 2, _shader_state_value_integer },
	{ D3DRS_POLYGONOFFSETZSLOPESCALE, 3, _shader_state_value_real },
	{ D3DRS_POLYGONOFFSETZOFFSET, 4, _shader_state_value_real },
	{ D3DRS_LINEWIDTH, 5, _shader_state_value_real },
	{ D3DRS_FOGCOLOR, 6, _shader_state_value_alpha }
};

// The states of a texture stage that a shader can set. The six from D3DTSS_BUMPENVMAT00 on are the stage's bump
// environment: a matrix for the offsets of the coordinates, then a scale and an offset for the brightness.
s_shader_device_state_parameter g_shader_texture_stage_parameter_table[11] = {
	{ D3DTSS_MIPMAPLODBIAS, 0, _shader_state_value_real },
	{ D3DTSS_COLORKEYCOLOR, 1, _shader_state_value_alpha },
	{ D3DTSS_BORDERCOLOR, 2, _shader_state_value_alpha },
	{ D3DTSS_BORDERCOLOR, 3, _shader_state_value_alpha },
	{ D3DTSS_BUMPENVMAT00, 4, _shader_state_value_real },
	{ D3DTSS_BUMPENVMAT01, 5, _shader_state_value_real },
	{ D3DTSS_BUMPENVMAT10, 6, _shader_state_value_real },
	{ D3DTSS_BUMPENVMAT11, 7, _shader_state_value_real },
	{ D3DTSS_BUMPENVLSCALE, 8, _shader_state_value_real },
	{ D3DTSS_BUMPENVLOFFSET, 9, _shader_state_value_real },
	{ 0, 0, 0 }
};

#define k_packed_red_mask 0x00ff0000
#define k_packed_green_mask 0x0000ff00
#define k_packed_blue_mask 0x000000ff
#define k_packed_alpha_mask 0xff000000

// Bits 0 to 2 of s_shader_value_target::channels select which channels to copy from a packed color.
// Entries 0 through 4 select red, green, blue, alpha and RGB. Entries 5 through 7 repeat the first three masks.
// Only the masks repeat. The input and animation evaluators receive the original component number.
// In shader_input_get_components, numbers 5 through 7 select texture scale components.
// In shader_animated_parameter_evaluate, a scalar component must be 0 through 3.
dword g_shader_color_channel_mask_table[8] = {
	k_packed_red_mask, k_packed_green_mask, k_packed_blue_mask, k_packed_alpha_mask,
	k_pixel32_rgb_mask, k_packed_red_mask, k_packed_green_mask, k_packed_blue_mask };

/* The two three-bit fields of s_shader_value_target::channels */
#define SHADER_CHANNELS_COMPONENT(channels) ((channels) & 7)
#define SHADER_CHANNELS_WAVE(channels) (((channels) >> 3) & 7)

/* Gives the range of parts that the pixel program is put together from. An empty range means the pass uses fixed
   combiner stages (the steps of a pixel program, shader_pass_records.h). Otherwise
   shader_state_build_combiners records the starting stage of each selected block. */
static inline s_packed_shader_range const *shader_combiner_part_range(s_render_reset_state const *shader)
{
	return (s_packed_shader_range const *)&shader->variant->combiner_part_range;
}

/* A dword of the shader state and one of an array there. The offsets are added up in bytes to match the
   original's code. */
#define SHADER_STATE_DWORD(state, member) (*(dword *)((byte *)(state) + offsetof(s_render_reset_state, member)))
#define SHADER_STATE_DWORD_AT(state, member, index) (*(dword *)((byte *)(state) + \
	offsetof(s_render_reset_state, member) + (index) * (long)sizeof(dword)))

// Changes the masked channels of a pixel constant and marks it for upload. packed tells whether the constant
// belongs to the final stage and which of the stage's two constants it is; index is the stage.
PRIVATE __forceinline void store_pixel_constant_at_stage(s_render_reset_state *shader, word packed, long index, dword mask, dword value)
{
	if ((packed & k_shader_pixel_constant_stage_mask) != k_shader_pixel_constant_final_stage)
	{
		if (!(packed & k_shader_pixel_constant_second_flag))
		{
			SHADER_STATE_DWORD_AT(shader, program.PSConstant0, index) = (SHADER_STATE_DWORD_AT(shader, program.PSConstant0, index) & ~mask) | (value & mask);
			SHADER_STATE_DWORD(shader, changed_constants0) |= 1 << index;
		}
		else
		{
			SHADER_STATE_DWORD_AT(shader, program.PSConstant1, index) = (SHADER_STATE_DWORD_AT(shader, program.PSConstant1, index) & ~mask) | (value & mask);
			SHADER_STATE_DWORD(shader, changed_constants1) |= 1 << index;
		}
	}
	else if (!(packed & k_shader_pixel_constant_second_flag))
	{
		SHADER_STATE_DWORD(shader, program.PSFinalCombinerConstant0) = (SHADER_STATE_DWORD(shader, program.PSFinalCombinerConstant0) & ~mask) | (value & mask);
		SHADER_STATE_DWORD(shader, changed_constants0) |= k_shader_final_stage_changed_flag;
	}
	else
	{
		SHADER_STATE_DWORD(shader, program.PSFinalCombinerConstant1) = (SHADER_STATE_DWORD(shader, program.PSFinalCombinerConstant1) & ~mask) | (value & mask);
		SHADER_STATE_DWORD(shader, changed_constants1) |= k_shader_final_stage_changed_flag;
	}
}

/* Changes the masked channels of a pixel constant and marks it for upload.
   In a program with fixed stages the target itself holds the stage.
   The repeated reads match the original's code. */
PRIVATE __forceinline void store_pixel_constant_at_target_stage(s_render_reset_state *shader, word const &packed, dword mask, dword value)
{
	if ((packed & k_shader_pixel_constant_stage_mask) != k_shader_pixel_constant_final_stage)
	{
		if (!(packed & k_shader_pixel_constant_second_flag))
		{
			SHADER_STATE_DWORD_AT(shader, program.PSConstant0, SHADER_PIXEL_CONSTANT_STAGE(packed)) = (SHADER_STATE_DWORD_AT(shader, program.PSConstant0, SHADER_PIXEL_CONSTANT_STAGE(packed)) & ~mask) | (value & mask);
			SHADER_STATE_DWORD(shader, changed_constants0) |= 1 << SHADER_PIXEL_CONSTANT_STAGE(packed);
		}
		else
		{
			SHADER_STATE_DWORD_AT(shader, program.PSConstant1, SHADER_PIXEL_CONSTANT_STAGE(packed)) = (SHADER_STATE_DWORD_AT(shader, program.PSConstant1, SHADER_PIXEL_CONSTANT_STAGE(packed)) & ~mask) | (value & mask);
			SHADER_STATE_DWORD(shader, changed_constants1) |= 1 << SHADER_PIXEL_CONSTANT_STAGE(packed);
		}
	}
	else if (!(packed & k_shader_pixel_constant_second_flag))
	{
		SHADER_STATE_DWORD(shader, program.PSFinalCombinerConstant0) = (SHADER_STATE_DWORD(shader, program.PSFinalCombinerConstant0) & ~mask) | (value & mask);
		SHADER_STATE_DWORD(shader, changed_constants0) |= k_shader_final_stage_changed_flag;
	}
	else
	{
		SHADER_STATE_DWORD(shader, program.PSFinalCombinerConstant1) = (SHADER_STATE_DWORD(shader, program.PSFinalCombinerConstant1) & ~mask) | (value & mask);
		SHADER_STATE_DWORD(shader, changed_constants1) |= k_shader_final_stage_changed_flag;
	}
}

// Copies the material's fixed colors to the selected channels of the pixel constants. In a program put together from
// parts, a color for a value of the part's switch that is not the current one is left out.
// @retail 0x17170
void shader_load_fixed_pixel_colors(s_render_reset_state *shader, word const *range)
{
	dword const *values = shader->material->colors;
	s_shader_value_target const *target = TABLE_ENTRY(s_shader_value_target, shader->tables->fixed_value_targets, SHADER_RANGE_FIRST(*range));
	word part_range = shader_combiner_part_range(shader)->packed;
	if (!(part_range & k_shader_range_count_mask))
	{
		for (long i = 0; i < SHADER_RANGE_COUNT(*range); ++target, ++i)
		{
			dword mask = g_shader_color_channel_mask_table[SHADER_CHANNELS_COMPONENT(target->channels)];
			dword value = values[target->source];
			store_pixel_constant_at_target_stage(shader, target->destination, mask, value);
		}
	}
	else
	{
		s_shader_combiner_part const *parts = TABLE_ENTRY(s_shader_combiner_part, shader->pass_definition->combiner_parts, SHADER_RANGE_FIRST(part_range));
		for (long i = 0; i < SHADER_RANGE_COUNT(*range); ++target, ++i)
		{
			word packed = target->destination;
			s_shader_combiner_part const *part = TABLE_ENTRY(s_shader_combiner_part, parts, SHADER_PIXEL_CONSTANT_PART(packed));
			if (part->switch_index == NONE || SHADER_PIXEL_CONSTANT_SWITCH(packed) == shader->switches[part->switch_index])
			{
				dword mask = g_shader_color_channel_mask_table[SHADER_CHANNELS_COMPONENT(target->channels)];
				dword value = values[target->source];
				if ((packed & k_shader_pixel_constant_stage_mask) != k_shader_pixel_constant_final_stage)
				{
					long index = shader->remapping[SHADER_PIXEL_CONSTANT_PART(packed)] + SHADER_PIXEL_CONSTANT_STAGE(packed);
					store_pixel_constant_at_stage(shader, packed, index, mask, value);
				}
				else
				{
					store_pixel_constant_at_stage(shader, packed, SHADER_PIXEL_CONSTANT_STAGE(packed), mask, value);
				}
			}
		}
	}
}

// Limits a color channel to the range 0 to 1.
static inline void shader_clamp_color_channel(real &value)
{
	if (0.0f > value)
		value = 0.0f;
	else if (value > 1.0f)
		value = 1.0f;
}

// Writes animated colors to the selected channels of the pixel constants.
// The first curve in each target's range supplies one channel or all three color channels.
// Each channel is clamped to the range 0 to 1 before packing.
// In a program built from parts, a switch can exclude the target.
// For a regular stage, add the part's starting stage to the stage within the part.
// The final stage has its own constants and needs no adjustment.
// @retail 0x176a0
void shader_load_animated_pixel_colors(s_render_reset_state *shader, s_packed_shader_range const *range)
{
	if (range->count() > 0)
	{
		s_shader_value_target const *target = TABLE_ENTRY(s_shader_value_target, shader->material->animated_targets, range->index());
		for (long i = 0; i < (long)range->count(); ++target, ++i)
		{
			s_material_shader_data const *material = shader->material;
			long curve_index = SHADER_RANGE_FIRST(((word const *)material->curve_ranges)[target->source]);
			long index = material->curves[curve_index].parameter_index;
			s_shader_animated_parameter const *parameter = TABLE_ENTRY(s_shader_animated_parameter, material->animated_parameters, index);
			real values[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
			shader_animated_parameter_evaluate((long)shader, parameter, SHADER_CHANNELS_COMPONENT(target->channels),
				SHADER_CHANNELS_WAVE(target->channels), values);
			shader_clamp_color_channel(values[0]);
			shader_clamp_color_channel(values[1]);
			shader_clamp_color_channel(values[2]);
			shader_clamp_color_channel(values[3]);
			color4f color;
			color.red = values[0];
			color.green = values[1];
			color.blue = values[2];
			color.alpha = values[3];
			dword value = pack_color4f(&color);
			word packed = target->destination;
			long slot = SHADER_PIXEL_CONSTANT_PART(packed);
			s_shader_combiner_part const *part = TABLE_ENTRY(s_shader_combiner_part,
				shader->pass_definition->combiner_parts, shader_combiner_part_range(shader)->index() + slot);
			if (shader_combiner_part_range(shader)->count() == 0 || part->switch_index == NONE ||
				SHADER_PIXEL_CONSTANT_SWITCH(packed) == shader->switches[part->switch_index])
			{
				dword mask = g_shader_color_channel_mask_table[SHADER_CHANNELS_COMPONENT(target->channels)];
				if ((packed & k_shader_pixel_constant_stage_mask) != k_shader_pixel_constant_final_stage)
				{
					long output_index = SHADER_PIXEL_CONSTANT_STAGE(packed);
					if (shader_combiner_part_range(shader)->count() > 0)
						output_index += shader->remapping[slot];
					store_pixel_constant_at_stage(shader, packed, output_index, mask, value);
				}
				else
				{
					store_pixel_constant_at_stage(shader, packed, SHADER_PIXEL_CONSTANT_STAGE(packed), mask, value);
				}
			}
		}
	}
}

/* Clears two numbers in this order to match the original's code. */
PRIVATE inline void value_pair_clear(real *values, long first)
{
	values[first] = 0.0f;
	values[first + 1] = 0.0f;
}

// Writes a shader input to the chosen components (e_shader_value_component) and always returns true.
// A single component takes a scalar after the selected wave (e_shader_value_wave).
// _shader_value_color takes the three components of a vector.
// The other choices use the texture width and height as scale factors, with no rotation or offset.
// The three scale factors include a W scale of one, but a request for the whole W row gives four zeros.
// texture is a stage counted from 1, and 0 gives a size of 1 by 1.
// @retail 0x1b2c0
bool shader_input_get_components(s_render_reset_state const *shader, real *out, long index, long component, long texture, long wave)
{
	if (component < _shader_value_color)
	{
		// A number for one component
		real value = shader->scalars[index];
		switch (wave)
		{
		case _shader_wave_inverted: value = 1.0f - value; break;
		case _shader_wave_cosine:
			value = PIN((real)((cos(value * k_radians_per_turn) + 1.0f) * 0.5f), 0.0f, 1.0f);
			break;
		case _shader_wave_inverted_cosine:
			value = PIN((real)(0.5f - cos(value * k_radians_per_turn) * 0.5f), 0.0f, 1.0f);
			break;
		case _shader_wave_sine:
			value = PIN((real)((sin(value * k_radians_per_turn) + 1.0f) * 0.5f), 0.0f, 1.0f);
			break;
		case _shader_wave_inverted_sine:
			value = PIN((real)(0.5f - sin(value * k_radians_per_turn) * 0.5f), 0.0f, 1.0f);
			break;
		}
		out[component] = value;
		return true;
	}
	else if (component == _shader_value_color)
	{
		// The color leaves the fourth component untouched.
		out[0] = shader->vectors[index].red;
		out[1] = shader->vectors[index].green;
		out[2] = shader->vectors[index].blue;
	}
	else
	{
		// The size of a texture in place of its transform, without a rotation or an offset
		real width = 1.0f;
		real height = 1.0f;
		if (texture)
		{
			width = (real)SHADER_STATE_SLOT(shader, texture - 1)->width;
			height = (real)SHADER_STATE_SLOT(shader, texture - 1)->height;
		}
		long output_component = component - _shader_value_scale_u_in_x;
		switch (component)
		{
		case _shader_value_scale_u_in_x: out[output_component] = width; break;
		case _shader_value_scale_u_in_y: out[output_component] = width; break;
		case _shader_value_scale_u_in_z: out[output_component] = width; break;
		case _shader_value_scale_u_in_w: out[output_component] = width; break;
		case _shader_value_scale_uv_in_xy:
			out[0] = width;
			out[1] = height;
			break;
		case _shader_value_scale_uv_in_zw:
			out[2] = width;
			out[3] = height;
			break;
		case _shader_value_offset_uv_in_xy: out[0] = out[1] = 0.0f; break;
		case _shader_value_offset_uv_in_zw: value_pair_clear(out, 2); break;
		case _shader_value_scale_and_offset_uv:
			out[0] = width;
			out[1] = height;
			value_pair_clear(out, 2);
			break;
		case _shader_value_row_u:
			out[0] = width;
			out[3] = out[2] = out[1] = 0.0f;
			break;
		case _shader_value_row_v:
			out[1] = height;
			out[0] = out[3] = out[2] = 0.0f;
			break;
		case _shader_value_scale_uvw:
			out[0] = width;
			out[1] = height;
			out[2] = 1.0f;
			break;
		case _shader_value_offset_uvw: out[0] = out[1] = out[2] = 0.0f; break;
		case _shader_value_volume_row_u:
			out[0] = width;
			out[3] = out[2] = out[1] = 0.0f;
			break;
		case _shader_value_volume_row_v:
			out[1] = height;
			out[0] = out[3] = out[2] = 0.0f;
			break;
		case _shader_value_volume_row_w: out[0] = out[1] = out[3] = out[2] = 0.0f; break;
		default: __assume(0);
		}
	}
	return true;
}

// Rounds a number to an integer with the rounding mode of the floating point unit.
PRIVATE __forceinline long rounded_shader_integer(real value)
{
	long result;
	__asm { fld value }
	__asm { fistp result }
	return result;
}

// Sets render states of the graphics device from scalar and color inputs.
// A render state can take its alpha and RGB from separate shader inputs.
// @retail 0x1a170
void __stdcall shader_apply_input_render_states(s_render_reset_state *shader, s_packed_shader_range const *range)
{
	if (range->count() <= 0)
		return;
	s_shader_value_target const *target = TABLE_ENTRY(s_shader_value_target, shader->pass_definition->input_targets, range->index());
	for (long i = 0; i < (long)range->count(); ++target, ++i)
	{
		s_shader_device_state_parameter const *parameter = &g_shader_render_state_parameter_table[target->render_state];
		if (target->render_state_type == _shader_input_scalar)
		{
			real value = shader->scalars[target->source];
			switch (parameter->value_type)
			{
			case _shader_state_value_alpha:
				{
					dword alpha = packed_shader_alpha(value);
					dword old = 0;
					D3DDevice_GetRenderState((D3DRENDERSTATETYPE)parameter->state, &old);
					D3DDevice_SetRenderState((D3DRENDERSTATETYPE)parameter->state, alpha ^ ((old ^ alpha) & k_pixel32_rgb_mask));
				}
				break;
			case _shader_state_value_real: D3DDevice_SetRenderState((D3DRENDERSTATETYPE)parameter->state, *(dword *)&value); break;
			case _shader_state_value_integer:
				{
					dword integer_value = rounded_shader_integer(value);
					D3DDevice_SetRenderState((D3DRENDERSTATETYPE)parameter->state, integer_value);
				}
				break;
			}
		}
		else
		{
			dword color = pack_color3f(shader->vectors + target->source);
			dword old = 0;
			D3DDevice_GetRenderState((D3DRENDERSTATETYPE)parameter->state, &old);
			D3DDevice_SetRenderState((D3DRENDERSTATETYPE)parameter->state, (old & k_packed_alpha_mask) | (color & k_pixel32_rgb_mask));
		}
	}
}

// Sets render states of the graphics device from animation curves.
// Each target uses the first curve in its range. A color curve replaces
// only the RGB channels, leaving the current opacity in place.
// @retail 0x17b60
void __stdcall shader_apply_animated_render_states(s_render_reset_state *shader, s_packed_shader_range const *range)
{
	if (range->count() <= 0)
		return;
	s_material_shader_data const *material = shader->material;
	s_shader_value_target const *target = TABLE_ENTRY(s_shader_value_target, material->animated_targets, range->index());
	for (long i = 0; i < (long)range->count(); ++i)
	{
		material = shader->material;
		word selection = material->curve_ranges[target->source];
		short index = material->curves[SHADER_RANGE_FIRST(selection)].parameter_index;
		s_shader_animated_parameter *parameter = TABLE_ENTRY(s_shader_animated_parameter, material->animated_parameters, index);
		s_shader_device_state_parameter const *setting = &g_shader_render_state_parameter_table[target->render_state];
		if (target->render_state_type == _shader_input_scalar)
		{
			// A scalar curve maps the fraction between its limits.
			s_function_data const *curve = &parameter->function;
			real value = shader_function_evaluate(curve, parameter->input_name, parameter->range_name, parameter->period);
			s_function_header *header = curve->header;
			if (!(header->flags & k_function_output_kind_mask))
			{
				real low = header->minimum, high = header->maximum;
				if (0.0f > value)
					value = 0.0f;
				else if (value > 1.0f)
					value = 1.0f;
				value = (high - low) * value + low;
			}
			// The device takes an alpha byte, real or rounded integer.
			switch (setting->value_type)
			{
			case _shader_state_value_alpha:
				{
					dword alpha = packed_shader_alpha(value);
					dword previous;
					D3DDevice_GetRenderState((D3DRENDERSTATETYPE)setting->state, &previous);
					D3DDevice_SetRenderState((D3DRENDERSTATETYPE)setting->state, alpha ^ ((previous ^ alpha) & k_pixel32_rgb_mask));
				}
				break;
			case _shader_state_value_real: D3DDevice_SetRenderState((D3DRENDERSTATETYPE)setting->state, *(dword *)&value); break;
			case _shader_state_value_integer:
				{
					dword integer_value = rounded_shader_integer(value);
					D3DDevice_SetRenderState((D3DRENDERSTATETYPE)setting->state, integer_value);
				}
				break;
			}
		}
		else
		{
			// The fraction selects a color without changing opacity.
			s_function_data const *curve = &parameter->function;
			real value = shader_function_evaluate(curve, parameter->input_name, parameter->range_name, parameter->period);
			dword color = tag_function_get_packed_color((s_tag_data const *)curve, value);
			dword previous;
			D3DDevice_GetRenderState((D3DRENDERSTATETYPE)setting->state, &previous);
			D3DDevice_SetRenderState((D3DRENDERSTATETYPE)setting->state, (previous & k_packed_alpha_mask) | (color & k_pixel32_rgb_mask));
		}
		++target;
	}
}

// Sets sampler states, which say how a texture stage reads its texture, from scalar and color inputs.
// Each entry names a texture stage first, then the setting and the input that supplies it.
// @retail 0x1ab50
void __stdcall shader_apply_input_sampler_states(s_render_reset_state *shader, s_packed_shader_range const *range)
{
	if (range->count() <= 0)
		return;
	s_shader_value_target *target = TABLE_ENTRY(s_shader_value_target, shader->pass_definition->input_targets, range->index());
	for (long i = 0; i < (long)range->count(); ++i)
	{
		s_shader_device_state_parameter const *parameter = &g_shader_texture_stage_parameter_table[target->sampler_state];
		if (target->sampler_state_type == _shader_input_scalar)
		{
			real value = shader->scalars[target->source];
			switch (parameter->value_type)
			{
			case _shader_state_value_alpha:
				{
					dword alpha = packed_shader_alpha(value);
					dword old;
					D3DDevice_GetTextureStageState(target->stage, (D3DTEXTURESTAGESTATETYPE)parameter->state, &old);
					sampler_state_write(target->stage, (D3DTEXTURESTAGESTATETYPE)parameter->state, alpha ^ ((old ^ alpha) & k_pixel32_rgb_mask));
				}
				break;
			case _shader_state_value_real:
				sampler_state_write(target->stage, (D3DTEXTURESTAGESTATETYPE)parameter->state, *(dword *)&value);
				break;
			case _shader_state_value_integer:
				{
					dword integer_value = rounded_shader_integer(value);
					sampler_state_write(target->stage, (D3DTEXTURESTAGESTATETYPE)parameter->state, integer_value);
				}
				break;
			}
		}
		else
		{
			dword color = pack_color3f(shader->vectors + target->source);
			dword old;
			D3DDevice_GetTextureStageState(target->stage, (D3DTEXTURESTAGESTATETYPE)parameter->state, &old);
			sampler_state_write(target->stage, (D3DTEXTURESTAGESTATETYPE)parameter->state, (old & k_packed_alpha_mask) | (color & k_pixel32_rgb_mask));
		}
		++target;
	}
}

// Writes shader inputs to vertex attributes and constants. The upper three bits of the destination select the texture
// for inputs that use its dimensions. Each write marks
// the destination attribute or constant for upload, even if only one component changes.
// @retail 0x19be0
void __stdcall shader_load_input_vertex_values(s_render_reset_state *shader, word const *range)
{
	real *values[2] = { shader->values[0], shader->constants[0] };
	dword *masks[2] = { &shader->changed_attributes, &shader->changed_constants };
	s_shader_value_target const *target = TABLE_ENTRY(s_shader_value_target, shader->pass_definition->input_targets, SHADER_RANGE_FIRST(*range));
	for (long i = 0; i < SHADER_RANGE_COUNT(*range); ++i)
	{
		word packed = target->destination;
		shader_input_get_components(shader, values[SHADER_VERTEX_VALUE_IS_CONSTANT(packed)] +
			SHADER_VERTEX_VALUE_INDEX(packed) * (long)k_shader_vertex_slot_components, target->source,
			SHADER_VERTEX_VALUE_COMPONENT(packed), packed >> k_shader_vertex_value_texture_shift, _shader_wave_none);
		packed = target->destination;
		*masks[SHADER_VERTEX_VALUE_IS_CONSTANT(packed)] |= 1 << SHADER_VERTEX_VALUE_INDEX(packed);
		++target;
	}
}

// Sets sampler states of the texture stages from animation curves.
// The animation runs after the shader inputs and can override a setting on the same texture stage.
// @retail 0x18560
void __stdcall shader_apply_animated_sampler_states(s_render_reset_state *shader, s_packed_shader_range const *range)
{
	if (range->count() <= 0)
		return;
	s_material_shader_data const *material = shader->material;
	s_shader_value_target *target = TABLE_ENTRY(s_shader_value_target, material->animated_targets, range->index());
	for (long i = 0; i < (long)range->count(); ++i)
	{
		// The first curve in the range drives this sampler setting.
		material = shader->material;
		word selection = material->curve_ranges[target->source];
		short index = material->curves[SHADER_RANGE_FIRST(selection)].parameter_index;
		s_shader_animated_parameter *parameter = TABLE_ENTRY(s_shader_animated_parameter, material->animated_parameters, index);
		s_shader_device_state_parameter const *setting = &g_shader_texture_stage_parameter_table[target->sampler_state];
		s_function_data const *curve = &parameter->function;
		if (target->sampler_state_type == _shader_input_scalar)
		{
			// The curve's limits turn a fraction into a sampler value.
			real value = shader_function_evaluate(curve, parameter->input_name, parameter->range_name, parameter->period);
			s_function_header *header = curve->header;
			if (!(header->flags & k_function_output_kind_mask))
			{
				real low = header->minimum, high = header->maximum;
				if (0.0f > value)
					value = 0.0f;
				else if (value > 1.0f)
					value = 1.0f;
				value = (high - low) * value + low;
			}
			switch (setting->value_type)
			{
			case _shader_state_value_alpha:
				{
					dword alpha = packed_shader_alpha(value);
					dword previous;
					D3DDevice_GetTextureStageState(target->stage, (D3DTEXTURESTAGESTATETYPE)setting->state, &previous);
					sampler_state_write(target->stage, (D3DTEXTURESTAGESTATETYPE)setting->state, alpha ^ ((previous ^ alpha) & k_pixel32_rgb_mask));
				}
				break;
			case _shader_state_value_real: sampler_state_write(target->stage, (D3DTEXTURESTAGESTATETYPE)setting->state, *(dword *)&value); break;
			case _shader_state_value_integer:
				{
					dword integer_value = rounded_shader_integer(value);
					sampler_state_write(target->stage, (D3DTEXTURESTAGESTATETYPE)setting->state, integer_value);
				}
				break;
			}
		}
		else
		{
			// The texture stage keeps its opacity when the color changes.
			real value = shader_function_evaluate(curve, parameter->input_name, parameter->range_name, parameter->period);
			dword color = tag_function_get_packed_color((s_tag_data const *)curve, value);
			dword previous;
			D3DDevice_GetTextureStageState(target->stage, (D3DTEXTURESTAGESTATETYPE)setting->state, &previous);
			sampler_state_write(target->stage, (D3DTEXTURESTAGESTATETYPE)setting->state, (previous & k_packed_alpha_mask) | (color & k_pixel32_rgb_mask));
		}
		++target;
	}
}

// Writes shader inputs to the selected channels of the pixel constants. Targets that a switch rules out are skipped.
// Bit 11 of a destination (k_shader_pixel_constant_signed_flag) maps the signed range [-1, 1] to [0, 1] before
// clamping.
// @retail 0x19ca0
void shader_load_input_pixel_colors(s_render_reset_state *shader, word const *range)
{
	s_shader_pass_definition const *definition = shader->pass_definition;
	s_shader_value_target const *target = TABLE_ENTRY(s_shader_value_target, definition->input_targets, SHADER_RANGE_FIRST(*range));
	word part_range = shader_combiner_part_range(shader)->packed;
	real values[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	if (!(part_range & k_shader_range_count_mask))
	{
		// The pixel program is whole: the stages are where the target says.
		for (long i = 0; i < SHADER_RANGE_COUNT(*range); ++i)
		{
			long component = SHADER_CHANNELS_COMPONENT(target->channels);
			dword mask = g_shader_color_channel_mask_table[component];
			shader_input_get_components(shader, values, target->source,
				SHADER_CHANNELS_COMPONENT(target->channels), 0, SHADER_CHANNELS_WAVE(target->channels));
			if (target->destination & k_shader_pixel_constant_signed_flag)
			{
				// Both loops use this form to keep the call to pack_color4f as in the original's code.
				long j = 0;
				while (j < (long)NUMBEROF(values))
				{
					values[j] = (values[j] + 1.0f) * 0.5f;
					++j;
				}
			}
			values[0] = values[0] < 0.0f ? 0.0f : values[0] > 1.0f ? 1.0f : values[0];
			values[1] = values[1] < 0.0f ? 0.0f : values[1] > 1.0f ? 1.0f : values[1];
			values[2] = values[2] < 0.0f ? 0.0f : values[2] > 1.0f ? 1.0f : values[2];
			values[3] = values[3] < 0.0f ? 0.0f : values[3] > 1.0f ? 1.0f : values[3];
			color4f color;
			color.red = values[0];
			color.green = values[1];
			color.blue = values[2];
			color.alpha = values[3];
			dword value = pack_color4f(&color);
			store_pixel_constant_at_target_stage(shader, target->destination, mask, value);
			++target;
		}
	}
	else
	{
		// The program consists of parts. Skip colors for blocks that the part's switch does not select.
		// Each part follows the preceding parts. remapping gives its first stage in the program.
		// Add that first stage to the target's stage within the part. The final stage has its own
		// constants and needs no adjustment.
		s_shader_combiner_part const *parts = TABLE_ENTRY(s_shader_combiner_part, definition->combiner_parts, SHADER_RANGE_FIRST(part_range));
		for (long i = 0; i < SHADER_RANGE_COUNT(*range); ++i)
		{
			word packed = target->destination;
			long slot = SHADER_PIXEL_CONSTANT_PART(packed);
			s_shader_combiner_part const *part = TABLE_ENTRY(s_shader_combiner_part, parts, slot);
			if (part->switch_index != NONE && SHADER_PIXEL_CONSTANT_SWITCH(packed) != shader->switches[part->switch_index])
			{
				++target;
				continue;
			}
			long component = SHADER_CHANNELS_COMPONENT(target->channels);
			dword mask = g_shader_color_channel_mask_table[component];
			shader_input_get_components(shader, values, target->source,
				SHADER_CHANNELS_COMPONENT(target->channels), 0, SHADER_CHANNELS_WAVE(target->channels));
			if (target->destination & k_shader_pixel_constant_signed_flag)
			{
				long j = 0;
				while (j < (long)NUMBEROF(values))
				{
					values[j] = (values[j] + 1.0f) * 0.5f;
					++j;
				}
			}
			values[0] = values[0] < 0.0f ? 0.0f : values[0] > 1.0f ? 1.0f : values[0];
			values[1] = values[1] < 0.0f ? 0.0f : values[1] > 1.0f ? 1.0f : values[1];
			values[2] = values[2] < 0.0f ? 0.0f : values[2] > 1.0f ? 1.0f : values[2];
			values[3] = values[3] < 0.0f ? 0.0f : values[3] > 1.0f ? 1.0f : values[3];
			color4f color;
			color.red = values[0];
			color.green = values[1];
			color.blue = values[2];
			color.alpha = values[3];
			dword value = pack_color4f(&color);
			packed = target->destination;
			if ((packed & k_shader_pixel_constant_stage_mask) != k_shader_pixel_constant_final_stage)
			{
				store_pixel_constant_at_stage(shader, packed,
					shader->remapping[SHADER_PIXEL_CONSTANT_PART(packed)] + SHADER_PIXEL_CONSTANT_STAGE(packed),
					mask, value);
			}
			else
			{
				store_pixel_constant_at_stage(shader, packed, SHADER_PIXEL_CONSTANT_STAGE(packed), mask, value);
			}
			++target;
		}
	}
}

/* Each of the eight regular stages has two pixel constants.
   Render states 10 through 17 hold constant 0 for stages 0 through 7.
   Render states 18 through 25 hold constant 1 for the same stages. */
enum
{
	k_render_state_pixel_constant0 = 10,
	k_render_state_pixel_constant1 = 18,
};

// Sends the pixel constants marked for upload to the graphics device. The pass uses this while the pixel program
// stays the same.
// Each mask covers eight regular stages and uses bit 8 for the final combiner, which is sent last.
// @retail 0x18ee0
void __stdcall shader_submit_changed_pixel_constants(s_render_reset_state *shader)
{
	bool final_constant0_changed = (shader->changed_constants0 & k_shader_final_stage_changed_flag) != 0;
	bool final_constant1_changed = (shader->changed_constants1 & k_shader_final_stage_changed_flag) != 0;
	shader->changed_constants0 &= ~k_shader_final_stage_changed_flag;
	shader->changed_constants1 &= ~k_shader_final_stage_changed_flag;
	while (shader->changed_constants0)
	{
		dword remaining = shader->changed_constants0;
		long index;
		__asm { bsf ecx, remaining }
		__asm { mov index, ecx }
		shader->changed_constants0 &= ~(1 << index);
		D3DDevice_SetRenderState((D3DRENDERSTATETYPE)(index + k_render_state_pixel_constant0), shader->program.PSConstant0[index]);
	}
	while (shader->changed_constants1)
	{
		dword remaining = shader->changed_constants1;
		long index;
		__asm { bsf ecx, remaining }
		__asm { mov index, ecx }
		shader->changed_constants1 &= ~(1 << index);
		D3DDevice_SetRenderState((D3DRENDERSTATETYPE)(index + k_render_state_pixel_constant1), shader->program.PSConstant1[index]);
	}
	if (final_constant0_changed)
		D3DDevice_SetRenderState(D3DRS_PSFINALCOMBINERCONSTANT0, shader->program.PSFinalCombinerConstant0);
	if (final_constant1_changed)
		D3DDevice_SetRenderState(D3DRS_PSFINALCOMBINERCONSTANT1, shader->program.PSFinalCombinerConstant1);
}

// Applies the animations of the selected group, stage, pass and variant, except those of the textures.
// The pass has already applied the texture animation in the first range. The last four ranges supply
// render states, sampler states, pixel colors and vertex values.
// @retail 0x17420
void shader_pass_apply_animations(s_render_reset_state *shader, long group, long stage, long pass, long variant)
{
	s_material_shader_data const *material = shader->material;
	if (group < material->animation_group_count)
	{
		s_shader_animation_group const *group_entry = TABLE_ENTRY(s_shader_animation_group, material->animation_groups, group);
		if ((group_entry->stage_mask & (1 << stage)) &&
			stage < SHADER_RANGE_COUNT(group_entry->stage_range))
		{
			s_packed_shader_range const *stage_range =
				(s_packed_shader_range const *)material->animation_stages +
				SHADER_RANGE_FIRST(group_entry->stage_range) + stage;
			if (pass < (long)stage_range->count())
			{
				s_packed_shader_range const *pass_range =
					(s_packed_shader_range const *)material->animation_passes + stage_range->index() + pass;
				if (variant < (long)pass_range->count())
				{
					s_shader_animated_value_ranges const *ranges = TABLE_ENTRY(s_shader_animated_value_ranges, material->animation_variants, pass_range->index() + variant);
					shader_load_animated_pixel_colors(shader, (s_packed_shader_range const *)&ranges->pixel_color_range);
					shader_load_animated_vertex_values(shader, &ranges->vertex_value_range);
					shader_apply_animated_render_states(shader, (s_packed_shader_range const *)&ranges->render_state_range);
					shader_apply_animated_sampler_states(shader, (s_packed_shader_range const *)&ranges->sampler_state_range);
				}
			}
		}
	}
}

// Reads the inputs of this pass that are out of date again. Other inputs stay pending for later passes.
// Each refreshed switch tells shader_pass_apply to reload the pixel program.
// @retail 0x1ae70
void shader_inputs_refresh(s_render_reset_state *shader)
{
	shader->changed_switches = 0;
	dword scalar_pending[k_shader_input_mask_words];
	dword vector_pending[k_shader_input_mask_words];
	dword switches_pending;
	for (long word_index = 0; word_index < (long)k_shader_input_mask_words; ++word_index)
		scalar_pending[word_index] = shader->dirty_scalar_mask[word_index] & shader->scalar_mask[word_index];
	for (long word_index = 0; word_index < (long)k_shader_input_mask_words; ++word_index)
		vector_pending[word_index] = shader->dirty_vector_mask[word_index] & shader->vector_mask[word_index];
	switches_pending = shader->dirty_switch_mask & shader->switch_mask;
	// Each scalar bit selects one value, such as shadow opacity.
	for (long word_index = 0; word_index < (long)k_shader_input_mask_words; ++word_index)
	{
		dword remaining = scalar_pending[word_index];
		while (remaining)
		{
			long bit;
			__asm { bsf ecx, remaining }
			__asm { mov bit, ecx }
			long index = word_index * k_bit_vector_dword_bits + bit;
			shader->scalars[index] = shader_input_get_scalar(index);
			remaining &= ~(1 << bit);
			shader->dirty_scalar_mask[index >> k_bit_vector_dword_shift] &= ~(1 << (index & k_bit_vector_dword_mask));
		}
	}
	// A single bit refreshes all three components of a vector.
	for (long word_index = 0; word_index < (long)k_shader_input_mask_words; ++word_index)
	{
		dword remaining = vector_pending[word_index];
		while (remaining)
		{
			long bit;
			__asm { bsf ecx, remaining }
			__asm { mov bit, ecx }
			long index = word_index * k_bit_vector_dword_bits + bit;
			// The same three reals hold a direction or a color.
			shader_external_vector_get(index, (vector3f *)(shader->vectors + index));
			remaining &= ~(1 << bit);
			shader->dirty_vector_mask[index >> k_bit_vector_dword_shift] &= ~(1 << (index & k_bit_vector_dword_mask));
		}
	}
	// Light and material switches select blocks of stages within parts of the pixel program.
	dword remaining = switches_pending;
	while (remaining)
	{
		long bit;
		__asm { bsf ecx, remaining }
		__asm { mov bit, ecx }
		shader->switches[bit] = shader_external_index_get(bit, shader->stage_group->stage_mask);
		remaining &= ~(1 << bit);
		(&shader->dirty_switch_mask)[bit >> k_bit_vector_dword_shift] &= ~(1 << (bit & k_bit_vector_dword_mask));
		(&shader->changed_switches)[bit >> k_bit_vector_dword_shift] |= 1 << (bit & k_bit_vector_dword_mask);
	}
}
