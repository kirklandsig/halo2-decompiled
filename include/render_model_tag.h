#ifndef RENDER_MODEL_TAG_H
#define RENDER_MODEL_TAG_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include "geometry_cache.h"

#define k_model_tag_index_mask 0xffff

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

/* The regions of a render model, as the head or the arms of a character. Of the permutations of each region one is
   shown, and it has a section for each detail level. */
enum
{
	k_render_model_level_count = 6,
	k_no_render_model_section = 0xff,  /* where a region shows nothing */
};

struct s_render_model_permutation_sections
{
	long name;
	short section_indices[k_render_model_level_count];
};
CHECK_SIZE(s_render_model_permutation_sections, 0x10);

struct s_render_model_region_sections
{
	byte unknown00[8];
	long permutation_count;
	s_render_model_permutation_sections *permutations;
};
CHECK_SIZE(s_render_model_region_sections, 0x10);

struct s_model_section_record;
struct s_material_shader_reference;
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

/* The nodes that one matrix is blended from, up to four; k_no_blend_node ends the list. The fourth gets the weight that
   the others leave. */
enum
{
	k_blend_node_count = 4,
	k_no_blend_node = 0xff,
};

struct s_render_model_node_blend
{
	byte nodes[k_blend_node_count];
	real weights[k_blend_node_count - 1];
};
CHECK_SIZE(s_render_model_node_blend, 0x10);

/* The blended matrices that a detail level needs */
struct s_model_blend_list
{
	byte unknown00[4];
	long blend_count;
	s_render_model_node_blend *blends;
};
CHECK_SIZE(s_model_blend_list, 0xc);

/* A marker, a named place on a model, relative to its node. A region_index of NONE means no region. */
struct s_render_model_marker
{
	char region_index;
	char permutation_index;
	byte node_index;
	byte unknown03;
	point3f translation;
	quaternionf rotation;
	real scale;
};
CHECK_SIZE(s_render_model_marker, 0x24);

struct s_render_model_marker_group
{
	long name;
	long marker_count;
	s_render_model_marker *markers;
};
CHECK_SIZE(s_render_model_marker_group, 0xc);

struct s_structure_leaf;
struct s_structure_triangle_reference;

/* The triangles of a section that follow one of its nodes, for finding the one that a collision hit: for each leaf of
   the node's collision bsp a run of triangle references. Without the same number of leaves the two do not belong
   together. */
struct s_render_model_node_triangles
{
	long leaf_count;
	s_structure_leaf *leaves;
	long triangle_count;
	s_structure_triangle_reference *triangle_references;
};
CHECK_SIZE(s_render_model_node_triangles, 0x10);

struct s_render_model_section_triangles
{
	long node_count;
	s_render_model_node_triangles *nodes;
};
CHECK_SIZE(s_render_model_section_triangles, 8);

/* The model's sections pick their matrices for each region from the first ones, one node for each. */
enum { k_render_model_has_region_nodes_flag = 4 };

struct s_render_model_tag_view
{
	byte unknown00[4];
	byte flags;
	byte unknown05[3];
	long checksum;
	byte unknown0c[8];
	long vertex_bounds_count;
	real *vertex_bounds;  /* pairs of lowest and highest values */
	long region_count;
	s_render_model_region_sections *regions;
	long section_count;
	s_model_section_record *sections;
	byte unknown2c[0x38 - 0x2c];
	s_model_blend_list *blend_groups;
	char level_blend_groups[k_render_model_level_count];  /* the group of each detail level */
	byte unknown42[2];
	long node_compatibility_key;
	union { long node_count; dword unsigned_node_count; };
	s_render_model_node *nodes;
	byte unknown50[0x58 - 0x50];
	long marker_group_count;
	s_render_model_marker_group *marker_groups;
	long material_count;
	s_material_shader_reference *materials;
	byte unknown68[8];
	real body_visibility_threshold;
	long light_transfer_count;
	union { s_light_transfer_definition *light_transfer; s_coefficient_layout *coefficients; };
	long section_triangles_count;
	s_render_model_section_triangles *section_triangles;  /* for each section, if there are any */
};
CHECK_SIZE(s_render_model_tag_view, 0x84);
CHECK_OFFSET(s_render_model_tag_view, blend_groups, 0x38);
CHECK_OFFSET(s_render_model_tag_view, marker_group_count, 0x58);
CHECK_OFFSET(s_render_model_tag_view, checksum, 8);
CHECK_OFFSET(s_render_model_tag_view, materials, 0x64);
CHECK_OFFSET(s_render_model_tag_view, vertex_bounds, 0x18);
CHECK_OFFSET(s_render_model_tag_view, region_count, 0x1c);
CHECK_OFFSET(s_render_model_tag_view, regions, 0x20);
CHECK_OFFSET(s_render_model_tag_view, section_count, 0x24);
CHECK_OFFSET(s_render_model_tag_view, sections, 0x28);
CHECK_OFFSET(s_render_model_tag_view, node_compatibility_key, 0x44);
CHECK_OFFSET(s_render_model_tag_view, material_count, 0x60);
CHECK_OFFSET(s_render_model_tag_view, body_visibility_threshold, 0x70);
CHECK_OFFSET(s_render_model_tag_view, node_count, 0x48);
CHECK_OFFSET(s_render_model_tag_view, unsigned_node_count, 0x48);
CHECK_OFFSET(s_render_model_tag_view, nodes, 0x4c);
CHECK_OFFSET(s_render_model_tag_view, light_transfer_count, 0x74);
CHECK_OFFSET(s_render_model_tag_view, light_transfer, 0x78);
CHECK_OFFSET(s_render_model_tag_view, coefficients, 0x78);

#endif
