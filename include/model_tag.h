#ifndef MODEL_TAG_H
#define MODEL_TAG_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_model_region_index_view;
struct s_model_variant_permutation;

struct s_model_node_name_view
{
	long name;
	short parent_node_index;
	byte unknown06[0x5c - 6];
};
CHECK_SIZE(s_model_node_name_view, 0x5c);
CHECK_OFFSET(s_model_node_name_view, name, 0x0);
CHECK_OFFSET(s_model_node_name_view, parent_node_index, 0x4);

struct s_variant_region_choices
{
	byte unknown00[8];
	long permutation_count;
	s_model_variant_permutation *permutations;
	short region_value;
	byte unknown12[2];
};
CHECK_SIZE(s_variant_region_choices, 0x14);
CHECK_OFFSET(s_variant_region_choices, permutation_count, 0x8);
CHECK_OFFSET(s_variant_region_choices, permutations, 0xc);
CHECK_OFFSET(s_variant_region_choices, region_value, 0x10);

/* Each model region maps to one entry in the variant or to NONE. */
struct s_model_variant
{
	byte unknown00[4];
	char region_indices[16];
	byte unknown14[4];
	s_variant_region_choices *regions;
	byte unknown1c[0x38 - 0x1c];
};
CHECK_SIZE(s_model_variant, 0x38);
CHECK_OFFSET(s_model_variant, region_indices, 0x4);
CHECK_OFFSET(s_model_variant, regions, 0x18);

/* The shield materials in the first entry of the model damage block. */
struct s_model_damage_materials_view
{
	byte unknown00[0x80];
	long first_person_shield_hit_material;
	byte unknown84[4];
	long shield_hit_material;
	byte unknown8c[0xec - 0x8c];
	long first_person_overcharge_material;
	byte unknownf0[4];
	long overcharge_material;
};
CHECK_SIZE(s_model_damage_materials_view, 0xf8);
CHECK_OFFSET(s_model_damage_materials_view, first_person_shield_hit_material, 0x80);
CHECK_OFFSET(s_model_damage_materials_view, shield_hit_material, 0x88);
CHECK_OFFSET(s_model_damage_materials_view, first_person_overcharge_material, 0xec);
CHECK_OFFSET(s_model_damage_materials_view, overcharge_material, 0xf4);

struct s_model_tag_view
{
	byte unknown00[4];
	long render_model_index;
	byte unknown08[0x54 - 8];
	s_model_variant *variants;
	byte unknown58[8];
	long damage_info_count;
	s_model_damage_materials_view *damage_info;
	byte unknown68[8];
	long region_count;
	s_model_region_index_view *regions;
	long node_count;
	s_model_node_name_view *nodes;
	byte unknown80[0x9c - 0x80];
	dword camouflage_flags;
	byte unknowna0[4];
	dword deferred_node_mask[8];
	dword deferred_section_mask[8];
	byte unknowne4[0xf4 - 0xe4];
	long function_overlay_material;
	long overlay_function_name;
};
CHECK_SIZE(s_model_tag_view, 0xfc);
CHECK_OFFSET(s_model_tag_view, render_model_index, 0x4);
CHECK_OFFSET(s_model_tag_view, variants, 0x54);
CHECK_OFFSET(s_model_tag_view, damage_info_count, 0x60);
CHECK_OFFSET(s_model_tag_view, damage_info, 0x64);
CHECK_OFFSET(s_model_tag_view, region_count, 0x70);
CHECK_OFFSET(s_model_tag_view, regions, 0x74);
CHECK_OFFSET(s_model_tag_view, node_count, 0x78);
CHECK_OFFSET(s_model_tag_view, nodes, 0x7c);
CHECK_OFFSET(s_model_tag_view, camouflage_flags, 0x9c);
CHECK_OFFSET(s_model_tag_view, deferred_node_mask, 0xa4);
CHECK_OFFSET(s_model_tag_view, deferred_section_mask, 0xc4);
CHECK_OFFSET(s_model_tag_view, function_overlay_material, 0xf4);
CHECK_OFFSET(s_model_tag_view, overlay_function_name, 0xf8);

#endif
