#ifndef SHADER_PASS_RECORDS_H
#define SHADER_PASS_RECORDS_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_shader_entry
{
	long field_00;
	dword input_count;
	word *inputs;
	long byte_count;
	dword *program;
	byte field_14[8];
};

/* The entries of a vertex shader, one for each way that vertices can reach it. Those between are for the parts of the
   level and of models (vertex_shader_get_variant). */
enum
{
	_vertex_shader_variant_mesh = 1,  /* placed models and particle models */
	_vertex_shader_variant_quad = 7,  /* particles and placed quads */
	_vertex_shader_variant_second_quad = 8,  /* effect beams, and placed quads that stand in another way */
};

struct s_shader_tag
{
	long field_00;
	dword entry_count;
	s_shader_entry *entries;
};
CHECK_SIZE(s_shader_entry, 0x1c);
CHECK_OFFSET(s_shader_entry, byte_count, 0xc);
CHECK_SIZE(s_shader_tag, 0xc);
CHECK_OFFSET(s_shader_tag, entry_count, 4);
CHECK_OFFSET(s_shader_tag, entries, 8);

/* A range in a table, packed in a word: the place of its first entry in the low nine bits, the number of
   entries in the seven above them. */
#define SHADER_RANGE_FIRST(range) ((range) & 0x1ff)
#define SHADER_RANGE_COUNT(range) ((range) >> 9)
enum { k_shader_range_count_mask = 0xfe00 };

#pragma pack(push, 2)
/* The textures that must be drawn before a variant can use them, as bits of its flags */
enum
{
	_shader_variant_reads_sky_reflection_bit = 19,
	_shader_variant_reads_refraction_bit = 20,
};

/* One variant of a shader pass. The words named range select entries of the tables in
   s_shader_pass_definition. */
struct s_shader_pass_program_view
{
    word texture_range;
    word render_state_range;
    word sampler_state_range;
    /* The pixel program, a D3DPIXELSHADERDEF. A program without combiner_range is copied whole. Otherwise
       shader_state_build_combiners takes only the three fields after pixel_program from it. */
    byte pixel_program[0xde - 6];
    dword texture_modes;
    dword dot_mapping;
    dword input_texture;
    byte unknownea[0xf6 - 0xea];
    word combiner_range;
    byte unknownf8[8];
    long program;
    /* The shader inputs that the variant reads, a bit for each */
    dword vector_mask[2];
    dword scalar_mask[2];
    dword switch_mask;
    dword flags;
    /* The render states to put back when another pass follows */
    word closing_render_state_range;
    word input_render_state_range;
    word input_sampler_state_range;
    word input_pixel_color_range;
    word input_vertex_value_range;
    byte unknown126[0x132 - 0x126];
};
CHECK_SIZE(s_shader_pass_program_view, 0x132);
CHECK_OFFSET(s_shader_pass_program_view, texture_modes, 0xde);
CHECK_OFFSET(s_shader_pass_program_view, dot_mapping, 0xe2);
CHECK_OFFSET(s_shader_pass_program_view, input_texture, 0xe6);
CHECK_OFFSET(s_shader_pass_program_view, combiner_range, 0xf6);
CHECK_OFFSET(s_shader_pass_program_view, program, 0x100);
CHECK_OFFSET(s_shader_pass_program_view, vector_mask, 0x104);
CHECK_OFFSET(s_shader_pass_program_view, scalar_mask, 0x10c);
CHECK_OFFSET(s_shader_pass_program_view, switch_mask, 0x114);
CHECK_OFFSET(s_shader_pass_program_view, flags, 0x118);
CHECK_OFFSET(s_shader_pass_program_view, closing_render_state_range, 0x11c);
CHECK_OFFSET(s_shader_pass_program_view, input_vertex_value_range, 0x124);

struct s_shader_stage_group
{
    word stage_range;
    dword stage_mask;
    real detail_threshold;
};
CHECK_SIZE(s_shader_stage_group, 0xa);
CHECK_OFFSET(s_shader_stage_group, stage_range, 0x0);
CHECK_OFFSET(s_shader_stage_group, stage_mask, 0x2);
CHECK_OFFSET(s_shader_stage_group, detail_threshold, 0x6);

struct s_shader_pass_entry
{
    byte unknown00[4];
    long pass_tag;
    word variant_range;
};
CHECK_SIZE(s_shader_pass_entry, 0xa);
CHECK_OFFSET(s_shader_pass_entry, pass_tag, 0x4);
CHECK_OFFSET(s_shader_pass_entry, variant_range, 0x8);

#pragma pack(pop)

/* The last stage of the block is the final stage of the program. */
enum { k_combiner_block_has_final_stage = 1 };

/* A row of combiner stages, one of the blocks from which shader_state_build_combiners puts a pixel program
   together */
struct s_shader_combiner_block
{
    byte unknown00[2];
    byte flags;
    byte unknown03;
    word stage_range;
};
CHECK_SIZE(s_shader_combiner_block, 0x6);
CHECK_OFFSET(s_shader_combiner_block, flags, 0x2);
CHECK_OFFSET(s_shader_combiner_block, stage_range, 0x4);

/* The packed place of a vertex value: which of the 16 values of four numbers, bit 4 for a vertex constant
   instead of a vertex attribute, the components (e_shader_value_component) and, for the components that come
   from a texture, the texture stage counted from 1. */
#define SHADER_VERTEX_VALUE_INDEX(destination) ((destination) & 15)
#define SHADER_VERTEX_VALUE_COMPONENT(destination) (((destination) >> 5) & 31)
enum { k_shader_vertex_value_texture_shift = 13 };

/* The packed place of a pixel constant: bits 0 to 2 are the part of the program, bits 3 to 5 the value that
   the part's switch must have, bits 6 to 9 the stage within the part. */
#define SHADER_PIXEL_CONSTANT_PART(destination) ((destination) & 7)
#define SHADER_PIXEL_CONSTANT_SWITCH(destination) (((destination) >> 3) & 7)
#define SHADER_PIXEL_CONSTANT_STAGE(destination) (((destination) >> 6) & 15)

enum
{
    k_shader_pixel_constant_stage_mask = 0x3c0,
    k_shader_pixel_constant_final_stage = 0x200,  /* stage 8, the final combiner */
    k_shader_pixel_constant_second_flag = 0x400,  /* the second of the stage's two constants */
    k_shader_pixel_constant_signed_flag = 0x800,  /* the input runs from -1 to 1 */
};

/* The components that a value fills. Those from 5 on come from a texture's transform (its scale, offset and
   rotation) or, for a shader input, from its size with an offset of 0. */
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
    /* The rows that give u and v of a flat texture: two factors, 0 and the offset */
    _shader_value_row_u,
    _shader_value_row_v,
    _shader_value_scale_uvw,
    _shader_value_offset_uvw,
    /* The rows that give u, v and w of a volume texture: three factors and the offset */
    _shader_value_volume_row_u,
    _shader_value_volume_row_v,
    _shader_value_volume_row_w,
};

/* What is done to a number from 0 to 1 before it is stored: one of the waves runs over a whole turn. */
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

/* Where a value of a material goes when a pass is set up. The first two bytes name the place:
   - for a vertex value or a pixel constant they are packed, as the constants below say;
   - for a bitmap, texture is a texture of the material;
   - for a render state or a sampler state they hold its row in the tables of
     src/shader_pass_parameters.cpp, and whether the value is a number or a color.
   source is the place of the value in the table that it comes from. */
struct s_shader_value_target
{
    union
    {
        word destination;
        byte texture;
        struct { byte render_state, render_state_type; };
        struct { byte stage, sampler_state; };
    };
    union
    {
        byte channels;  /* the channels of a pixel constant in bits 0 to 2, e_shader_value_wave in 3 to 5 */
        byte sampler_state_type;
    };
    byte source;
};
CHECK_SIZE(s_shader_value_target, 4);
CHECK_OFFSET(s_shader_value_target, channels, 2);
CHECK_OFFSET(s_shader_value_target, source, 3);

/* The ranges of a variant in fixed_value_targets: the bitmaps, colors and vertex values of the material that
   do not change. */
struct s_shader_fixed_value_ranges
{
    word texture_range;
    word pixel_color_range;
    word vertex_value_range;
};
CHECK_SIZE(s_shader_fixed_value_ranges, 6);

/* The passes of a shader. Each group has a range of stages (the render modes), each stage a range of passes
   and each pass a range of variants. */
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

/* A part of a pixel program: the block that the shader switch picks, or the first one with a switch of NONE */
struct s_shader_combiner_part
{
    short switch_index;
    word block_range;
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

/* The textures that the engine supplies to a shader. texture_stage_set_engine_source binds them all but the
   lightmap, which shader_load_textures binds itself. The numbered globals are bitmaps of
   s_render_globals_definition. */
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
    _engine_texture_globals_04 = 9,
    _engine_texture_light = 10,                /* the light's own shader, its bitmap or the screen copy */
    _engine_texture_lightmap = 11,
    _engine_texture_light_bitmap = 12,
    _engine_texture_shadow_map = 13,
    _engine_texture_globals_14_first = 14,
    _engine_texture_globals_14_second = 15,
    _engine_texture_interface_bitmap = 16,
    _engine_texture_fog_sheets = 17,
    _engine_texture_screen_copy = 18,
    _engine_texture_sky_reflection = 19,
    _engine_texture_water_refraction = 20,
    _engine_texture_first_shader = 21,         /* what s_material_shader_template::first_shader drew */
    _engine_texture_second_shader = 22,
    _engine_texture_previous_frame = 23,
    _engine_texture_first_filter = 24,         /* the results of a screen effect's two filters */
    _engine_texture_second_filter = 25,
    _engine_texture_material_bitmap = 26,      /* the bitmap of the fifth pair in bitmap_index_table */
    _engine_texture_crosshair = 27,
};

/* What a texture stage of a pass shows: a texture of the material or, with k_shader_binding_no_texture, one
   that the engine supplies (e_engine_texture) */
struct s_shader_texture_binding
{
    byte texture;
    byte engine_texture;
    byte stage;
    byte flags;
};
CHECK_SIZE(s_shader_texture_binding, 4);
enum
{
    k_shader_binding_no_texture = 0xff,
    /* The shader reads the size of the bitmap, which is stored for linear bitmaps */
    k_shader_binding_uses_size_flag = 2,
};

/* A render state of the graphics device, by its number, and its value */
#pragma pack(push, 1)
struct s_shader_render_state
{
    byte state;
    dword value;
};
#pragma pack(pop)
CHECK_SIZE(s_shader_render_state, 5);

/* The settings of a texture stage. The filters and the small numbers have four bits each. */
struct s_shader_sampler_states
{
    byte filters;
    byte mip_filters;
    byte color_flags;
    byte mip_limits;
    byte address_u, address_v, address_w, unknown07;
    dword border_color;
    dword key_color;
    dword color_sign;
    dword lod_bias;
};
CHECK_SIZE(s_shader_sampler_states, 0x18);

/* A pass of a shader: its variants and the tables that their ranges select from */
struct s_shader_pass_definition
{
    long variant_count;
    s_shader_pass_program_view *variants;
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

struct s_sorted_draw_record_view
{
    byte unknown00[4];
    byte variant;
    byte unknown05[3];
    word format;
    byte unknown0a[6];
    s_shader_pass_program_view const *pass;
};

CHECK_SIZE(s_sorted_draw_record_view, 0x14);
CHECK_OFFSET(s_sorted_draw_record_view, variant, 4);
CHECK_OFFSET(s_sorted_draw_record_view, format, 8);
CHECK_OFFSET(s_sorted_draw_record_view, pass, 0x10);

#endif
