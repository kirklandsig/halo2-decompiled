/* An object's model ties its visible parts to collision, physics, animation and damage.
   A variant chooses which parts appear together, which objects to attach and which voice to use. */

#ifndef MODEL_TAG_H
#define MODEL_TAG_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "object_drawing_state.h"

enum { k_model_deferred_mask_words = 8 };

struct s_model_region_index_view;
struct s_model_variant_permutation;

/* A node in the model skeleton. Its name identifies it across models. */
struct s_model_node_name_view
{
	long name;
	short parent_node_index;  /* NONE at the root */
	byte unknown06[0x5c - 6];
};
CHECK_SIZE(s_model_node_name_view, 0x5c);
CHECK_OFFSET(s_model_node_name_view, name, 0x0);
CHECK_OFFSET(s_model_node_name_view, parent_node_index, 0x4);

/* The permutations a variant allows for one region and the order for drawing its transparent parts. */
struct s_variant_region_choices
{
	byte unknown00[8];
	long permutation_count;
	s_model_variant_permutation *permutations;
	short transparent_sort_level;  /* 0 to 15 */
	byte unknown12[2];
};
CHECK_SIZE(s_variant_region_choices, 0x14);
CHECK_OFFSET(s_variant_region_choices, permutation_count, 0x8);
CHECK_OFFSET(s_variant_region_choices, permutations, 0xc);
CHECK_OFFSET(s_variant_region_choices, transparent_sort_level, 0x10);

/* The variant attaches the child at the parent marker. A child marker name of zero or NONE uses
   the child's origin. A child tag index of NONE skips the attachment. */
struct s_model_variant_child
{
	long parent_marker_name;
	long child_marker_name;
	byte unknown08[4];
	long child_tag_index;
};
CHECK_SIZE(s_model_variant_child, 0x10);
CHECK_OFFSET(s_model_variant_child, parent_marker_name, 0x0);
CHECK_OFFSET(s_model_variant_child, child_marker_name, 4);
CHECK_OFFSET(s_model_variant_child, child_tag_index, 0xc);

/* Each model region indexes the variant's regions here. NONE leaves the choice of permutation
   to the model and gives the region a transparent sort level of zero. */
struct s_model_variant
{
	long name;
	char region_indices[k_model_region_limit];
	byte unknown14[4];
	s_variant_region_choices *regions;
	long child_count;
	s_model_variant_child *children;
	byte unknown24[0x2c - 0x24];
	long playback_label;  /* zero or NONE keeps the label already chosen for the unit */
	byte unknown30[4];
	long dialogue_tag_index;
};
CHECK_SIZE(s_model_variant, 0x38);
CHECK_OFFSET(s_model_variant, name, 0x0);
CHECK_OFFSET(s_model_variant, region_indices, 0x4);
CHECK_OFFSET(s_model_variant, regions, 0x18);
CHECK_OFFSET(s_model_variant, child_count, 0x1c);
CHECK_OFFSET(s_model_variant, children, 0x20);
CHECK_OFFSET(s_model_variant, playback_label, 0x2c);
CHECK_OFFSET(s_model_variant, dialogue_tag_index, 0x34);

/* Damage and shield effects use the first damage block. s_damage_info in damage.cpp
   types the arrays through the constraints. This view also includes the overcharge materials. */
struct s_model_damage_materials_view
{
	byte unknown00[0x28];
	real maximum_body_vitality;
	byte unknown2c[0x80 - 0x2c];
	long first_person_shield_hit_material;
	byte unknown84[4];
	long shield_hit_material;
	real maximum_shield_vitality;
	byte unknown90[0xbc - 0x90];
	long region_count;
	void *regions;
	byte unknownc4[0xcc - 0xc4];
	short shield_material_index;
	short default_material_index;
	byte unknownd0[0xe0 - 0xd0];
	union
	{
		long joint_count;
		byte joint_count_byte;  /* the simulation reads the low byte and sends the count in 5 bits */
	};
	byte unknowne4[8];
	long first_person_overcharge_material;
	byte unknownf0[4];
	long overcharge_material;
};
CHECK_SIZE(s_model_damage_materials_view, 0xf8);
CHECK_OFFSET(s_model_damage_materials_view, maximum_body_vitality, 0x28);
CHECK_OFFSET(s_model_damage_materials_view, first_person_shield_hit_material, 0x80);
CHECK_OFFSET(s_model_damage_materials_view, shield_hit_material, 0x88);
CHECK_OFFSET(s_model_damage_materials_view, maximum_shield_vitality, 0x8c);
CHECK_OFFSET(s_model_damage_materials_view, region_count, 0xbc);
CHECK_OFFSET(s_model_damage_materials_view, regions, 0xc0);
CHECK_OFFSET(s_model_damage_materials_view, shield_material_index, 0xcc);
CHECK_OFFSET(s_model_damage_materials_view, default_material_index, 0xce);
CHECK_OFFSET(s_model_damage_materials_view, joint_count, 0xe0);
CHECK_OFFSET(s_model_damage_materials_view, joint_count_byte, 0xe0);
CHECK_OFFSET(s_model_damage_materials_view, first_person_overcharge_material, 0xec);
CHECK_OFFSET(s_model_damage_materials_view, overcharge_material, 0xf4);

/* A surface in the model selects a material and the region that takes a hit. */
struct s_model_material
{
	byte unknown00[6];
	short damage_region_index;  /* NONE for no region */
	byte unknown08[8];
	short material_index;
	byte unknown12[2];
};
CHECK_SIZE(s_model_material, 0x14);
CHECK_OFFSET(s_model_material, damage_region_index, 0x6);
CHECK_OFFSET(s_model_material, material_index, 0x10);

/* A marker the AI can aim at. Weapons and the HUD use its lock-on flags. */
struct s_model_target
{
	long marker_name;
	real radius;  /* world units */
	real maximum_angle;  /* radians from the marker forward axis */
	short damage_region_index;  /* NONE for no region */
	byte unknown0e[0x14 - 0xe];
	/* Bit 0 allows a lock. Bits 1 and 4 allow charged shots to track while shielded or always,
	   respectively. Bits 2 and 3 select two HUD marks. */
	dword lock_on_flags;
	byte unknown18[4];
};
CHECK_SIZE(s_model_target, 0x1c);
CHECK_OFFSET(s_model_target, marker_name, 0x0);
CHECK_OFFSET(s_model_target, radius, 0x4);
CHECK_OFFSET(s_model_target, maximum_angle, 0x8);
CHECK_OFFSET(s_model_target, damage_region_index, 0xc);
CHECK_OFFSET(s_model_target, lock_on_flags, 0x14);

/* One choice for a region, with its counterparts in the collision and physics models. */
struct s_model_permutation_mapping
{
	long name;
	byte flags;
	signed char collision_index;
	signed char physics_index;
	byte unknown07;
};
CHECK_SIZE(s_model_permutation_mapping, 0x8);
CHECK_OFFSET(s_model_permutation_mapping, flags, 4);
CHECK_OFFSET(s_model_permutation_mapping, collision_index, 0x5);
CHECK_OFFSET(s_model_permutation_mapping, physics_index, 0x6);

/* A named part of the model and the permutations that can replace it. */
struct s_model_region_mapping
{
	long name;
	signed char collision_index;
	union
	{
		signed char physics_index;
		char physics_region_index;
	};
	byte unknown06[2];
	long permutation_count;
	s_model_permutation_mapping *permutations;
};
CHECK_SIZE(s_model_region_mapping, 0x10);
CHECK_OFFSET(s_model_region_mapping, collision_index, 0x4);
CHECK_OFFSET(s_model_region_mapping, physics_index, 0x5);
CHECK_OFFSET(s_model_region_mapping, physics_region_index, 0x5);
CHECK_OFFSET(s_model_region_mapping, permutation_count, 0x8);
CHECK_OFFSET(s_model_region_mapping, permutations, 0xc);

/* The model tag referenced by an object definition. Optional tag indices can be NONE. */
struct s_model_tag_view
{
	byte unknown00[4];
	long render_model_index;
	byte unknown08[4];
	long collision_model_index;
	byte unknown10[4];
	long animation_graph_index;
	byte unknown18[0x24 - 0x18];
	long physics_model_index;
	real visibility_range;  /* world units, used for object cleanup when positive */
	byte unknown2c[0x50 - 0x2c];
	long variant_count;
	s_model_variant *variants;
	byte unknown58[4];
	s_model_material *materials;
	long damage_info_count;
	s_model_damage_materials_view *damage_info;
	long target_count;
	s_model_target *targets;
	long region_count;
	union
	{
		s_model_region_index_view *regions;  /* same table as region_mappings */
		s_model_region_mapping *region_mappings;
	};
	long node_count;
	s_model_node_name_view *nodes;
	byte unknown80[0x90 - 0x80];
	long dialogue_tag_index;
	byte unknown94[0x9c - 0x94];
	dword camouflage_flags;
	long playback_label;
	/* Nodes left for the later pose update and sections that need them. */
	dword deferred_node_mask[k_model_deferred_mask_words];
	dword deferred_section_mask[k_model_deferred_mask_words];
	byte unknowne4[0xf4 - 0xe4];
	long function_overlay_material;
	long overlay_function_name;
};
CHECK_SIZE(s_model_tag_view, 0xfc);
CHECK_OFFSET(s_model_tag_view, render_model_index, 0x4);
CHECK_OFFSET(s_model_tag_view, collision_model_index, 0xc);
CHECK_OFFSET(s_model_tag_view, animation_graph_index, 0x14);
CHECK_OFFSET(s_model_tag_view, physics_model_index, 0x24);
CHECK_OFFSET(s_model_tag_view, visibility_range, 0x28);
CHECK_OFFSET(s_model_tag_view, variant_count, 0x50);
CHECK_OFFSET(s_model_tag_view, variants, 0x54);
CHECK_OFFSET(s_model_tag_view, materials, 0x5c);
CHECK_OFFSET(s_model_tag_view, damage_info_count, 0x60);
CHECK_OFFSET(s_model_tag_view, damage_info, 0x64);
CHECK_OFFSET(s_model_tag_view, target_count, 0x68);
CHECK_OFFSET(s_model_tag_view, targets, 0x6c);
CHECK_OFFSET(s_model_tag_view, region_count, 0x70);
CHECK_OFFSET(s_model_tag_view, regions, 0x74);
CHECK_OFFSET(s_model_tag_view, region_mappings, 0x74);
CHECK_OFFSET(s_model_tag_view, node_count, 0x78);
CHECK_OFFSET(s_model_tag_view, nodes, 0x7c);
CHECK_OFFSET(s_model_tag_view, dialogue_tag_index, 0x90);
CHECK_OFFSET(s_model_tag_view, camouflage_flags, 0x9c);
CHECK_OFFSET(s_model_tag_view, playback_label, 0xa0);
CHECK_OFFSET(s_model_tag_view, deferred_node_mask, 0xa4);
CHECK_OFFSET(s_model_tag_view, deferred_section_mask, 0xc4);
CHECK_OFFSET(s_model_tag_view, function_overlay_material, 0xf4);
CHECK_OFFSET(s_model_tag_view, overlay_function_name, 0xf8);

#endif
