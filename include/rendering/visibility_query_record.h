/* A visibility query stores the clusters, geometry instances, objects and lights that a camera sees,
   a light reaches or an object may cast a shadow on. A cluster is a region of the level.
   A portal search records the parts of the camera view that reach each cluster through openings
   between regions. The starting cluster gets the whole view. A search by the level's visibility
   bits gives each cluster the whole view. A sphere search supplies no view volumes. */

#ifndef VISIBILITY_QUERY_RECORD_H
#define VISIBILITY_QUERY_RECORD_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "object_queries.h"
#include "layout_checks.h"
#include "visible_item_list.h"
#include "visible_clusters.h"
#include "cluster_marks_storage.h"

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

/* What a query looks for and what it was given, in its query_flags, and the sizes of its pools */
enum
{
	k_visibility_query_has_filter_flag = 1,
	k_visibility_query_skips_lights_flag = 0x10,
	k_visibility_query_skips_geometry_flag = 0x20,  /* clusters and instances */
	k_visibility_query_skips_objects_flag = 0x40,
	_visibility_query_keeps_all_bit = 7,
	/* Keeps items that fail the distance or frustum test. Camera queries use the level's visibility bits. */
	k_visibility_query_keeps_all_flag = 1 << _visibility_query_keeps_all_bit,
	/* With cameras, use portals even for a reach of less than 3 units.
	   A camera query that keeps all items still uses the level's visibility bits. */
	k_visibility_query_always_uses_portals_flag = 0x100,
	k_visibility_query_has_plane_flag = 0x200,
	/* Of the colliding objects in ordinary clusters, finds only machines. Noncolliding objects and the objects of the
	   sky's cluster are found as usual. */
	k_visibility_query_only_colliding_machines_flag = 0x400,

	k_visibility_query_pool_words = 512,
	k_visibility_cluster_mask_limit = 512,
};

/* What a query says about an item that it found, in the item_flags of its lists */
enum
{
	k_visible_item_is_faded_out_flag = 0x1,
	k_visible_item_is_in_sky_flag = 0x200,
	k_visible_item_is_in_planar_fog_flag = 0x400,  /* in a cluster with the planar fog of the view */
	k_visible_item_is_contained_flag = 0x800,  /* accept the whole item without testing its parts */
	k_visible_item_is_lit_flag = 0x1000,
	k_visible_item_casts_shadow_flag = 0x2000,
	k_visible_item_is_in_front_flag = 0x4000,  /* of the plane of the query */
	k_visible_item_is_behind_flag = 0x8000,
};

struct s_masked_list;
struct s_object_render_request;
struct s_volume_overlap;

/* The start of s_visibility_query, with a name for each of its lists. The light and shadow passes read a query
   through it. */
struct s_visibility_object_lists
{
	s_visible_cluster_collection *found_clusters;
	s_location location;
	c_visible_item_list *clusters;
	c_visible_item_list *lights;
	c_visible_item_list *objects;
	c_visible_item_list *instances;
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

/* Allocation limits for the camera query and the shared light and shadow query. */
struct s_visibility_query_sizes
{
	short camera_limit;
	short list_sizes[k_visibility_list_count];  /* clusters, lights, objects, instances */
	short record_count;  /* zero skips allocation of overlap records */
};

/* The query records where its view volumes overlap those of the filter camera. */
struct s_volume_overlap_records
{
	long record_count;
	long camera_overlap_counts[k_search_camera_limit];
	/* Initialized to zero. The clipper only writes a first index if it finds NONE here. */
	long first_overlap_indices[k_search_camera_limit];
	s_volume_overlap *records;
};

/* The settings and the results of a query. The lists hold the clusters, the lights, the objects and the
   geometry instances that were found, in this order. */
struct s_visibility_query
{
	/* the found clusters with the view volumes they are seen through */
	s_visible_cluster_collection *found_clusters;
	/* the place of the camera or the light */
	s_location location;
	union
	{
		c_visible_item_list *lists[k_visibility_list_count];
		struct
		{
			s_masked_list *clusters;  /* the camera supplies these clusters for decals and weather */
			s_masked_list *lights;    /* the camera supplies these lights for lighting and lens flares */
		} masked_lists;  /* The first two of lists, for masked_list_iterate. It takes a c_visible_item_list under
			the name s_masked_list. It visits items whose flags share a bit with the mask. Setting all 16 low
			bits visits every item, including those with no flags. */
	};
	/* One byte for each cluster of the level: its position in found_clusters, or -1 if it was not found.
	   The bytes are declared as longs, because visibility_query_clear sets four at a time.
	   A query that skips geometry leaves all the bytes at -1 and all of found_cluster_bits clear. */
	long found_cluster_positions[k_maximum_clusters / sizeof(long)];
	dword found_cluster_bits[k_maximum_clusters / 32];  /* one bit for each cluster of the level */
	/* memory for the bit vectors that mark the visible parts of the drawn geometry */
	dword pool[k_visibility_query_pool_words];
	word pool_used;  /* dwords allocated */
	word cluster_mask_count;  /* cluster masks allocated */
	/* The clusters that an object or an instance lies in, with a bit for each position in found_clusters. The
	   cluster_mask_indices of a list select one. */
	dword cluster_masks[k_visibility_cluster_mask_limit][k_visible_cluster_limit / 32];
	dword query_flags;  /* k_visibility_query_*_flag */
	short camera_count;  /* cameras passed to visibility_query_begin */
	byte unknown2a66[2];
	point3f center;
	real radius;  /* reach from center in world units */
	long mode;  /* e_visibility_query_mode */
	long query_type;  /* e_visibility_query_type */
	byte unknown2a80[4];
	real plane_offset;  /* added to the first camera's near plane distance */
	plane3f plane;
	s_volume_overlap_records overlaps;
	/* The camera query used to filter a light or shadow query, or NULL.
	   A missing cluster can exclude its geometry. An object or instance missing from the
	   camera's list can still enter the results with its lighting and shadow flags clear. */
	s_visibility_query *filter;
	s_visibility_query_sizes sizes;

	/* Submits an object's overlays, its models and what is attached to it. Camouflage replaces the ordinary model
	   draw. Function and camouflage overlays include attachments even if includes_children is false. Shield overlays
	   and first-person models skip attachments. */
	void submit_object_with_children(s_object_render_request *request, bool includes_children, bool is_overlay,
		bool ignores_first_person);
};
CHECK_SIZE(s_visibility_query, 0x2ae0);
CHECK_OFFSET(s_visibility_query, masked_lists.clusters, 0xc);
CHECK_OFFSET(s_visibility_query, masked_lists.lights, 0x10);
CHECK_OFFSET(s_visibility_query, found_cluster_bits, 0x21c);
CHECK_OFFSET(s_visibility_query, overlaps, 0x2a98);
CHECK_OFFSET(s_visibility_query, sizes, 0x2ad4);

/* The query for the view being drawn. */
extern s_visibility_query g_visibility_camera_query;

#endif
