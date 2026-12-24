// @flags /O2 /arch:SSE /Gr
// Each shader pass combines fixed material values, inputs from the scene and animated parameters.
// Change masks track which inputs need a fresh value and which constants to send to the graphics device.
// The renderer also sets its clip distances and split-screen view bounds here.

#include "reset_storage.h"
#include "timed_effect.h"
#include "base_definitions.h"
#include "packed_shader_alpha.h"
#include "globals.h"
#include <xmmintrin.h>
#include <string.h>
#include <math.h>
#include "effects.h"
#include "sampler_state.h"

// A range stores the first table index in the low nine bits and the entry count in the high seven.
struct s_packed_shader_range
{
    word packed;
    __forceinline dword count() const { return (dword)packed >> 9; }
    __forceinline long index() const { return packed & 0x1ff; }
};

// Types 1, 2 and 3 select scalar, vector and switch inputs. Each type numbers its keys separately.
// A key can depend on several sources, such as both the material and the object's lighting.
struct input_mapping_entry
{
	byte type;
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

input_mapping_entry g_shader_input_dependency_table[0x5e] =
{
	{ 1, -1, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x01 } },
	{ 2, 0, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 1, { 0x00, 0x00, 0x02 } },
	{ 2, 1, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 1, { 0x00, 0x00, 0x03 } },
	{ 2, 2, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 1, { 0x00, 0x00, 0x04 } },
	{ 2, 3, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x05 } },
	{ 2, 4, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x06 } },
	{ 1, 0, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x07 } },
	{ 2, 5, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x08 } },
	{ 2, 6, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x09 } },
	{ 2, 7, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 1, { 0x00, 0x00, 0x0a } },
	{ 2, 8, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 1, { 0x00, 0x00, 0x0b } },
	{ 2, 9, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 1, { 0x00, 0x00, 0x0c } },
	{ 2, 10, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 1, { 0x00, 0x00, 0x0d } },
	{ 2, 11, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 1, { 0x00, 0x00, 0x0e } },
	{ 2, 12, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 1, { 0x00, 0x00, 0x0f } },
	{ 1, 1, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x10 } },
	{ 2, 13, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x11 } },
	{ 1, 2, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 1, 0, 0, 0, { 0x00, 0x00, 0x12 } },
	{ 2, 14, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 1, 0, 0, 1, { 0x00, 0x00, 0x13 } },
	{ 2, 15, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 1, 0, 0, 0, { 0x00, 0x00, 0x14 } },
	{ 2, 16, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 1, 0, 0, 1, { 0x00, 0x00, 0x15 } },
	{ 2, 17, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 1, 0, 0, 0, { 0x00, 0x00, 0x16 } },
	{ 2, 18, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x17 } },
	{ 1, 10, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x18 } },
	{ 2, 19, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x19 } },
	{ 1, 3, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x1a } },
	{ 1, 4, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x1b } },
	{ 1, 5, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x1c } },
	{ 1, 6, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x1d } },
	{ 2, 20, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x1e } },
	{ 1, 7, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x1f } },
	{ 1, 8, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x20 } },
	{ 1, 9, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x21 } },
	{ 3, 0, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x22 } },
	{ 3, 1, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x23 } },
	{ 3, 2, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x24 } },
	{ 3, 3, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x25 } },
	{ 3, 4, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 1, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x26 } },
	{ 1, 11, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x27 } },
	{ 1, 12, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x28 } },
	{ 1, 13, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x29 } },
	{ 1, 14, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x2a } },
	{ 1, 15, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x2b } },
	{ 1, 16, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x2c } },
	{ 1, 17, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x2d } },
	{ 1, 18, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x2e } },
	{ 1, 19, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x2f } },
	{ 1, 20, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x30 } },
	{ 2, 21, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x31 } },
	{ 2, 22, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x32 } },
	{ 2, 23, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 1, 0, 0, 1, 0, 0, 0, { 0x00, 0x00, 0x33 } },
	{ 3, 5, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 1, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x34 } },
	{ 2, 24, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 1, 0, 0, 1, 0, 0, 0, { 0x00, 0x00, 0x35 } },
	{ 1, 21, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 1, 0, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x36 } },
	{ 1, 22, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 1, 0, 0, 0, { 0x00, 0x00, 0x37 } },
	{ 1, 23, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 1, 0, 0, 0, { 0x00, 0x00, 0x38 } },
	{ 1, 24, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x39 } },
	{ 2, 25, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x3a } },
	{ 2, 26, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x3b } },
	{ 1, 25, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x3c } },
	{ 1, 26, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x3d } },
	{ 1, 27, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x3e } },
	{ 1, 28, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x3f } },
	{ 2, 27, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x40 } },
	{ 2, 28, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x41 } },
	{ 1, 29, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x42 } },
	{ 1, 30, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x43 } },
	{ 1, 31, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x44 } },
	{ 1, 32, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x45 } },
	{ 2, 29, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x46 } },
	{ 2, 30, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x47 } },
	{ 1, 33, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x48 } },
	{ 2, 31, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x49 } },
	{ 2, 32, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x4a } },
	{ 1, 34, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x4b } },
	{ 1, 35, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x4c } },
	{ 1, 36, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x4d } },
	{ 2, 33, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x4e } },
	{ 2, 34, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x4f } },
	{ 2, 35, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 1, 0, 0, 1, 0, 0, 0, { 0x00, 0x00, 0x50 } },
	{ 3, 6, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x51 } },
	{ 3, 7, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x52 } },
	{ 1, 37, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x53 } },
	{ 1, 38, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x54 } },
	{ 2, 36, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x55 } },
	{ 2, 37, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x56 } },
	{ 2, 38, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x57 } },
	{ 2, 39, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x58 } },
	{ 2, 40, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 1, 0, 0, 0, 0, 0, { 0x00, 0x00, 0x59 } },
	{ 2, 41, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 1, { 0x00, 0x00, 0x5a } },
	{ 1, 39, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 0, 0, 1, 0, 0, { 0x00, 0x00, 0x5b } },
	{ 1, 40, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x5c } },
	{ 1, 41, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x5d } },
	{ 1, 42, { 0x00, 0x01, 0x00, 0x00, 0x00 }, 0, 0, 1, 0, 0, 0, 0, { 0x00, 0x00, 0x00 } }
};

// Each mask has one bit per input key. For vectors, vac tracks object lighting and vbc tracks
// the object itself. The separate mask v94 holds vector keys whose table entry has extra set.
struct input_bit_vectors
{
	dword view_switch_mask, shader_switch_mask, object_lighting_switch_mask, light_switch_mask, object_switch_mask;
	dword shader_scalar_mask[2], view_scalar_mask[2], object_lighting_scalar_mask[2], light_scalar_mask[2], object_scalar_mask[2], v94[2];
	dword shader_vector_mask[2], view_vector_mask[2], vac[2], light_vector_mask[2], vbc[2];
};

input_bit_vectors g_shader_input_change_masks;

struct s_render_state_source;
struct s_shader_pixel_program_view;
struct s_shader_vertex_attributes_view;
struct s_shader_constant_state;
void shader_state_load_bitmaps(byte *state, word const *range);
void shader_load_fixed_vertex_values(byte *state, word const *range);
void __stdcall shader_state_apply_render_states(s_render_state_source const *state, word const *range);
void shader_state_apply_samplers(byte const *state, word const *range);
void shader_state_build_combiners(byte *state);
void shader_load_textures(byte *state, word const *descriptor);
void shader_state_apply_vertex_attributes(s_shader_vertex_attributes_view *state);
void shader_state_apply_vertex_constants(s_shader_constant_state *state);
void __stdcall shader_state_bind_textures(byte *state);
void texture_stages_apply(void);
void shader_state_apply_pixel_program(s_shader_pixel_program_view *state);
void shader_load_fixed_pixel_colors(byte *state, word const *range);
void shader_pass_animate_textures(byte *state, long group, long stage, long pass, long entry);
void shader_pass_apply_animations(byte *state, long stage, long group, long pass, long variant);
void shader_inputs_refresh(byte *state);
void __stdcall shader_load_input_vertex_values(byte *state, word const *range);
void shader_load_input_pixel_colors(byte *state, word const *range);
void __stdcall shader_apply_input_render_states(byte *state, s_packed_shader_range const *range);
void __stdcall shader_apply_input_sampler_states(byte *state, s_packed_shader_range const *range);
void __stdcall shader_submit_changed_pixel_constants(byte *state);

// Both kinds of particle tag supply their material through the particle interface.
PRIVATE inline byte const *material_parameters(long tag)
{
    dword group = ((dword *)g_tag_instances)[(short)tag * 4];
    if (group == 0x5052544d || group == 0x70727433)
        return (byte const *)particle_get_tag_interface(tag)->particle_get_material_parameters();
    return *(byte **)(g_tag_instances[tag & 0xffff].bytes + 0x24);
}

// The four indices select a material group, stage, pass and variant in that order. A new material
// tag or a different pass record reloads the fixed values. A switch can change the pixel program
// within the same pass.
// @retail 0x16b90
void __stdcall shader_pass_apply(byte *state, long tag, long first, long second,
    long third, long fourth, real scale)
{
    byte const *parameters = material_parameters(tag);
    byte *definition = g_tag_instances[*(long const *)parameters & 0xffff].bytes;
    byte *tables = *(byte **)(definition + 0x5c);
    byte *entry = *(byte **)(tables + 4) + first * 10;
    word packed = *(word *)entry;
    word next = ((word *)*(byte **)(tables + 0xc))[(packed & 0x1ff) + second];
    byte *pass = *(byte **)(tables + 0x14) + ((next & 0x1ff) + third) * 10;
    byte *pass_definition = g_tag_instances[*(long *)(pass + 4) & 0xffff].bytes;
    byte *records = *(byte **)(pass_definition + 0x20);
    byte *record = *(byte **)(records + 4) + fourth * 0x132;
    bool changed = record != *(byte **)(state + 0x24) || records != *(byte **)(state + 0x20);
    long previous = *(long *)state;
    bool different_tag = tag != previous;
    *(long *)(state + 4) = previous;
    *(long *)state = tag;
    // The texture detail bias uses the logarithm of the reciprocal scale.
    real inverse;
    if (scale > 0.0f) inverse = 1.0f / scale;
    else inverse = 100000.0f;
    *(real *)(state + 0x28) = inverse;
    *(real *)(state + 0x2c) = (real)log((double)inverse) * 0.6931471824645996f;
    memset(state + 0x58, 0, sizeof(dword));
    state[0x1514] = false;
    *(dword *)(state + 0x1518) = 0;
    *(dword *)(state + 0x151c) = 0;
    if (changed || different_tag)
    {
        parameters = material_parameters(tag);
        *(byte const **)(state + 0xc) = parameters;
        definition = g_tag_instances[*(long const *)parameters & 0xffff].bytes;
        tables = *(byte **)(definition + 0x5c);
        *(byte **)(state + 0x10) = tables;
        *(byte **)(state + 0x14) = *(byte **)(*(byte **)(state + 0x10) + 4) + first * 10;
        packed = *(word *)*(byte **)(state + 0x14);
        next = ((word *)*(byte **)(*(byte **)(state + 0x10) + 0xc))[(packed & 0x1ff) + second];
        pass = *(byte **)(*(byte **)(state + 0x10) + 0x14) + ((next & 0x1ff) + third) * 10;
        *(byte **)(state + 0x18) = pass;
        byte *&range = *(byte **)(state + 0x1c);
        range = *(byte **)(*(byte **)(state + 0x10) + 0x1c) + ((*(word *)(pass + 8) & 0x1ff) + fourth) * 6;
        for (long word_index = 0; word_index < 2; ++word_index)
            ((dword *)(state + 0x30))[word_index] |= g_shader_input_change_masks.shader_scalar_mask[word_index];
        for (long mask_index = 0; mask_index < 2; ++mask_index)
            ((dword *)(state + 0x38))[mask_index] |= g_shader_input_change_masks.shader_vector_mask[mask_index];
        *(dword *)(state + 0x40) |= g_shader_input_change_masks.shader_switch_mask;
        shader_state_load_bitmaps(state, (word const *)range);
        shader_load_fixed_vertex_values(state, (word const *)(range + 4));
        if (changed)
        {
            // Apply the old pass's closing render states before the new pass takes over.
            byte *old = *(byte **)(state + 0x24);
            if (old && *(byte **)(state + 0x20))
                shader_state_apply_render_states((s_render_state_source *)state, (word const *)(old + 0x11c));
            *(byte **)(state + 0x24) = record;
            *(byte **)(state + 0x20) = records;
            *(dword *)(state + 0x44) = *(dword *)(*(byte **)(state + 0x24) + 0x10c);
            *(dword *)(state + 0x48) = *(dword *)(*(byte **)(state + 0x24) + 0x110);
            *(dword *)(state + 0x4c) = *(dword *)(*(byte **)(state + 0x24) + 0x104);
            *(dword *)(state + 0x50) = *(dword *)(*(byte **)(state + 0x24) + 0x108);
            *(dword *)(state + 0x54) = *(dword *)(*(byte **)(state + 0x24) + 0x114);
            shader_state_apply_render_states((s_render_state_source *)state, (word const *)(*(byte **)(state + 0x24) + 2));
            shader_state_apply_samplers(state, (word const *)(*(byte **)(state + 0x24) + 4));
        }
    }
    shader_inputs_refresh(state);
    if (changed || (*(dword *)(state + 0x58) & *(dword *)(state + 0x54)))
    {
        record = *(byte **)(state + 0x24);
        state[0x1514] = true;
        if (!(record[0xf7] & 0xfe)) memcpy(state + 0x1424, record + 6, 0xf0);
        else shader_state_build_combiners(state);
    }
    if (changed || different_tag || (*(dword *)(state + 0x58) & *(dword *)(state + 0x54)))
        shader_load_fixed_pixel_colors(state, (word const *)(*(byte **)(state + 0x1c) + 2));
    // Texture animation selects the bitmap frame before the pass assigns textures to stages.
    shader_pass_animate_textures(state, first, second, third, fourth);
    byte *const &shader_record = *(byte **)(state + 0x24);
    shader_load_textures(state, (word const *)shader_record);
    shader_load_input_vertex_values(state, (word const *)(shader_record + 0x124));
    shader_load_input_pixel_colors(state, (word const *)(shader_record + 0x122));
    shader_apply_input_render_states(state, (s_packed_shader_range const *)(shader_record + 0x11e));
    shader_apply_input_sampler_states(state, (s_packed_shader_range const *)(shader_record + 0x120));
    shader_pass_apply_animations(state, first, second, third, fourth);
    shader_state_apply_vertex_attributes((s_shader_vertex_attributes_view *)state);
    shader_state_apply_vertex_constants((s_shader_constant_state *)state);
    shader_state_bind_textures(state);
    texture_stages_apply();
    if (state[0x1514]) shader_state_apply_pixel_program((s_shader_pixel_program_view *)state);
    else shader_submit_changed_pixel_constants(state);
}

// Grouping keys by dependency lets a change of shader, view, light, object or object lighting
// mark all affected inputs at once without walking the table again.
// @retail 0x167a0
void shader_inputs_build_change_masks()
{
	dword *tables[4][5] = {
		{ 0, 0, 0, 0, 0 },
		{ g_shader_input_change_masks.shader_scalar_mask, g_shader_input_change_masks.object_scalar_mask, g_shader_input_change_masks.light_scalar_mask, g_shader_input_change_masks.object_lighting_scalar_mask, g_shader_input_change_masks.view_scalar_mask },
		{ g_shader_input_change_masks.shader_vector_mask, g_shader_input_change_masks.vbc, g_shader_input_change_masks.light_vector_mask, g_shader_input_change_masks.vac, g_shader_input_change_masks.view_vector_mask },
		{ &g_shader_input_change_masks.shader_switch_mask, &g_shader_input_change_masks.object_switch_mask, &g_shader_input_change_masks.light_switch_mask, &g_shader_input_change_masks.object_lighting_switch_mask, &g_shader_input_change_masks.view_switch_mask },
	};

	memset(g_shader_input_change_masks.vbc, 0, sizeof(g_shader_input_change_masks.vbc));
	memset(g_shader_input_change_masks.light_vector_mask, 0, sizeof(g_shader_input_change_masks.light_vector_mask));
	memset(g_shader_input_change_masks.vac, 0, sizeof(g_shader_input_change_masks.vac));
	memset(g_shader_input_change_masks.view_vector_mask, 0, sizeof(g_shader_input_change_masks.view_vector_mask));
	memset(g_shader_input_change_masks.shader_vector_mask, 0, sizeof(g_shader_input_change_masks.shader_vector_mask));
	memset(g_shader_input_change_masks.v94, 0, sizeof(g_shader_input_change_masks.v94));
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

	input_mapping_entry *e = g_shader_input_dependency_table;
	for (long i = 0x5e; i > 0; i--, e++)
	{
		if (e->depends_on_shader)
			tables[e->type][0][e->key >> 5] |= 1 << (e->key & 0x1f);
		if (e->depends_on_object)
			tables[e->type][1][e->key >> 5] |= 1 << (e->key & 0x1f);
		if (e->depends_on_light)
			tables[e->type][2][e->key >> 5] |= 1 << (e->key & 0x1f);
		if (e->uses_object_lighting)
			tables[e->type][3][e->key >> 5] |= 1 << (e->key & 0x1f);
		if (e->depends_on_view)
			tables[e->type][4][e->key >> 5] |= 1 << (e->key & 0x1f);
		if (e->extra && e->type == 2)
			g_shader_input_change_masks.v94[e->key >> 5] |= 1 << (e->key & 0x1f);
	}
}

extern short g_video_refresh_rate;
dword g_render_default_near_clip = 0x3c800000, g_render_default_far_clip = 0x44800000;
__int64 g_render_frame_count;

__declspec(noinline) void render_globals_set_defaults();

// Rendering starts at frame one with clip distances of 1/64 and 1024 units.
// A display with no known refresh rate defaults to 60 Hz.
// @retail 0x169f0
void render_globals_set_defaults()
{
	g_render_frame_count = 1;
	*(dword *)&g_render_clip_distances.lo = g_render_default_near_clip;
	*(dword *)&g_render_clip_distances.hi = g_render_default_far_clip;
	if (g_video_refresh_rate == 0)
		g_video_refresh_rate = 60;
}

// The edges are stored in the order top, left, bottom, right.
struct short_rect
{
	short v0, v1, v2, v3;
};

struct short_rect_pair
{
	short_rect a, b;
};

// The flag records whether the graphics device is ready. The rectangles cover the full screen
// and the safe area inside the display margins, respectively.
struct s_display_setup
{
	byte flag;
	short_rect_pair screen_rectangles;
};
s_display_setup g_render_display_setup;

// A fixed value can fill part of a vertex attribute or constant. The low four bits select the slot,
// bit 4 selects the bank and bits 5 through 9 select which components to copy.
// @retail 0x17000
void shader_load_fixed_vertex_values(byte *context, word const *range)
{
	struct { dword *banks[2]; dword *masks[2]; } tables_r16 = {
        { (dword *)(context + 0x1530), (dword *)(context + 0x1630) },
        { (dword *)(context + 0x1730), (dword *)(context + 0x1734) }
    };
	
	byte *definition = *(byte **)(context + 0xc);
	byte *instance = *(byte **)(context + 0x10);
	dword *values = *(dword **)(definition + 0x18);
	byte *record = *(byte **)(instance + 0x24) + (*range & 0x1ff) * 4;
	for (long i = 0; i < (*range >> 9); record += 4, ++i)
	{
		word packed = *(word *)record;
		long bank = packed >> 4;
		long slot = packed & 15;
		dword *base = tables_r16.banks[bank & 1];
		dword *out = base + slot * 4;
		dword *source = values + record[3] * 4;
		dword *mask = tables_r16.masks[bank & 1];
		*mask |= 1 << slot;
		switch (((dword)*(word *)record >> 5) & 31)
		{
		case 0: case 5: out[0] = source[0]; break;
		case 1: case 6: out[1] = source[1]; break;
		case 2: case 7: out[2] = source[2]; break;
		case 3: case 8: out[3] = source[3]; break;
		case 4: case 16: case 17:
			out[0] = source[0]; out[1] = source[1]; out[2] = source[2]; break;
		case 9: case 11:
			out[0] = source[0]; out[1] = source[1]; break;
		case 10: case 12:
			out[2] = source[2]; out[3] = source[3]; break;
		case 13: case 18: case 19: case 20:
			out[0] = source[0]; out[1] = source[1]; out[2] = source[2]; out[3] = source[3]; break;
		case 14: case 15:
			out[0] = source[0]; out[1] = source[1]; out[3] = source[3]; break;
		}
	}
}

const real g_render_screen_base_height = 480.0f, g_render_screen_base_width = 640.0f;

struct s_view_grid_point
{
	short x, y;
};

// Each view spans one or more cells of the safe area. Its outer rectangle extends to the screen
// edges it touches. Its inner rectangle leaves a four-pixel margin along each split.
// @retail 0x2f6b0
void split_screen_get_view_bounds(s_view_grid_point const *position, s_view_grid_point const *grid,
	s_view_grid_point const *span, short_rect *outer, short_rect *inner)
{
	short_rect full = g_render_display_setup.screen_rectangles.a;
	short_rect bounds = g_render_display_setup.screen_rectangles.b;
	s_view_grid_point step;
	step.x = (bounds.v3 - bounds.v1) / grid->x;
	step.y = (bounds.v2 - bounds.v0) / grid->y;
	short_rect cell;
	cell.v1 = bounds.v1 + position->x * step.x;
	cell.v3 = bounds.v1 + (span->x + position->x) * step.x;
	cell.v0 = bounds.v0 + position->y * step.y;
	cell.v2 = bounds.v0 + (span->y + position->y) * step.y;
	*outer = cell;
	*inner = cell;
	if (position->x == 0)
		outer->v1 = full.v1;
	else
		inner->v1 += 4;
	if (position->x + span->x >= grid->x)
		outer->v3 = full.v3;
	else
		inner->v3 -= 4;
	if (position->y == 0)
		outer->v0 = full.v0;
	else
		inner->v0 += 4;
	if (position->y + span->y >= grid->y)
		outer->v2 = full.v2;
	else
		inner->v2 -= 4;
}

__declspec(noinline) void render_set_screen_bounds(real scale, long y, long x);

// The margins apply after scaling the 640 by 480 screen. The y argument sets
// the left and right margins in pixels, and x sets the top and bottom margins.
// @retail 0x16a30
void render_set_screen_bounds(real scale, long y, long x)
{
	g_render_display_setup.screen_rectangles.a.v1 = 0;
	g_render_display_setup.screen_rectangles.a.v0 = 0;
	g_render_display_setup.screen_rectangles.a.v3 = (short)(scale * g_render_screen_base_width);
	g_render_display_setup.screen_rectangles.a.v2 = (short)(scale * g_render_screen_base_height);
	g_render_display_setup.screen_rectangles.b.v3 = g_render_display_setup.screen_rectangles.a.v3 - y;
	g_render_display_setup.screen_rectangles.b.v1 = y;
	g_render_display_setup.screen_rectangles.b.v0 = x;
	g_render_display_setup.screen_rectangles.b.v2 = g_render_display_setup.screen_rectangles.a.v2 - x;
}

byte g_video_widescreen_enabled;

// The active main menu (state 3) uses the standard aspect ratio even on a widescreen display.
// @retail 0x16a90
byte render_is_widescreen()
{
	s_game_options_view *s = g_current_game_options;
	if (s && s->flag && s->index != NONE && s->state == 3)
		return false;
	return g_video_widescreen_enabled;
}

// Frame modes 5 through 7 skip screen effects such as depth blur.
// @retail 0x16ac0
bool frame_mode_omits_screen_effects()
{
	return g_frame_parameters.mode >= 5 && g_frame_parameters.mode <= 7;
}

inline __declspec(noinline) long real_floored_to_long(real value);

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

// Before each view is drawn, its camera and fog inputs need fresh values.
// @retail 0x1bdf0
void shader_inputs_mark_view_changed(void)
{
    g_reset_storage.input_masks[0] |= g_shader_input_change_masks.view_scalar_mask[0];
    g_reset_storage.input_masks[1] |= g_shader_input_change_masks.view_scalar_mask[1];
    g_reset_storage.input_masks[2] |= g_shader_input_change_masks.view_vector_mask[0];
    g_reset_storage.input_masks[3] |= g_shader_input_change_masks.view_vector_mask[1];
    g_reset_storage.input_masks[4] |= g_shader_input_change_masks.view_switch_mask;
}

// HUD widgets also use the light change masks to refresh their colors between draws.
// @retail 0x1be50
void shader_inputs_mark_light_changed(void)
{
    g_reset_storage.input_masks[0] |= g_shader_input_change_masks.light_scalar_mask[0];
    g_reset_storage.input_masks[1] |= g_shader_input_change_masks.light_scalar_mask[1];
    g_reset_storage.input_masks[2] |= g_shader_input_change_masks.light_vector_mask[0];
    g_reset_storage.input_masks[3] |= g_shader_input_change_masks.light_vector_mask[1];
    g_reset_storage.input_masks[4] |= g_shader_input_change_masks.light_switch_mask;
}

struct s_shader_external_vectors;
extern s_shader_external_vectors *g_shader_input_context;

// The context supplies the object's function values and lighting. Clearing it always marks both
// sets of inputs for refresh, even when the context was already empty.
// @retail 0x1bd50
void shader_inputs_set_context(void *state)
{
    if (g_shader_input_context != state || !state)
    {
        g_shader_input_context = (s_shader_external_vectors *)state;
        g_reset_storage.input_masks[0] |= g_shader_input_change_masks.object_scalar_mask[0];
        g_reset_storage.input_masks[1] |= g_shader_input_change_masks.object_scalar_mask[1];
        g_reset_storage.input_masks[2] |= g_shader_input_change_masks.vbc[0];
        g_reset_storage.input_masks[3] |= g_shader_input_change_masks.vbc[1];
        g_reset_storage.input_masks[4] |= g_shader_input_change_masks.object_switch_mask;
        g_reset_storage.input_masks[0] |= g_shader_input_change_masks.object_lighting_scalar_mask[0];
        g_reset_storage.input_masks[1] |= g_shader_input_change_masks.object_lighting_scalar_mask[1];
        g_reset_storage.input_masks[2] |= g_shader_input_change_masks.vac[0];
        g_reset_storage.input_masks[3] |= g_shader_input_change_masks.vac[1];
        g_reset_storage.input_masks[4] |= g_shader_input_change_masks.object_lighting_switch_mask;
    }
}

#include <math.h>

#define PIN(value, minimum, maximum) ((value) < (minimum) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))

struct s_shader_function_source
{
	void *context;
	real (__stdcall *evaluate)(void *, long);
};

struct s_shader_function_curve
{
	long size;
	byte *data;
};

real tag_function_evaluate_fraction(void const *function, real input, real range);

// The context supplies the input and, for curves with two ranges, the blend between them.
// Input index zero uses frame time divided by the period and requires curve data to read the type.
// Only periodic curves (type 3) keep the whole cycles of this time input.
// @retail 0x1b230
real shader_function_evaluate(s_shader_function_curve const *definition, long input_index, long range_index, real period)
{
	// Taking the parameter addresses here and below matches the original's code.
	(void)&range_index;
	(void)&period;
	real input = 0.0f;
	real range = 0.0f;
	s_shader_function_source *state = (s_shader_function_source *)g_shader_input_context;
	if (state && state->evaluate)
	{
		input = state->evaluate(state->context, input_index);
		range = ((s_shader_function_source *)g_shader_input_context)->evaluate(((s_shader_function_source *)g_shader_input_context)->context, range_index);
	}
	if (!input_index)
	{
		input = (real)(g_frame_parameters.time / period);
		if (definition->data[0] != 3)
			input = (real)fmod((double)input, 1.0);
	}
	return tag_function_evaluate_fraction(definition, input, range);
}

// Each texture has its own animation values for the bitmap frame, scale, offset and rotation.
// A parameter can drive several of these values through separate curves.
// @retail 0x17550
void shader_animate_texture_values(byte *context, word const *range)
{
	word const *const *range_reference = &range;
	if (((dword)*range >> 9) > 0)
	{
		byte *definition = *(byte **)(context + 0xc);
		byte *entry = *(byte **)(definition + 0x58) + (*range & 0x1ff) * 4;
		for (long i = 0; i < (**range_reference >> 9); entry += 4, ++i)
		{
			definition = *(byte **)(context + 0xc);
			word const *subrange = *(word **)(definition + 0x50) + entry[3];
			short const *item = *(short **)(definition + 0x48) + (*subrange & 0x1ff) * 2;
			for (long j = 0; j < (*subrange >> 9); item += 2, ++j)
			{
				byte *function = *(byte **)(*(byte **)(context + 0xc) + 0x40) + item[0] * 20;
				s_shader_function_curve const *curve = (s_shader_function_curve *)(function + 12);
				real value = shader_function_evaluate(curve, *(long *)function, *(long *)(function + 4), *(real *)(function + 8));
				byte *data = curve->data;
				if (!(data[1] & 0xf0))
				{
					real lower = *(real *)(data + 4);
					real upper = *(real *)(data + 8);
					if (0.0f > value) value = 0.0f;
					else if (value > 1.0f) value = 1.0f;
					value = (upper - lower) * value + lower;
				}
				((real *)(context + 0x338))[entry[0] * 16 + item[1]] = value;
			}
		}
	}
}

// The group mask determines which stages have animations. The first of the five ranges in
// each animation record controls textures.
// @retail 0x174d0
void shader_pass_animate_textures(byte *context, long group, long stage, long pass, long entry)
{
	byte *const *context_reference = &context;
	byte *definition = *(byte **)(*context_reference + 0xc);
	if (group < *(long *)(definition + 0x1c))
	{
		byte *record = *(byte **)(definition + 0x20) + group * 6;
		if (*(dword *)record & (1 << stage))
		{
			word range = *(word *)(record + 4);
			if (stage < (range >> 9))
			{
				// The separate range pointers match the original's code.
				word *stage_range = *(word **)(definition + 0x28) + (range & 0x1ff) + stage;
				word *const *stage_range_reference = &stage_range;
				range = **stage_range_reference;
				if (pass < (range >> 9))
				{
					word *pass_range = *(word **)(definition + 0x30) + (range & 0x1ff) + pass;
					word *const *pass_range_reference = &pass_range;
					range = **pass_range_reference;
					if (entry < (range >> 9))
					{
						word const *selected = (word *)(*(byte **)(definition + 0x38) + ((range & 0x1ff) + entry) * 10);
						shader_animate_texture_values(*context_reference, selected);
					}
				}
			}
		}
	}
}

// Texture rotation is in turns about the center of the texture. Modes 5 through 20 select which
// components of the scale, rotation and offset to write into the vertex value.
// @retail 0x1b790
bool shader_texture_transform_get_components(byte const *state, long index, real *out, long mode)
{
    real const *values = (real const *)(state + 0x320 + index * 0x40);
    real sine = 0.0f;
    real cosine = 1.0f;
    real sx = values[7];
    real sy = values[8];
    transform4x3f matrix;
    memset(&matrix, 0, sizeof(matrix));
    if (!(fabs(values[13]) < 0.0001f))
    {
        sine = sinf(values[13] * 6.2831854820251465f);
        cosine = cosf(values[13] * 6.2831854820251465f);
    }
    matrix.forward.i = sx * cosine;
    matrix.forward.j = 0.0f - sx * sine;
    matrix.position.x = (1.0f - cosine + sine) * sx * 0.5f + values[10];
    matrix.left.i = sy * sine;
    matrix.left.j = sy * cosine;
    matrix.position.y = (1.0f - cosine - sine) * sy * 0.5f + values[11];
    matrix.up.k = values[9];
    matrix.position.z = values[12];
    switch (mode)
    {
    case 5: case 6: case 7: case 8:
        out[mode - 5] = matrix.forward.i; break;
    case 9: out[0] = matrix.forward.i; out[1] = matrix.left.j; break;
    case 10: out[2] = matrix.forward.i; out[3] = matrix.left.j; break;
    case 11: out[0] = matrix.position.x; out[1] = matrix.position.y; break;
    case 12: out[2] = matrix.position.x; out[3] = matrix.position.y; break;
    case 13:
        out[0] = matrix.forward.i; out[1] = matrix.left.j;
        out[2] = matrix.position.x; out[3] = matrix.position.y; break;
    case 14:
        out[0] = matrix.forward.i; out[1] = matrix.forward.j;
        out[2] = 0.0f; out[3] = matrix.position.x; break;
    case 15:
        out[0] = matrix.left.i; out[1] = matrix.left.j;
        out[2] = 0.0f; out[3] = matrix.position.y; break;
    case 16:
        out[0] = matrix.forward.i; out[1] = matrix.left.j; out[2] = matrix.up.k; break;
    case 17:
        out[0] = matrix.position.x; out[1] = matrix.position.y; out[2] = matrix.position.z; break;
    case 18:
        out[0] = matrix.forward.i; out[1] = matrix.forward.j;
        out[2] = matrix.up.i; out[3] = matrix.position.x; break;
    case 19:
        out[0] = matrix.left.i; out[1] = matrix.left.j;
        out[2] = matrix.up.j; out[3] = matrix.position.y; break;
    case 20:
        out[0] = matrix.forward.k; out[1] = matrix.left.k;
        out[2] = matrix.up.k; out[3] = matrix.position.z; break;
    default: __assume(0);
    }
    return true;
}

struct s_tag_data;
dword tag_function_get_packed_color(s_tag_data const *function, real input);
color3f *unpack_color3f(dword pixel, color3f *color);

/* A scalar curve maps a fraction from 0 to 1 into its own range. Color curves use the fraction
   directly to select a color. */
PRIVATE __forceinline real shader_curve_remap(s_shader_function_curve const *curve, real value)
{
    byte const *data = curve->data;
    if (!(data[1] & 0xf0))
    {
        real low = *(real const *)(data + 4);
        real high = *(real const *)(data + 8);
        value = PIN(value, 0.0f, 1.0f);
        return (high - low) * value + low;
    }
    return value;
}

// After evaluation, component 4 samples an RGB color or uses white if the curve is empty.
// For a single component, mode 1 inverts the value and modes 2 through 5 use cosine or sine over one turn.
// @retail 0x1b580
bool shader_animated_parameter_evaluate(long unused, byte const *definition, long component, long mode, real *out)
{
    long const *unused_reference = &unused;
    (void)unused_reference;
    s_shader_function_curve const *curve = (s_shader_function_curve const *)(definition + 0xc);
    real sample = shader_function_evaluate(curve, *(long const *)definition,
        *(long const *)(definition + 4), *(real const *)(definition + 8));
    if (component != 4)
    {
        real value = shader_curve_remap(curve, sample);
        switch (mode)
        {
        case 1: value = 1.0f - value; break;
        case 2:
            value = PIN((real)((cos(value * 6.2831854820251465f) + 1.0f) * 0.5f), 0.0f, 1.0f);
            break;
        case 3:
            value = PIN((real)(0.5f - cos(value * 6.2831854820251465f) * 0.5f), 0.0f, 1.0f);
            break;
        case 4:
            value = PIN((real)((sin(value * 6.2831854820251465f) + 1.0f) * 0.5f), 0.0f, 1.0f);
            break;
        case 5:
            value = PIN((real)(0.5f - sin(value * 6.2831854820251465f) * 0.5f), 0.0f, 1.0f);
            break;
        }
        out[component] = value;
    }
    else
    {
        color3f color;
        if (curve->data && curve->size > 0)
            unpack_color3f(tag_function_get_packed_color((s_tag_data const *)curve, sample), &color);
        else
            color = *(color3f const *)&g_color_argb_white->red;
        out[0] = color.red;
        out[1] = color.green;
        out[2] = color.blue;
    }
    return true;
}

/* Each four-byte entry directs one animated parameter to a vertex attribute or constant.
   For a texture transform, kind selects the texture. */
struct s_shader_value_entry
{
    word output : 4;
    word group : 1;
    word mode : 5;
    word kind : 3;
    word unused : 3;
    byte unknown2;
    byte parameter;
};

// Modes 0 through 4 sample a curve. Higher modes build the transform from the animated texture values.
// Each write marks the whole vertex slot for upload.
// @retail 0x17960
void __stdcall shader_load_animated_vertex_values(byte *state, word const *range)
{
    dword initial_range = *range;
    s_packed_shader_range const *range_view = (s_packed_shader_range const *)range;
    if (range_view->count() > 0)
    {
        byte const *definition = *(byte **)(state + 0xc);
        s_shader_value_entry const *entry = (s_shader_value_entry const *)(*(byte **)(definition + 0x58) + (initial_range & 0x1ff) * 4);
        real *outputs[2] = { (real *)(state + 0x1530), (real *)(state + 0x1630) };
        dword *changed[2] = { (dword *)(state + 0x1730), (dword *)(state + 0x1734) };
        for (long i = 0; i < (*range >> 9); ++i)
        {
            definition = *(byte **)(state + 0xc);
            long range_index = ((word const *)*(byte **)(definition + 0x50))[entry->parameter] & 0x1ff;
            long index = ((short const *)*(byte **)(definition + 0x48))[range_index * 2];
            byte const *parameter = *(byte **)(definition + 0x40) + index * 20;
            real *out = outputs[entry->group] + entry->output * 4;
            if (entry->mode < 5)
            {
                s_shader_function_curve const *curve = (s_shader_function_curve const *)(parameter + 12);
                long mode = entry->mode;
                real value = shader_function_evaluate(curve, *(long const *)parameter,
                    *(long const *)(parameter + 4), *(real const *)(parameter + 8));
                if (mode != 4)
                {
                    out[mode] = shader_curve_remap(curve, value);
                }
                else
                {
                    color3f color;
                    if (curve->data && curve->size > 0)
                        unpack_color3f(tag_function_get_packed_color((s_tag_data const *)curve, value), &color);
                    else
                        color = *(color3f const *)&g_color_argb_white->red;
                    out[0] = color.red;
                    out[1] = color.green;
                    out[2] = color.blue;
                }
            }
            else
                shader_texture_transform_get_components(state, entry->kind, out, entry->mode);
            *changed[entry->group] |= 1 << entry->output;
            ++entry;
        }
    }
}

// For a scalar parameter, value_type 0 replaces just the alpha byte, 1 passes the value through
// and 2 rounds it to an integer. A color parameter always preserves the existing alpha.
struct s_texture_stage_parameter
{
    word state;
    byte index;
    byte value_type;
};

s_texture_stage_parameter g_shader_render_state_parameter_table[7] = {
    { 75, 0, 0 }, { 75, 1, 0 }, { 61, 2, 2 }, { 77, 3, 1 },
    { 78, 4, 1 }, { 157, 5, 1 }, { 138, 6, 0 }
};

s_texture_stage_parameter g_shader_texture_stage_parameter_table[11] = {
    { 6, 0, 1 },
    { 30, 1, 0 },
    { 29, 2, 0 },
    { 29, 3, 0 },
    { 22, 4, 1 },
    { 23, 5, 1 },
    { 25, 6, 1 },
    { 24, 7, 1 },
    { 26, 8, 1 },
    { 27, 9, 1 },
    { 0, 0, 0 }
};

dword g_shader_color_channel_mask_table[8] = { 0x00ff0000, 0x0000ff00, 0x000000ff, 0xff000000,
    0x00ffffff, 0x00ff0000, 0x0000ff00, 0x000000ff };

/* An empty remapping range means the pass uses fixed combiner stages. Otherwise
   shader_state_build_combiners records the starting stage of each selected block. */
static inline s_packed_shader_range const *shader_remapping(byte const *state)
{
    return (s_packed_shader_range const *)(*(byte **)(state + 0x24) + 0xf6);
}

// Bits 6 through 9 select the stage within a combiner block. Stage 8 always means the final combiner.
// Bit 10 selects the second of the stage's two constants. Only the masked color channels change.
PRIVATE __forceinline void store_shader_mask(byte *state, word packed, long index, dword mask, dword value)
{
    if ((packed & 0x3c0) != 0x200)
    {
        if (!(packed & 0x400))
        {
            *(dword *)(state + 0x144c + index * 4) = (*(dword *)(state + 0x144c + index * 4) & ~mask) | (value & mask);
            *(dword *)(state + 0x1518) |= 1 << index;
        }
        else
        {
            *(dword *)(state + 0x146c + index * 4) = (*(dword *)(state + 0x146c + index * 4) & ~mask) | (value & mask);
            *(dword *)(state + 0x151c) |= 1 << index;
        }
    }
    else if (!(packed & 0x400))
    {
        *(dword *)(state + 0x14d0) = (*(dword *)(state + 0x14d0) & ~mask) | (value & mask);
        *(dword *)(state + 0x1518) |= 0x100;
    }
    else
    {
        *(dword *)(state + 0x14d4) = (*(dword *)(state + 0x14d4) & ~mask) | (value & mask);
        *(dword *)(state + 0x151c) |= 0x100;
    }
}

/* With fixed stages the descriptor supplies the output index directly. The repeated reads
   match the original's code. */
PRIVATE __forceinline void store_descriptor_mask(byte *state, word const &packed, dword mask, dword value)
{
    if ((packed & 0x3c0) != 0x200)
    {
        if (!(packed & 0x400))
        {
            *(dword *)(state + 0x144c + ((packed >> 6) & 15) * 4) = (*(dword *)(state + 0x144c + ((packed >> 6) & 15) * 4) & ~mask) | (value & mask);
            *(dword *)(state + 0x1518) |= 1 << ((packed >> 6) & 15);
        }
        else
        {
            *(dword *)(state + 0x146c + ((packed >> 6) & 15) * 4) = (*(dword *)(state + 0x146c + ((packed >> 6) & 15) * 4) & ~mask) | (value & mask);
            *(dword *)(state + 0x151c) |= 1 << ((packed >> 6) & 15);
        }
    }
    else if (!(packed & 0x400))
    {
        *(dword *)(state + 0x14d0) = (*(dword *)(state + 0x14d0) & ~mask) | (value & mask);
        *(dword *)(state + 0x1518) |= 0x100;
    }
    else
    {
        *(dword *)(state + 0x14d4) = (*(dword *)(state + 0x14d4) & ~mask) | (value & mask);
        *(dword *)(state + 0x151c) |= 0x100;
    }
}

// Fixed colors fill the selected channels of each pixel constant. For a remapped stage,
// bits 0 through 2 select the block and bits 3 through 5 must match its switch if it has one.
// @retail 0x17170
void shader_load_fixed_pixel_colors(byte *state, word const *range)
{
    dword const *values = *(dword **)(*(byte **)(state + 0xc) + 0x10);
    byte const *entry = *(byte **)(*(byte **)(state + 0x10) + 0x24) + (*range & 0x1ff) * 4;
    word remapping = shader_remapping(state)->packed;
    if (!(remapping & 0xfe00))
    {
        for (long i = 0; i < (*range >> 9); entry += 4, ++i)
        {
            dword mask = g_shader_color_channel_mask_table[entry[2] & 7];
            dword value = values[entry[3]];
            store_descriptor_mask(state, *(word const *)entry, mask, value);
        }
    }
    else
    {
        byte const *mapping = *(byte **)(*(byte **)(state + 0x20) + 0x24) + (remapping & 0x1ff) * 4;
        for (long i = 0; i < (*range >> 9); entry += 4, ++i)
        {
            word packed = *(word const *)entry;
            short const *source = (short const *)(mapping + (packed & 7) * 4);
            if (*source == NONE || ((packed >> 3) & 7) == *(long *)(state + 0x300 + *source * 4))
            {
                dword mask = g_shader_color_channel_mask_table[entry[2] & 7];
                dword value = values[entry[3]];
                if ((packed & 0x3c0) != 0x200)
                {
                    long index = *(signed char *)(state + 0x1520 + (packed & 7)) + ((packed >> 6) & 15);
                    store_shader_mask(state, packed, index, mask, value);
                }
                else
                {
                    store_shader_mask(state, packed, (packed >> 6) & 15, mask, value);
                }
            }
        }
    }
}

dword __cdecl pack_color4f(color4f const *color);

static inline void shader_clamp_color_channel(real &value)
{
    if (0.0f > value)
        value = 0.0f;
    else if (value > 1.0f)
        value = 1.0f;
}

// Each animated channel is clamped to the range 0 to 1 before packing. A switch can exclude
// the resulting color from the current combiner program.
// @retail 0x176a0
void shader_load_animated_pixel_colors(byte *state, s_packed_shader_range const *range)
{
    if (range->count() > 0)
    {
        byte const *entry = *(byte **)(*(byte **)(state + 0xc) + 0x58) + range->index() * 4;
        for (long i = 0; i < (long)range->count(); entry += 4, ++i)
        {
            byte const *definition = *(byte **)(state + 0xc);
            long range_index = ((word const *)*(byte **)(definition + 0x50))[entry[3]] & 0x1ff;
            long index = ((short const *)*(byte **)(definition + 0x48))[range_index * 2];
            byte const *parameter = *(byte **)(definition + 0x40) + index * 20;
            real values[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
            shader_animated_parameter_evaluate((long)state, parameter, entry[2] & 7, (entry[2] >> 3) & 7, values);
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
            word packed = *(word const *)entry;
            long slot = packed & 7;
            short const *source = (short const *)(*(byte **)(*(byte **)(state + 0x20) + 0x24) + (shader_remapping(state)->index() + slot) * 4);
            if (shader_remapping(state)->count() == 0 || *source == NONE || ((packed >> 3) & 7) == *(long *)(state + 0x300 + *source * 4))
            {
                dword mask = g_shader_color_channel_mask_table[entry[2] & 7];
                if ((packed & 0x3c0) != 0x200)
                {
                    long output_index = (packed >> 6) & 15;
                    if (shader_remapping(state)->count() > 0)
                        output_index += *(signed char *)(state + 0x1520 + slot);
                    store_shader_mask(state, packed, output_index, mask, value);
                }
                else
                {
                    store_shader_mask(state, packed, (packed >> 6) & 15, mask, value);
                }
            }
        }
    }
}

/* Cases 12 and 13 clear components 2 and 3 in this order to match the original's code. */
PRIVATE inline void value_pair_clear(real *values, long first)
{
    values[first] = 0.0f;
    values[first + 1] = 0.0f;
}

// Selectors 0 through 3 write one scalar component and 4 copies a three-component vector.
// Selectors 5 through 20 combine texture width and height with zeros and ones.
// Texture index zero gives a size of one by one.
// @retail 0x1b2c0
bool shader_input_get_components(byte const *state, real *out, long index, long component, long texture, long mode)
{
    if (component < 4)
    {
        real value = ((real const *)(state + 0x5c))[index];
        switch (mode)
        {
        case 1: value = 1.0f - value; break;
        case 2:
            value = PIN((real)((cos(value * 6.2831854820251465f) + 1.0f) * 0.5f), 0.0f, 1.0f);
            break;
        case 3:
            value = PIN((real)(0.5f - cos(value * 6.2831854820251465f) * 0.5f), 0.0f, 1.0f);
            break;
        case 4:
            value = PIN((real)((sin(value * 6.2831854820251465f) + 1.0f) * 0.5f), 0.0f, 1.0f);
            break;
        case 5:
            value = PIN((real)(0.5f - sin(value * 6.2831854820251465f) * 0.5f), 0.0f, 1.0f);
            break;
        }
        out[component] = value;
        return true;
    }
    else if (component == 4)
    {
        out[0] = ((color3f const *)(state + 0x108))[index].red;
        out[1] = ((color3f const *)(state + 0x108))[index].green;
        out[2] = ((color3f const *)(state + 0x108))[index].blue;
    }
    else
    {
        real width = 1.0f;
        real height = 1.0f;
        if (texture)
        {
            width = (real)*(long const *)(state + 0x12e8 + texture * 64);
            height = (real)*(long const *)(state + 0x12ec + texture * 64);
        }
        long output_component = component - 5;
        switch (component)
        {
        case 5: out[output_component] = width; break;
        case 6: out[output_component] = width; break;
        case 7: out[output_component] = width; break;
        case 8: out[output_component] = width; break;
        case 9: out[0] = width; out[1] = height; break;
        case 10: out[2] = width; out[3] = height; break;
        case 11: out[0] = out[1] = 0.0f; break;
        case 12: value_pair_clear(out, 2); break;
        case 13: out[0] = width; out[1] = height; value_pair_clear(out, 2); break;
        case 14: {
            out[0] = width;
            out[3] = out[2] = out[1] = 0.0f;
            break;
        }
        case 15: out[1] = height; out[0] = out[3] = out[2] = 0.0f; break;
        case 16: out[0] = width; out[1] = height; out[2] = 1.0f; break;
        case 17: out[0] = out[1] = out[2] = 0.0f; break;
        case 18: {
            out[0] = width;
            out[3] = out[2] = out[1] = 0.0f;
            break;
        }
        case 19: out[1] = height; out[0] = out[3] = out[2] = 0.0f; break;
        case 20: out[0] = out[1] = out[3] = out[2] = 0.0f; break;
        default: __assume(0);
        }
    }
    return true;
}

#include <xtl.h>
dword __cdecl pack_color3f(color3f const *color);

PRIVATE __forceinline long rounded_shader_integer(real value)
{
    long result;
    __asm { fld value }
    __asm { fistp result }
    return result;
}

// A render state can take its alpha and RGB from separate shader inputs.
// @retail 0x1a170
void __stdcall shader_apply_input_render_states(byte *state, s_packed_shader_range const *range)
{
    if (range->count() <= 0) return;
    byte const *entry = *(byte **)(*(byte **)(state + 0x20) + 0x3c) + range->index() * 4;
    for (long i = 0; i < (long)range->count(); entry += 4, ++i)
    {
        s_texture_stage_parameter const *parameter = &g_shader_render_state_parameter_table[entry[0]];
        if (entry[1] == 1)
        {
            real value = ((real *)(state + 0x5c))[entry[3]];
            switch (parameter->value_type)
            {
            case 0:
                {
                    dword alpha = packed_shader_alpha(value);
                    dword old = 0;
                    D3DDevice_GetRenderState((D3DRENDERSTATETYPE)parameter->state, &old);
                    D3DDevice_SetRenderState((D3DRENDERSTATETYPE)parameter->state, alpha ^ ((old ^ alpha) & 0xffffff));
                }
                break;
            case 1: D3DDevice_SetRenderState((D3DRENDERSTATETYPE)parameter->state, *(dword *)&value); break;
            case 2:
                {
                    dword integer_value = rounded_shader_integer(value);
                    D3DDevice_SetRenderState((D3DRENDERSTATETYPE)parameter->state, integer_value);
                }
                break;
            }
        }
        else
        {
            dword color = pack_color3f((color3f *)(state + 0x108) + entry[3]);
            dword old = 0;
            D3DDevice_GetRenderState((D3DRENDERSTATETYPE)parameter->state, &old);
            D3DDevice_SetRenderState((D3DRENDERSTATETYPE)parameter->state, (old & 0xff000000) | (color & 0xffffff));
        }
    }
}

// Animated render states use the first curve in the parameter's range. A color curve replaces
// only the RGB channels, leaving the current opacity in place.
// @retail 0x17b60
void __stdcall shader_apply_animated_render_states(byte *context, s_packed_shader_range const *range)
{
    if (range->count() <= 0) return;
    byte *definition = *(byte **)(context + 0xc);
    byte const *entry = *(byte **)(definition + 0x58) + range->index() * 4;
    for (long i = 0; i < (long)range->count(); ++i)
    {
        definition = *(byte **)(context + 0xc);
        word selection = (*(word **)(definition + 0x50))[entry[3]];
        short index = (*(short **)(definition + 0x48))[(selection & 0x1ff) * 2];
        byte *parameter = *(byte **)(definition + 0x40) + index * 20;
        s_texture_stage_parameter const *setting = &g_shader_render_state_parameter_table[entry[0]];
        if (entry[1] == 1)
        {
            s_shader_function_curve const *curve = (s_shader_function_curve *)(parameter + 12);
            real value = shader_function_evaluate(curve, *(long *)parameter, *(long *)(parameter + 4), *(real *)(parameter + 8));
            byte *data = curve->data;
            if (!(data[1] & 0xf0))
            {
                real low = *(real *)(data + 4), high = *(real *)(data + 8);
                if (0.0f > value) value = 0.0f;
                else if (value > 1.0f) value = 1.0f;
                value = (high - low) * value + low;
            }
            switch (setting->value_type)
            {
            case 0:
                {
                    dword alpha = packed_shader_alpha(value);
                    dword previous;
                    D3DDevice_GetRenderState((D3DRENDERSTATETYPE)setting->state, &previous);
                    D3DDevice_SetRenderState((D3DRENDERSTATETYPE)setting->state, alpha ^ ((previous ^ alpha) & 0xffffff));
                }
                break;
            case 1: D3DDevice_SetRenderState((D3DRENDERSTATETYPE)setting->state, *(dword *)&value); break;
            case 2:
                {
                    dword integer_value = rounded_shader_integer(value);
                    D3DDevice_SetRenderState((D3DRENDERSTATETYPE)setting->state, integer_value);
                }
                break;
            }
        }
        else
        {
            s_shader_function_curve const *curve = (s_shader_function_curve *)(parameter + 12);
            real value = shader_function_evaluate(curve, *(long *)parameter, *(long *)(parameter + 4), *(real *)(parameter + 8));
            dword color = tag_function_get_packed_color((s_tag_data const *)curve, value);
            dword previous;
            D3DDevice_GetRenderState((D3DRENDERSTATETYPE)setting->state, &previous);
            D3DDevice_SetRenderState((D3DRENDERSTATETYPE)setting->state, (previous & 0xff000000) | (color & 0xffffff));
        }
        entry += 4;
    }
}

// Each sampler entry names a texture stage first, then the setting and the input that supplies it.
// @retail 0x1ab50
void __stdcall shader_apply_input_sampler_states(byte *state, s_packed_shader_range const *range)
{
    if (range->count() <= 0)
        return;
    byte *entry = *(byte **)(*(byte **)(state + 0x20) + 0x3c) + range->index() * 4;
    for (long i = 0; i < (long)range->count(); ++i)
    {
        s_texture_stage_parameter const *parameter = &g_shader_texture_stage_parameter_table[entry[1]];
        if (entry[2] == 1)
        {
            real value = ((real *)(state + 0x5c))[entry[3]];
            switch (parameter->value_type)
            {
            case 0:
                {
                    dword alpha = packed_shader_alpha(value);
                    dword old;
                    D3DDevice_GetTextureStageState(entry[0], (D3DTEXTURESTAGESTATETYPE)parameter->state, &old);
                    sampler_state_write(entry[0], (D3DTEXTURESTAGESTATETYPE)parameter->state, alpha ^ ((old ^ alpha) & 0xffffff));
                }
                break;
            case 1:
                sampler_state_write(entry[0], (D3DTEXTURESTAGESTATETYPE)parameter->state, *(dword *)&value);
                break;
            case 2:
                {
                    dword integer_value = rounded_shader_integer(value);
                    sampler_state_write(entry[0], (D3DTEXTURESTAGESTATETYPE)parameter->state, integer_value);
                }
                break;
            }
        }
        else
        {
            dword color = pack_color3f((color3f *)(state + 0x108) + entry[3]);
            dword old;
            D3DDevice_GetTextureStageState(entry[0], (D3DTEXTURESTAGESTATETYPE)parameter->state, &old);
            sampler_state_write(entry[0], (D3DTEXTURESTAGESTATETYPE)parameter->state, (old & 0xff000000) | (color & 0xffffff));
        }
        entry += 4;
    }
}

// The upper three bits select the texture for inputs that use its dimensions. Each write marks
// the destination attribute or constant for upload, even if only one component changes.
// @retail 0x19be0
void __stdcall shader_load_input_vertex_values(byte *state, word const *range)
{
    real *values[2] = { (real *)(state + 0x1530), (real *)(state + 0x1630) };
    dword *masks[2] = { (dword *)(state + 0x1730), (dword *)(state + 0x1734) };
    byte const *entry = *(byte **)(*(byte **)(state + 0x20) + 0x3c) + (*range & 0x1ff) * 4;
    for (long i = 0; i < (*range >> 9); ++i)
    {
        word packed = *(word const *)entry;
        shader_input_get_components(state, values[(packed >> 4) & 1] + (packed & 15) * 4, entry[3],
            (packed >> 5) & 31, packed >> 13, 0);
        packed = *(word const *)entry;
        *masks[(packed >> 4) & 1] |= 1 << (packed & 15);
        entry += 4;
    }
}

// The animation runs after the shader inputs and can override a setting on the same texture stage.
// @retail 0x18560
void __stdcall shader_apply_animated_sampler_states(byte *context, s_packed_shader_range const *range)
{
    if (range->count() <= 0) return;
    byte *definition = *(byte **)(context + 0xc);
    byte *entry = *(byte **)(definition + 0x58) + range->index() * 4;
    for (long i = 0; i < (long)range->count(); ++i)
    {
        definition = *(byte **)(context + 0xc);
        word selection = (*(word **)(definition + 0x50))[entry[3]];
        short index = (*(short **)(definition + 0x48))[(selection & 0x1ff) * 2];
        byte *parameter = *(byte **)(definition + 0x40) + index * 20;
        s_texture_stage_parameter const *setting = &g_shader_texture_stage_parameter_table[entry[1]];
        s_shader_function_curve const *curve = (s_shader_function_curve *)(parameter + 12);
        if (entry[2] == 1)
        {
            real value = shader_function_evaluate(curve, *(long *)parameter, *(long *)(parameter + 4), *(real *)(parameter + 8));
            byte *data = curve->data;
            if (!(data[1] & 0xf0))
            {
                real low = *(real *)(data + 4), high = *(real *)(data + 8);
                if (0.0f > value) value = 0.0f;
                else if (value > 1.0f) value = 1.0f;
                value = (high - low) * value + low;
            }
            switch (setting->value_type)
            {
            case 0:
                {
                    dword alpha = packed_shader_alpha(value);
                    dword previous;
                    D3DDevice_GetTextureStageState(entry[0], (D3DTEXTURESTAGESTATETYPE)setting->state, &previous);
                    sampler_state_write(entry[0], (D3DTEXTURESTAGESTATETYPE)setting->state, alpha ^ ((previous ^ alpha) & 0xffffff));
                }
                break;
            case 1: sampler_state_write(entry[0], (D3DTEXTURESTAGESTATETYPE)setting->state, *(dword *)&value); break;
            case 2:
                {
                    dword integer_value = rounded_shader_integer(value);
                    sampler_state_write(entry[0], (D3DTEXTURESTAGESTATETYPE)setting->state, integer_value);
                }
                break;
            }
        }
        else
        {
            real value = shader_function_evaluate(curve, *(long *)parameter, *(long *)(parameter + 4), *(real *)(parameter + 8));
            dword color = tag_function_get_packed_color((s_tag_data const *)curve, value);
            dword previous;
            D3DDevice_GetTextureStageState(entry[0], (D3DTEXTURESTAGESTATETYPE)setting->state, &previous);
            sampler_state_write(entry[0], (D3DTEXTURESTAGESTATETYPE)setting->state, (previous & 0xff000000) | (color & 0xffffff));
        }
        entry += 4;
    }
}

// Each active combiner stage gets the selected channels of the packed input color.
// Bit 11 maps the signed range [-1, 1] to [0, 1] before clamping.
// @retail 0x19ca0
void shader_load_input_pixel_colors(byte *state, word const *range)
{
    byte const *definition = *(byte **)(state + 0x20);
    byte const *entry = *(byte **)(definition + 0x3c) + (*range & 0x1ff) * 4;
    word remapping = shader_remapping(state)->packed;
    real values[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (!(remapping & 0xfe00))
    {
        for (long i = 0; i < (*range >> 9); ++i)
        {
            long component = entry[2] & 7;
            dword mask = g_shader_color_channel_mask_table[component];
            shader_input_get_components(state, values, entry[3], entry[2] & 7, 0, (entry[2] >> 3) & 7);
            if (*(word const *)entry & 0x800)
            {
                // Both loops use this form to keep the call to pack_color4f as in the original's code.
                long j = 0;
                while (j < 4)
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
            color.red = values[0]; color.green = values[1]; color.blue = values[2]; color.alpha = values[3];
            dword value = pack_color4f(&color);
            store_descriptor_mask(state, *(word const *)entry, mask, value);
            entry += 4;
        }
    }
    else
    {
        byte const *mapping = *(byte **)(definition + 0x24) + (remapping & 0x1ff) * 4;
        for (long i = 0; i < (*range >> 9); ++i)
        {
            word packed = *(word const *)entry;
            long slot = packed & 7;
            short const *source = (short const *)(mapping + slot * 4);
            if (*source != NONE && ((packed >> 3) & 7) != *(long *)(state + 0x300 + *source * 4))
            {
                entry += 4;
                continue;
            }
            long component = entry[2] & 7;
            dword mask = g_shader_color_channel_mask_table[component];
            shader_input_get_components(state, values, entry[3], entry[2] & 7, 0, (entry[2] >> 3) & 7);
            if (*(word const *)entry & 0x800)
            {
                long j = 0;
                while (j < 4)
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
            color.red = values[0]; color.green = values[1]; color.blue = values[2]; color.alpha = values[3];
            dword value = pack_color4f(&color);
            packed = *(word const *)entry;
            if ((packed & 0x3c0) != 0x200)
            {
                store_shader_mask(state, packed, *(signed char *)(state + 0x1520 + (packed & 7)) + ((packed >> 6) & 15), mask, value);
            }
            else
            {
                store_shader_mask(state, packed, (packed >> 6) & 15, mask, value);
            }
            entry += 4;
        }
    }
}

// When the pixel program stays the same, only changed constants go to the graphics device.
// Each mask covers eight regular stages and uses bit 8 for the final combiner, which is sent last.
// @retail 0x18ee0
void __stdcall shader_submit_changed_pixel_constants(byte *state)
{
    bool first_constant = (*(dword *)(state + 0x1518) & 0x100) != 0;
    bool second_constant = (*(dword *)(state + 0x151c) & 0x100) != 0;
    *(dword *)(state + 0x1518) &= ~0x100;
    *(dword *)(state + 0x151c) &= ~0x100;
    while (*(dword *)(state + 0x1518))
    {
        dword remaining = *(dword *)(state + 0x1518);
        long index;
        __asm { bsf ecx, remaining }
        __asm { mov index, ecx }
        *(dword *)(state + 0x1518) &= ~(1 << index);
        D3DDevice_SetRenderState((D3DRENDERSTATETYPE)(index + 10), *(dword *)(state + 0x144c + index * 4));
    }
    while (*(dword *)(state + 0x151c))
    {
        dword remaining = *(dword *)(state + 0x151c);
        long index;
        __asm { bsf ecx, remaining }
        __asm { mov index, ecx }
        *(dword *)(state + 0x151c) &= ~(1 << index);
        D3DDevice_SetRenderState((D3DRENDERSTATETYPE)(index + 18), *(dword *)(state + 0x146c + index * 4));
    }
    if (first_constant)
        D3DDevice_SetRenderState(D3DRS_PSFINALCOMBINERCONSTANT0, *(dword *)(state + 0x14d0));
    if (second_constant)
        D3DDevice_SetRenderState(D3DRS_PSFINALCOMBINERCONSTANT1, *(dword *)(state + 0x14d4));
}

// Here stage selects the material group and group selects the stage within it, as passed by shader_pass_apply.
// The pass has already applied the texture animation in the first range. The last four ranges supply
// render states, sampler states, pixel colors and vertex values.
// @retail 0x17420
void shader_pass_apply_animations(byte *state, long stage, long group, long pass, long variant)
{
    byte const *definition = *(byte **)(state + 0xc);
    if (stage < *(long *)(definition + 0x1c))
    {
        byte const *stage_entry = *(byte **)(definition + 0x20) + stage * 6;
        if ((*(dword const *)stage_entry & (1 << group)) &&
            group < (*(word const *)(stage_entry + 4) >> 9))
        {
            s_packed_shader_range const *group_range =
                (s_packed_shader_range const *)*(byte **)(definition + 0x28) +
                (*(word const *)(stage_entry + 4) & 0x1ff) + group;
            if (pass < (long)group_range->count())
            {
                s_packed_shader_range const *pass_range =
                    (s_packed_shader_range const *)*(byte **)(definition + 0x30) + group_range->index() + pass;
                if (variant < (long)pass_range->count())
                {
                    word const *entry = (word const *)(*(byte **)(definition + 0x38) +
                        (pass_range->index() + variant) * 10);
                    shader_load_animated_pixel_colors(state, (s_packed_shader_range const *)(entry + 3));
                    shader_load_animated_vertex_values(state, entry + 4);
                    shader_apply_animated_render_states(state, (s_packed_shader_range const *)(entry + 1));
                    shader_apply_animated_sampler_states(state, (s_packed_shader_range const *)(entry + 2));
                }
            }
        }
    }
}

real shader_input_get_scalar(long selector);
void shader_external_vector_get(long selector, vector3f *out);
long shader_external_index_get(long mode, dword flags);

// Only stale inputs used by this pass get fresh values. Other inputs stay pending for later passes.
// Each refreshed switch tells shader_pass_apply to rebuild the pixel program.
// @retail 0x1ae70
void shader_inputs_refresh(byte *state)
{
    *(dword *)(state + 0x58) = 0;
    dword scalar_pending[2];
    dword vector_pending[2];
    dword last_pending;
    for (long mask = 0; mask < 2; ++mask)
        scalar_pending[mask] = ((dword *)(state + 0x30))[mask] & ((dword *)(state + 0x44))[mask];
    for (long mask = 0; mask < 2; ++mask)
        vector_pending[mask] = ((dword *)(state + 0x38))[mask] & ((dword *)(state + 0x4c))[mask];
    last_pending = *(dword *)(state + 0x40) & *(dword *)(state + 0x54);
    for (long mask = 0; mask < 2; ++mask)
    {
        dword remaining = scalar_pending[mask];
        while (remaining)
        {
            long bit;
            __asm { bsf ecx, remaining }
            __asm { mov bit, ecx }
            long index = mask * 32 + bit;
            ((real *)(state + 0x5c))[index] = shader_input_get_scalar(index);
            remaining &= ~(1 << bit);
            ((dword *)(state + 0x30))[index >> 5] &= ~(1 << (index & 31));
        }
    }
    for (long mask = 0; mask < 2; ++mask)
    {
        dword remaining = vector_pending[mask];
        while (remaining)
        {
            long bit;
            __asm { bsf ecx, remaining }
            __asm { mov bit, ecx }
            long index = mask * 32 + bit;
            shader_external_vector_get(index, (vector3f *)(state + 0x108 + index * 12));
            remaining &= ~(1 << bit);
            ((dword *)(state + 0x38))[index >> 5] &= ~(1 << (index & 31));
        }
    }
    dword remaining = last_pending;
    while (remaining)
    {
        long bit;
        __asm { bsf ecx, remaining }
        __asm { mov bit, ecx }
        ((long *)(state + 0x300))[bit] = shader_external_index_get(bit, *(dword *)(*(byte **)(state + 0x14) + 2));
        remaining &= ~(1 << bit);
        ((dword *)(state + 0x40))[bit >> 5] &= ~(1 << (bit & 31));
        ((dword *)(state + 0x58))[bit >> 5] |= 1 << (bit & 31);
    }
}
