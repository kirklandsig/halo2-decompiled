/* The lightmap of a part of the level (g_level_baked_lighting->lighting): baked light in bitmaps or at the vertices,
   for clusters, for instances of level geometry and for scenery objects. */

#ifndef LIGHTMAP_OBJECT_LOOKUP_H
#define LIGHTMAP_OBJECT_LOOKUP_H

#include "geometry_cache.h"
#include "render_geometry.h"
#include "layout_checks.h"

struct s_scenery_location;

/* A scenery object that has baked light, found by its placement */
struct s_bsp_location_entry
{
	long unique_id;
	short origin_bsp;
	byte object_type;
	byte placement_source;
	long model_checksum;
};

/* The bitmap and the palette of an instance or a cluster, or NONE */
struct s_lightmap_bitmap_entry
{
	short bitmap_index;
	signed char palette_index;
	byte unknown3;
};

enum
{
	k_lightmap_palette_size = 256 * sizeof(dword),

	k_lightmap_has_vertex_directions_flag = 1,
	k_lightmap_has_vertex_colors_flag = 2,
};

/* The two streams of a resource: for each vertex the direction that its light comes from, as a packed normal, and its
   color */
struct s_lightmap_vertex_streams
{
	long count;
	s_geometry_stream *streams;
};

/* Baked light at vertices, for one or several pieces of geometry. Each cluster has the one of its own index. */
struct s_lightmap_vertex_resource
{
	byte flags;
	byte unknown01[0xc - 1];
	s_geometry_block_info block;
	byte unknown30[4];
	s_lightmap_vertex_streams *runtime;
};

/* Where the light of an instance or an object lies in the streams of a resource: the place of the first vertex, for
   an object one for each section of its model */
struct s_lightmap_vertex_run
{
	word unknown00;
	word resource_index;
	byte unknown04[4];
	word *first_vertices;
};

/* The checksum must match that of the structure before the renderer uses the light. */
struct s_level_lightmap
{
	byte unknown00[4];
	long checksum;
	long palette_count;
	dword palettes;  /* the address of palettes with k_lightmap_palette_size bytes each */
	byte unknown10[0xc];
	long bitmap_tag_index;
	byte unknown20[0xc];
	s_lightmap_bitmap_entry *cluster_bitmaps;
	byte unknown30[0x10];
	long resource_count;
	s_lightmap_vertex_resource *resources;
	byte unknown48[4];
	s_lightmap_bitmap_entry *instance_bitmaps;
	byte unknown50[4];
	s_lightmap_vertex_run *instance_runs;
	long object_count;
	s_bsp_location_entry *objects;
	byte unknown60[4];
	s_lightmap_vertex_run *object_runs;
};

CHECK_SIZE(s_bsp_location_entry, 0xc);
CHECK_OFFSET(s_bsp_location_entry, model_checksum, 8);
CHECK_SIZE(s_lightmap_bitmap_entry, 4);
CHECK_OFFSET(s_lightmap_bitmap_entry, bitmap_index, 0);
CHECK_OFFSET(s_lightmap_bitmap_entry, palette_index, 2);
CHECK_SIZE(s_lightmap_vertex_run, 0xc);
CHECK_OFFSET(s_lightmap_vertex_run, resource_index, 2);
CHECK_OFFSET(s_lightmap_vertex_run, first_vertices, 8);
CHECK_SIZE(s_lightmap_vertex_resource, 0x38);
CHECK_OFFSET(s_lightmap_vertex_resource, block, 0xc);
CHECK_OFFSET(s_lightmap_vertex_resource, runtime, 0x34);
CHECK_SIZE(s_level_lightmap, 0x68);
CHECK_OFFSET(s_level_lightmap, checksum, 4);
CHECK_OFFSET(s_level_lightmap, bitmap_tag_index, 0x1c);
CHECK_OFFSET(s_level_lightmap, cluster_bitmaps, 0x2c);
CHECK_OFFSET(s_level_lightmap, resources, 0x44);
CHECK_OFFSET(s_level_lightmap, instance_bitmaps, 0x4c);
CHECK_OFFSET(s_level_lightmap, instance_runs, 0x54);
CHECK_OFFSET(s_level_lightmap, object_count, 0x58);
CHECK_OFFSET(s_level_lightmap, objects, 0x5c);
CHECK_OFFSET(s_level_lightmap, object_runs, 0x64);

/* Finds the baked light of a scenery object by its placement and the checksum of its render model, or returns NONE.
   The origin bsp counts only for placement source 0. */
long __fastcall lightmap_find_object_entry(s_scenery_location *location, long model_checksum);

#endif
