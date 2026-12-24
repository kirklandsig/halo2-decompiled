#ifndef VISIBILITY_STORAGE_H
#define VISIBILITY_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "real_math_types.h"
#include "object_queries.h"

class c_entry_list;
struct s_masked_list;
struct s_object_render_request;
struct s_bit_vector_pool_sizes
{
	short unknown0;
	short list_sizes[4];
	short record_count;
};

struct s_bit_vector_pool
{
	void *context;
	s_location location;
	union
	{
		c_entry_list *lists[4];
		struct
		{
			s_masked_list *visible;
			s_masked_list *filtered;
		} legacy_lists;
	};
	long indices[0x80];
	dword flags[0x10];
	dword pool[0x200];
	word pool_used;
	word entry_count;
	dword entries[0x200][4];
	dword query_flags;
	short frustum_count;
	byte unknown2a66[2];
	point3f center;
	real radius;
	long mode;
	long query_type;
	byte unknown2a80[4];
	real plane_offset;
	plane3f plane;
	long counters[13];
	byte *records;
	void *filter;
	s_bit_vector_pool_sizes sizes;

	void submit_object_with_children(s_object_render_request *entry, bool arg_3, bool arg_4, bool arg_5);
};

extern s_bit_vector_pool g_visibility_camera_query;

#define g_visibility_cluster_list (g_visibility_camera_query.legacy_lists.visible)
#define g_visibility_light_list (g_visibility_camera_query.legacy_lists.filtered)

typedef char assert_visibility_size[(sizeof(s_bit_vector_pool) == 0x2ae0) ? 1 : -1];
typedef char assert_visibility_visible[(offsetof(s_bit_vector_pool, legacy_lists.visible) == 0xc) ? 1 : -1];
typedef char assert_visibility_filtered[(offsetof(s_bit_vector_pool, legacy_lists.filtered) == 0x10) ? 1 : -1];
typedef char assert_visibility_flags[(offsetof(s_bit_vector_pool, flags) == 0x21c) ? 1 : -1];
#endif
