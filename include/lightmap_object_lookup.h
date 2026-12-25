/* When a structure loads, scenery_find_lightmap_entry looks up the baked lighting for each eligible
   scenery object by its placement and the checksum of its render model. */

#ifndef LIGHTMAP_OBJECT_LOOKUP_H
#define LIGHTMAP_OBJECT_LOOKUP_H

#include "geometry_cache.h"
#include "layout_checks.h"

struct s_scenery_location;

struct s_bsp_location_entry
{
	long unique_id;
	short origin_bsp;
	byte object_type;
	byte placement_source;
	long model_checksum;
};

/* Which lightmap bitmap and palette an instance or a cluster uses. */
struct s_lightmap_bitmap_entry
{
    short bitmap_index;
    char palette_index;
    byte unknown3;
};

struct s_surface_colour_bucket
{
	word unknown00;
	word resource_index;
	byte unknown04[4];
	word *first_vertices;
};

struct s_surface_colour_resource
{
	byte flags;
	byte unknown01[0xc - 1];
	s_geometry_block_info block;
	byte unknown30[4];
	struct s_surface_colour_runtime *runtime;
};

/* The first group stores the bitmap and vertex colors for the loaded structure.
   Its checksum must match the structure before the renderer can use its lighting. */
struct s_surface_colour_group
{
	byte unknown00[4];
	long checksum;
	byte unknown08[0x14];
	long bitmap_tag_index;
	byte unknown20[0xc];
	s_lightmap_bitmap_entry *cluster_bitmaps;
	byte unknown30[0x14];
	s_surface_colour_resource *resources;
	byte unknown48[4];
	s_lightmap_bitmap_entry *instance_bitmaps;
	byte unknown50[4];
	s_surface_colour_bucket *buckets_by_instance;
	long object_count;
	s_bsp_location_entry *objects;
	byte unknown60[4];
	s_surface_colour_bucket *other_buckets;
};

CHECK_SIZE(s_bsp_location_entry, 0xc);
CHECK_OFFSET(s_bsp_location_entry, model_checksum, 8);
CHECK_SIZE(s_lightmap_bitmap_entry, 4);
CHECK_OFFSET(s_lightmap_bitmap_entry, bitmap_index, 0);
CHECK_OFFSET(s_lightmap_bitmap_entry, palette_index, 2);
CHECK_SIZE(s_surface_colour_bucket, 0xc);
CHECK_OFFSET(s_surface_colour_bucket, resource_index, 2);
CHECK_OFFSET(s_surface_colour_bucket, first_vertices, 8);
CHECK_SIZE(s_surface_colour_resource, 0x38);
CHECK_OFFSET(s_surface_colour_resource, block, 0xc);
CHECK_OFFSET(s_surface_colour_resource, runtime, 0x34);
CHECK_SIZE(s_surface_colour_group, 0x68);
CHECK_OFFSET(s_surface_colour_group, checksum, 4);
CHECK_OFFSET(s_surface_colour_group, bitmap_tag_index, 0x1c);
CHECK_OFFSET(s_surface_colour_group, cluster_bitmaps, 0x2c);
CHECK_OFFSET(s_surface_colour_group, resources, 0x44);
CHECK_OFFSET(s_surface_colour_group, instance_bitmaps, 0x4c);
CHECK_OFFSET(s_surface_colour_group, buckets_by_instance, 0x54);
CHECK_OFFSET(s_surface_colour_group, object_count, 0x58);
CHECK_OFFSET(s_surface_colour_group, objects, 0x5c);
CHECK_OFFSET(s_surface_colour_group, other_buckets, 0x64);

/* Only placement source 0 requires a matching origin BSP. The caller reads the render model through a
   field named collision_model_index and passes its checksum in value. The result is the first matching
   index or NONE. */
long __fastcall lightmap_find_object_entry(s_scenery_location *location, long model_checksum);

#endif
