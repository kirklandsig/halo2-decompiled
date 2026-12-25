#ifndef RENDER_MODEL_TAG_H
#define RENDER_MODEL_TAG_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include "geometry_cache.h"

/* A node of a render model: its place in the tree of nodes and its default pose. */
struct s_render_model_node
{
	long name;
	short parent_node_index;
	short first_child_node_index;
	short next_sibling_node_index;
	short unknown0a;
	point3f default_translation;
	quaternionf default_rotation;
	transform4x3f inverse;
	byte unknown5c[4];
};
CHECK_SIZE(s_render_model_node, 0x60);
CHECK_OFFSET(s_render_model_node, name, 0);
CHECK_OFFSET(s_render_model_node, parent_node_index, 4);
CHECK_OFFSET(s_render_model_node, first_child_node_index, 6);
CHECK_OFFSET(s_render_model_node, next_sibling_node_index, 8);
CHECK_OFFSET(s_render_model_node, default_translation, 0xc);
CHECK_OFFSET(s_render_model_node, default_rotation, 0x18);
CHECK_OFFSET(s_render_model_node, inverse, 0x28);

struct s_light_transfer_level;
struct s_coefficient_layout;

struct s_light_transfer_definition
{
	byte unknown00[0x14];
	long count;
	s_light_transfer_level *groups;
	byte unknown1c[0x14];
	byte *data;
	s_geometry_block_info block;
};
CHECK_SIZE(s_light_transfer_definition, 0x58);
CHECK_OFFSET(s_light_transfer_definition, count, 0x14);
CHECK_OFFSET(s_light_transfer_definition, groups, 0x18);
CHECK_OFFSET(s_light_transfer_definition, data, 0x30);
CHECK_OFFSET(s_light_transfer_definition, block, 0x34);

struct s_material_shader_reference;

struct s_render_model_section_request
{
	byte unknown00[0x38];
	s_geometry_block_info block;
};
CHECK_OFFSET(s_render_model_section_request, block, 0x38);
CHECK_SIZE(s_render_model_section_request, 0x5c);

struct s_render_model_tag_view
{
	byte unknown00[8];
	long checksum;
	byte unknown0c[0x10];
	long region_count;
	byte unknown20[4];
	long section_count;
	s_render_model_section_request *sections;
	byte unknown2c[0x44 - 0x2c];
	long node_compatibility_key;
	union { long node_count; dword unsigned_node_count; };
	s_render_model_node *nodes;
	byte unknown50[0x60 - 0x50];
	long material_count;
	s_material_shader_reference *materials;
	byte unknown68[8];
	real body_visibility_threshold;
	long light_transfer_count;
	union { s_light_transfer_definition *light_transfer; s_coefficient_layout *coefficients; };
};
CHECK_SIZE(s_render_model_tag_view, 0x7c);
CHECK_OFFSET(s_render_model_tag_view, checksum, 8);
CHECK_OFFSET(s_render_model_tag_view, region_count, 0x1c);
CHECK_OFFSET(s_render_model_tag_view, section_count, 0x24);
CHECK_OFFSET(s_render_model_tag_view, sections, 0x28);
CHECK_OFFSET(s_render_model_tag_view, node_compatibility_key, 0x44);
CHECK_OFFSET(s_render_model_tag_view, material_count, 0x60);
CHECK_OFFSET(s_render_model_tag_view, materials, 0x64);
CHECK_OFFSET(s_render_model_tag_view, body_visibility_threshold, 0x70);
CHECK_OFFSET(s_render_model_tag_view, node_count, 0x48);
CHECK_OFFSET(s_render_model_tag_view, unsigned_node_count, 0x48);
CHECK_OFFSET(s_render_model_tag_view, nodes, 0x4c);
CHECK_OFFSET(s_render_model_tag_view, light_transfer_count, 0x74);
CHECK_OFFSET(s_render_model_tag_view, light_transfer, 0x78);
CHECK_OFFSET(s_render_model_tag_view, coefficients, 0x78);

#endif
