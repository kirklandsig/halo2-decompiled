/* A visibility query stores the clusters, geometry instances, objects and lights that a camera sees,
   a light reaches or an object may cast a shadow on. See src/visibility_query.cpp. */

#ifndef VISIBILITY_STORAGE_H
#define VISIBILITY_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "real_math_types.h"
#include "object_queries.h"

class c_entry_list;
struct s_masked_list;
struct s_object_render_request;

/* the sizes of the four lists of a query and of its overlap records */
struct s_bit_vector_pool_sizes
{
	short unknown0;
	short list_sizes[4];
	short record_count;
};

/* The settings and the results of a query. The lists hold the clusters, the lights, the objects and the
   geometry instances that were found, in this order. */
struct s_bit_vector_pool
{
	/* the found clusters with the view volumes they are seen through */
	void *context;
	/* the place of the camera or the light */
	s_location location;
	union
	{
		c_entry_list *lists[4];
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
	dword pool[0x200];
	word pool_used;
	word entry_count;
	/* masks of the found clusters that an item lies in, with a bit for each place in context */
	dword entries[0x200][4];
	/* A filter sets 0x1 and a plane sets 0x200. Flags 0x10, 0x20 and 0x40 skip lights, clusters and
	   instances together, and objects, respectively. Flag 0x400 limits collision matches to machines.
	   Flag 0x80 keeps items out of reach and selects query type 2 for the camera. Flag 0x100 allows
	   portal searches even when the radius is below 3. */
	dword query_flags;
	short frustum_count;
	byte unknown2a66[2];
	point3f center;
	real radius;
	/* 0 for the camera, 1 for a light and 2 for the shadow of an object */
	long mode;
	/* how clusters are found: 0 through the portals, 1 by the sphere of center and radius, 2 by the
	   visibility bits that are stored with the level */
	long query_type;
	byte unknown2a80[4];
	real plane_offset;
	plane3f plane;
	/* where the view volumes of the query overlap those of the filter: a total and two rows of six */
	long counters[13];
	byte *records;
	/* the camera's query, for a light or a shadow that only matters where the camera sees it, or NULL */
	void *filter;
	s_bit_vector_pool_sizes sizes;

	void submit_object_with_children(s_object_render_request *entry, bool includes_children, bool is_overlay, bool ignores_first_person);
};

/* the query of the view that is being drawn */
extern s_bit_vector_pool g_visibility_camera_query;

typedef char assert_visibility_size[(sizeof(s_bit_vector_pool) == 0x2ae0) ? 1 : -1];
typedef char assert_visibility_visible[(offsetof(s_bit_vector_pool, legacy_lists.visible) == 0xc) ? 1 : -1];
typedef char assert_visibility_filtered[(offsetof(s_bit_vector_pool, legacy_lists.filtered) == 0x10) ? 1 : -1];
typedef char assert_visibility_flags[(offsetof(s_bit_vector_pool, flags) == 0x21c) ? 1 : -1];
#endif
