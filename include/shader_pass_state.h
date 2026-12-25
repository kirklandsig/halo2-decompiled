#ifndef SHADER_PASS_STATE_H
#define SHADER_PASS_STATE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

#include <xtl.h>

struct s_packed_render_states;
struct s_shader_pass_program_view;

struct s_shader_texture_slot
{
	long bitmap_tag;
	byte flags;
	byte unknown05[3];
	long width;
	long height;
	real detail_level;
	union { real detail_bias; long detail_bias_bits; };
	real frame;
	byte unknown1c[0x40 - 0x1c];
};
CHECK_SIZE(s_shader_texture_slot, 0x40);
CHECK_OFFSET(s_shader_texture_slot, bitmap_tag, 0x0);
CHECK_OFFSET(s_shader_texture_slot, flags, 0x4);
CHECK_OFFSET(s_shader_texture_slot, width, 0x8);
CHECK_OFFSET(s_shader_texture_slot, height, 0xc);
CHECK_OFFSET(s_shader_texture_slot, detail_level, 0x10);
CHECK_OFFSET(s_shader_texture_slot, detail_bias, 0x14);
CHECK_OFFSET(s_shader_texture_slot, detail_bias_bits, 0x14);
CHECK_OFFSET(s_shader_texture_slot, frame, 0x18);

struct s_render_reset_state
{
	long index;
	long previous_index;
	byte unknown08[0x4];
	union
	{
		long fields[5];
		struct
		{
			union
			{
				byte const *parameters;
				byte *parameter_data;
			};
			byte *tables;
			byte *entry;
			byte *pass;
			byte *range;
		};
	};
	union
	{
		s_packed_render_states *states;
		byte *records;
	};
	union { byte *block; s_shader_pass_program_view *variant; };
	real inverse_scale;
	real scale_bias;
	dword dirty_scalar_mask[2];
	dword dirty_vector_mask[2];
	union
	{
		long dirty_switch_mask;
		dword pending_switches;
	};
	dword scalar_mask[2];
	dword vector_mask[2];
	dword switch_mask;
	dword changed_switches;
	real scalars[43];
	color3f vectors[42];
	long switches[8];
	byte unknown320[0x1000];
	s_shader_texture_slot slots[4];
	dword texture_stage_mask;
	D3DPIXELSHADERDEF program;
	union
	{
		bool program_changed;
		byte reload_program;
	};
	byte unknown1515[0x3];
	dword changed_constants0;
	dword changed_constants1;
	signed char remapping[16];
	real values[16][4];
	real constants[16][4];
	dword changed_attributes;
	dword changed_constants;
	byte unknown1738[0x888];
};
CHECK_SIZE(s_render_reset_state, 0x1fc0);
CHECK_OFFSET(s_render_reset_state, index, 0x0);
CHECK_OFFSET(s_render_reset_state, previous_index, 0x4);
CHECK_OFFSET(s_render_reset_state, parameters, 0xc);
CHECK_OFFSET(s_render_reset_state, parameter_data, 0xc);
CHECK_OFFSET(s_render_reset_state, tables, 0x10);
CHECK_OFFSET(s_render_reset_state, entry, 0x14);
CHECK_OFFSET(s_render_reset_state, pass, 0x18);
CHECK_OFFSET(s_render_reset_state, range, 0x1c);
CHECK_OFFSET(s_render_reset_state, states, 0x20);
CHECK_OFFSET(s_render_reset_state, records, 0x20);
CHECK_OFFSET(s_render_reset_state, block, 0x24);
CHECK_OFFSET(s_render_reset_state, variant, 0x24);
CHECK_OFFSET(s_render_reset_state, inverse_scale, 0x28);
CHECK_OFFSET(s_render_reset_state, scale_bias, 0x2c);
CHECK_OFFSET(s_render_reset_state, dirty_scalar_mask, 0x30);
CHECK_OFFSET(s_render_reset_state, dirty_vector_mask, 0x38);
CHECK_OFFSET(s_render_reset_state, dirty_switch_mask, 0x40);
CHECK_OFFSET(s_render_reset_state, pending_switches, 0x40);
CHECK_OFFSET(s_render_reset_state, scalar_mask, 0x44);
CHECK_OFFSET(s_render_reset_state, vector_mask, 0x4c);
CHECK_OFFSET(s_render_reset_state, switch_mask, 0x54);
CHECK_OFFSET(s_render_reset_state, changed_switches, 0x58);
CHECK_OFFSET(s_render_reset_state, scalars, 0x5c);
CHECK_OFFSET(s_render_reset_state, vectors, 0x108);
CHECK_OFFSET(s_render_reset_state, switches, 0x300);
CHECK_OFFSET(s_render_reset_state, texture_stage_mask, 0x1420);
CHECK_OFFSET(s_render_reset_state, slots, 0x1320);
CHECK_OFFSET(s_render_reset_state, program, 0x1424);
CHECK_OFFSET(s_render_reset_state, program_changed, 0x1514);
CHECK_OFFSET(s_render_reset_state, reload_program, 0x1514);
CHECK_OFFSET(s_render_reset_state, changed_constants0, 0x1518);
CHECK_OFFSET(s_render_reset_state, changed_constants1, 0x151c);
CHECK_OFFSET(s_render_reset_state, remapping, 0x1520);
CHECK_OFFSET(s_render_reset_state, values, 0x1530);
CHECK_OFFSET(s_render_reset_state, constants, 0x1630);
CHECK_OFFSET(s_render_reset_state, changed_attributes, 0x1730);
CHECK_OFFSET(s_render_reset_state, changed_constants, 0x1734);

CHECK_OFFSET(s_render_reset_state, fields, 0xc);
CHECK_SIZE(D3DPIXELSHADERDEF, 0xf0);
CHECK_OFFSET(D3DPIXELSHADERDEF, PSConstant0, 0x28);
CHECK_OFFSET(D3DPIXELSHADERDEF, PSConstant1, 0x48);
CHECK_OFFSET(D3DPIXELSHADERDEF, PSFinalCombinerConstant0, 0xac);
CHECK_OFFSET(D3DPIXELSHADERDEF, PSFinalCombinerConstant1, 0xb0);

#endif
