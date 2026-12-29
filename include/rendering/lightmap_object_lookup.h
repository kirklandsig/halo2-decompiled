/* The lightmap, the baked lighting of one level section. It supplies bitmaps for clusters, vertex streams for
   scenery and either for instances of level geometry. lightmap_find_object_entry finds the entry of a scenery
   object by its placement and model. */

#ifndef LIGHTMAP_OBJECT_LOOKUP_H
#define LIGHTMAP_OBJECT_LOOKUP_H

#include "animated_light_sample.h"
#include "geometry_cache.h"
#include "render_geometry.h"
#include "layout_checks.h"

enum
{
	k_lightmap_palette_entries = 256,
	k_lightmap_palette_size = k_lightmap_palette_entries * sizeof(dword),

	/* s_lightmap_vertex_resource::flags */
	k_lightmap_has_vertex_directions_flag = 1,
	k_lightmap_has_vertex_colors_flag = 2,
};

/* Identifies the placement of a scenery object: which entry of the level's scenery it comes from. The object keeps
   the same identifier as an s_placement_identifier (placement_identifier.h). The lightmap has a record of its own
   because it compares type and source as unsigned bytes. */
struct s_scenery_identifier
{
	long unique_id;
	short origin_bsp;
	byte type;
	byte source;
};
CHECK_SIZE(s_scenery_identifier, 8);

/* A scenery object that has baked light, found by its placement */
struct s_lightmap_object_entry
{
	s_scenery_identifier identifier;
	long model_checksum;
};

/* The bitmap and the palette of an instance or a cluster, or NONE */
struct s_lightmap_bitmap_entry
{
	short bitmap_index;
	signed char palette_index;
	byte unknown3;
};

/* When present, stream 0 supplies a packed light direction and stream 1 a color for each vertex. */
struct s_lightmap_vertex_streams
{
	long count;
	s_geometry_stream *streams;
};

/* The geometry cache loads vertex lighting for one or more pieces of geometry. A script can request the resource
   at a cluster's own index (lightmap_request_vertex_colors), but the renderer draws a cluster with its bitmap. */
struct s_lightmap_vertex_resource
{
	byte flags;  /* Which vertex streams are present, k_lightmap_has_vertex_*_flag. */
	byte unknown01[0xc - 1];
	s_geometry_block_info block;
	byte unknown30[4];
	s_lightmap_vertex_streams *runtime;
};

/* Locates the vertex lighting of one instance or scenery object. resource_index selects an entry in
   s_level_lightmap::resources. first_vertices gives the starting vertex for the instance or for each
   section of the scenery model. */
struct s_lightmap_vertex_run
{
	word unknown00;
	word resource_index;
	byte unknown04[4];
	word *first_vertices;
};

/* Baked lighting for one structure. Its checksum must match the structure. Each object and its vertex run
   share an index, as do the bitmap and vertex run for an instance. */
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
	byte unknown30[8];
	s_light_sample_list samples;
	long resource_count;
	s_lightmap_vertex_resource *resources;
	byte unknown48[4];
	s_lightmap_bitmap_entry *instance_bitmaps;
	byte unknown50[4];
	s_lightmap_vertex_run *instance_runs;
	long object_count;
	s_lightmap_object_entry *objects;
	byte unknown60[4];
	s_lightmap_vertex_run *object_runs;
};

CHECK_SIZE(s_lightmap_object_entry, 0xc);
CHECK_OFFSET(s_lightmap_object_entry, model_checksum, 8);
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
CHECK_OFFSET(s_level_lightmap, samples, 0x38);
CHECK_OFFSET(s_level_lightmap, resources, 0x44);
CHECK_OFFSET(s_level_lightmap, instance_bitmaps, 0x4c);
CHECK_OFFSET(s_level_lightmap, instance_runs, 0x54);
CHECK_OFFSET(s_level_lightmap, object_count, 0x58);
CHECK_OFFSET(s_level_lightmap, objects, 0x5c);
CHECK_OFFSET(s_level_lightmap, object_runs, 0x64);

/* Returns the first index in objects and object_runs matching the unique ID, object type, placement source
   and render model checksum, or NONE if no entry matches or there is no lightmap. Only
   _placement_source_with_origin_bsp also checks the level section where the object originated. */
long __fastcall lightmap_find_object_entry(s_scenery_identifier *identifier, long model_checksum);

#endif
