/* Gives the loaded structure bsp's table of placed objects, the small repeated models and quads that are
   drawn in batches. Pointers at +0x14, +0x1c and +0x24 lead to geometry blocks (0x2c bytes each),
   batch records (24 bytes) and octree nodes (24 bytes). Each node holds child indices and a batch range. */
#ifndef PLACEMENT_TABLE_H
#define PLACEMENT_TABLE_H

#include "globals.h"
#include "geometry_cache.h"
#include "tag_links.h"

struct s_placement_block_contents;
struct s_stream_description;

struct s_placement_block
{
    s_geometry_block_info block;
    long count;
    s_placement_block_contents const *geometry;
};

struct s_placement_batch
{
    signed char model;
    byte group_index;
    byte variant_index;
    byte packed_radius;  /* 8 units at 255 */
    short cluster_index;
    short page;
    short first;
    short count;
    word first_vertex;
    word vertex_count;
    byte unknown10[4];
    dword packed_position;
};

struct s_placement_node
{
    short children[8];
    byte unknown10[2];
    short batch_count;
    long first_batch;
};
CHECK_SIZE(s_placement_node, 0x18);
CHECK_OFFSET(s_placement_node, children, 0x0);
CHECK_OFFSET(s_placement_node, batch_count, 0x12);
CHECK_OFFSET(s_placement_node, first_batch, 0x14);

/* A placed model as the level holds it. packed holds, from the lowest bit on, the kind (3 bits), the variant
   (6), the turn (4), the tint (3), the size (4) and the direction of the ground (12).
   coordinates holds 10 bits for each axis within the cell. */
struct s_placement_instance
{
	dword packed;
	dword coordinates;
	dword color;
	dword light;
	dword direction;
	real distance;
};

#define PLACEMENT_KIND(packed) ((packed) & 7)
#define PLACEMENT_VARIANT(packed) (((packed) >> 3) & 0x3f)
#define PLACEMENT_TURN(packed) (((packed) >> 9) & 0xf)
#define PLACEMENT_TINT(packed) (((packed) >> 13) & 7)
#define PLACEMENT_SIZE(packed) (((packed) >> 16) & 0xf)
#define PLACEMENT_GROUND(packed) ((packed) >> 20)

/* A placement handle: the visible cell in the low 8 bits, the batch in the next 22 and the fade step in the
   top 2 */
#define PLACEMENT_HANDLE_CELL(handle) ((handle) & 0xff)
#define PLACEMENT_HANDLE_BATCH(handle) (((handle) >> 8) & 0x3fffff)
#define PLACEMENT_HANDLE_FADE(handle) ((handle) >> 30)
CHECK_SIZE(s_placement_instance, 24);

/* The placed objects of a level, in a tree of cells around center that is cell_span cells of 8 units wide */
struct s_placement_table_view
{
    point3f center;
    long cell_span;
    long page_count;
    s_placement_block *pages;
    long placement_count;
    s_placement_batch const *placements;
    long node_count;
    s_placement_node const *nodes;
};

CHECK_SIZE(s_placement_block, 0x2c);
CHECK_OFFSET(s_placement_block, block, 0x0);
CHECK_OFFSET(s_placement_block, geometry, 0x28);
CHECK_SIZE(s_placement_batch, 24);
CHECK_OFFSET(s_placement_batch, model, 0x0);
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

CHECK_SIZE(s_placement_table_view, 0x28);
CHECK_OFFSET(s_placement_table_view, cell_span, 0xc);
CHECK_OFFSET(s_placement_table_view, pages, 0x14);
CHECK_OFFSET(s_placement_table_view, placements, 0x1c);
CHECK_OFFSET(s_placement_table_view, node_count, 0x20);
CHECK_OFFSET(s_placement_table_view, nodes, 0x24);

struct s_placement_index_range
{
    dword unknown00;
    word first;
    word count;
};

struct s_placement_variant
{
    byte unknown00[4];
    byte material_index;
    byte unknown05[3];
    byte flags;  /* k_placement_follows_ground_flag */
    byte distance_class;
    byte variant;
    byte unknown0b;
    real_bounds size;
    byte unknown14[0x14];
};

enum { k_placement_follows_ground_flag = 1 };  /* it stands on the slope, else upright */

/* How the placements of a kind are drawn. placement_submit_visible has a function for each. */
enum e_placement_type
{
	_placement_models = 0,
	_placement_flat_quads = 1,  /* lying on the surface */
	_placement_flat_triangles = 2,
	_placement_quads = 3,
	/* The next two are drawn like _placement_quads. */
	_placement_quads_second = 4,
	_placement_quads_third = 5,
};

struct s_placement_kind
{
    byte unknown00[4];
    byte type;  /* e_placement_type */
    byte unknown05[7];
    long count;
    s_placement_variant const *settings;
};

struct s_placement_definition
{
    long material_count;
    s_tag_reference const *materials;
    real fade_start;
    real fade_scale;
    long group_count;
    s_placement_kind const *groups;
    long draw_count;
    s_placement_index_range const *draws;
    byte unknown20[8];
    long index_count;
    word const *indices;
    long stream_count;
    s_stream_description const *streams;
    s_geometry_block_info block;
};

CHECK_SIZE(s_placement_index_range, 8);
CHECK_SIZE(s_placement_variant, 40);
CHECK_OFFSET(s_placement_variant, material_index, 0x4);
CHECK_OFFSET(s_placement_variant, distance_class, 0x9);
CHECK_SIZE(s_placement_kind, 20);
CHECK_OFFSET(s_placement_kind, type, 0x4);
CHECK_OFFSET(s_placement_kind, count, 0xc);
CHECK_OFFSET(s_placement_kind, settings, 0x10);
CHECK_SIZE(s_placement_definition, 0x5c);
CHECK_OFFSET(s_placement_definition, material_count, 0x0);
CHECK_OFFSET(s_placement_definition, materials, 0x4);
CHECK_OFFSET(s_placement_definition, group_count, 0x10);
CHECK_OFFSET(s_placement_definition, groups, 0x14);

/* NULL when the bsp has no table. The test is written this way to match the original's code. */
inline byte *placement_table_get(void)
{
	byte *table = *(byte **)((byte *)g_loaded_level_section + 0x238);
	if (table)
		return table;
	return NULL;
}

#endif
