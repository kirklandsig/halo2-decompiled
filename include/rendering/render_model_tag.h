/* A render model tag holds the skeleton and attachment points, the sections to draw for each look and detail
   level, and the data for lighting and locating hits on the surface. */

#ifndef RENDER_MODEL_TAG_H
#define RENDER_MODEL_TAG_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include "geometry_cache.h"

enum
{
	k_maximum_model_nodes = 255,
	k_render_model_level_count = 6,
	k_no_render_model_section = 0xff,  /* where a region shows nothing */

	k_blend_node_count = 4,
	k_no_blend_node = 0xff,
};

/* With this flag only the first base matrix and the individual sections' copies are kept. */
enum { k_render_model_has_region_nodes_flag = 4 };

/* A node in the model's default pose. Each missing link in the tree is NONE. */
struct s_render_model_node
{
	long name;
	short parent_node_index;
	short first_child_node_index;
	short next_sibling_node_index;
	short unknown0a;
	point3f default_translation;
	quaternionf default_rotation;
	transform4x3f inverse;  /* from model space to this node in the default pose */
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

/* One look for a region. section_indices runs from detail level 0 (farthest) to 5 (nearest). */
struct s_render_model_permutation_sections
{
	long name;
	short section_indices[k_render_model_level_count];
};
CHECK_SIZE(s_render_model_permutation_sections, 0x10);

/* A part of the model, such as the head, and its possible looks. */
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

/* The model groups per-vertex lighting weights by detail level and section. */
struct s_light_transfer_definition
{
	byte unknown00[0x14];
	long count;  /* number of groups */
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

/* A weighted sum of up to four node matrices. k_no_blend_node ends a short list.
   The fourth weight is 1 minus the sum of the first three. */
struct s_render_model_node_blend
{
	byte nodes[k_blend_node_count];
	real weights[k_blend_node_count - 1];
};
CHECK_SIZE(s_render_model_node_blend, 0x10);

/* The model's list of blends for one or more detail levels. */
struct s_model_blend_list
{
	byte unknown00[4];
	long blend_count;
	s_render_model_node_blend *blends;
};
CHECK_SIZE(s_model_blend_list, 0xc);

/* A named place relative to a node. A marker with region_index NONE is always visible.
   Otherwise the region must show permutation_index when a permutation table is supplied. */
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

/* All the markers in this model that share a name. */
struct s_render_model_marker_group
{
	long name;
	long marker_count;
	s_render_model_marker *markers;
};
CHECK_SIZE(s_render_model_marker_group, 0xc);

struct s_structure_leaf;
struct s_structure_triangle_reference;

/* The node's collision model has a tree of planes, its BSP, that divides space into regions called leaves.
   Each leaf has a run of triangle references here, so the search for a hit tests only the triangles in the
   leaf it reaches. The number of leaves must agree with the collision model. */
struct s_render_model_node_triangles
{
	long leaf_count;
	s_structure_leaf *leaves;
	long triangle_count;
	s_structure_triangle_reference *triangle_references;
};
CHECK_SIZE(s_render_model_node_triangles, 0x10);

/* The model stores a separate triangle lookup for each node of a section. */
struct s_render_model_section_triangles
{
	long node_count;
	s_render_model_node_triangles *nodes;
};
CHECK_SIZE(s_render_model_section_triangles, 8);

/* The render model referenced by a model tag. Regions choose geometry and nodes place it. */
struct s_render_model_tag_view
{
	byte unknown00[4];
	byte flags;
	byte unknown05[3];
	long checksum;  /* matched with the placement identifier to find the scenery's baked lighting */
	byte unknown0c[8];
	long vertex_bounds_count;
	real *vertex_bounds;  /* minimum and maximum pairs for unpacking x, y, z and texture coordinates u, v */
	long region_count;
	s_render_model_region_sections *regions;
	long section_count;
	s_model_section_record *sections;
	byte unknown2c[0x38 - 0x2c];
	s_model_blend_list *blend_groups;
	char level_blend_groups[k_render_model_level_count];  /* the group of each detail level */
	byte unknown42[2];
	long node_compatibility_key;  /* must match the unit's key and node count to borrow its pose in first person */
	union
	{
		long node_count;
		dword unsigned_node_count;
	};
	s_render_model_node *nodes;
	byte unknown50[0x58 - 0x50];
	long marker_group_count;
	s_render_model_marker_group *marker_groups;
	long material_count;
	s_material_shader_reference *materials;
	byte unknown68[8];
	real body_visibility_threshold;  /* show the first-person body below this camera forward.k, or always at zero */
	long light_transfer_count;
	union
	{
		s_light_transfer_definition *light_transfer;  /* Locates the vertex weights. */
		s_coefficient_layout *coefficients;  /* A second view of the same data, for computing node colors. */
	};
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
