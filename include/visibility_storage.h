/* A visibility query stores the clusters, geometry instances, objects and lights that a camera sees,
   a light reaches or an object may cast a shadow on. See src/visibility_query.cpp. */

#ifndef VISIBILITY_STORAGE_H
#define VISIBILITY_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "real_math_types.h"
#include "object_queries.h"
#include "layout_checks.h"
#include "visible_item_list.h"

struct s_masked_list;
struct s_visible_cluster_collection;
struct s_object_render_request;

/* Whose view a query is made for */
enum e_visibility_query_mode
{
	_visibility_query_camera = 0,
	_visibility_query_light = 1,
	_visibility_query_shadow = 2,  /* of an object */
};

/* How a query finds clusters */
enum e_visibility_query_type
{
	_visibility_query_through_portals = 0,
	_visibility_query_in_sphere = 1,
	_visibility_query_from_level = 2,  /* by the visibility bits that are stored with the level */
};

enum
{
	k_visibility_query_has_filter_flag = 1,
	k_visibility_query_skips_lights_flag = 0x10,
	k_visibility_query_skips_geometry_flag = 0x20,  /* clusters and instances */
	k_visibility_query_skips_objects_flag = 0x40,
	_visibility_query_keeps_all_bit = 7,
	k_visibility_query_keeps_all_flag = 1 << _visibility_query_keeps_all_bit,  /* items out of reach too, and for the camera all clusters by the level's bits */
	k_visibility_query_always_uses_portals_flag = 0x100,  /* even for a reach of less than 3 units */
	k_visibility_query_has_plane_flag = 0x200,
	k_visibility_query_only_machines_flag = 0x400,  /* of the objects in the first partition */

	k_visibility_query_pool_words = 512,
	k_visibility_cluster_mask_limit = 512,
};

/* What a query says about an item that it found, in the entry_flags of its lists */
enum
{
	k_visible_item_is_faded_out_flag = 0x1,
	k_visible_item_is_in_sky_flag = 0x200,
	k_visible_item_is_in_planar_fog_flag = 0x400,  /* in a cluster with the planar fog of the view */
	k_visible_item_is_contained_flag = 0x800,  /* in reach as a whole */
	k_visible_item_is_lit_flag = 0x1000,
	k_visible_item_casts_shadow_flag = 0x2000,
	k_visible_item_is_in_front_flag = 0x4000,  /* of the plane of the query */
	k_visible_item_is_behind_flag = 0x8000,
};

/* The first part of a query with its lists by name */
struct s_visibility_object_lists
{
	s_visible_cluster_collection *context;
	s_location location;
	c_entry_list *clusters;
	c_entry_list *lights;
	c_entry_list *objects;
	c_entry_list *instances;
};

// The same index selects a result list and its allocation size.
enum e_visibility_list
{
	_visibility_list_clusters,
	_visibility_list_lights,
	_visibility_list_objects,
	_visibility_list_instances,
	k_visibility_list_count
};

/* the sizes of the four lists of a query and of its overlap records */
struct s_bit_vector_pool_sizes
{
	short camera_limit;
	short list_sizes[k_visibility_list_count];
	short record_count;
};

/* Where the view volumes of a query overlap those of its filter: the number of overlaps in all and for each camera
   of the query, the first one for each camera, and the records themselves */
struct s_volume_overlap;
struct s_volume_overlap_records
{
	long record_count;
	long camera_overlap_counts[6];
	long first_overlap_indices[6];
	s_volume_overlap *records;
};

/* The settings and the results of a query. The lists hold the clusters, the lights, the objects and the
   geometry instances that were found, in this order. */
struct s_bit_vector_pool
{
	/* the found clusters with the view volumes they are seen through */
	s_visible_cluster_collection *context;
	/* the place of the camera or the light */
	s_location location;
	union
	{
		c_entry_list *lists[k_visibility_list_count];
		struct
		{
			s_masked_list *visible;   /* the clusters in the camera view, for the weather and the decals */
			s_masked_list *filtered;  /* The renderer uses these lights for lighting and lens flares. */
		} legacy_lists;
	};
	/* read as bytes: the place in context of each found cluster */
	long indices[0x80];
	/* a bit for each cluster that was found */
	dword flags[0x10];
	/* memory for the bit vectors that mark the visible parts of the drawn geometry */
	dword pool[k_visibility_query_pool_words];
	word pool_used;
	word entry_count;
	/* masks of the found clusters that an item lies in, with a bit for each place in context */
	dword entries[k_visibility_cluster_mask_limit][4];
	dword query_flags;  /* k_visibility_query_*_flag */
	short frustum_count;
	byte unknown2a66[2];
	point3f center;
	real radius;
	long mode;  /* e_visibility_query_mode */
	long query_type;  /* e_visibility_query_type */
	byte unknown2a80[4];
	real plane_offset;
	plane3f plane;
	s_volume_overlap_records overlaps;
	/* the camera's query, for a light or a shadow that only matters where the camera sees it, or NULL */
	s_bit_vector_pool *filter;
	s_bit_vector_pool_sizes sizes;

	void submit_object_with_children(s_object_render_request *entry, bool includes_children, bool is_overlay, bool ignores_first_person);
};

/* the query of the view that is being drawn */
extern s_bit_vector_pool g_visibility_camera_query;

CHECK_SIZE(s_bit_vector_pool, 0x2ae0);
CHECK_OFFSET(s_bit_vector_pool, legacy_lists.visible, 0xc);
CHECK_OFFSET(s_bit_vector_pool, legacy_lists.filtered, 0x10);
CHECK_OFFSET(s_bit_vector_pool, flags, 0x21c);
CHECK_OFFSET(s_bit_vector_pool, overlaps, 0x2a98);
CHECK_OFFSET(s_bit_vector_pool, sizes, 0x2ad4);
#endif
