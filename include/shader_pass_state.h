/* The state of the shader pass being drawn (s_shader_pass_state). It keeps the last material and pass, their animated
   textures and the shader inputs that need updating before the next draw. */

#ifndef SHADER_PASS_STATE_H
#define SHADER_PASS_STATE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include "texture_stage_storage.h"
#include "shader_pass_records.h"

#include <xtl.h>

/* The detail levels come from natural logarithms. They are multiplied by ln 2, where a logarithm to the base 2
   would divide by it. */
#define k_natural_log_of_two 0.6931472f

/* The detail level of a texture that is not bound yet. It is coarser than any real one, so the next use of
   the stage binds the bitmap. */
#define k_shader_texture_unbound_level 3.0f

enum
{
	k_shader_pass_pointer_count = 5,
	k_shader_scalar_count = 43,
	k_shader_vector_count = 42,
	k_shader_switch_count = 8,
	k_shader_texture_count = 64,
	k_shader_texture_value_count = 8,
	k_shader_combiner_part_count = 16,
	k_shader_vertex_slot_count = 16,
	k_shader_vertex_slot_components = 4
};

/* The bit of the final combiner's constants in changed_constants0 and changed_constants1. */
enum { k_shader_final_stage_changed_flag = 0x100 };

struct s_material_shader_data;
struct s_shader_fixed_value_ranges;
struct s_shader_pass_definition;
struct s_shader_pass_entry;
struct s_shader_pass_variant;
struct s_shader_pass_tables;
struct s_shader_stage_group;

enum { k_shader_texture_skips_detail_bias_flag = 1 }; /* s_shader_texture_slot::flags */

/* A texture of a material or of a stage. The material supplies the initial frame. Animation curves
   can change the frame and the transform (see s_shader_curve_reference in geometry_materials.h).
   A lightmap takes its frame from the current lightmap bitmap index. */
struct s_shader_texture_slot
{
	long bitmap_tag; /* NONE skips binding by tag. The engine may already have bound a texture here. */
	byte flags;
	byte unknown05[3];
	long width; /* bitmap dimensions in pixels */
	long height;
	real detail_level; /* 0 to 2, or k_shader_texture_unbound_level */
	union
	{
		real detail_bias;
		long detail_bias_bits;
	};
	union
	{
		real animated_values[k_shader_texture_value_count]; /* indexed by e_shader_texture_value */
		struct
		{
			real frame; /* wraps at the bitmap count */
			real scale_u;
			real scale_v;
			real scale_w;
			real offset_u;
			real offset_v;
			real offset_w;
			real rotation;  /* in turns */
		};
	};
	byte unknown38[0x40 - 0x38];
};

enum { k_shader_texture_slot_reals = sizeof(s_shader_texture_slot) / sizeof(real) };
CHECK_SIZE(s_shader_texture_slot, 0x40);
CHECK_OFFSET(s_shader_texture_slot, bitmap_tag, 0x0);
CHECK_OFFSET(s_shader_texture_slot, flags, 0x4);
CHECK_OFFSET(s_shader_texture_slot, width, 0x8);
CHECK_OFFSET(s_shader_texture_slot, height, 0xc);
CHECK_OFFSET(s_shader_texture_slot, detail_level, 0x10);
CHECK_OFFSET(s_shader_texture_slot, detail_bias, 0x14);
CHECK_OFFSET(s_shader_texture_slot, detail_bias_bits, 0x14);
CHECK_OFFSET(s_shader_texture_slot, animated_values, 0x18);
CHECK_OFFSET(s_shader_texture_slot, frame, 0x18);
CHECK_OFFSET(s_shader_texture_slot, scale_u, 0x1c);
CHECK_OFFSET(s_shader_texture_slot, rotation, 0x34);

/* The state of the shader pass being drawn: its material, pass and variant, the last value read for each
   input, the textures, the pixel program and the vertex values. It occupies
   g_shader_input_state.data. The dirty input masks mark values to read again
   when a pass needs them. The change masks for vertex values and pixel constants mark values
   to send to the device. */
struct s_shader_pass_state
{
	long material_tag;
	long previous_material_tag;  /* before the last pass was chosen */
	long part_material_tag;  /* the part's own material, even when the default material is drawn in its place */
	union
	{
		long pass_pointer_words[k_shader_pass_pointer_count];
		struct
		{
			s_material_shader_data const *material;
			s_shader_pass_tables *tables;
			s_shader_stage_group *stage_group;
			s_shader_pass_entry *pass;
			s_shader_fixed_value_ranges *fixed_values;
		};
	};
	s_shader_pass_definition *pass_definition;
	s_shader_pass_variant *variant;
	real inverse_scale; /* Reciprocal of the pass's screen scale, or 100000 for a nonpositive scale. */
	real scale_bias; /* ln(inverse_scale) times ln 2, added to the texture's detail bias. */
	/* The inputs whose values are out of date, a bit for each */
	dword dirty_scalar_mask[k_shader_input_mask_words];
	dword dirty_vector_mask[k_shader_input_mask_words];
	dword dirty_switch_mask;
	/* The inputs that the variant reads */
	dword scalar_mask[k_shader_input_mask_words];
	dword vector_mask[k_shader_input_mask_words];
	dword switch_mask;
	dword changed_switches; /* Switches refreshed this pass, even if their values stayed the same. */
	real scalars[k_shader_scalar_count];
	color3f vectors[k_shader_vector_count];
	long switches[k_shader_switch_count];
	s_shader_texture_slot textures[k_shader_texture_count];  /* those of the material */
	s_shader_texture_slot slots[k_texture_stage_count];  /* those of the four texture stages */
	dword texture_stage_mask; /* stages to check for bitmap changes */
	D3DPIXELSHADERDEF program;  /* the pixel program */
	bool program_changed;
	byte unknown1515[0x3];
	/* The pixel constants to send again, a bit for each stage and k_shader_final_stage_changed_flag */
	dword changed_constants0;
	dword changed_constants1;
	signed char part_first_stages[k_shader_combiner_part_count];  /* the first stage of each part of the pixel program */
	real attributes[k_shader_vertex_slot_count][k_shader_vertex_slot_components];  /* of a vertex */
	real constants[k_shader_vertex_slot_count][k_shader_vertex_slot_components];  /* vertex constants */
	/* The vertex attributes and vertex constants to send again, a bit for each slot */
	dword changed_attributes;
	dword changed_constants;
	/* The stipple patterns in s_shader_input_state.stipple_patterns start eight bytes into this tail. */
	byte unknown1738[0x888];
};

CHECK_SIZE(s_shader_pass_state, 0x1fc0);
CHECK_OFFSET(s_shader_pass_state, material_tag, 0x0);
CHECK_OFFSET(s_shader_pass_state, previous_material_tag, 0x4);
CHECK_OFFSET(s_shader_pass_state, pass_pointer_words, 0xc);
CHECK_OFFSET(s_shader_pass_state, material, 0xc);
CHECK_OFFSET(s_shader_pass_state, tables, 0x10);
CHECK_OFFSET(s_shader_pass_state, stage_group, 0x14);
CHECK_OFFSET(s_shader_pass_state, pass, 0x18);
CHECK_OFFSET(s_shader_pass_state, fixed_values, 0x1c);
CHECK_OFFSET(s_shader_pass_state, pass_definition, 0x20);
CHECK_OFFSET(s_shader_pass_state, variant, 0x24);
CHECK_OFFSET(s_shader_pass_state, inverse_scale, 0x28);
CHECK_OFFSET(s_shader_pass_state, scale_bias, 0x2c);
CHECK_OFFSET(s_shader_pass_state, dirty_scalar_mask, 0x30);
CHECK_OFFSET(s_shader_pass_state, dirty_vector_mask, 0x38);
CHECK_OFFSET(s_shader_pass_state, dirty_switch_mask, 0x40);
CHECK_OFFSET(s_shader_pass_state, scalar_mask, 0x44);
CHECK_OFFSET(s_shader_pass_state, vector_mask, 0x4c);
CHECK_OFFSET(s_shader_pass_state, switch_mask, 0x54);
CHECK_OFFSET(s_shader_pass_state, changed_switches, 0x58);
CHECK_OFFSET(s_shader_pass_state, scalars, 0x5c);
CHECK_OFFSET(s_shader_pass_state, vectors, 0x108);
CHECK_OFFSET(s_shader_pass_state, switches, 0x300);
CHECK_OFFSET(s_shader_pass_state, texture_stage_mask, 0x1420);
CHECK_OFFSET(s_shader_pass_state, textures, 0x320);
CHECK_OFFSET(s_shader_pass_state, slots, 0x1320);
CHECK_OFFSET(s_shader_pass_state, program, 0x1424);
CHECK_OFFSET(s_shader_pass_state, program_changed, 0x1514);
CHECK_OFFSET(s_shader_pass_state, changed_constants0, 0x1518);
CHECK_OFFSET(s_shader_pass_state, changed_constants1, 0x151c);
CHECK_OFFSET(s_shader_pass_state, part_first_stages, 0x1520);
CHECK_OFFSET(s_shader_pass_state, attributes, 0x1530);
CHECK_OFFSET(s_shader_pass_state, constants, 0x1630);
CHECK_OFFSET(s_shader_pass_state, changed_attributes, 0x1730);
CHECK_OFFSET(s_shader_pass_state, changed_constants, 0x1734);

CHECK_SIZE(D3DPIXELSHADERDEF, 0xf0);
CHECK_OFFSET(D3DPIXELSHADERDEF, PSConstant0, 0x28);
CHECK_OFFSET(D3DPIXELSHADERDEF, PSConstant1, 0x48);
CHECK_OFFSET(D3DPIXELSHADERDEF, PSFinalCombinerConstant0, 0xac);
CHECK_OFFSET(D3DPIXELSHADERDEF, PSFinalCombinerConstant1, 0xb0);

/* A texture of the material and the texture of a stage. The addresses are written out in bytes to match the
   original's code, for which plain indexing is another form. */
#define SHADER_STATE_TEXTURE_SLOT(state, index) ((s_shader_texture_slot *)((byte *)(state) + \
	offsetof(s_shader_pass_state, textures) + \
	(index) * (long)sizeof(s_shader_texture_slot)))
#define SHADER_STATE_SLOT(state, stage) ((s_shader_texture_slot *)((byte *)(state) + \
	offsetof(s_shader_pass_state, slots) + \
	(stage) * (long)sizeof(s_shader_texture_slot)))

/* A field of these two, for code that adds the place of the field before that of the texture */
#define SHADER_STATE_TEXTURE_FIELD(state, index, type, field) (*(type *)((byte *)(state) + \
	offsetof(s_shader_pass_state, textures) + offsetof(s_shader_texture_slot, field) + \
	(index) * (long)sizeof(s_shader_texture_slot)))
#define SHADER_STATE_SLOT_FIELD(state, stage, type, field) (*(type *)((byte *)(state) + \
	offsetof(s_shader_pass_state, slots) + offsetof(s_shader_texture_slot, field) + \
	(stage) * (long)sizeof(s_shader_texture_slot)))

#endif
