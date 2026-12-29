/* What a material's shader does in each pass of drawing. Begin with s_shader_pass_tables.
   A material chooses a level of detail there, then a pass for the current stage of drawing. The variant of the pass
   selects two things: a set of fixed values among the variants of s_shader_pass_tables, and a program among the
   variants of s_shader_pass_definition, in the tag that the pass names. The program tells the renderer which vertex
   program, textures and pixel operations to use.
   The graphics device runs the pixel operations in up to eight combiner stages and a final one. A switch can select
   a different block of stages without changing the pass. */

#ifndef SHADER_PASS_RECORDS_H
#define SHADER_PASS_RECORDS_H

#include "base_definitions.h"
#include "layout_checks.h"

/* Entries of a vertex shader tag (s_vertex_shader_tag), which has one vertex program for each kind of vertices.
   Parts of the level and of models choose theirs by the vertex_kind of their section (s_geometry_part_summary in
   structure_geometry.h). vertex_shader_get_variant makes the choice. Kinds 0 to 2 use the entry of that number.
   Kind 3 uses the section's lightmapped_program or no_lightmap_program plus 2 or, if the shader has no such entry,
   entry 0. */
enum
{
	_vertex_shader_variant_mesh = 1,  /* placed models and particle models */
	_vertex_shader_variant_quad = 7,  /* particles and _placement_quads */
	_vertex_shader_variant_second_quad = 8,  /* effect beams and _placement_quads_second */
};

/* A packed range gives the first table index in the low nine bits and the count in the top seven. */
#define k_shader_range_first_mask 0x1ff
#define k_shader_range_count_shift 9
#define SHADER_RANGE_FIRST(range) ((range) & k_shader_range_first_mask)
#define SHADER_RANGE_COUNT(range) ((range) >> k_shader_range_count_shift)
enum { k_shader_range_count_mask = 0xfe00 };
/* shader_pass_apply tests the count in the range's high byte, whose low bit still belongs to the first index. */
#define k_shader_range_high_byte 1
#define k_shader_range_count_high_byte_mask 0xfe

/* Bits of s_shader_pass_variant::flags. The variant reads the image of the sky's reflection or the one for
   refraction, which has to be ready before it draws. */
enum
{
	_shader_variant_reads_sky_reflection_bit = 19,
	_shader_variant_reads_refraction_bit = 20,
};

/* A bit of s_shader_combiner_block::flags. The last stage of such a block is the final stage of the program. */
enum { k_combiner_block_has_final_stage = 1 };

/* How s_shader_value_target::destination names the place of a vertex value. The low four bits select a slot, and bit 4
   makes it a constant instead of an attribute. Bits 5 to 9 select components (e_shader_value_component).
   Animated values use bits 10 to 12 for a material texture, counting from 0.
   Shader inputs use bits 13 to 15 for a texture stage, counting from 1. Zero gives a size of 1 by 1. */
#define k_shader_vertex_value_index_mask 15
#define k_shader_vertex_value_constant_bit 4
#define k_shader_vertex_value_component_shift 5
#define k_shader_vertex_value_component_mask 31
#define SHADER_VERTEX_VALUE_INDEX(destination) ((destination) & k_shader_vertex_value_index_mask)
#define SHADER_VERTEX_VALUE_IS_CONSTANT(destination) (((destination) >> k_shader_vertex_value_constant_bit) & 1)
#define SHADER_VERTEX_VALUE_COMPONENT(destination) \
	(((destination) >> k_shader_vertex_value_component_shift) & k_shader_vertex_value_component_mask)
enum { k_shader_vertex_value_texture_shift = 13 };

/* A pixel constant destination selects a stage of the pixel program in bits 6 to 9.
   In a fixed program this is the stage number. In a program built from parts, bits 0 to 2
   select the part and the stage number counts from its start. Bits 3 to 5 give the required
   switch value if the part has a switch. Stage 8 always means the final combiner. */
#define k_shader_pixel_constant_part_mask 7
#define k_shader_pixel_constant_switch_shift 3
#define k_shader_pixel_constant_switch_mask 7
#define k_shader_pixel_constant_stage_shift 6
#define k_shader_pixel_constant_stage_index_mask 15
#define SHADER_PIXEL_CONSTANT_PART(destination) ((destination) & k_shader_pixel_constant_part_mask)
#define SHADER_PIXEL_CONSTANT_SWITCH(destination) \
	(((destination) >> k_shader_pixel_constant_switch_shift) & k_shader_pixel_constant_switch_mask)
#define SHADER_PIXEL_CONSTANT_STAGE(destination) \
	(((destination) >> k_shader_pixel_constant_stage_shift) & k_shader_pixel_constant_stage_index_mask)

enum
{
	k_shader_pixel_constant_stage_mask = 0x3c0,
	k_shader_pixel_constant_final_stage = 0x200,  /* stage 8, the final combiner */
	k_shader_pixel_constant_second_flag = 0x400,  /* the second of the stage's two constants */
	k_shader_pixel_constant_signed_flag = 0x800,  /* the input runs from -1 to 1 */
};

/* Which of the four components of a vertex value a target fills, and with what: one number, a color or a part of a
   texture transform. For a transform, a shader input supplies the size of a texture and a zero offset. */
enum e_shader_value_component
{
	_shader_value_x = 0,
	_shader_value_y,
	_shader_value_z,
	_shader_value_w,
	_shader_value_color,  /* x, y and z */
	_shader_value_scale_u_in_x,
	_shader_value_scale_u_in_y,
	_shader_value_scale_u_in_z,
	_shader_value_scale_u_in_w,
	_shader_value_scale_uv_in_xy,
	_shader_value_scale_uv_in_zw,
	_shader_value_offset_uv_in_xy,
	_shader_value_offset_uv_in_zw,
	_shader_value_scale_and_offset_uv,
	/* A flat texture row has two factors and an offset in w. Fixed values leave z alone.
	   Animated transforms and shader inputs set z to zero. */
	_shader_value_row_u,
	_shader_value_row_v,
	_shader_value_scale_uvw,
	_shader_value_offset_uvw,
	/* For a volume texture each row holds three factors and the offset. */
	_shader_value_volume_row_u,
	_shader_value_volume_row_v,
	_shader_value_volume_row_w,
};

/* Transforms a scalar before storage. Inversion gives 1 - x. Sine and cosine use turns. */
enum e_shader_value_wave
{
	_shader_wave_none = 0,
	_shader_wave_inverted,
	_shader_wave_cosine,
	_shader_wave_inverted_cosine,
	_shader_wave_sine,
	_shader_wave_inverted_sine,
};

/* The kinds of shader inputs. Each kind numbers its inputs separately. */
enum e_shader_input_type
{
	_shader_input_scalar = 1,
	_shader_input_vector = 2,
	_shader_input_switch = 3,
};

/* Textures that a pass takes from the engine instead of the material (s_shader_texture_binding::engine_texture).
   texture_stage_set_engine_source sets all but the lightmap. shader_load_textures marks a usable lightmap for binding.
   Without one it sets the default bitmap tag and leaves the stage unmarked.
   _engine_texture_globals_0c is bitmap0c of s_render_globals_definition. */
enum e_engine_texture
{
	_engine_texture_none = 0,
	_engine_texture_globals_0c = 1,
	_engine_texture_offscreen = 2,             /* reports a size of 1 by 1 */
	_engine_texture_offscreen_with_size = 3,
	_engine_texture_cleared = 4,
	_engine_texture_main_target = 5,
	_engine_texture_depth = 6,
	_engine_texture_object_shadow_map = 8,
	_engine_texture_spherical_light = 9,
	_engine_texture_light = 10,                /* Screen copy, light shader result, light bitmap or default bitmap. */
	_engine_texture_lightmap = 11,
	_engine_texture_light_bitmap = 12,
	_engine_texture_shadow_map = 13,
	_engine_texture_depth_lookup_first = 14,
	_engine_texture_depth_lookup_second = 15,
	_engine_texture_interface_bitmap = 16,
	_engine_texture_fog_sheets = 17,
	_engine_texture_screen_copy = 18,
	_engine_texture_sky_reflection = 19,
	_engine_texture_water_refraction = 20,
	_engine_texture_first_shader = 21,         /* what s_material_shader_template::first_shader drew */
	_engine_texture_second_shader = 22,
	_engine_texture_current_frame = 23,        /* what is drawn so far of the frame being drawn */
	_engine_texture_first_filter = 24,         /* the results of a screen effect's two filters */
	_engine_texture_second_filter = 25,
	_engine_texture_material_bitmap = 26,      /* Fifth bitmap_index_table pair. NONE selects the default material's pair. */
	_engine_texture_crosshair = 27,
};

/* Values of s_shader_texture_binding::texture and flags. */
enum
{
	k_shader_binding_no_texture = 0xff,
	/* Stores linear bitmap dimensions in the material slot after copying it to the stage. */
	k_shader_binding_uses_size_flag = 2,
};

enum
{
	/* Words in a mask of the shader inputs of one type, with a bit for each input. */
	k_shader_input_mask_words = 2,
	/* In s_shader_pass_variant the pixel program starts at byte 6.
	   Its first separately named field, texture_modes, starts at byte 0xde. */
	k_shader_pixel_program_prefix_size = 0xde - 6
};

/* An instruction of a vertex program has 16 bytes. */
enum { k_vertex_instruction_size_shift = 4 };

/* One vertex program in a vertex shader tag. The inputs array lists its vertex attributes in order. */
struct s_vertex_shader_entry
{
	long unknown00;
	dword input_count;
	word *inputs;
	long byte_count; /* Program length in bytes, 16 per instruction. */
	dword *program;
	byte unknown14[8];
};
CHECK_SIZE(s_vertex_shader_entry, 0x1c);
CHECK_OFFSET(s_vertex_shader_entry, byte_count, 0xc);

/* Vertex programs indexed by variant. A valid entry needs one complete instruction. */
struct s_vertex_shader_tag
{
	long unknown00;
	dword entry_count;
	s_vertex_shader_entry *entries;
};
CHECK_SIZE(s_vertex_shader_tag, 0xc);
CHECK_OFFSET(s_vertex_shader_tag, entry_count, 4);
CHECK_OFFSET(s_vertex_shader_tag, entries, 8);

#pragma pack(push, 2)
/* One variant of a shader pass. The words named range select entries of the tables in
   s_shader_pass_definition. */
struct s_shader_pass_variant
{
	word texture_range;
	word render_state_range;
	word sampler_state_range;
	/* The device program runs from pixel_program through pixel_constant_mappings.
	   combiner_part_range selects entries in s_shader_pass_definition::combiner_parts.
	   If the range is empty, the renderer copies the whole program. When building a program
	   from parts it reuses only texture_modes, dot_mapping and input_texture. */
	byte pixel_program[k_shader_pixel_program_prefix_size];
	dword texture_modes;
	dword dot_mapping;
	dword input_texture;
	byte pixel_constant_mappings[3 * sizeof(dword)]; /* PSC0Mapping, PSC1Mapping and PSFinalCombinerConstants. */
	word combiner_part_range;
	byte unknownf8[8];
	long vertex_shader_tag; /* Index of the tag that holds the vertex programs (s_vertex_shader_tag), or NONE. */
	/* The shader inputs that the variant reads, a bit for each */
	dword vector_mask[k_shader_input_mask_words];
	dword scalar_mask[k_shader_input_mask_words];
	dword switch_mask;
	dword flags;
	/* States to restore on a pass definition change, variant change or shader reset. */
	word closing_render_state_range;
	/* What the shader inputs set, as ranges of input_targets. */
	word input_render_state_range;
	word input_sampler_state_range;
	word input_pixel_color_range;
	word input_vertex_value_range;
	byte unknown126[0x132 - 0x126];
};
CHECK_SIZE(s_shader_pass_variant, 0x132);
CHECK_OFFSET(s_shader_pass_variant, texture_modes, 0xde);
CHECK_OFFSET(s_shader_pass_variant, dot_mapping, 0xe2);
CHECK_OFFSET(s_shader_pass_variant, input_texture, 0xe6);
CHECK_OFFSET(s_shader_pass_variant, pixel_constant_mappings, 0xea);
CHECK_OFFSET(s_shader_pass_variant, combiner_part_range, 0xf6);
CHECK_OFFSET(s_shader_pass_variant, vertex_shader_tag, 0x100);
CHECK_OFFSET(s_shader_pass_variant, vector_mask, 0x104);
CHECK_OFFSET(s_shader_pass_variant, scalar_mask, 0x10c);
CHECK_OFFSET(s_shader_pass_variant, switch_mask, 0x114);
CHECK_OFFSET(s_shader_pass_variant, flags, 0x118);
CHECK_OFFSET(s_shader_pass_variant, closing_render_state_range, 0x11c);
CHECK_OFFSET(s_shader_pass_variant, input_vertex_value_range, 0x124);

/* One level of detail of a material, with a range of passes for each stage of drawing (e_render_mode). The renderer
   takes the first group whose threshold the scaled screen size reaches, or the last group if none qualifies.
   Always-best mode takes the first group. Without any group the choice is -1. */
struct s_shader_stage_group
{
	word stage_range; /* In s_shader_pass_tables::stage_ranges, one entry per stage. */
	dword stage_mask; /* One bit per render mode this group supports. */
	real detail_threshold;
};
CHECK_SIZE(s_shader_stage_group, 0xa);
CHECK_OFFSET(s_shader_stage_group, stage_range, 0x0);
CHECK_OFFSET(s_shader_stage_group, stage_mask, 0x2);
CHECK_OFFSET(s_shader_stage_group, detail_threshold, 0x6);

/* One pass of a material in a stage of drawing. The tag supplies the program and the range selects fixed values. */
struct s_shader_pass_entry
{
	byte unknown00[4];
	long pass_tag;
	word variant_range; /* In s_shader_pass_tables::variants. */
};
CHECK_SIZE(s_shader_pass_entry, 0xa);
CHECK_OFFSET(s_shader_pass_entry, pass_tag, 0x4);
CHECK_OFFSET(s_shader_pass_entry, variant_range, 0x8);

#pragma pack(pop)

/* One block of stages that a switch can select for a part of the pixel program. */
struct s_shader_combiner_block
{
	byte unknown00[2];
	byte flags;
	byte unknown03;
	word stage_range; /* In s_shader_pass_definition::combiner_stages. */
};
CHECK_SIZE(s_shader_combiner_block, 0x6);
CHECK_OFFSET(s_shader_combiner_block, flags, 0x2);
CHECK_OFFSET(s_shader_combiner_block, stage_range, 0x4);

/* A pass directs each fixed, scene or animated value to a destination. Vertex values and pixel
   constants use the packed destinations above. A render or sampler state also needs the input
   type to distinguish numbers from colors. */
struct s_shader_value_target
{
	union
	{
		word destination;
		byte texture; /* Material texture slot. */
		struct
		{
			byte render_state; /* Row in g_shader_render_state_parameter_table. */
			byte render_state_type; /* e_shader_input_type, a number or a color. */
		};
		struct
		{
			byte stage; /* Texture stage. */
			byte sampler_state; /* Row in g_shader_texture_stage_parameter_table. */
		};
	};
	union
	{
		/* The channels of a color that the value fills. Bits 0 to 2 select red, green, blue, alpha, RGB, red, green or
		   blue. For a shader input, numbers 5 to 7 do not read the input. They ask for a texture's
		   width, but a pixel constant names no texture stage, so the channel gets 1.
		   Bits 3 to 5 select the wave of a scalar (e_shader_value_wave). */
		byte channels;
		byte sampler_state_type; /* e_shader_input_type, as above. */
	};
	byte source; /* Index in the source table for this kind of value. */
};
CHECK_SIZE(s_shader_value_target, 4);
CHECK_OFFSET(s_shader_value_target, channels, 2);
CHECK_OFFSET(s_shader_value_target, source, 3);

/* The variant selects its fixed bitmaps, colors and vertex values from fixed_value_targets. */
struct s_shader_fixed_value_ranges
{
	word texture_range;
	word pixel_color_range;
	word vertex_value_range;
};
CHECK_SIZE(s_shader_fixed_value_ranges, 6);

/* The material template groups stages by detail level. Each stage has a range of passes,
   each pass a range of variants and each variant a set of fixed values. */
struct s_shader_pass_tables
{
	long group_count;
	s_shader_stage_group *groups;
	long stage_count;
	word *stage_ranges;
	long pass_count;
	s_shader_pass_entry *passes;
	long variant_count;
	s_shader_fixed_value_ranges *variants;
	long fixed_value_target_count;
	s_shader_value_target *fixed_value_targets;
};
CHECK_SIZE(s_shader_pass_tables, 0x28);
CHECK_OFFSET(s_shader_pass_tables, group_count, 0x0);
CHECK_OFFSET(s_shader_pass_tables, groups, 0x4);
CHECK_OFFSET(s_shader_pass_tables, stage_ranges, 0xc);
CHECK_OFFSET(s_shader_pass_tables, passes, 0x14);
CHECK_OFFSET(s_shader_pass_tables, variants, 0x1c);
CHECK_OFFSET(s_shader_pass_tables, fixed_value_targets, 0x24);

/* One part of the pixel program. Its switch value selects a block within block_range. */
struct s_shader_combiner_part
{
	short switch_index; /* NONE always selects the first block. */
	word block_range; /* In s_shader_pass_definition::combiner_blocks. */
};
CHECK_SIZE(s_shader_combiner_part, 4);

/* A stage of a combiner block. In the final stage color_inputs and alpha_inputs are the two input words of
   the final combiner, and the outputs have no use. */
struct s_shader_combiner_stage
{
	dword color_inputs;
	dword color_outputs;
	dword alpha_inputs;
	dword alpha_outputs;
	dword constant0;
	dword constant1;
	byte unknown18[8];
};
CHECK_SIZE(s_shader_combiner_stage, 0x20);
CHECK_OFFSET(s_shader_combiner_stage, constant0, 0x10);

/* The texture that a pass binds to a texture stage. With k_shader_binding_no_texture it looks at
   engine_texture. If that too is empty (_engine_texture_none), it sets the stage's bitmap tag to NONE. */
struct s_shader_texture_binding
{
	byte texture; /* Material texture slot, or k_shader_binding_no_texture. */
	byte engine_texture; /* e_engine_texture */
	byte stage;
	byte flags;
};
CHECK_SIZE(s_shader_texture_binding, 4);

/* A render state of the graphics device, by its number, and its value */
#pragma pack(push, 1)
struct s_shader_render_state
{
	byte state;
	dword value;
};
#pragma pack(pop)
CHECK_SIZE(s_shader_render_state, 5);

/* Texture stage settings. The first four bytes hold four-bit fields. */
struct s_shader_sampler_states
{
	byte filters;     /* Minification filter in the high four bits. */
	byte mip_filters; /* Mip filter above the magnification filter. */
	byte color_flags; /* Color key operation above the alpha kill setting. */
	byte mip_limits;  /* Maximum mip level above maximum anisotropy. */
	byte address_u;
	byte address_v;
	byte address_w;
	byte unknown07;
	dword border_color;
	dword key_color;
	dword color_sign;
	dword lod_bias;
};
CHECK_SIZE(s_shader_sampler_states, 0x18);

/* The pass tag owns the variants and the tables their ranges select from. */
struct s_shader_pass_definition
{
	long variant_count;
	s_shader_pass_variant *variants;
	long texture_binding_count;
	s_shader_texture_binding *texture_bindings;
	long render_state_count;
	s_shader_render_state *render_states;
	long sampler_state_count;
	s_shader_sampler_states *sampler_states;
	long combiner_part_count;
	s_shader_combiner_part *combiner_parts;
	long combiner_block_count;
	s_shader_combiner_block *combiner_blocks;
	long combiner_stage_count;
	s_shader_combiner_stage *combiner_stages;
	long input_target_count;
	s_shader_value_target *input_targets;
};
CHECK_SIZE(s_shader_pass_definition, 0x40);
CHECK_OFFSET(s_shader_pass_definition, texture_bindings, 0xc);
CHECK_OFFSET(s_shader_pass_definition, render_states, 0x14);
CHECK_OFFSET(s_shader_pass_definition, sampler_states, 0x1c);
CHECK_OFFSET(s_shader_pass_definition, combiner_parts, 0x24);
CHECK_OFFSET(s_shader_pass_definition, combiner_blocks, 0x2c);
CHECK_OFFSET(s_shader_pass_definition, combiner_stages, 0x34);
CHECK_OFFSET(s_shader_pass_definition, input_targets, 0x3c);

/* The tag that s_shader_pass_entry::pass_tag names */
struct s_shader_pass_tag
{
	byte unknown00[0x20];
	s_shader_pass_definition *definition;
};
CHECK_OFFSET(s_shader_pass_tag, definition, 0x20);

/* The record of one draw in the render queue. This is s_sort_record (render_queue.h) up to pass, for files that draw
   from such a record without that header. Cloth and the ring around a hill read material_variant from it.
   The queue sorts by the other fields. Most stages compare pass, key, group and vertex_shader_variant. Light transfer
   compares group and subkey first, then pass, key, geometry_key and index. */
struct s_sorted_draw_record_view
{
	/* The source in the draw queue and the low word of the material's tag index. Transparent layers leave both unset. */
	word index;
	word key;
	byte material_variant; /* Variant of the shader pass. */
	byte group; /* Kind of geometry, one of the _sort_group_ values in render_queue.h. */
	word subkey; /* The system index for particles, k_no_sort_subkey for most others. Visible parts leave it unset. */
	word vertex_shader_variant;
	word unknown0a;
	/* The model and section of a visible part or the handle of a batch of placements. Particles, beams and queued
	   surfaces have NONE. A visible part of vertex kind 0 leaves it unset. */
	dword geometry_key;
	/* A visible part gives the address of the variant it selected. A queued surface always gives the first variant of the
	   pass, even if it selected another. Particles, beams and placements select the first. */
	s_shader_pass_variant const *pass;
};
CHECK_SIZE(s_sorted_draw_record_view, 0x14);
CHECK_OFFSET(s_sorted_draw_record_view, material_variant, 4);
CHECK_OFFSET(s_sorted_draw_record_view, vertex_shader_variant, 8);
CHECK_OFFSET(s_sorted_draw_record_view, geometry_key, 0xc);
CHECK_OFFSET(s_sorted_draw_record_view, pass, 0x10);

#endif
