// @flags /O2 /arch:SSE /Gr
// Finds the clusters a camera, light or shadow reaches and collects geometry instances and objects.
// Camera queries can also collect lights. The file also submits clusters and instances for drawing.
// A cluster is a region of the level. A portal is an opening between regions.
// visibility_query_run at the end chooses the search and gathers the results.
// Other helpers unpack bitmap colors and smooth transitions between scenario values.

#include "object_search_marks.h"
#include "object_tag_definitions.h"
#include "visible_geometry_list.h"
#include "light_visibility_storage.h"
#include "partition_colliding_storage.h"
#include "partition_noncolliding_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"
#include "light_marks_storage.h"

#include "base_definitions.h"
#include "fog_state.h"
#include "fog_records.h"
#include "visibility_query_record.h"
#include "visibility_object_lists.h"
#include "real_math_types.h"
#include "globals.h"
#include "object_queries.h"
#include <math.h>
#include <string.h>
#include <xtl.h>
#include "visibility_query.h"
#include "structure_cluster_portals.h"
#include "frustum_set.h"
#include "view_projection_and_weather.h"
#include "dynamic_lights.h"
#include "structure_location.h"
#include "object_memory_and_update.h"
#include "resource_requests.h"
#include "visible_geometry_add.h"
#include "frustum_projection.h"
#include "camera_observer_motion.h"
#include "visible_clusters.h"
#include "visible_item_list.h"
#include "light_datum.h"
#include "object_datum.h"
#include "object_kinds.h"
#include "model_tag.h"
#include "render_model_tag.h"
#include "structure_geometry.h"
#include "visible_geometry_entries.h"
#include "cluster_marks_storage.h"
#include "cluster_reference_lists.h"
#include "array_sort.h"
#include "ai.h"
#include "port_differences.h"
#include <stddef.h>
#include <xmmintrin.h>

#define k_pi 3.1415927f

#define k_camera_contained_radius 2.5f
#define k_portal_search_minimum_radius 3.0f
#define k_small_instance_radius 0.13f
#define k_small_instance_size_scale 1.75f
#define k_instance_invisible_pixels 25.0f
#define k_instance_fade_width_pixels 7.0f
#define k_opacity_byte_scale 255.0f
#define k_no_transform_table 0xffffffff

enum
{
	k_visibility_word_shift = 5,
	k_visibility_bit_mask = (1 << k_visibility_word_shift) - 1,
	k_opaque = 0xff,
	k_first_person_light_query_limit = 4,
	k_plane_fog_skips_outside_mark_flag = 2  /* in s_plane_fog_definition::flags (fog_records.h) */
};

// Each list reserves its last slot. Lights and shadows share the smaller lists.
enum
{
	k_visibility_query_count = 2,
	k_camera_view_count = 1,
	k_camera_light_limit = 64,
	k_camera_object_limit = 256,
	k_camera_instance_limit = 384,
	k_light_query_cluster_limit = 64,
	k_light_query_light_limit = 1,
	k_light_query_object_limit = 128,
	k_light_query_instance_limit = 96,
	k_light_query_overlap_limit = 256
};

// Returns true if the query recorded the cluster's level index in its visibility bits.
// A query that skips geometry leaves these bits clear even for clusters it reaches.
// @retail 0x1321f0
bool visibility_cluster_is_visible(long cluster_index, s_visible_cluster_bits_view const *query)
{
	return (query->found_cluster_bits[cluster_index >> k_visibility_word_shift] & (1 << (cluster_index & k_visibility_bit_mask))) != 0;
}

// Returns true if the first cluster has the higher level index.
// The two arguments are positions in the query results being sorted.
// @retail 0x134950
bool __stdcall visibility_cluster_sort_compare(long first, long second, void const *context)
{
	s_visible_cluster_collection const *collection = (s_visible_cluster_collection const *)context;
	return collection->clusters[first].index > collection->clusters[second].index;
}

// Finds clusters a sphere reaches through portals. A starting cluster of NONE gives no results.
// A nonpositive radius keeps only the starting cluster. Results must fit 128 slots despite the 512-entry check.
// The order array sorts cluster positions by level index. Only the first camera's volume count is cleared.
// @retail 0x132d60
void visibility_find_clusters_in_sphere(s_visibility_query *query)
{
	real radius = query->radius;
	short clusters[k_maximum_clusters];
	short count = 0;

	if (query->location.cluster_index != NONE)
	{
		if (radius > 0.0f)
		{
			g_cluster_marks_storage.current_cluster_stamp++;
			g_cluster_marks_storage.is_cluster_walk_active = true;
			count = structure_flood_from_sphere(query->location.cluster_index, &query->center, radius,
				k_maximum_clusters, clusters);
			g_cluster_marks_storage.is_cluster_walk_active = false;
		}
		else
		{
			count = 1;
			clusters[0] = query->location.cluster_index;
		}
		// The flood reports every cluster reached, even when the array filled up.
		if (count > k_maximum_clusters)
		{
			count = k_maximum_clusters;
		}
	}

	// Keep the order of discovery in clusters and sort a separate array of indices.
	query->found_clusters->cluster_count = count;
	for (long i = 0; i < query->found_clusters->cluster_count; i++)
	{
		s_visible_cluster_volumes *entry = &query->found_clusters->clusters[i];
		entry->index = clusters[i];
		entry->counts[0] = 0;
		query->found_clusters->order[i] = i;
	}
	c_array_sorter sorter;
	sorter.sort_4byte(query->found_clusters->order, query->found_clusters->cluster_count, visibility_cluster_sort_compare, query->found_clusters);
}

/* An overlap between a view volume of the filter and one of the query. It holds the projected bounds of the
   filter volume, clipped to the query volume's rectangle, and the indices of the query volume and its camera.
   Each overlap reserves space for the unclipped convex hull but uses only the clipped bounds.
   The query only writes these records. No code reads them. */
struct s_volume_overlap
{
	s_projected_frustum projected_frustum;
	long volume_index;
	long camera_index;
};
CHECK_SIZE(s_volume_overlap, 0x9c);
CHECK_OFFSET(s_volume_overlap, volume_index, 0x94);
CHECK_OFFSET(s_volume_overlap, camera_index, 0x98);

// Whether the query keeps items that fail its tests of distance or view. The bit is read as the sign of the low byte,
// so that the compiler keeps the signed shift.
#define QUERY_KEEPS_ALL(query) (((char)(query)->query_flags >> (long)_visibility_query_keeps_all_bit) != 0)

// Adds a bright enough light at most once and marks it only after insertion. Known visible lights
// and searches by level visibility bits skip the sphere test. Queries that keep all items ignore failure.
// A frustum is the whole camera view or the part that reaches a cluster through a portal.
// The frustum test writes whether the sphere is contained back into visible.
// @retail 0x132a30
void visibility_add_light(s_visibility_query *query, long light_index, long cluster_slot, bool visible)
{
	if (light_is_bright_enough(light_index))
	{
		// Keep the stamp test as a separate lookup for the original compiler.
		s_light_datum *light = &((s_light_datum *)g_lights->data)[light_index & k_record_pool_index_mask];
		if (((s_light_datum *)g_lights->data)[light_index & k_record_pool_index_mask].stamp != g_light_marks_storage.stamp)
		{
			if (!visible)
			{
				visible = false;
				point3f center = light->centre;
				real radius = light->radius;
				char intersects = true;
				if (query->query_type == _visibility_query_through_portals)
					intersects = frustum_set_test_sphere(query->found_clusters,
						cluster_slot, &center, radius, &visible);
				else if (query->query_type == _visibility_query_in_sphere)
					intersects = (char)points_are_within_distance(&query->center, &center, query->radius + radius);
				if (!(char)intersects && !QUERY_KEEPS_ALL(query))
					return;
			}
			if (query->lists[_visibility_list_lights]->add(light_index, 0, 0, NONE))
				light_mark_visited(light_index);
		}
	}
}

// Returns the distance between two points, worked out in doubles.
PRIVATE __forceinline real point_get_distance_in_doubles(point3f const *first_point, point3f const *second_point)
{
	double delta_x = (double)first_point->x - second_point->x;
	double delta_y = (double)first_point->y - second_point->y;
	double delta_z = (double)first_point->z - second_point->z;
	return sqrt(delta_z * delta_z + delta_y * delta_y + delta_x * delta_x);
}

// Returns true if the sphere passes the distance or view test. Level visibility bits
// and portal searches with skip_frustum_test always pass. Camera portal searches treat
// passing spheres of radius 2.5 or less as contained.
// Lighting and shadow flags stay true unless a passing sphere misses an enabled filter.
// @retail 0x132e60
bool visibility_sphere_check_against_query(s_visibility_query *query, point3f const *center, real radius,
	c_visible_item_list *filter_list, long item_index, short cluster_slot, bool skip_frustum_test,
	bool *contained, bool *is_lit, bool *casts_shadow)
{
	bool result = true;
	*is_lit = true;
	*casts_shadow = true;
	*contained = false;
	if (query->query_type == _visibility_query_through_portals)
	{
		if (!skip_frustum_test)
			result = frustum_set_test_sphere(query->found_clusters,
				cluster_slot, center, radius, contained);
		else
			result = true;
		// Small objects in a camera view can skip individual part tests.
		if (result && !*contained && query->mode == _visibility_query_camera && radius <= k_camera_contained_radius)
			*contained = true;
	}
	else if (query->query_type == _visibility_query_in_sphere)
	{
		real combined_radius = radius + query->radius;
		vector3f delta;
		vector3d_from_points3d(&query->center, center, &delta);
		result = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k <= combined_radius * combined_radius;
		if (result)
			*contained = point_get_distance_in_doubles(&query->center, center) + radius <= query->radius;
	}
	if (result && filter_list && (query->query_flags & k_visibility_query_has_filter_flag))
	{
		bool found = filter_list->find(item_index) != NONE;
		*casts_shadow = found;
		*is_lit = found;
	}
	return result;
}

// Sets up the query and returns the cluster search method. A camera query with the keeps-all flag uses the
// level's visibility bits. Otherwise, a query with cameras uses portals if its radius is large enough or the
// flags force a portal search. The rest use a sphere.
// @retail 0x132b80
long visibility_query_begin(s_visibility_query *query, long mode, s_planar_camera const *cameras,
	long cluster, long camera_count, dword flags, s_visibility_query *filter, point3f const *center, real radius,
	bool use_plane, real plane_offset)
{
	s_location *location = &query->location;
	location->cluster_index = cluster;
	location->bsp_index = g_scenario_loaded_structure;
	location->leaf_index = NONE;
	query->mode = mode;
	query->query_flags = flags;
	query->camera_count = (short)camera_count;
	query->center = *center;
	query->radius = radius;
	query->plane_offset = plane_offset;
	if (use_plane)
		query->query_flags |= k_visibility_query_has_plane_flag;
	else
		query->query_flags &= ~k_visibility_query_has_plane_flag;
	if (use_plane)
	{
		query->plane = cameras->near_plane;
		query->plane.d += plane_offset;
	}

	void *destination = query->found_clusters->cameras;
	if (cameras != destination)
		memcpy(destination, cameras, camera_count * sizeof(s_planar_camera));
	query->found_clusters->camera_count = (short)camera_count;
	if (cluster == NONE)
		location_find_for_position(location, center);

	query->filter = filter;
	if (filter)
	{
		query->query_flags |= k_visibility_query_has_filter_flag;
		// The clipper updates a first index only if it starts at NONE.
		// Starting at zero leaves every camera pointing at the first record.
		query->overlaps.record_count = 0;
		for (long i = 0; i < k_search_camera_limit; i++)
			query->overlaps.camera_overlap_counts[i] = 0;
		for (long i = 0; i < k_search_camera_limit; i++)
			query->overlaps.first_overlap_indices[i] = 0;
	}

	if (query->mode == _visibility_query_camera && (query->query_flags & k_visibility_query_keeps_all_flag))
		query->query_type = _visibility_query_from_level;
	else if (camera_count && (!(k_portal_search_minimum_radius > radius) ||
		(query->query_flags & k_visibility_query_always_uses_portals_flag)))
		query->query_type = _visibility_query_through_portals;
	else
		query->query_type = _visibility_query_in_sphere;
	return query->query_type;
}

// Allocates a bit vector from the query's pool. Returns NULL for a nonpositive bit count.
// A request that would fill or exceed the pool returns its start without advancing pool_used and can overlap earlier
// allocations. In the PC version a vector larger than the whole pool gets NULL instead.
// @retail 0x1332b0
dword *visibility_allocate_bit_vector(long bit_count, s_visibility_query *query)
{
	dword *result = NULL;
	if (bit_count > 0)
	{
		long word_count = (bit_count + k_visibility_bit_mask) >> k_visibility_word_shift;
		PORT_RETURN_WITH_NOTE_IF(word_count > k_visibility_query_pool_words, NULL, // NULL shows all parts
			"a piece of this level has more than 16,384 parts: all of them are drawn");
		result = query->pool;
		if (query->pool_used + word_count < k_visibility_query_pool_words)
		{
			result = &query->pool[query->pool_used];
			query->pool_used += word_count;
		}
	}
	return result;
}

// Claims a cluster mask, sets the bit for the cluster's position in the query results and returns the mask's
// index. A cluster mask marks the found clusters that one object or instance lies in, one bit per position.
// A full pool returns index zero without setting the bit.
// @retail 0x134300
long visibility_new_cluster_mask(s_visibility_query *query, short cluster_slot)
{
	long index = query->cluster_mask_count++;
	if (index >= 0 && index < k_visibility_cluster_mask_limit)
	{
		query->cluster_masks[index][3] = 0;
		query->cluster_masks[index][2] = 0;
		query->cluster_masks[index][1] = 0;
		query->cluster_masks[index][0] = 0;
		query->cluster_masks[(short)index][cluster_slot >> (long)k_visibility_word_shift] |= 1 << (cluster_slot & k_visibility_bit_mask);
		return index;
	}
	query->cluster_mask_count = k_visibility_cluster_mask_limit;
	return 0;
}

// Empties the query's lists and resets its cluster positions, cluster bits and pools.
// Only the first pool_used words are cleared, even if a reused vector extends farther.
// Cluster masks are cleared on allocation.
// @retail 0x1348e0
void visibility_query_clear(s_visibility_query *query)
{
	query->lists[_visibility_list_clusters]->count = 0;
	query->lists[_visibility_list_lights]->count = 0;
	query->lists[_visibility_list_objects]->count = 0;
	query->lists[_visibility_list_instances]->count = 0;
	memset(query->found_cluster_bits, 0, sizeof(query->found_cluster_bits));
	memset(query->pool, 0, query->pool_used * sizeof(dword));
	query->pool_used = 0;
	query->cluster_mask_count = 0;
	for (long i = 0; i < k_visible_cluster_limit; i++)
	{
		query->found_cluster_positions[i] = NONE;
	}
}

// Packs what the query found out about an item into the k_visible_item_ flags of its list entry.
// @retail 0x132b10
dword visibility_pack_item_flags(bool is_lit, bool casts_shadow, bool is_in_planar_fog, bool is_in_sky,
	bool is_contained, bool is_behind, bool is_in_front)
{
	return (is_in_front ? k_visible_item_is_in_front_flag : 0) |
		(casts_shadow ? k_visible_item_casts_shadow_flag : 0) |
		(is_lit ? k_visible_item_is_lit_flag : 0) |
		(is_contained ? k_visible_item_is_contained_flag : 0) |
		(is_in_planar_fog ? k_visible_item_is_in_planar_fog_flag : 0) |
		(is_in_sky ? k_visible_item_is_in_sky_flag : 0) |
		(is_behind ? k_visible_item_is_behind_flag : 0);
}

// The layout of a 16-bit real in the pixels of a bitmap. real_from_half_float unpacks it for bitmap_decode_pixel.
// The packed exponent occupies the low five bits, below the mantissa.
// Move the sign and mantissa into place and change the exponent bias from 15 to 127.
enum
{
	k_half_sign_shift = 15,
	k_half_exponent_bits = 5,
	k_half_exponent_mask = 0x1f,
	k_half_mantissa_bits = 10,
	k_half_mantissa_mask = 0x3ff,
	k_real_exponent_bits = 8,
	k_half_to_real_bias = 0x70,
	k_half_to_real_mantissa_shift = 13
};

// Converts a packed 16-bit number to a real. All exponents take the same bias adjustment,
// so even an all-zero bit pattern gives a positive value.
// @retail 0x135880
inline real real_from_half_float(word packed)
{
	union u_real_bits
	{
		long bits;
		real decoded_number;
	};
	long packed_bits = packed >> (long)k_half_sign_shift;
	packed_bits = (packed_bits << k_real_exponent_bits) | ((packed & k_half_exponent_mask) + k_half_to_real_bias);
	packed_bits = (packed_bits << k_half_mantissa_bits) | ((packed >> (long)k_half_exponent_bits) & k_half_mantissa_mask);
	u_real_bits result;
	result.bits = packed_bits << k_half_to_real_mantissa_shift;
	return result.decoded_number;
}

// Allocates the query lists and overlap records. A zero size omits the light list or the records.
// Clearing the query requires a light list.
// @retail 0x134980
void visibility_query_allocate(s_visibility_query *query, s_visibility_query_sizes const *sizes, s_visible_cluster_collection *context)
{
	query->found_clusters = context;
	query->sizes = *sizes;
	query->lists[_visibility_list_clusters] = new c_visible_item_list(query->sizes.list_sizes[_visibility_list_clusters]);
	query->lists[_visibility_list_objects] = new c_visible_item_list(query->sizes.list_sizes[_visibility_list_objects]);
	query->lists[_visibility_list_instances] = new c_visible_item_list(query->sizes.list_sizes[_visibility_list_instances]);
	query->lists[_visibility_list_lights] = NULL;
	if (query->sizes.list_sizes[_visibility_list_lights])
	{
		query->lists[_visibility_list_lights] = new c_visible_item_list(query->sizes.list_sizes[_visibility_list_lights]);
	}
	query->pool_used = 0;
	query->cluster_mask_count = 0;
	query->overlaps.records = NULL;
	if (query->sizes.record_count)
	{
		query->overlaps.records = (s_volume_overlap *)operator new(query->sizes.record_count * sizeof(s_volume_overlap));
	}
}

// Frees a query's lists and overlap records.
// @retail 0x134b20
void visibility_query_free(s_visibility_query *query)
{
	delete query->lists[_visibility_list_clusters];
	query->lists[_visibility_list_clusters] = NULL;
	delete query->lists[_visibility_list_lights];
	query->lists[_visibility_list_lights] = NULL;
	delete query->lists[_visibility_list_objects];
	query->lists[_visibility_list_objects] = NULL;
	delete query->lists[_visibility_list_instances];
	query->lists[_visibility_list_instances] = NULL;
	operator delete(query->overlaps.records);
	query->overlaps.records = NULL;
}

// Allocates the shared buffer and two queries, one for the camera and one for lights and shadows.
// @retail 0x131ff0
void visibility_allocate_queries(void)
{
	s_visibility_query_sizes camera_sizes;
	s_visibility_query_sizes light_sizes;
	byte *buffer;

	camera_sizes.camera_limit = k_camera_view_count;
	camera_sizes.list_sizes[_visibility_list_clusters] = k_visible_cluster_limit;
	camera_sizes.list_sizes[_visibility_list_lights] = k_camera_light_limit;
	camera_sizes.list_sizes[_visibility_list_objects] = k_camera_object_limit;
	camera_sizes.list_sizes[_visibility_list_instances] = k_camera_instance_limit;
	camera_sizes.record_count = 0;

	light_sizes.camera_limit = k_search_camera_limit;
	light_sizes.list_sizes[_visibility_list_clusters] = k_light_query_cluster_limit;
	// The light query needs a list to clear, but collects no lights. The last slot always stays free.
	light_sizes.list_sizes[_visibility_list_lights] = k_light_query_light_limit;
	light_sizes.list_sizes[_visibility_list_objects] = k_light_query_object_limit;
	light_sizes.list_sizes[_visibility_list_instances] = k_light_query_instance_limit;
	light_sizes.record_count = k_light_query_overlap_limit;

	// AI and physics can borrow the two adjacent contexts between queries.
	buffer = (byte *)VirtualAlloc(NULL, k_visibility_query_count * sizeof(s_visible_cluster_collection),
		MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	if (!buffer)
	{
		GetLastError();
	}
	g_visibility_query_buffer = buffer;

	visibility_query_allocate(&g_visibility_camera_query, &camera_sizes,
		(s_visible_cluster_collection *)g_visibility_query_buffer);
	visibility_query_allocate(&g_visibility_light_query, &light_sizes,
		(s_visible_cluster_collection *)(g_visibility_query_buffer + sizeof(s_visible_cluster_collection)));
}

// Frees the camera and light queries and their shared buffer.
// @retail 0x1320b0
void visibility_free_queries(void)
{
	visibility_query_free(&g_visibility_camera_query);
	visibility_query_free(&g_visibility_light_query);

	if (g_visibility_query_buffer)
	{
		if (!VirtualFree(g_visibility_query_buffer, 0, MEM_RELEASE))
		{
			GetLastError();
		}
		g_visibility_query_buffer = NULL;
	}
}

/* Moves objects with light transfer entries in their render model to the front of the list.
   Light transfer works out light at each vertex from weights stored with the model. */
// @retail 0x134240
void visibility_move_lit_models_first(s_visibility_query *query)
{
	long kept = 0;
	for (long i = 0; i < query->lists[_visibility_list_objects]->count; i++)
	{
		long object_index = query->lists[_visibility_list_objects]->item_indices[(short)i];
		if (object_index == NONE)
		{
			continue;
		}
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		if (!object || object->definition_index == NONE)
		{
			continue;
		}
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		if (!definition || definition->model_tag_index == NONE)
		{
			continue;
		}
		s_model_tag_view *model =
			(s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
		if (!model || model->render_model_index == NONE)
		{
			continue;
		}
		s_render_model_tag_view *render_model =
			(s_render_model_tag_view *)g_tag_instances[model->render_model_index & k_tag_index_mask].bytes;
		if (render_model->light_transfer_count > 0)
		{
			if (i != kept)
			{
				query->lists[_visibility_list_objects]->swap((short)i, (short)kept);
			}
			kept++;
		}
	}
}

// Maps a value, held between 0 and 1, onto a half turn of a cosine that rises from 0 to 1.
static inline real transition_cosine(real fraction)
{
	real clamped;
	if (0.0f > fraction)
	{
		clamped = 0.0f;
	}
	else if (fraction > 1.0f)
	{
		clamped = 1.0f;
	}
	else
	{
		clamped = fraction;
	}
	return (real)(0.5f - cos(clamped * k_pi) * 0.5f);
}

// Maps a value from 0 to 1 onto a smooth cosine curve, with the result kept between 0 and 1.
// @retail 0x134c50
real cosine_transition_evaluate(real fraction)
{
	return 0.0f > transition_cosine(fraction) ? 0.0f :
		(transition_cosine(fraction) > 1.0f ? 1.0f : transition_cosine(fraction));
}

/* Tells which sides of the query's plane a sphere touches. The plane splits the view into a near and a far
   layer for depth blur. Both sides count if the sphere touches or crosses the plane or the query has none. */
// @retail 0x132fd0
void visibility_get_plane_sides(s_visibility_query const *query, point3f const *center, bool *behind, bool *in_front, real radius)
{
	if (query->query_flags & k_visibility_query_has_plane_flag)
	{
		real distance = plane_distance_to_point(&query->plane, center);

		*in_front = false;
		*behind = false;
		if (0.0f > distance)
		{
			*behind = true;
		}
		if (distance > 0.0f)
		{
			*in_front = true;
		}
		if ((real)fabs(distance) <= radius)
		{
			*in_front = true;
			*behind = true;
		}
	}
	else
	{
		*in_front = true;
		*behind = true;
	}
}

// To form the render flags, align the lighting, shadow and back-plane bits with the front-plane bit, then shift all
// four down. The sky bit shifts up.
enum
{
	k_lighting_alignment_shift = 2,
	k_plane_flags_shift = 9,
	k_sky_flag_shift = 5,
	k_lighting_and_behind_mask = (k_visible_item_is_lit_flag | k_visible_item_casts_shadow_flag |
		k_visible_item_is_behind_flag) >> k_lighting_alignment_shift
};


// Copies lighting, shadow, plane-side and sky flags into their render positions. The two planar fog flags
// are independent. Geometry can carry both when the view draws the fog without separate layers.
// @retail 0x1332f0
dword visibility_get_geometry_flags(s_visibility_query const *query, word flags)
{
	dword result = ((((flags >> (long)k_lighting_alignment_shift) & k_lighting_and_behind_mask) |
		(flags & k_visible_item_is_in_front_flag)) >> k_plane_flags_shift) |
		((flags & k_visible_item_is_in_sky_flag) << k_sky_flag_shift);

	if (QUERY_KEEPS_ALL(query))
	{
		result |= VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit);
	}
	if (g_render_view_storage.view_context.fog_mode == _fog_mode_plane)
	{
		// Mark geometry outside the fog only when the viewer is outside too and the fog's tag does not skip the mark.
		// The first byte of the tag is the low byte of s_plane_fog_definition::flags.
		if (g_render_view_storage.view_context.plane_tag_index != NONE &&
			g_render_view_storage.view_context.plane_viewer_depth == 0.0f &&
			!(flags & k_visible_item_is_in_planar_fog_flag) &&
			!(g_tag_instances[g_render_view_storage.view_context.plane_tag_index & k_tag_index_mask].bytes[
				(long)offsetof(s_plane_fog_definition, flags)] & k_plane_fog_skips_outside_mark_flag))
		{
			result |= VISIBLE_ENTRY_FLAG(_visible_entry_is_outside_planar_fog_bit);
		}
		if (!g_render_view_storage.view_context.draws_layers_with_plane || (flags & k_visible_item_is_in_planar_fog_flag))
		{
			result |= VISIBLE_ENTRY_FLAG(_visible_entry_is_in_planar_fog_bit);
		}
	}

	return result;
}

// Adds an object to the query or updates its cluster mask and fog and sky flags. Each mask bit gives a cluster's
// position in the query. Only objects with lightmap models that need further part tests get a mask.
// Sky objects skip the portal frustum test.
// @retail 0x133050
void visibility_add_object(s_visibility_query *query, long object_index, short cluster_slot, bool is_in_planar_fog, bool is_in_sky)
{
	if (g_object_search_marks.marks[object_index & k_record_pool_index_mask] != g_object_search_marks.stamp)
	{
		bool is_lit = true;
		bool casts_shadow = true;
		bool contained = true;
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);

		// Reuse one pointer for the filter query and its object list for the original compiler.
		c_visible_item_list *filter = (c_visible_item_list *)query->filter;
		if (filter)
			filter = ((s_visibility_query *)filter)->lists[_visibility_list_objects];

		// Lights and shadows use a different bounding sphere from the camera.
		point3f const *center;
		real radius;
		if (query->mode == _visibility_query_camera)
		{
			center = &object->bounds_center;
			radius = object->bounds_radius;
		}
		else
		{
			center = &object->dynamic_light_sphere_center;
			radius = object->dynamic_light_sphere_radius;
		}

		// A filter miss clears both lighting flags. The object can also disable shadows in light and shadow queries.
		bool visible = visibility_sphere_check_against_query(query, center, radius, filter, object_index,
			cluster_slot, is_in_sky, &contained, &is_lit, &casts_shadow) || QUERY_KEEPS_ALL(query);
		if (query->mode != _visibility_query_camera && casts_shadow)
			casts_shadow = !(object->object_flags & k_object_shadow_disabled);

		// Save the plane tests and any cluster mask. Mark the object visited only after insertion.
		if (visible)
		{
			bool in_front;
			bool behind;
			visibility_get_plane_sides(query, center, &behind, &in_front, radius);
			dword flags = visibility_pack_item_flags(is_lit, casts_shadow, is_in_planar_fog,
				is_in_sky, contained, behind, in_front);
			long mask_index = NONE;
			if (!(flags & k_visible_item_is_contained_flag) && OBJECT_HAS_LIGHTMAP_MODELS(object))
				mask_index = visibility_new_cluster_mask(query, cluster_slot);
			if (query->lists[_visibility_list_objects]->add(object_index, (short)flags, 0, (short)mask_index))
				object_mark_once(object_index);
		}
	}
	else
	{
		// On later visits, update any cluster mask without retesting the sphere.
		c_visible_item_list *list = query->lists[_visibility_list_objects];
		short index = NONE;
		bool found = false;
		for (long i = 0; i < list->count && !found; i++)
		{
			found = list->item_indices[(short)i] == object_index;
			index = (short)i;
		}
		if (!(list->item_flags[index] & k_visible_item_is_contained_flag))
		{
			short mask_index = list->cluster_mask_indices[index];
			if (mask_index != NONE)
				query->cluster_masks[mask_index][cluster_slot >> (long)k_visibility_word_shift] |= 1 << (cluster_slot & k_visibility_bit_mask);
		}

		// Fog and sky membership accumulate across clusters. Keep the separate
		// searches so the compiler reloads the list for each flag.
		if (is_in_planar_fog)
		{
			list = query->lists[_visibility_list_objects];
			for (long i = 0; i < list->count; i++)
			{
				if (list->item_indices[(short)i] == object_index)
				{
					short *flags = &list->item_flags[(short)i];
					*flags |= k_visible_item_is_in_planar_fog_flag;
					break;
				}
			}
		}

		if (is_in_sky)
		{
			list = query->lists[_visibility_list_objects];
			for (long i = 0; i < list->count; i++)
			{
				if (list->item_indices[(short)i] == object_index)
				{
					short *flags = &list->item_flags[(short)i];
					*flags |= k_visible_item_is_in_sky_flag;
					break;
				}
			}
		}
	}
}

// Submits each cluster for drawing and estimates its pixel diameter from the sphere around its box.
// The calculation uses the absolute depth of the box center, with a minimum of 0.1 units.
// @retail 0x133390
void visibility_submit_clusters(s_visibility_query const *query)
{
	c_visible_item_list *cluster_list = query->lists[_visibility_list_clusters];
	for (long list_index = 0; list_index < cluster_list->count; list_index++)
	{
		dword geometry_flags = visibility_get_geometry_flags(query, cluster_list->item_flags[(short)list_index]);
		long cluster_index = cluster_list->item_indices[(short)list_index];
		// A byte of all ones must widen back to NONE.
		short found_index = ((signed char const *)query->found_cluster_positions)[(short)cluster_index];
		s_level_cluster const *cluster = &g_loaded_level_section->clusters[cluster_index];
		point3f center;
		real_point3d_set(&center, (cluster->bounds[0][0] + cluster->bounds[0][1]) * 0.5f,
			(cluster->bounds[1][0] + cluster->bounds[1][1]) * 0.5f,
			(cluster->bounds[2][0] + cluster->bounds[2][1]) * 0.5f);
		point3f corner;
		corner.x = cluster->bounds[0][1];
		corner.y = cluster->bounds[1][1];
		corner.z = cluster->bounds[2][1];
		vector3f extent;
		vector3d_from_points3d(&center, &corner, &extent);
		real bounding_radius = sqrt(extent.k * extent.k + extent.j * extent.j + extent.i * extent.i);
		real view_depth = center.y * g_render_view_storage.projection.camera.world_y_axis.k +
			center.x * g_render_view_storage.projection.camera.world_x_axis.k +
			center.z * g_render_view_storage.projection.camera.world_z_axis.k +
			g_render_view_storage.projection.camera.world_origin.z;
		if (!(view_depth >= 0.0f))
			view_depth = 0.0f - view_depth;
		if (!(view_depth > k_visibility_minimum_depth))
			view_depth = k_visibility_minimum_depth;
		real screen_size = (g_render_view_storage.projection.scale.y / view_depth) * bounding_radius * 2.0f;
		// A cluster has no model, transform, override material or depth group. Those arguments stay empty.
		visible_geometry_add(cluster_index, geometry_flags | VISIBLE_ENTRY_FLAG(_visible_entry_tests_parts_bit),
			NONE, NONE, 0, NONE, 0, NULL,
			found_index, k_opaque, NULL, NONE, screen_size, NONE, NONE, false, false,
			false, 0.0f, 0.0f, 0.0f, 0, g_real_math_origin3d, 0.0f);
		cluster_list = query->lists[_visibility_list_clusters];
	}
}

// Submits instances of level geometry for drawing. They fade out as their diameter falls from 32 to 25 pixels.
// Instances with a radius below 0.13 units count as 1.75 times as large. Fully faded instances are marked and skipped.
// @retail 0x133520
void __stdcall visibility_submit_instances(s_visibility_query *query)
{
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	long list_index = 0;
	while (list_index < query->lists[_visibility_list_instances]->count)
	{
		long instance_index = (short)query->lists[_visibility_list_instances]->item_indices[(short)list_index];
		s_structure_geometry_instance *instance = &bsp->instances[(short)instance_index];
		dword geometry_flags = visibility_get_geometry_flags(query,
			query->lists[_visibility_list_instances]->item_flags[(short)list_index]);
		point3f const *bounds_center = &instance->center;
		real view_depth = bounds_center->z * g_render_view_storage.projection.camera.world_z_axis.k +
			bounds_center->y * g_render_view_storage.projection.camera.world_y_axis.k +
			bounds_center->x * g_render_view_storage.projection.camera.world_x_axis.k +
			g_render_view_storage.projection.camera.world_origin.z;
		if (!(view_depth >= 0.0f))
			view_depth = 0.0f - view_depth;
		if (!(view_depth > k_visibility_minimum_depth))
			view_depth = k_visibility_minimum_depth;

		// Count small instances as larger for fading and material detail.
		real screen_size = (instance->radius / view_depth) * g_render_view_storage.projection.scale.y * 2.0f;
		short cluster_mask_index = query->lists[_visibility_list_instances]->cluster_mask_indices[(short)list_index];
		if (instance->radius < k_small_instance_radius)
			screen_size *= k_small_instance_size_scale;
		real opacity = (screen_size - k_instance_invisible_pixels) * (1.0f / k_instance_fade_width_pixels);
		if (0.0f > opacity)
			opacity = 0.0f;
		else
		{
			real unclamped_opacity = opacity;
			opacity = 1.0f;
			if (!(unclamped_opacity > 1.0f))
				opacity = unclamped_opacity;
		}

		// Skip fully faded geometry but leave a flag on the query result.
		byte opacity_byte = (byte)(long)(opacity * k_opacity_byte_scale);
		if (!(query->lists[_visibility_list_instances]->item_flags[(short)list_index] &
			k_visible_item_is_contained_flag))
			geometry_flags |= VISIBLE_ENTRY_FLAG(_visible_entry_tests_parts_bit);
		else
			geometry_flags |= VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit);
		if (opacity_byte > 0)
		{
			visible_geometry_add(0, geometry_flags | VISIBLE_ENTRY_FLAG(_visible_entry_is_instance_bit) |
				VISIBLE_ENTRY_FLAG(_visible_entry_has_cluster_mask_bit),
				NONE, k_no_transform_table, 0, instance_index,
				0, NULL, cluster_mask_index, opacity_byte, &instance->transform, NONE, screen_size, NONE, NONE,
				false, false, false, 0.0f, 0.0f, 0.0f, 0, bounds_center, instance->radius);
		}
		else
			query->lists[_visibility_list_instances]->item_flags[(short)list_index] |= k_visible_item_is_faded_out_flag;
		list_index++;
	}
}

// Returns true if it appends the item with its flags and cluster mask index.
// The last slot stays free. If no other slot is available, the function returns false.
// Inline c_visible_item_list::add with a zero unused value to match the original's code.
__forceinline bool visibility_append(c_visible_item_list *list, long index, short flags, short cluster_mask_index)
{
	if ((word)list->count < list->maximum_count - 1)
	{
		list->item_indices[(word)list->count] = index;
		list->item_flags[(word)list->count] = flags;
		list->unused_values[(word)list->count] = 0;
		list->cluster_mask_indices[(word)list->count] = cluster_mask_index;
		list->count++;
		return true;
	}
	return false;
}

// Returns the instances that the query's filter has found, or NULL without a filter.
static inline c_visible_item_list *visibility_filter_instance_list(s_visibility_query const *query)
{
	if (!query->filter)
		return NULL;
	return query->filter->lists[_visibility_list_instances];
}

// Builds the cluster and instance lists from the clusters the search reaches.
// A query that skips geometry leaves both lists empty and records no cluster bits or positions.
// Otherwise it records every reached cluster in found_cluster_bits and found_cluster_positions. Only clusters with geometry enter
// the cluster list. If the filter misses such a cluster, this pass also skips its instances there.
// @retail 0x134390
void __stdcall visibility_gather_clusters_and_instances(s_visibility_query *query)
{
	if (query->query_flags & k_visibility_query_skips_geometry_flag)
		return;

	// Record every reached cluster before filtering the geometry it contains.
	for (long i = 0; (short)i < query->found_clusters->cluster_count; i++)
	{
		s_visible_cluster_volumes *item = &query->found_clusters->clusters[(short)i];
		s_level_cluster *cluster = &g_loaded_level_section->clusters[item->index];
		query->found_cluster_bits[item->index >> (long)k_visibility_word_shift] |= 1 << (item->index & k_visibility_bit_mask);
		// Each cleared long holds four one-byte positions in the result array.
		((byte *)query->found_cluster_positions)[item->index] = (byte)i;

		// Even a cluster without geometry can contain instances. Only its own
		// geometry needs the bounding sphere and plane test here.
		if (cluster->section.info.subpart_count > 0)
		{
			long cluster_index = item->index;
			s_level_cluster *bounds = &g_loaded_level_section->clusters[cluster_index];
			point3f center;
			real_point3d_set(&center, (bounds->bounds[0][0] + bounds->bounds[0][1]) * 0.5f,
				(bounds->bounds[1][0] + bounds->bounds[1][1]) * 0.5f, (bounds->bounds[2][0] + bounds->bounds[2][1]) * 0.5f);
			point3f corner;
			real_point3d_set(&corner, bounds->bounds[0][1], bounds->bounds[1][1], bounds->bounds[2][1]);
			vector3f extent;
			vector3d_from_points3d(&center, &corner, &extent);
			bool behind;
			bool in_front;
			visibility_get_plane_sides(query, &center, &behind, &in_front, sqrt(length_sq3f(&extent)));

			// A missed cluster skips its instances here. Other clusters can still supply them.
			if (query->filter && (query->query_flags & k_visibility_query_has_filter_flag))
			{
				c_visible_item_list *list = query->filter->lists[_visibility_list_clusters];
				short index = NONE;
				for (long j = 0; j < (word)list->count; j++)
				{
					if (list->item_indices[j] == cluster_index)
					{
						index = (short)j;
						break;
					}
				}
				if (index == NONE)
					continue;
			}

			// The compiler needs the cluster insertion written out here.
			short flags = (cluster_contains_fog(cluster_index, g_render_view_storage.view_context.plane_tag_index) ?
				k_visible_item_is_in_planar_fog_flag : 0) |
				(behind ? k_visible_item_is_behind_flag : 0) |
				(k_visible_item_is_lit_flag | k_visible_item_casts_shadow_flag);
			c_visible_item_list *list = query->lists[_visibility_list_clusters];
			if ((word)list->count < list->maximum_count - 1)
			{
				list->item_indices[(word)list->count] = cluster_index;
				list->item_flags[(word)list->count] = (in_front ? k_visible_item_is_in_front_flag : 0) | flags;
				list->unused_values[(word)list->count] = 0;
				list->cluster_mask_indices[(word)list->count] = NONE;
				list->count++;
			}
		}

		// Test new instances with subparts and record their clusters in masks for later part tests.
		for (long j = 0; j < cluster->instance_count; j++)
		{
			word instance_index = cluster->instance_indices[j];
			s_structure_bsp_tag *current_bsp = g_loaded_level_section;
			s_structure_geometry_instance *instance = &current_bsp->instances[instance_index];
			s_structure_instance_definition *definition = TABLE_ENTRY(s_structure_instance_definition,
				current_bsp->instance_definitions, instance->definition_index);
			if (g_cluster_marks_storage.instance_visit_stamps[(short)instance_index] != g_cluster_marks_storage.current_instance_stamp)
			{
				c_visible_item_list *filter = visibility_filter_instance_list(query);
				if (definition->section.info.subpart_count > 0)
				{
					bool contained, is_lit, casts_shadow;
					if (visibility_sphere_check_against_query(query, &instance->center, instance->radius,
						filter, instance_index, (short)i, false, &contained, &is_lit, &casts_shadow) ||
						QUERY_KEEPS_ALL(query))
					{
						long mask_index = NONE;
						bool behind;
						bool in_front;
						visibility_get_plane_sides(query, &instance->center, &behind, &in_front, instance->radius);
						short flags = (cluster_contains_fog(item->index, g_render_view_storage.view_context.plane_tag_index) ?
							k_visible_item_is_in_planar_fog_flag : 0) |
							(in_front ? k_visible_item_is_in_front_flag : 0) |
							(casts_shadow ? k_visible_item_casts_shadow_flag : 0) |
							(is_lit ? k_visible_item_is_lit_flag : 0) |
							(contained ? k_visible_item_is_contained_flag : 0) |
							(behind ? k_visible_item_is_behind_flag : 0);
						if (!(flags & k_visible_item_is_contained_flag))
							mask_index = visibility_new_cluster_mask(query, (short)i);
						if (visibility_append(query->lists[_visibility_list_instances], instance_index,
							flags, (short)mask_index))
							g_cluster_marks_storage.instance_visit_stamps[(short)instance_index] =
								g_cluster_marks_storage.current_instance_stamp;
					}
				}
			}
			else
			{
				// A new cluster can add fog even when the whole instance is visible.
				c_visible_item_list *list = query->lists[_visibility_list_instances];
				short index = NONE;
				bool found = false;
				for (long k = 0; k < list->count && !found; k++)
				{
					found = list->item_indices[(short)k] == instance_index;
					index = (short)k;
				}
				if (!(list->item_flags[index] & k_visible_item_is_contained_flag))
				{
					short mask_index = list->cluster_mask_indices[index];
					query->cluster_masks[mask_index][(short)i >> (long)k_visibility_word_shift] |= 1 << ((short)i & k_visibility_bit_mask);
				}
				if (cluster_contains_fog(item->index, g_render_view_storage.view_context.plane_tag_index))
					query->lists[_visibility_list_instances]->item_flags[index] |= k_visible_item_is_in_planar_fog_flag;
			}
		}
	}
}

/* Returns the current object or light index and advances *next. An empty chain returns NONE. */
__forceinline long visibility_next(s_record_pool *pool, long *next)
{
	long result;
	if (*next != NONE)
	{
		s_data_reference *link = (s_data_reference *)(pool->data + (*next & k_record_pool_index_mask) * pool->size);
		long following = link->next_reference_index;
		if (following != NONE)
			_mm_prefetch((char const *)(pool->data + (following & k_record_pool_index_mask) * pool->size), _MM_HINT_T0);
		*next = following;
		result = link->data_index;
	}
	else
		result = NONE;
	return result;
}

// Collects colliding and noncolliding objects. Only cameras collect lights.
// A camera in a cluster can also collect first-person lights outside all clusters.
// Once it finds a cluster, the camera can add sky cluster objects without the portal frustum test.
// @retail 0x132220
void __stdcall visibility_gather_objects_and_lights(s_visibility_query *query)
{
	short sky_cluster = NONE;
	for (long i = 0; i < query->found_clusters->cluster_count; i++)
	{
		s_visible_cluster_collection *context = query->found_clusters;
		s_visible_cluster_volumes *entry = &context->clusters[i];
		long cluster = entry->index;
		bool is_in_planar_fog = cluster_contains_fog(cluster, g_render_view_storage.view_context.plane_tag_index);
		long next;
		long index;
		// The machines-only restriction applies to colliding objects in ordinary clusters.
// The separate sky walk accepts all object types.
		if (!(query->query_flags & k_visibility_query_skips_objects_flag))
		{
			next = g_partition_colliding_storage.cluster_first_data_references[cluster];
			for (index = visibility_next(g_partition_colliding_storage.data_references, &next);
				index != NONE; index = visibility_next(g_partition_colliding_storage.data_references, &next))
			{
				if (!(query->query_flags & k_visibility_query_only_colliding_machines_flag) ||
					OBJECT_DATUM_AT(index)->object_type == _object_kind_machine)
					visibility_add_object(query, index, (short)i, is_in_planar_fog, false);
			}
			next = g_partition_noncolliding_storage.cluster_first_data_references[entry->index];
			for (index = visibility_next(g_partition_noncolliding_storage.data_references, &next);
				index != NONE; index = visibility_next(g_partition_noncolliding_storage.data_references, &next))
				visibility_add_object(query, index, (short)i, is_in_planar_fog, false);
		}

		// Only a camera needs the lights that affect this cluster.
		if (query->mode == _visibility_query_camera && !(query->query_flags & k_visibility_query_skips_lights_flag))
		{
			next = g_light_visibility_clusters.cluster_first_data_references[entry->index];
			for (index = visibility_next(g_light_visibility_clusters.data_references, &next);
				index != NONE; index = visibility_next(g_light_visibility_clusters.data_references, &next))
				visibility_add_light(query, index, i, false);
		}

		// Remember the sky cluster for a separate walk after the ordinary clusters.
		if (sky_cluster == NONE && query->mode == _visibility_query_camera &&
			g_render_view_storage.view_context.sky_has_render_model &&
			g_render_view_storage.view_context.sky_index != NONE &&
			g_scenario_loaded_structure != NONE)
		{
			s_structure_bsp_tag *bsp = g_loaded_level_section;
			if (bsp->sky_cluster_count > 0)
				sky_cluster = bsp->sky_clusters[g_render_view_storage.view_context.sky_index];
		}
	}

	// A light that follows the first-person camera can be outside every cluster.
	if (query->mode == _visibility_query_camera && !(query->query_flags & k_visibility_query_skips_lights_flag) &&
		query->location.cluster_index != NONE)
	{
		long indices[k_first_person_light_query_limit];
		long count = lights_collect_first_person(g_render_view_storage.view_context.view_index,
			indices,
			k_first_person_light_query_limit);
		for (long i = 0; i < count; i++)
		{
			long index = indices[i];
			// The light's cluster is looked up separately from its stamp to match the original's code.
			s_light_datum *light = &((s_light_datum *)g_lights->data)[index & k_record_pool_index_mask];
			if (((s_light_datum *)g_lights->data)[index & k_record_pool_index_mask].location.cluster_index == NONE &&
				light_is_bright_enough(index) && light->stamp != g_light_marks_storage.stamp)
			{
				if (query->lists[_visibility_list_lights]->add(index, 0, 0, NONE))
					light_mark_visited(index);
			}
		}
	}

	// Sky objects bypass the portal sphere test.
	if (sky_cluster != NONE && !(query->query_flags & k_visibility_query_skips_objects_flag))
	{
		long next = g_partition_colliding_storage.cluster_first_data_references[sky_cluster];
		long index;
		for (index = visibility_next(g_partition_colliding_storage.data_references, &next);
			index != NONE; index = visibility_next(g_partition_colliding_storage.data_references, &next))
			visibility_add_object(query, index, NONE, false, true);
		next = g_partition_noncolliding_storage.cluster_first_data_references[sky_cluster];
		for (index = visibility_next(g_partition_noncolliding_storage.data_references, &next);
			index != NONE; index = visibility_next(g_partition_noncolliding_storage.data_references, &next))
			visibility_add_object(query, index, NONE, false, true);
	}
}

/* Read the camera's volume count and first index from the start of the cluster record
   to match the original's code. The index is valid only for a positive count. */
#define CLUSTER_VOLUME_COUNT(cluster, camera) \
	(((short const *)(cluster))[(camera) + (long)(offsetof(s_visible_cluster_volumes, counts) / sizeof(short))])
#define CLUSTER_FIRST_VOLUME(cluster, camera) \
	(((short const *)(cluster))[(camera) + (long)(offsetof(s_visible_cluster_volumes, heads) / sizeof(short))])

// Records where the filter's view volumes overlap those of one query camera in a shared cluster.
// Returns true only if at least one pair overlaps and all pairs are tested. Running out of space
// leaves earlier records intact. filter_camera must be zero.
// @retail 0x132780
bool visibility_volumes_clip_in_cluster(s_visible_cluster_collection const *filter_context,
	s_visible_cluster_collection const *query_context,
	long query_order, long filter_camera, long maximum_count, long filter_order, long query_camera,
	s_volume_overlap_records *overlaps)
{
	// Taking these addresses keeps the arguments on the stack for the original compiler.
	(void)&filter_context;
	(void)&query_context;
	(void)&query_order;
	(void)&filter_camera;
	(void)&maximum_count;
	s_visible_cluster_volumes const *filter_cluster = &filter_context->clusters[filter_context->order[filter_order]];
	s_visible_cluster_volumes const *query_cluster = &query_context->clusters[query_context->order[query_order]];
	bool has_overlap = false;
	for (long query_volume_index = 0; query_volume_index < CLUSTER_VOLUME_COUNT(query_cluster, query_camera); query_volume_index++)
	{
		s_view_volume const *query_volume = TABLE_ENTRY(s_view_volume const, query_context->volumes,
			CLUSTER_FIRST_VOLUME(query_cluster, query_camera) + query_volume_index);
		for (long filter_volume_index = 0;
			filter_volume_index < CLUSTER_VOLUME_COUNT(filter_cluster, filter_camera); filter_volume_index++)
		{
			// The caller filters against camera zero, the player's view.
			s_view_volume const *filter_volume = TABLE_ENTRY(s_view_volume const, filter_context->volumes,
				CLUSTER_FIRST_VOLUME(filter_cluster, 0) + filter_volume_index);
			if (overlaps->record_count >= maximum_count)
				return false;
			s_volume_overlap *overlap = TABLE_ENTRY(s_volume_overlap, overlaps->records, overlaps->record_count);
			// Projection reads the filter volume as a frustum and the query volume as clip bounds.
			if (frustum_project_onto_view((s_view_frustum const *)filter_volume,
				(s_planar_camera_view *)TABLE_ENTRY(s_planar_camera const, query_context->cameras, query_volume->camera_index),
				(s_projection_clip_bounds const *)query_volume, &overlap->projected_frustum, false))
			{
				long record_index = overlaps->record_count++;
				overlap->volume_index = CLUSTER_FIRST_VOLUME(query_cluster, query_camera) + query_volume_index;
				overlap->camera_index = query_camera;
				if (overlaps->first_overlap_indices[query_camera] == NONE)
					overlaps->first_overlap_indices[query_camera] = record_index;
				overlaps->camera_overlap_counts[query_camera]++;
				has_overlap = true;
			}
		}
	}
	return has_overlap;
}

// Records projected overlaps in clusters shared by the query and its filter, up to the record limit.
// Both order arrays follow increasing cluster index, so one pass suffices.
// @retail 0x132900
void visibility_intersect_queries(s_visibility_query *query,
	s_visible_cluster_collection const *query_context, s_visible_cluster_collection const *filter_context)
{
	// Taking these addresses keeps the arguments on the stack for the original compiler.
	(void)&query;
	(void)&filter_context;
	long query_order = 0;
	long filter_order = 0;
	while (query_order < query_context->cluster_count && filter_order < filter_context->cluster_count)
	{
		s_visible_cluster_volumes const *query_cluster = &query_context->clusters[query_context->order[query_order]];
		s_visible_cluster_volumes const *filter_cluster = &filter_context->clusters[filter_context->order[filter_order]];
		short cluster_index = query_cluster->index;
		if (filter_cluster->index > cluster_index)
			query_order++;
		else if (filter_cluster->index < cluster_index)
			filter_order++;
		else
		{
			if (filter_cluster->counts[0] > 0)
			{
				for (long query_camera = 0; query_camera < query_context->camera_count; query_camera++)
				{
					// Indexing counts through a short pointer preserves the code here and in visibility_query_run.
					if (((short const *)query_cluster->counts)[query_camera] > 0)
						visibility_volumes_clip_in_cluster(filter_context, query_context, query_order, 0,
							query->sizes.record_count, filter_order, query_camera, &query->overlaps);
				}
			}
			query_order++;
			filter_order++;
		}
	}
}

// Finds what a camera sees, a light reaches or a shadow may fall on. Returns the current query for drawing.
// Reusing the query overwrites its results. Lights and shadows share one query and can use the camera's results
// to filter geometry. Objects and instances absent from their filter lists can still enter unlit and without shadows.
// Only a sphere search tests distance from center against radius. For cluster NONE, portal and sphere searches
// look up the cluster at center. A search by level visibility bits uses the supplied cluster and finds none.
// @retail 0x1320f0
s_visibility_query *visibility_query_run(long mode, long flags, s_planar_camera const *cameras, long camera_count,
	point3f const *center, real radius, s_visibility_query *filter, bool use_plane, real plane_offset, long cluster)
{
	s_visibility_query *query = &g_visibility_camera_query;
	if (mode != _visibility_query_camera)
		query = &g_visibility_light_query;
	long query_type = visibility_query_begin(query, mode, cameras, cluster, camera_count, flags,
		filter, center, radius, use_plane, plane_offset);
	g_visible_geometry.list.query = query;
	visibility_query_clear(query);

	// Only a filtered portal search records projected overlaps.
	switch (query_type)
	{
	case _visibility_query_through_portals:
		visibility_find_clusters_through_portals(camera_count, cameras, query->location.cluster_index, query->found_clusters);
		if (query->filter)
			visibility_intersect_queries(query, query->found_clusters, query->filter->found_clusters);
		break;
	case _visibility_query_in_sphere:
		visibility_find_clusters_in_sphere(query);
		break;
	case _visibility_query_from_level:
		visibility_find_potential_clusters(cluster, query->found_clusters, cameras);
		break;
	}

	// Each pass has its own visit stamp so a shared item enters the results once.
	g_cluster_marks_storage.current_instance_stamp++;
	g_cluster_marks_storage.is_instance_walk_active = true;
	visibility_gather_clusters_and_instances(query);
	g_cluster_marks_storage.is_instance_walk_active = false;

	g_object_search_marks.stamp++;
	g_object_search_marks.active = true;
	g_light_marks_storage.stamp++;
	g_light_marks_storage.active = true;
	visibility_gather_objects_and_lights(query);
	g_object_search_marks.active = false;
	g_light_marks_storage.active = false;
	return query;
}

s_visibility_query g_visibility_camera_query;
s_visibility_query g_visibility_light_query;
