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

/* The low nine bits of a range give the first index, the upper seven its count. */
#pragma pack(push, 2)
struct s_shader_pass_program_view
{
    byte unknown00[0xde];
    dword texture_modes;
    dword dot_mapping;
    dword input_texture;
    byte unknownea[0xf6 - 0xea];
    word combiner_range;
    byte unknownf8[8];
    long program;
    byte unknown104[0x14];
    dword flags;
    byte unknown11c[0x132 - 0x11c];
};
CHECK_SIZE(s_shader_pass_program_view, 0x132);
CHECK_OFFSET(s_shader_pass_program_view, texture_modes, 0xde);
CHECK_OFFSET(s_shader_pass_program_view, dot_mapping, 0xe2);
CHECK_OFFSET(s_shader_pass_program_view, input_texture, 0xe6);
CHECK_OFFSET(s_shader_pass_program_view, combiner_range, 0xf6);
CHECK_OFFSET(s_shader_pass_program_view, program, 0x100);
CHECK_OFFSET(s_shader_pass_program_view, flags, 0x118);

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

struct s_shader_pass_tables
{
    long group_count;
    s_shader_stage_group *groups;
    byte unknown08[4];
    word *stage_ranges;
    byte unknown10[4];
    s_shader_pass_entry *passes;
};
CHECK_SIZE(s_shader_pass_tables, 0x18);
CHECK_OFFSET(s_shader_pass_tables, group_count, 0x0);
CHECK_OFFSET(s_shader_pass_tables, groups, 0x4);
CHECK_OFFSET(s_shader_pass_tables, stage_ranges, 0xc);
CHECK_OFFSET(s_shader_pass_tables, passes, 0x14);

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
