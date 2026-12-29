/* The models, quads and triangles that a level repeats in many places. The structure BSP (the loaded section
   of the level) groups them into batches in an octree, a tree that splits each branch into eight cells.
   The renderer finds the visible cells, chooses materials and draws each batch.
   Start at s_placement_table_view, the whole table of a section. A batch draws from two places. Its geometry
   page (s_placement_block) holds the placements or their vertices. Its definition (s_placement_definition), a tag
   that batches share, holds the materials, the draw settings and the model that is repeated.
   These placements are not game objects. scenario_object_placement.h describes the objects that a scenario places. */

#ifndef PLACEMENT_TABLE_H
#define PLACEMENT_TABLE_H

#include "globals.h"
#include "geometry_cache.h"
#include "tag_links.h"

enum
{
	k_placement_follows_ground_flag = 1, /* Align to the slope instead of world up. */
	k_placement_node_child_count = 8
};

/* How the placements of a group are drawn (s_placement_group::type). placement_submit_visible has a function
   for each. */
enum e_placement_type
{
	_placement_models = 0,
	_placement_flat_quads = 1,  /* lying on the surface */
	_placement_flat_triangles = 2,
	_placement_quads = 3,
	/* The next two share the quad draw routine but select different vertex shader variants. */
	_placement_quads_second = 4,
	_placement_quads_third = 5,
};

struct s_placement_block_contents;
struct s_stream_description;

/* A geometry page: a block of the level's data that the geometry cache loads when it is needed. Its contents
   hold model instances and vertex streams. */
struct s_placement_block
{
	s_geometry_block_info block;
	long count;
	s_placement_block_contents const *geometry;
};

CHECK_SIZE(s_placement_block, 0x2c);
CHECK_OFFSET(s_placement_block, block, 0x0);
CHECK_OFFSET(s_placement_block, geometry, 0x28);

/* One draw batch in a leaf cell. Its group and variant select a material and draw distance.
   first and count select model instances. first_vertex and vertex_count select streamed geometry.
   Even a batch of streamed geometry needs a positive count to enter the render queue. */
struct s_placement_batch
{
	signed char tag_reference_index; /* Index in the scenario's tag references. An out-of-range index skips the batch. */
	byte group_index;
	byte variant_index;
	byte packed_radius;  /* 8 units at 255 */
	short cluster_index; /* NONE or a hidden cluster skips the batch. */
	short page; /* Index in s_placement_table_view::pages. */
	short first;
	short count;
	word first_vertex;
	word vertex_count;
	byte unknown10[4];
	dword packed_position; /* Center of the bounding sphere, packed like instance coordinates. */
};

CHECK_SIZE(s_placement_batch, 24);
CHECK_OFFSET(s_placement_batch, tag_reference_index, 0x0);
CHECK_OFFSET(s_placement_batch, group_index, 0x1);
CHECK_OFFSET(s_placement_batch, variant_index, 0x2);
CHECK_OFFSET(s_placement_batch, packed_radius, 0x3);
CHECK_OFFSET(s_placement_batch, cluster_index, 0x4);
CHECK_OFFSET(s_placement_batch, page, 0x6);
CHECK_OFFSET(s_placement_batch, first, 0x8);
CHECK_OFFSET(s_placement_batch, count, 0xa);
CHECK_OFFSET(s_placement_batch, first_vertex, 0xc);
CHECK_OFFSET(s_placement_batch, vertex_count, 0xe);
CHECK_OFFSET(s_placement_batch, packed_position, 0x14);

/* A node in the placement octree. NONE marks a missing child. Leaves name consecutive batches. */
struct s_placement_node
{
	short children[k_placement_node_child_count];
	byte unknown10[2];
	short batch_count;
	long first_batch;
};
CHECK_SIZE(s_placement_node, 0x18);
CHECK_OFFSET(s_placement_node, children, 0x0);
CHECK_OFFSET(s_placement_node, batch_count, 0x12);
CHECK_OFFSET(s_placement_node, first_batch, 0x14);

/* A placed model as the level holds it. packed holds, from the lowest bit on, the group (3 bits), the variant
   (6), the turn (4), the tint (3), the size (4) and the direction of the ground (12).
   The group is an index in s_placement_definition::groups and the variant an index in that group's variants.
   Within the eight-unit cell, the coordinates word uses 10 bits each for x and y and 12 for z.
   Turn and size run from 0 to 15 over a full revolution and the variant's size range respectively. */
struct s_placement_instance
{
	dword packed;
	dword coordinates;
	dword color;
	dword light;
	dword direction; /* The vertex shader gets x, y and z from 11, 11 and 10 bits, each scaled to -1 through 1. */
	real distance; /* The renderer scales distance minus fade_start to get opacity. */
};

CHECK_SIZE(s_placement_instance, 24);

/* A leaf cell of the octree that may be in view, with its center in world space. placement_octree_find_visible
   gathers up to 256 of them for each view. */
struct s_placement_visible_cell
{
	long node; /* Index in s_placement_table_view::nodes. */
	point3f center;
};

/* The placement table of one structure BSP: its batches and the octree that finds them. center is the middle of
   the tree. Each leaf cell is eight units wide. */
struct s_placement_table_view
{
	point3f center;
	long cell_span; /* Width of the whole tree in eight-unit cells. */
	long page_count;
	s_placement_block *pages;
	long batch_count;
	s_placement_batch const *batches;
	long node_count;
	s_placement_node const *nodes;
};

CHECK_SIZE(s_placement_table_view, 0x28);
CHECK_OFFSET(s_placement_table_view, cell_span, 0xc);
CHECK_OFFSET(s_placement_table_view, pages, 0x14);
CHECK_OFFSET(s_placement_table_view, batches, 0x1c);
CHECK_OFFSET(s_placement_table_view, node_count, 0x20);
CHECK_OFFSET(s_placement_table_view, nodes, 0x24);

/* One model of the placement definition: a run of its triangle list indices. s_placement_variant::draw_index
   selects it. */
struct s_placement_index_range
{
	dword unknown00;
	word first;
	word count;
};

CHECK_SIZE(s_placement_index_range, 8);

/* One set of draw settings within a group. The instance tint selects a blend between the
   two colors, from 0 for first_tint to 7 for second_tint. Both amounts are clamped to 0 through 1. */
struct s_placement_variant
{
	byte unknown00[4];
	byte material_index;
	byte unknown05[3];
	byte flags;  /* k_placement_follows_ground_flag */
	byte distance_class; /* 0 to 2, the class in a placement handle */
	byte draw_index; /* Index in s_placement_definition::draws. */
	byte unknown0b;
	real_bounds size;
	dword first_tint;
	dword second_tint;
	real color_amount;
	real light_amount;
	byte unknown24[4];
};

CHECK_SIZE(s_placement_variant, 40);
CHECK_OFFSET(s_placement_variant, material_index, 0x4);
CHECK_OFFSET(s_placement_variant, distance_class, 0x9);
CHECK_OFFSET(s_placement_variant, first_tint, 0x14);
CHECK_OFFSET(s_placement_variant, second_tint, 0x18);
CHECK_OFFSET(s_placement_variant, color_amount, 0x1c);
CHECK_OFFSET(s_placement_variant, light_amount, 0x20);

/* A group of variants that are drawn in the same way. */
struct s_placement_group
{
	byte unknown00[4];
	byte type;  /* e_placement_type */
	byte unknown05[7];
	long variant_count;
	s_placement_variant const *variants;
};

CHECK_SIZE(s_placement_group, 20);
CHECK_OFFSET(s_placement_group, type, 0x4);
CHECK_OFFSET(s_placement_group, variant_count, 0xc);
CHECK_OFFSET(s_placement_group, variants, 0x10);

/* The placement tag that a batch names. It supplies the materials, the draw ranges and the cached geometry of the
   repeated model. */
struct s_placement_definition
{
	long material_count;
	s_tag_reference const *materials;
	real fade_start;
	real fade_scale;
	long group_count;
	s_placement_group const *groups;
	long draw_count;
	s_placement_index_range const *draws;
	byte unknown20[8];
	long index_count;
	word const *indices;
	long stream_count;
	s_stream_description const *streams;
	s_geometry_block_info block;
};

CHECK_SIZE(s_placement_definition, 0x5c);
CHECK_OFFSET(s_placement_definition, material_count, 0x0);
CHECK_OFFSET(s_placement_definition, materials, 0x4);
CHECK_OFFSET(s_placement_definition, group_count, 0x10);
CHECK_OFFSET(s_placement_definition, groups, 0x14);

/* The parts of s_placement_instance::packed. */
#define PLACEMENT_GROUP(packed) ((packed) & 7)
#define PLACEMENT_VARIANT(packed) (((packed) >> 3) & 0x3f)
#define PLACEMENT_TURN(packed) (((packed) >> 9) & 0xf)
#define PLACEMENT_TINT(packed) (((packed) >> 13) & 7)
#define PLACEMENT_SIZE(packed) (((packed) >> 16) & 0xf)
#define PLACEMENT_GROUND(packed) ((packed) >> 20)

/* A placement handle holds the visible cell in the low 8 bits, the batch in the next 22 and the distance class
   in the top 2. Classes 0 through 2 select draw distance and fade constants. */
#define PLACEMENT_HANDLE_CELL(handle) ((handle) & 0xff)
#define PLACEMENT_HANDLE_BATCH(handle) (((handle) >> 8) & 0x3fffff)
#define PLACEMENT_HANDLE_DISTANCE_CLASS(handle) ((handle) >> 30)

/* Returns the current structure's placement table or NULL.
   The test is written this way to match the original's code. */
inline s_placement_table_view const *placement_table_get(void)
{
	s_placement_table_view const *table = g_loaded_level_section->placement_tables;
	if (table)
		return table;
	return NULL;
}

#endif
