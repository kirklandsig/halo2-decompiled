// @flags /O2 /arch:SSE /Gr
// A shader pass sets up the graphics device to draw a material: its pixel program, textures, constants and states.
// It can take values from the material, from the scene (camera, fog, lights, the current object) and from curves that
// animate the material over time. Several draws can share a pass. Its variant, one version of the pass, supplies the
// pixel program or its parts and can name a tag containing vertex programs.
// s_shader_pass_state, the parameter shader of most functions here, keeps the values between draws. Its masks mark
// the inputs to read again and the values to send to the device again.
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

// A range of a shader table: the first index and the count in one word (SHADER_RANGE_FIRST in shader_pass_records.h).
// Some of the functions below read it through this struct, whose types match the original's code.
struct s_packed_shader_range
{
	word packed;
	__forceinline dword count() const { return SHADER_RANGE_COUNT((dword)packed); }
	__forceinline long index() const { return SHADER_RANGE_FIRST(packed); }
};

// Tells which changes make a shader input out of date. An input is a value that a pass looks up while the game
// draws: a scalar, a vector or a switch, a small number that selects a block of stages in the pixel program.
// Scalars, vectors and switches each number their keys from zero.
// Each dependency sets a bit for that key in the corresponding change mask.
struct s_shader_input_dependency
{
	byte type;  /* e_shader_input_type */
	signed char key;
	byte unused_before_flags[5];
	byte depends_on_shader : 1;
	byte depends_on_object : 1;
	byte depends_on_light : 1;
	byte uses_object_lighting : 1;
	byte depends_on_view : 1;
	byte flags_pad : 3;
	byte in_unused_vector_mask;
	byte unused_tail[3];
};

enum { k_shader_input_dependency_count = 0x5e };

// Each row starts with the input type and its key within that type.
// Look up scalar keys in shader_input_get_scalar in render_lights_shadows_sky.cpp,
// vector keys in e_shader_external_vector in shader_external_vector.cpp,
// and switch keys in shader_external_index_get in render_visibility_lists.cpp.
// The table includes keys that the input readers do not handle.
// The numbers after the first braces give the flags for shader, object, light,
// object lighting and view, followed by flags_pad and in_unused_vector_mask.
// Of the keys with that last mark, those that shader_external_vector_get handles all give directions.
// Nothing reads the bytes in braces. The last of them is the number of the next row, or 0 at the end.
// The first row has key -1 and sets no bits.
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

// The inputs that depend on each source, a bit for each input key. A change of the source marks them for refresh.
// unused_vector_mask collects the vector keys with in_unused_vector_mask set in the table. Nothing reads it.
struct s_shader_input_change_masks
{
	dword view_switch_mask, shader_switch_mask, object_lighting_switch_mask, light_switch_mask, object_switch_mask;
	dword shader_scalar_mask[k_shader_input_mask_words];
	dword view_scalar_mask[k_shader_input_mask_words];
	dword object_lighting_scalar_mask[k_shader_input_mask_words];
	dword light_scalar_mask[k_shader_input_mask_words];
	dword object_scalar_mask[k_shader_input_mask_words];
	dword unused_vector_mask[k_shader_input_mask_words];
	dword shader_vector_mask[k_shader_input_mask_words];
	dword view_vector_mask[k_shader_input_mask_words];
	dword object_lighting_vector_mask[k_shader_input_mask_words];
	dword light_vector_mask[k_shader_input_mask_words];
	dword object_vector_mask[k_shader_input_mask_words];
};

s_shader_input_change_masks g_shader_input_change_masks;

void shader_load_fixed_vertex_values(s_shader_pass_state *shader, word const *range);
void shader_load_fixed_pixel_colors(s_shader_pass_state *shader, word const *range);
void shader_pass_animate_textures(s_shader_pass_state *shader, long group, long stage, long pass, long variant);
void shader_pass_apply_animations(s_shader_pass_state *shader, long group, long stage, long pass, long variant);
void shader_inputs_refresh(s_shader_pass_state *shader);
void __stdcall shader_load_input_vertex_values(s_shader_pass_state *shader, word const *range);
void shader_load_input_pixel_colors(s_shader_pass_state *shader, word const *range);
void __stdcall shader_apply_input_render_states(s_shader_pass_state *shader, s_packed_shader_range const *range);
void __stdcall shader_apply_input_sampler_states(s_shader_pass_state *shader, s_packed_shader_range const *range);
void __stdcall shader_submit_changed_pixel_constants(s_shader_pass_state *shader);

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
// The four indices select a detail group (a level of detail of the material), a stage, a pass and a variant in that
// order. This stage is the render mode (e_render_mode), not a stage of the pixel program or of the textures.
// scale controls texture detail. Visible parts use their scaled size on screen in pixels. Other draws can use a fixed
// value. A larger positive scale favors finer textures.
// A change of material tag, pass definition or variant reloads the fixed values.
// A switch can change the pixel program within the same pass.
// @retail 0x16b90
void __stdcall shader_pass_apply(s_shader_pass_state *shader, long tag, long group, long stage,
	long pass_index, long variant, real scale)
{
	// Find the pass and its variant in the tables of the material's shader.
	s_material_shader_data const *material = material_get_data(tag);
	s_material_shader_template *shader_template = (s_material_shader_template *)g_tag_instances[material->template_index & k_tag_index_mask].bytes;
	s_shader_pass_tables *tables = shader_template->tables;
	s_shader_stage_group *detail_group = TABLE_ENTRY(s_shader_stage_group, tables->groups, group);
	word stage_range = detail_group->stage_range;
	word pass_range = tables->stage_ranges[SHADER_RANGE_FIRST(stage_range) + stage];
	s_shader_pass_entry *pass = TABLE_ENTRY(s_shader_pass_entry, tables->passes, SHADER_RANGE_FIRST(pass_range) + pass_index);
	s_shader_pass_tag *pass_tag = (s_shader_pass_tag *)g_tag_instances[pass->pass_tag & k_tag_index_mask].bytes;
	s_shader_pass_contents *pass_definition = pass_tag->definition;
	s_shader_pass_variant *variant_record = TABLE_ENTRY(s_shader_pass_variant, pass_definition->variants, variant);
	bool pass_definition_or_variant_changed = variant_record != shader->variant || pass_definition != shader->pass_definition;
	long previous_tag = shader->material_tag;
	bool different_tag = tag != previous_tag;
	shader->previous_material_tag = previous_tag;
	shader->material_tag = tag;
	// The bias for texture detail is the natural logarithm of the reciprocal scale times ln 2. A scale of zero or less
	// takes 100000 as its reciprocal. shader_state_bind_textures adds the bias to that of each texture, unless the
	// texture's flag or the view's detail override leaves it out.
	real inverse_scale;
	if (scale > 0.0f)
		inverse_scale = 1.0f / scale;
	else
		inverse_scale = k_shader_default_inverse_scale;
	shader->inverse_scale = inverse_scale;
	shader->scale_bias = (real)log((double)inverse_scale) * k_natural_log_of_two;
	memset(&shader->changed_switches, 0, sizeof(shader->changed_switches));
	shader->program_changed = false;
	shader->changed_constants0 = 0;
	shader->changed_constants1 = 0;
	// Reload the fixed values when the material tag, pass definition or variant changes.
	if (pass_definition_or_variant_changed || different_tag)
	{
		material = material_get_data(tag);
		// The address is added up in bytes to match the original's code.
		*(s_material_shader_data const **)((byte *)shader + offsetof(s_shader_pass_state, material)) = material;
		shader_template = (s_material_shader_template *)g_tag_instances[material->template_index & k_tag_index_mask].bytes;
		tables = shader_template->tables;
		shader->tables = tables;
		shader->stage_group = TABLE_ENTRY(s_shader_stage_group, shader->tables->groups, group);
		stage_range = shader->stage_group->stage_range;
		pass_range = shader->tables->stage_ranges[SHADER_RANGE_FIRST(stage_range) + stage];
		pass = TABLE_ENTRY(s_shader_pass_entry, shader->tables->passes, SHADER_RANGE_FIRST(pass_range) + pass_index);
		shader->pass = pass;
		// This reference and current_variant below read the pointer from the state at each use, to match the
		// original's code.
		s_shader_fixed_value_ranges *&fixed_values = shader->fixed_values;
		fixed_values = TABLE_ENTRY(s_shader_fixed_value_ranges, shader->tables->variants, SHADER_RANGE_FIRST(pass->variant_range) + variant);
		for (long word_index = 0; word_index < k_shader_input_mask_words; ++word_index)
			shader->dirty_scalar_mask[word_index] |= g_shader_input_change_masks.shader_scalar_mask[word_index];
		for (long mask_index = 0; mask_index < k_shader_input_mask_words; ++mask_index)
			shader->dirty_vector_mask[mask_index] |= g_shader_input_change_masks.shader_vector_mask[mask_index];
		shader->dirty_switch_mask |= g_shader_input_change_masks.shader_switch_mask;
		shader_state_load_bitmaps(shader, &fixed_values->texture_range);
		shader_load_fixed_vertex_values(shader, &fixed_values->vertex_value_range);
		if (pass_definition_or_variant_changed)
		{
			// The old variant's closing render states undo its settings before the new variant takes over. They lie in
			// a table of the old pass definition, so both pointers have to be there.
			s_shader_pass_variant *old_variant = shader->variant;
			if (old_variant && shader->pass_definition)
				shader_state_apply_render_states(shader, &old_variant->closing_render_state_range);
			shader->variant = variant_record;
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
	// Read the stale inputs that this variant uses. A switch among them selects a block of stages in a part of the
	// pixel program, so the program is loaded again, even if the switch kept its value. A part without a switch uses
	// its first block.
	shader_inputs_refresh(shader);
	if (pass_definition_or_variant_changed || (shader->changed_switches & shader->switch_mask))
	{
		variant_record = shader->variant;
		shader->program_changed = true;
		// Build the program from parts if the count is nonzero.
		// The upper seven bits of the high byte hold the count. Its low bit belongs to the first index.
		// A whole program runs on from pixel_program through pixel_constant_mappings.
		if (!(((byte const *)&variant_record->combiner_part_range)[k_shader_range_high_byte] & k_shader_range_count_high_byte_mask))
			memcpy(&shader->program, variant_record->pixel_program, sizeof(shader->program));
		else
			shader_state_build_combiners(shader);
	}
	if (pass_definition_or_variant_changed || different_tag || (shader->changed_switches & shader->switch_mask))
		shader_load_fixed_pixel_colors(shader, &shader->fixed_values->pixel_color_range);
	// Animate bitmap frames and texture coordinates before assigning textures to stages.
	shader_pass_animate_textures(shader, group, stage, pass_index, variant);
	s_shader_pass_variant *const &current_variant = shader->variant;
	shader_load_textures(shader, &current_variant->texture_range);
	// The values from the inputs come next, then the animated ones, which can replace them.
	shader_load_input_vertex_values(shader, &current_variant->input_vertex_value_range);
	shader_load_input_pixel_colors(shader, &current_variant->input_pixel_color_range);
	shader_apply_input_render_states(shader, (s_packed_shader_range const *)&current_variant->input_render_state_range);
	shader_apply_input_sampler_states(shader, (s_packed_shader_range const *)&current_variant->input_sampler_state_range);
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

// Columns of the local table masks in shader_inputs_build_change_masks, in the order of the flags in
// s_shader_input_dependency.
enum
{
	_shader_column_shader,
	_shader_column_object,
	_shader_column_light,
	_shader_column_object_lighting,
	_shader_column_view,
	k_shader_dependency_column_count
};

// Builds masks of the scalar, vector and switch inputs that depend on each source.
// A change to that source can then mark all affected inputs without scanning the table again.
// @retail 0x167a0
void shader_inputs_build_change_masks()
{
	// Pointers to the masks: a row for each type of input, a column for each source that an input can depend on.
	// The types start at 1, so row 0 is empty.
	dword *masks[_shader_input_switch + 1][k_shader_dependency_column_count] = {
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
	memset(g_shader_input_change_masks.unused_vector_mask, 0, sizeof(g_shader_input_change_masks.unused_vector_mask));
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

	// Set the input's bit in each mask named by the row's flags.
	s_shader_input_dependency *dependency = g_shader_input_dependency_table;
	for (long i = k_shader_input_dependency_count; i > 0; i--, dependency++)
	{
		if (dependency->depends_on_shader)
			masks[dependency->type][_shader_column_shader][dependency->key >> k_bit_vector_dword_shift] |=
				1 << (dependency->key & k_bit_vector_dword_mask);
		if (dependency->depends_on_object)
			masks[dependency->type][_shader_column_object][dependency->key >> k_bit_vector_dword_shift] |=
				1 << (dependency->key & k_bit_vector_dword_mask);
		if (dependency->depends_on_light)
			masks[dependency->type][_shader_column_light][dependency->key >> k_bit_vector_dword_shift] |=
				1 << (dependency->key & k_bit_vector_dword_mask);
		if (dependency->uses_object_lighting)
			masks[dependency->type][_shader_column_object_lighting][dependency->key >> k_bit_vector_dword_shift] |=
				1 << (dependency->key & k_bit_vector_dword_mask);
		if (dependency->depends_on_view)
			masks[dependency->type][_shader_column_view][dependency->key >> k_bit_vector_dword_shift] |=
				1 << (dependency->key & k_bit_vector_dword_mask);
		if (dependency->in_unused_vector_mask && dependency->type == _shader_input_vector)
			g_shader_input_change_masks.unused_vector_mask[dependency->key >> k_bit_vector_dword_shift] |= 1 << (dependency->key & k_bit_vector_dword_mask);
	}
}

// The bits of the reals 1 / 64 and 1024.
dword g_render_default_near_clip = 0x3c800000, g_render_default_far_clip = 0x44800000;
__int64 g_render_frame_count;

// Declared out of line to match the original's code.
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

// Copies the material's fixed values to parts of vertex attributes and constants, the two kinds of values that a pass
// gives a vertex program. The target says which one, whether it is an attribute or a constant, and which components
// to copy (e_shader_value_component).
// @retail 0x17000
void shader_load_fixed_vertex_values(s_shader_pass_state *shader, word const *range)
{
	// The places are added up in bytes to match the original's code.
	struct { dword *banks[2]; dword *masks[2]; } outputs = {
		{ (dword *)((byte *)shader + offsetof(s_shader_pass_state, attributes)),
			(dword *)((byte *)shader + offsetof(s_shader_pass_state, constants)) },
		{ (dword *)((byte *)shader + offsetof(s_shader_pass_state, changed_attributes)),
			(dword *)((byte *)shader + offsetof(s_shader_pass_state, changed_constants)) }
	};

	s_material_shader_data const *material = shader->material;
	s_shader_pass_tables *tables = shader->tables;
	dword *values = material->vertex_values;
	s_shader_value_target *target = TABLE_ENTRY(s_shader_value_target, tables->fixed_value_targets, SHADER_RANGE_FIRST(*range));
	for (long i = 0; i < SHADER_RANGE_COUNT(*range); ++target, ++i)
	{
		word destination = target->destination;
		// Bit zero now selects the bank. The component and texture bits remain above it.
		long destination_from_bank_bit = destination >> k_shader_vertex_value_constant_bit;
		long slot = SHADER_VERTEX_VALUE_INDEX(destination);
		dword *base = outputs.banks[destination_from_bank_bit & 1];
		dword *out = base + slot * (long)k_shader_vertex_slot_components;
		dword *source = values + target->source * (long)k_shader_vertex_slot_components;
		// Even a single component marks the whole slot of four numbers for upload.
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
		// A row for a flat texture leaves z alone.
		case _shader_value_row_u: case _shader_value_row_v:
			out[0] = source[0];
			out[1] = source[1];
			out[3] = source[3];
			break;
		}
	}
}

const real g_render_screen_base_height = 480.0f, g_render_screen_base_width = 640.0f;

/* Inner margin in pixels along each screen split. */
enum { k_split_screen_margin = 4 };

// Computes the outer and inner rectangles of a split-screen view.
// position is the view's first cell, counted from zero. span and grid give the size of the view and of the whole
// screen in cells. Each view spans one or more cells of the safe area. Its outer rectangle extends to the screen
// edges it touches. Its inner rectangle leaves a four-pixel margin along each split.
// @retail 0x2f6b0
void split_screen_get_view_bounds(s_view_grid_point const *position, s_view_grid_point const *grid,
	s_view_grid_point const *span, short_rectangle2d *outer, short_rectangle2d *inner)
{
	short_rectangle2d display = g_render_display_setup.screen_rectangles.display;
	short_rectangle2d safe_area = g_render_display_setup.screen_rectangles.safe_area;
	s_view_grid_point cell_size;
	cell_size.x = (safe_area.right - safe_area.left) / grid->x;
	cell_size.y = (safe_area.bottom - safe_area.top) / grid->y;
	short_rectangle2d cell;
	cell.left = safe_area.left + position->x * cell_size.x;
	cell.right = safe_area.left + (span->x + position->x) * cell_size.x;
	cell.top = safe_area.top + position->y * cell_size.y;
	cell.bottom = safe_area.top + (span->y + position->y) * cell_size.y;
	*outer = cell;
	*inner = cell;
	if (position->x == 0)
		outer->left = display.left;
	else
		inner->left += k_split_screen_margin;
	if (position->x + span->x >= grid->x)
		outer->right = display.right;
	else
		inner->right -= k_split_screen_margin;
	if (position->y == 0)
		outer->top = display.top;
	else
		inner->top += k_split_screen_margin;
	if (position->y + span->y >= grid->y)
		outer->bottom = display.bottom;
	else
		inner->bottom -= k_split_screen_margin;
}

// Declared out of line to match the original's code.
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
	if (game && game->map_active && game->active_bsp_index != NONE && game->game_mode == _game_mode_main_menu)
		return false;
	return g_video_widescreen_enabled;
}

// Returns true for modes 5 through 7, which skip depth blur and scenario screen effects. The game never sets them
// (e_frame_mode).
// @retail 0x16ac0
bool frame_mode_omits_screen_effects()
{
	return g_frame_parameters.mode >= k_first_frame_mode_without_screen_effects && g_frame_parameters.mode <= k_last_unused_frame_mode;
}

// Declared out of line to match the original's code.
inline __declspec(noinline) long real_floored_to_long(real value);

// Returns the greatest integer not above the value. It must fit in a signed 32-bit integer.
// The conversion drops the fraction, so a negative value with a fraction takes one more step down.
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
// in s_shader_pass_state.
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
// context is an s_shader_input_context or, for beams, an s_beam_shader_inputs. The HUD and particles can supply their
// own. A new context marks the inputs that depend on the object or on its lighting for refresh.
// Clearing it always marks them, even when the context was already empty.
// Function values take no mark. shader_function_evaluate reads them from the context each time.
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

// Evaluates a curve of the material and returns a fraction from 0 to 1. The callers map it between the limits of a
// scalar curve or look up a color with it. Where a color curve has to give a number, they use the fraction itself.
// input_name and range_name are string handles. By these names the context gives the input and the blend between the
// curve's two ranges. Both values start at zero and are read only if the context has a reader.
// With input_name 0 the input is the frame time divided by the period instead. A periodic curve takes the whole
// quotient, any other curve only its fractional part. The curve needs a header then, because the header gives its type.
// A constant curve with two ranges returns the blend.
// @retail 0x1b230
real shader_function_evaluate(s_function_data const *curve, long input_name, long range_name, real period)
{
	// Taking the parameter addresses here and below matches the original's code.
	(void)&range_name;
	(void)&period;
	real input = 0.0f;
	real range_blend = 0.0f;
	s_shader_input_context *context = g_shader_input_context;
	if (context && context->read_function_value)
	{
		input = context->read_function_value(context->object_index, input_name);
		range_blend = g_shader_input_context->read_function_value(g_shader_input_context->object_index, range_name);
	}
	if (!input_name)
	{
		input = (real)(g_frame_parameters.time / period);
		if (curve->header->type != _function_periodic)
			input = (real)fmod((double)input, 1.0);
	}
	return tag_function_evaluate_fraction(curve, input, range_blend);
}

CHECK_LAYOUT(k_shader_texture_value_count == _shader_texture_rotation + 1);

// Writes the animated values of the material's textures. Each target names a texture and a range of curves. Each curve
// sets one value of that texture: the bitmap frame, a scale, an offset or the rotation. Values that no curve names stay
// as they are.
// @retail 0x17550
void shader_animate_texture_values(s_shader_pass_state *shader, word const *range)
{
	// The address is taken to match the original's code.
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
				// A scalar curve maps the fraction between its limits. A color curve leaves the fraction as it is.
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

// Applies the texture animations of the selected group, stage, pass and variant, if the material has any for them.
// The group has to exist and its mask to name the stage. The stage, the pass and the variant each have to lie within
// their range. The first of the variant's five ranges controls textures.
// @retail 0x174d0
void shader_pass_animate_textures(s_shader_pass_state *shader, long group, long stage, long pass, long variant)
{
	// The addresses taken here and below match the original's code.
	s_shader_pass_state *const *shader_reference = &shader;
	s_material_shader_data const *material = (*shader_reference)->material;
	if (group < material->animation_group_count)
	{
		s_shader_animation_group *animation_group = TABLE_ENTRY(s_shader_animation_group, material->animation_groups, group);
		if (animation_group->stage_mask & (1 << stage))
		{
			word range = animation_group->stage_range;
			if (stage < SHADER_RANGE_COUNT(range))
			{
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
						word const *texture_range = &TABLE_ENTRY(s_shader_animated_value_ranges, material->animation_variants, SHADER_RANGE_FIRST(range) + variant)->texture_range;
						shader_animate_texture_values(*shader_reference, texture_range);
					}
				}
			}
		}
	}
}

// Writes the requested parts of the texture coordinate transform into a vertex value and always returns true.
// component is an e_shader_value_component past _shader_value_color. out points to the four numbers of the value.
// Rotation is in turns about the center of the texture.
// @retail 0x1b790
bool shader_texture_transform_get_components(s_shader_pass_state const *shader, long material_texture_index, real *out, long component)
{
	s_shader_texture_slot const *texture = SHADER_STATE_TEXTURE_SLOT(shader, material_texture_index);
	real sine = 0.0f;
	real cosine = 1.0f;
	real scale_u = texture->scale_u;
	real scale_v = texture->scale_v;
	transform4x3f matrix;
	memset(&matrix, 0, sizeof(matrix));
	// A rotation of less than 0.0001 turns either way counts as none.
	if (!(fabs(texture->rotation) < k_shader_minimum_rotation))
	{
		sine = sinf(texture->rotation * k_radians_per_turn);
		cosine = cosf(texture->rotation * k_radians_per_turn);
	}
	// The transform of the texture coordinates; it turns about the point 0.5, 0.5.
	// forward and position.x hold the terms of u, left and position.y those of v, up.k and position.z those of w.
	// The terms that would mix w with u or v stay zero.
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
   For a scalar curve, first limit the fraction to the range from 0 to 1. */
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
// The selected wave (e_shader_value_wave) applies to the scalar before it goes into out[component].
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
	real fraction = shader_function_evaluate(curve, parameter->input_name, parameter->range_name, parameter->period);
	if (component != _shader_value_color)
	{
		real value = shader_curve_remap(curve, fraction);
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
			// s_tag_data is the general form of a curve's data block (tag_function.h).
			unpack_color3f(tag_function_get_packed_color((s_tag_data const *)curve, fraction), &color);
		else
			color = g_color_argb_white->rgb;
		out[0] = color.red;
		out[1] = color.green;
		out[2] = color.blue;
	}
	return true;
}

/* The target of an animated vertex value: s_shader_value_target with its destination split into fields.
   shader_load_animated_vertex_values looks up the curve even for a texture transform, but only samples it for x, y, z,
   w or color. */
struct s_shader_animated_vertex_target
{
	word output : 4;  /* number of the vertex attribute or constant */
	word is_constant : 1;
	word component : 5;  /* e_shader_value_component */
	word material_texture_index : 3;  /* counted from zero, for a texture transform */
	word unused : 3;
	byte unused_channels;
	byte curve_range;  /* index in s_material_shader_data::curve_ranges */
};
CHECK_SIZE(s_shader_animated_vertex_target, sizeof(s_shader_value_target));
CHECK_OFFSET(s_shader_animated_vertex_target, unused_channels, offsetof(s_shader_value_target, channels));
CHECK_OFFSET(s_shader_animated_vertex_target, curve_range, offsetof(s_shader_value_target, source));

// Fills vertex attributes and constants from animation curves or animated texture transforms.
// Components from x through _shader_value_color sample a curve. The others use the texture transform.
// Each write marks the whole vertex value for upload.
// @retail 0x17960
void __stdcall shader_load_animated_vertex_values(s_shader_pass_state *shader, word const *range)
{
	// The range is read in three ways to match the original's code.
	dword initial_range = *range;
	s_packed_shader_range const *range_view = (s_packed_shader_range const *)range;
	if (range_view->count() > 0)
	{
		s_material_shader_data const *material = shader->material;
		s_shader_animated_vertex_target const *entry = TABLE_ENTRY(s_shader_animated_vertex_target, material->animated_targets, SHADER_RANGE_FIRST(initial_range));
		real *outputs[2] = { shader->attributes[0], shader->constants[0] };
		dword *changed_masks[2] = { &shader->changed_attributes, &shader->changed_constants };
		for (long i = 0; i < SHADER_RANGE_COUNT(*range); ++i)
		{
			material = shader->material;
			long curve_index = SHADER_RANGE_FIRST(((word const *)material->curve_ranges)[entry->curve_range]);
			long parameter_index = material->curves[curve_index].parameter_index;
			s_shader_animated_parameter const *parameter = TABLE_ENTRY(s_shader_animated_parameter, material->animated_parameters, parameter_index);
			real *out = outputs[entry->is_constant] + entry->output * (long)k_shader_vertex_slot_components;
			// The bound is written this way to match the original's code.
			if (entry->component < (long)_shader_value_color + 1)
			{
				s_function_data const *curve = &parameter->function;
				long component = entry->component;
				real fraction = shader_function_evaluate(curve, parameter->input_name,
					parameter->range_name, parameter->period);
				if (component != _shader_value_color)
				{
					out[component] = shader_curve_remap(curve, fraction);
				}
				else
				{
					color3f color;
					if (curve->header && curve->size > 0)
						unpack_color3f(tag_function_get_packed_color((s_tag_data const *)curve, fraction), &color);
					else
						color = g_color_argb_white->rgb;
					out[0] = color.red;
					out[1] = color.green;
					out[2] = color.blue;
				}
			}
			else
				shader_texture_transform_get_components(shader, entry->material_texture_index, out, entry->component);
			*changed_masks[entry->is_constant] |= 1 << entry->output;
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

// A state of the graphics device or of a texture stage that shaders can set. value_type tells how a number is written
// to the state. A color ignores value_type. It replaces red, green and blue and leaves the alpha byte as it is.
struct s_shader_device_state_parameter
{
	word state;
	byte index;  /* the row number except in the empty row, which has zero. Nothing reads it. */
	byte value_type;  /* e_shader_state_value_type */
};

// The render states that inputs and animation curves can change
s_shader_device_state_parameter g_shader_render_state_parameter_table[7] = {
	{ D3DRS_BLENDCOLOR, 0, _shader_state_value_alpha },
	{ D3DRS_BLENDCOLOR, 1, _shader_state_value_alpha },
	{ D3DRS_ALPHAREF, 2, _shader_state_value_integer },
	{ D3DRS_POLYGONOFFSETZSLOPESCALE, 3, _shader_state_value_real },
	{ D3DRS_POLYGONOFFSETZOFFSET, 4, _shader_state_value_real },
	{ D3DRS_LINEWIDTH, 5, _shader_state_value_real },
	{ D3DRS_FOGCOLOR, 6, _shader_state_value_alpha }
};

// The settings of a texture stage that inputs and animation curves can change. The six from D3DTSS_BUMPENVMAT00 on are
// the stage's bump environment: a matrix for the offsets of the coordinates, then a scale and an offset for the
// brightness. The last row is empty.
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
#define k_shader_channels_field_mask 7
#define k_shader_channels_wave_shift 3
#define SHADER_CHANNELS_COMPONENT(channels) ((channels) & k_shader_channels_field_mask)
#define SHADER_CHANNELS_WAVE(channels) (((channels) >> k_shader_channels_wave_shift) & k_shader_channels_field_mask)

/* Gives the range of parts that the pixel program is put together from. An empty range means the pass uses fixed
   combiner stages (the steps of a pixel program, shader_pass_records.h). Otherwise
   shader_state_build_combiners records the starting stage of each selected block. */
static inline s_packed_shader_range const *shader_combiner_part_range(s_shader_pass_state const *shader)
{
	return (s_packed_shader_range const *)&shader->variant->combiner_part_range;
}

/* A dword of the shader state and one of an array there. The offsets are added up in bytes to match the
   original's code. */
#define SHADER_STATE_DWORD(state, member) (*(dword *)((byte *)(state) + offsetof(s_shader_pass_state, member)))
#define SHADER_STATE_DWORD_AT(state, member, index) (*(dword *)((byte *)(state) + \
	offsetof(s_shader_pass_state, member) + (index) * (long)sizeof(dword)))

// Updates masked channels of a pixel constant and marks it for upload.
// destination tells which of a stage's two constants to change. It also tells whether the constant belongs to a regular
// stage of the pixel program, whose number is stage, or to the final stage, which ignores stage.
PRIVATE __forceinline void store_pixel_constant_at_stage(s_shader_pass_state *shader, word destination, long stage, dword mask, dword value)
{
	if ((destination & k_shader_pixel_constant_stage_mask) != k_shader_pixel_constant_final_stage)
	{
		if (!(destination & k_shader_pixel_constant_second_flag))
		{
			SHADER_STATE_DWORD_AT(shader, program.PSConstant0, stage) = (SHADER_STATE_DWORD_AT(shader, program.PSConstant0, stage) & ~mask) | (value & mask);
			SHADER_STATE_DWORD(shader, changed_constants0) |= 1 << stage;
		}
		else
		{
			SHADER_STATE_DWORD_AT(shader, program.PSConstant1, stage) = (SHADER_STATE_DWORD_AT(shader, program.PSConstant1, stage) & ~mask) | (value & mask);
			SHADER_STATE_DWORD(shader, changed_constants1) |= 1 << stage;
		}
	}
	else if (!(destination & k_shader_pixel_constant_second_flag))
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
PRIVATE __forceinline void store_pixel_constant_at_target_stage(s_shader_pass_state *shader, word const &destination, dword mask, dword value)
{
	if ((destination & k_shader_pixel_constant_stage_mask) != k_shader_pixel_constant_final_stage)
	{
		if (!(destination & k_shader_pixel_constant_second_flag))
		{
			SHADER_STATE_DWORD_AT(shader, program.PSConstant0, SHADER_PIXEL_CONSTANT_STAGE(destination)) = (SHADER_STATE_DWORD_AT(shader, program.PSConstant0, SHADER_PIXEL_CONSTANT_STAGE(destination)) & ~mask) | (value & mask);
			SHADER_STATE_DWORD(shader, changed_constants0) |= 1 << SHADER_PIXEL_CONSTANT_STAGE(destination);
		}
		else
		{
			SHADER_STATE_DWORD_AT(shader, program.PSConstant1, SHADER_PIXEL_CONSTANT_STAGE(destination)) = (SHADER_STATE_DWORD_AT(shader, program.PSConstant1, SHADER_PIXEL_CONSTANT_STAGE(destination)) & ~mask) | (value & mask);
			SHADER_STATE_DWORD(shader, changed_constants1) |= 1 << SHADER_PIXEL_CONSTANT_STAGE(destination);
		}
	}
	else if (!(destination & k_shader_pixel_constant_second_flag))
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

// Copies the material's fixed colors to the selected channels of the pixel constants.
// In a program built from parts, a color can belong to one value of its part's switch and is left out while the switch
// has another. There a regular stage counts from the first stage of the part, which part_first_stages gives. The final stage
// has its own constants.
// @retail 0x17170
void shader_load_fixed_pixel_colors(s_shader_pass_state *shader, word const *range)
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
			word destination = target->destination;
			s_shader_combiner_part const *part = TABLE_ENTRY(s_shader_combiner_part, parts, SHADER_PIXEL_CONSTANT_PART(destination));
			if (part->switch_index == NONE || SHADER_PIXEL_CONSTANT_SWITCH(destination) == shader->switches[part->switch_index])
			{
				dword mask = g_shader_color_channel_mask_table[SHADER_CHANNELS_COMPONENT(target->channels)];
				dword value = values[target->source];
				if ((destination & k_shader_pixel_constant_stage_mask) != k_shader_pixel_constant_final_stage)
				{
					long stage = shader->part_first_stages[SHADER_PIXEL_CONSTANT_PART(destination)] + SHADER_PIXEL_CONSTANT_STAGE(destination);
					store_pixel_constant_at_stage(shader, destination, stage, mask, value);
				}
				else
				{
					store_pixel_constant_at_stage(shader, destination, SHADER_PIXEL_CONSTANT_STAGE(destination), mask, value);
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

// Writes animated colors to pixel constants. Each target's first curve supplies one channel or all three RGB channels,
// limited to [0, 1].
// In a program built from parts, switches can exclude targets, and a regular stage counts from the first stage of its
// part. In a whole program the target gives the regular stage itself. The final stage has its own constants.
// @retail 0x176a0
void shader_load_animated_pixel_colors(s_shader_pass_state *shader, s_packed_shader_range const *range)
{
	if (range->count() > 0)
	{
		s_shader_value_target const *target = TABLE_ENTRY(s_shader_value_target, shader->material->animated_targets, range->index());
		for (long i = 0; i < (long)range->count(); ++target, ++i)
		{
			s_material_shader_data const *material = shader->material;
			long curve_index = SHADER_RANGE_FIRST(((word const *)material->curve_ranges)[target->source]);
			long parameter_index = material->curves[curve_index].parameter_index;
			s_shader_animated_parameter const *parameter = TABLE_ENTRY(s_shader_animated_parameter, material->animated_parameters, parameter_index);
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
			word destination = target->destination;
			long part_index = SHADER_PIXEL_CONSTANT_PART(destination);
			s_shader_combiner_part const *part = TABLE_ENTRY(s_shader_combiner_part,
				shader->pass_definition->combiner_parts, shader_combiner_part_range(shader)->index() + part_index);
			if (shader_combiner_part_range(shader)->count() == 0 || part->switch_index == NONE ||
				SHADER_PIXEL_CONSTANT_SWITCH(destination) == shader->switches[part->switch_index])
			{
				dword mask = g_shader_color_channel_mask_table[SHADER_CHANNELS_COMPONENT(target->channels)];
				if ((destination & k_shader_pixel_constant_stage_mask) != k_shader_pixel_constant_final_stage)
				{
					long stage = SHADER_PIXEL_CONSTANT_STAGE(destination);
					if (shader_combiner_part_range(shader)->count() > 0)
						stage += shader->part_first_stages[part_index];
					store_pixel_constant_at_stage(shader, destination, stage, mask, value);
				}
				else
				{
					store_pixel_constant_at_stage(shader, destination, SHADER_PIXEL_CONSTANT_STAGE(destination), mask, value);
				}
			}
		}
	}
}

/* Sets values[first] and the number after it to zero, in this order to match the original's code. */
PRIVATE inline void value_pair_clear(real *values, long first)
{
	values[first] = 0.0f;
	values[first + 1] = 0.0f;
}

// Writes a shader input to the chosen components (e_shader_value_component) and always returns true.
// x, y, z and w take a scalar, changed by the wave (e_shader_value_wave) first. Color takes the RGB of a vector.
// The components of a texture transform take no input. They get the texture's width and height in pixels as the scale
// for u and v, without a rotation or an offset. The scale for w is 1, but the volume row for w is all zeros.
// texture_stage_number counts the texture stages from 1. Zero gives a size of 1 by 1.
// @retail 0x1b2c0
bool shader_input_get_components(s_shader_pass_state const *shader, real *out, long input_key, long component, long texture_stage_number, long wave)
{
	if (component < _shader_value_color)
	{
		// A number for x, y, z or w
		real value = shader->scalars[input_key];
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
		out[0] = shader->vectors[input_key].red;
		out[1] = shader->vectors[input_key].green;
		out[2] = shader->vectors[input_key].blue;
	}
	else
	{
		// The size of a texture in place of its transform, without a rotation or an offset
		real width = 1.0f;
		real height = 1.0f;
		if (texture_stage_number)
		{
			width = (real)SHADER_STATE_SLOT(shader, texture_stage_number - 1)->width;
			height = (real)SHADER_STATE_SLOT(shader, texture_stage_number - 1)->height;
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
void __stdcall shader_apply_input_render_states(s_shader_pass_state *shader, s_packed_shader_range const *range)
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
			// The device takes whole colors, so a new alpha goes out with the previous RGB. Other states take the bits
			// of the real or a rounded integer.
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
// Each target uses the first curve in its range. A color target replaces
// only the RGB channels, leaving the current opacity in place.
// @retail 0x17b60
void __stdcall shader_apply_animated_render_states(s_shader_pass_state *shader, s_packed_shader_range const *range)
{
	if (range->count() <= 0)
		return;
	s_material_shader_data const *material = shader->material;
	s_shader_value_target const *target = TABLE_ENTRY(s_shader_value_target, material->animated_targets, range->index());
	for (long i = 0; i < (long)range->count(); ++i)
	{
		material = shader->material;
		word curve_range = material->curve_ranges[target->source];
		short parameter_index = material->curves[SHADER_RANGE_FIRST(curve_range)].parameter_index;
		s_shader_animated_parameter *parameter = TABLE_ENTRY(s_shader_animated_parameter, material->animated_parameters, parameter_index);
		s_shader_device_state_parameter const *setting = &g_shader_render_state_parameter_table[target->render_state];
		if (target->render_state_type == _shader_input_scalar)
		{
			// Only scalar curves clamp the fraction to [0, 1] and map it between their limits.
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
			// The device takes whole colors, so a new alpha goes out with the previous RGB. Other states take the bits
			// of the real or a rounded integer.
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
			// Take RGB from the curve's packed color and keep the current alpha.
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
void __stdcall shader_apply_input_sampler_states(s_shader_pass_state *shader, s_packed_shader_range const *range)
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
			// A new alpha goes out with the previous RGB.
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

// Writes shader inputs to vertex attributes and constants and marks each whole one for upload.
// A target can also take the size of a texture. The upper three bits of its destination then give the texture stage,
// counted from 1. Zero gives a size of 1 by 1.
// @retail 0x19be0
void __stdcall shader_load_input_vertex_values(s_shader_pass_state *shader, word const *range)
{
	real *values[2] = { shader->attributes[0], shader->constants[0] };
	dword *masks[2] = { &shader->changed_attributes, &shader->changed_constants };
	s_shader_value_target const *target = TABLE_ENTRY(s_shader_value_target, shader->pass_definition->input_targets, SHADER_RANGE_FIRST(*range));
	for (long i = 0; i < SHADER_RANGE_COUNT(*range); ++i)
	{
		word destination = target->destination;
		shader_input_get_components(shader, values[SHADER_VERTEX_VALUE_IS_CONSTANT(destination)] +
			SHADER_VERTEX_VALUE_INDEX(destination) * (long)k_shader_vertex_slot_components, target->source,
			SHADER_VERTEX_VALUE_COMPONENT(destination), destination >> k_shader_vertex_value_texture_shift, _shader_wave_none);
		destination = target->destination;
		*masks[SHADER_VERTEX_VALUE_IS_CONSTANT(destination)] |= 1 << SHADER_VERTEX_VALUE_INDEX(destination);
		++target;
	}
}

// Sets sampler states of the texture stages from animation curves.
// The animation runs after the shader inputs and can override a setting on the same texture stage.
// @retail 0x18560
void __stdcall shader_apply_animated_sampler_states(s_shader_pass_state *shader, s_packed_shader_range const *range)
{
	if (range->count() <= 0)
		return;
	s_material_shader_data const *material = shader->material;
	s_shader_value_target *target = TABLE_ENTRY(s_shader_value_target, material->animated_targets, range->index());
	for (long i = 0; i < (long)range->count(); ++i)
	{
		// The first curve in the range drives this sampler setting.
		material = shader->material;
		word curve_range = material->curve_ranges[target->source];
		short parameter_index = material->curves[SHADER_RANGE_FIRST(curve_range)].parameter_index;
		s_shader_animated_parameter *parameter = TABLE_ENTRY(s_shader_animated_parameter, material->animated_parameters, parameter_index);
		s_shader_device_state_parameter const *setting = &g_shader_texture_stage_parameter_table[target->sampler_state];
		s_function_data const *curve = &parameter->function;
		if (target->sampler_state_type == _shader_input_scalar)
		{
			// Only scalar curves clamp the fraction to [0, 1] and map it between their limits.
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
			// A new alpha goes out with the previous RGB.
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
void shader_load_input_pixel_colors(s_shader_pass_state *shader, word const *range)
{
	s_shader_pass_contents const *pass_definition = shader->pass_definition;
	s_shader_value_target const *target = TABLE_ENTRY(s_shader_value_target, pass_definition->input_targets, SHADER_RANGE_FIRST(*range));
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
		// Each part follows the preceding parts. part_first_stages gives its first stage in the program.
		// Add that first stage to the target's stage within the part. The final stage has its own
		// constants and needs no adjustment.
		s_shader_combiner_part const *parts = TABLE_ENTRY(s_shader_combiner_part, pass_definition->combiner_parts, SHADER_RANGE_FIRST(part_range));
		for (long i = 0; i < SHADER_RANGE_COUNT(*range); ++i)
		{
			word destination = target->destination;
			long part_index = SHADER_PIXEL_CONSTANT_PART(destination);
			s_shader_combiner_part const *part = TABLE_ENTRY(s_shader_combiner_part, parts, part_index);
			if (part->switch_index != NONE && SHADER_PIXEL_CONSTANT_SWITCH(destination) != shader->switches[part->switch_index])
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
			destination = target->destination;
			if ((destination & k_shader_pixel_constant_stage_mask) != k_shader_pixel_constant_final_stage)
			{
				store_pixel_constant_at_stage(shader, destination,
					shader->part_first_stages[SHADER_PIXEL_CONSTANT_PART(destination)] + SHADER_PIXEL_CONSTANT_STAGE(destination),
					mask, value);
			}
			else
			{
				store_pixel_constant_at_stage(shader, destination, SHADER_PIXEL_CONSTANT_STAGE(destination), mask, value);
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

// Sends marked pixel constants to the device while the pixel program stays the same.
// Each mask covers eight regular stages. Bit 8 marks a final combiner constant, sent last.
// @retail 0x18ee0
void __stdcall shader_submit_changed_pixel_constants(s_shader_pass_state *shader)
{
	bool final_constant0_changed = (shader->changed_constants0 & k_shader_final_stage_changed_flag) != 0;
	bool final_constant1_changed = (shader->changed_constants1 & k_shader_final_stage_changed_flag) != 0;
	shader->changed_constants0 &= ~k_shader_final_stage_changed_flag;
	shader->changed_constants1 &= ~k_shader_final_stage_changed_flag;
	while (shader->changed_constants0)
	{
		// bsf finds the lowest bit that is set.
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
void shader_pass_apply_animations(s_shader_pass_state *shader, long group, long stage, long pass, long variant)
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

// Reads the stale inputs that this pass uses. Other stale inputs stay marked until a pass uses them.
// Each switch read here makes shader_pass_apply load the pixel program again, even if its value stayed the same.
// @retail 0x1ae70
void shader_inputs_refresh(s_shader_pass_state *shader)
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
			// bsf finds the lowest bit that is set.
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
			// Three reals hold a direction, RGB, three copies of a biped's transparency or a HUD input of unknown
			// meaning.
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
		// Each switch mask fits in one word. It is indexed like the masks above to match the original's code.
		(&shader->dirty_switch_mask)[bit >> k_bit_vector_dword_shift] &= ~(1 << (bit & k_bit_vector_dword_mask));
		(&shader->changed_switches)[bit >> k_bit_vector_dword_shift] |= 1 << (bit & k_bit_vector_dword_mask);
	}
}
