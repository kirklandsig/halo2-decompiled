// @flags /O2 /arch:SSE /Gr
/* The visibility query: finds the clusters of the level that a camera, a light or the shadow of an object
   reaches, then the geometry instances, objects and lights in them, and hands the clusters and instances to
   the list of visible geometry. */
#include "object_masks_storage.h"
#include "object_tag_definitions.h"
#include "material_records_storage.h"
#include "light_visibility_storage.h"
#include "partition_colliding_storage.h"
#include "partition_noncolliding_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"
#include "light_marks_storage.h"

#include "base_definitions.h"
#include "fog_state.h"
#include "visibility_storage.h"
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
#include "index_cache_storage.h"

#define k_pi 3.14159265359f

struct s_visible_cluster_bits_view
{
	byte unknown000[0x21c];
	dword flags[1];
};

// Tells whether a cluster is among those that a visibility query found.
// @retail 0x1321f0
bool visibility_cluster_is_visible(long index, s_visible_cluster_bits_view const *data)
{
	return (data->flags[index >> 5] & (1 << (index & 31))) != 0;
}

enum { k_sphere_cluster_limit = 512 };

// Tells whether the first of two found clusters has the higher index, for the sort of the found clusters.
// @retail 0x134950
bool __stdcall visibility_cluster_sort_compare(long a, long b, void const *context)
{
	s_visible_cluster_collection const *data = (s_visible_cluster_collection const *)context;
	return data->clusters[a].index > data->clusters[b].index;
}

#include "cluster_marks_storage.h"
#include "array_sort.h"

// Finds the clusters that a sphere reaches through the portals and sorts them by cluster index. A nonpositive
// radius keeps just the starting cluster. The clusters get no view volumes, though only the count for the first
// camera is cleared.
// @retail 0x132d60
void visibility_find_clusters_in_sphere(s_bit_vector_pool *data)
{
	real radius = data->radius;
	short clusters[k_sphere_cluster_limit];
	short count = 0;

	if (data->location.cluster_index != NONE)
	{
		if (radius > 0.0f)
		{
			g_cluster_marks_storage.current_cluster_stamp++;
			g_cluster_marks_storage.is_cluster_walk_active = true;
			count = structure_flood_from_sphere(data->location.cluster_index, &data->center, radius, k_sphere_cluster_limit, clusters);
			g_cluster_marks_storage.is_cluster_walk_active = false;
		}
		else
		{
			count = 1;
			clusters[0] = data->location.cluster_index;
		}
		if (count > k_sphere_cluster_limit)
		{
			count = k_sphere_cluster_limit;
		}
	}

	data->context->cluster_count = count;
	for (long i = 0; i < data->context->cluster_count; i++)
	{
		s_visible_cluster_volumes *entry = &data->context->clusters[i];
		entry->index = clusters[i];
		entry->counts[0] = 0;
		data->context->order[i] = i;
	}
	c_array_sorter sorter;
	sorter.sort_4byte(data->context->order, data->context->cluster_count, visibility_cluster_sort_compare, data->context);
}

/* The projected bounds of a filter volume, clipped to the query volume's rectangle, and the indices of
   the query volume and its camera. The projection here does not build a hull. */
struct s_volume_overlap
{
	byte projected_frustum[0x94];
	long volume_index;
	long camera_index;
};
CHECK_SIZE(s_volume_overlap, 0x9c);

/* With this flag a query keeps items out of its reach. */
#define QUERY_KEEPS_ALL(query) (((char)(query)->query_flags >> 7) != 0)

// Adds a bright enough light once per query. section_index is the place of its cluster among the found ones.
// With visible set its sphere is not tested.
// @retail 0x132a30
void visibility_add_light(s_bit_vector_pool *data, long index, long section_index, bool visible)
{
	if (light_is_bright_enough(index))
	{
		s_light_datum *light = &((s_light_datum *)g_lights->data)[index & 0xffff];
		if (((s_light_datum *)g_lights->data)[index & 0xffff].stamp != g_light_marks_storage.stamp)
		{
			if (!visible)
			{
				visible = false;
				point3f center = light->centre;
				real radius = light->radius;
				char intersects = true;
				if (data->query_type == _visibility_query_through_portals)
					intersects = frustum_set_test_sphere((s_frustum_set_view *)data->context, section_index, &center, radius, &visible);
				else if (data->query_type == _visibility_query_in_sphere)
					intersects = (char)points_are_within_distance(&data->center, &center, data->radius + radius);
				if (!(char)intersects && !QUERY_KEEPS_ALL(data))
					return;
			}
			if (data->lists[1]->add(index, 0, 0, NONE))
				light_mark_visited(index);
		}
	}
}

PRIVATE __forceinline real point_get_distance_in_doubles(point3f const *first_point, point3f const *second_point)
{
	double delta_x = (double)first_point->x - second_point->x;
	double delta_y = (double)first_point->y - second_point->y;
	double delta_z = (double)first_point->z - second_point->z;
	return sqrt(delta_z * delta_z + delta_y * delta_y + delta_x * delta_x);
}

// Returns whether the sphere is in reach. A portal search for the camera treats a passing sphere of radius
// 2.5 or less as contained, so its parts need no further tests. A filter miss clears both the lighting and
// shadow flags without rejecting the sphere.
// @retail 0x132e60
bool visibility_sphere_check_against_query(s_bit_vector_pool *data, point3f const *center, real radius,
	c_entry_list *list, long index, short section, bool skip_frustum_test, bool *contained, bool *is_lit, bool *casts_shadow)
{
	bool result = true;
	*is_lit = true;
	*casts_shadow = true;
	*contained = false;
	if (data->query_type == _visibility_query_through_portals)
	{
		if (!skip_frustum_test)
			result = frustum_set_test_sphere((s_frustum_set_view *)data->context, section, center, radius, contained);
		else
			result = true;
		if (result && !*contained && data->mode == _visibility_query_camera && radius <= 2.5f)
			*contained = true;
	}
	else if (data->query_type == _visibility_query_in_sphere)
	{
		real sum = radius + data->radius;
		vector3f delta;
		vector3d_from_points3d(&data->center, center, &delta);
		result = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k <= sum * sum;
		if (result)
			*contained = point_get_distance_in_doubles(&data->center, center) + radius <= data->radius;
	}
	if (result && list && (data->query_flags & k_visibility_query_has_filter_flag))
	{
		bool found = list->find(index) != NONE;
		*casts_shadow = found;
		*is_lit = found;
	}
	return result;
}

// A camera query with the keeps-all flag uses the level's visibility bits. Otherwise, a query with cameras
// uses portals if its radius is at least 3 units or the flags force a portal search. The rest use a sphere.
// @retail 0x132b80
long visibility_query_begin(s_bit_vector_pool *data, long mode, s_planar_camera const *cameras,
	long cluster, long camera_count, dword flags, s_bit_vector_pool *filter, point3f const *center, real radius,
	bool use_plane, real plane_offset)
{
	s_location *location = &data->location;
	location->cluster_index = cluster;
	location->bsp_index = g_scenario_loaded_structure;
	location->leaf_index = NONE;
	data->mode = mode;
	data->query_flags = flags;
	data->frustum_count = (short)camera_count;
	data->center = *center;
	data->radius = radius;
	data->plane_offset = plane_offset;
	if (use_plane)
		data->query_flags |= k_visibility_query_has_plane_flag;
	else
		data->query_flags &= ~k_visibility_query_has_plane_flag;
	if (use_plane)
	{
		data->plane = cameras->near_plane;
		data->plane.d += plane_offset;
	}
	void *destination = data->context->cameras;
	if (cameras != destination)
		memcpy(destination, cameras, camera_count * sizeof(s_planar_camera));
	data->context->camera_count = (short)camera_count;
	if (cluster == NONE)
		location_find_for_position(location, center);
	data->filter = filter;
	if (filter)
	{
		data->query_flags |= k_visibility_query_has_filter_flag;
		// The first indices start at 0 and not at NONE, so visibility_volumes_clip_in_cluster never sets them.
		data->overlaps.record_count = 0;
		for (long i = 0; i < k_search_camera_limit; i++)
			data->overlaps.camera_overlap_counts[i] = 0;
		for (long i = 0; i < k_search_camera_limit; i++)
			data->overlaps.first_overlap_indices[i] = 0;
	}
	if (data->mode == _visibility_query_camera && (data->query_flags & k_visibility_query_keeps_all_flag))
		data->query_type = _visibility_query_from_level;
	else if (camera_count && (!(3.0f > radius) || (data->query_flags & k_visibility_query_always_uses_portals_flag)))
		data->query_type = _visibility_query_through_portals;
	else
		data->query_type = _visibility_query_in_sphere;
	return data->query_type;
}

// Returns NULL for a nonpositive bit count. If the allocation would fill or exceed the 512-word pool,
// returns the start of the pool without advancing pool_used. The result can overlap earlier allocations.
// @retail 0x1332b0
dword *visibility_allocate_bit_vector(long bit_count, s_bit_vector_pool *data)
{
	dword *result = NULL;
	if (bit_count > 0)
	{
		long count = (bit_count + 31) >> 5;
		result = data->pool;
		if (data->pool_used + count < k_visibility_query_pool_words)
		{
			result = &data->pool[data->pool_used];
			data->pool_used += count;
		}
	}
	return result;
}

// Takes a new mask of 128 found clusters from a query, sets the bit of one of them and returns the index of
// the mask, or 0 when all 512 are taken.
// @retail 0x134300
long visibility_new_cluster_mask(s_bit_vector_pool *data, short bit)
{
	long index = data->entry_count++;
	if (index >= 0 && index < k_visibility_cluster_mask_limit)
	{
		data->entries[index][3] = 0;
		data->entries[index][2] = 0;
		data->entries[index][1] = 0;
		data->entries[index][0] = 0;
		data->entries[(short)index][bit >> 5] |= 1 << (bit & 31);
		return index;
	}
	data->entry_count = k_visibility_cluster_mask_limit;
	return 0;
}

// Empties the lists, the cluster bits, the memory for bit vectors and the cluster masks of a query.
// @retail 0x1348e0
void visibility_query_clear(s_bit_vector_pool *data)
{
	data->lists[0]->count = 0;
	data->lists[1]->count = 0;
	data->lists[2]->count = 0;
	data->lists[3]->count = 0;
	memset(data->flags, 0, sizeof(data->flags));
	memset(data->pool, 0, data->pool_used * sizeof(dword));
	data->pool_used = 0;
	data->entry_count = 0;
	for (long i = 0; i < k_visible_cluster_limit; i++)
	{
		data->indices[i] = NONE;
	}
}

// Packs the flags of a found item.
// @retail 0x132b10
dword visibility_pack_entry_flags(bool is_lit, bool casts_shadow, bool is_in_planar_fog, bool is_in_sky, bool is_contained, bool is_behind, bool is_in_front)
{
	return (is_in_front ? k_visible_item_is_in_front_flag : 0) | (casts_shadow ? k_visible_item_casts_shadow_flag : 0) | (is_lit ? k_visible_item_is_lit_flag : 0) |
		(is_contained ? k_visible_item_is_contained_flag : 0) | (is_in_planar_fog ? k_visible_item_is_in_planar_fog_flag : 0) |
		(is_in_sky ? k_visible_item_is_in_sky_flag : 0) | (is_behind ? k_visible_item_is_behind_flag : 0);
}

/* Unpacks a 16-bit real, which has the sign at the top, then ten bits of mantissa and five of exponent. */
// @retail 0x135880
inline real real_from_half_float(word value)
{
	union u_real_bits
	{
		long bits;
		real decoded_number;
	};
	long packed_bits = value >> 15;
	packed_bits = (packed_bits << 8) | ((value & 0x1f) + 0x70);
	packed_bits = (packed_bits << 10) | ((value >> 5) & 0x3ff);
	u_real_bits result;
	result.bits = packed_bits << 13;
	return result.decoded_number;
}

// Allocates the query lists and overlap records. A zero size omits the light list or the records.
// @retail 0x134980
void visibility_query_allocate(s_bit_vector_pool *data, s_bit_vector_pool_sizes const *sizes, s_visible_cluster_collection *context)
{
	data->context = context;
	data->sizes = *sizes;
	data->lists[0] = new c_entry_list(data->sizes.list_sizes[0]);
	data->lists[2] = new c_entry_list(data->sizes.list_sizes[2]);
	data->lists[3] = new c_entry_list(data->sizes.list_sizes[3]);
	data->lists[1] = NULL;
	if (data->sizes.list_sizes[1])
	{
		data->lists[1] = new c_entry_list(data->sizes.list_sizes[1]);
	}
	data->pool_used = 0;
	data->entry_count = 0;
	data->overlaps.records = NULL;
	if (data->sizes.record_count)
	{
		data->overlaps.records = (s_volume_overlap *)operator new(data->sizes.record_count * sizeof(s_volume_overlap));
	}
}

// Frees the four item lists and the records of a query.
// @retail 0x134b20
void visibility_query_free(s_bit_vector_pool *data)
{
	delete data->lists[0];
	data->lists[0] = NULL;
	delete data->lists[1];
	data->lists[1] = NULL;
	delete data->lists[2];
	data->lists[2] = NULL;
	delete data->lists[3];
	data->lists[3] = NULL;
	operator delete(data->overlaps.records);
	data->overlaps.records = NULL;
}

/* One allocation with the contexts of both queries. The ai and the physics borrow it while no query needs
   it. */
extern byte *g_visibility_query_buffer;

// Allocates the shared buffer and the two queries, one for the camera and one for lights and shadows.
// @retail 0x131ff0
void visibility_allocate_queries(void)
{
	s_bit_vector_pool_sizes camera_sizes;
	s_bit_vector_pool_sizes light_sizes;
	byte *buffer;

	// Clusters, lights, objects and instances
	camera_sizes.camera_limit = 1;
	camera_sizes.list_sizes[0] = k_visible_cluster_limit;
	camera_sizes.list_sizes[1] = 64;
	camera_sizes.list_sizes[2] = 256;
	camera_sizes.list_sizes[3] = 384;
	camera_sizes.record_count = 0;
	light_sizes.camera_limit = k_search_camera_limit;
	light_sizes.list_sizes[0] = 64;
	// The light query needs a list to clear, but collects no lights. The last slot always stays free.
	light_sizes.list_sizes[1] = 1;
	light_sizes.list_sizes[2] = 128;
	light_sizes.list_sizes[3] = 96;
	light_sizes.record_count = 256;

	buffer = (byte *)VirtualAlloc(NULL, 2 * sizeof(s_visible_cluster_collection), MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	if (!buffer)
	{
		GetLastError();
	}
	g_visibility_query_buffer = buffer;

	visibility_query_allocate(&g_visibility_camera_query, &camera_sizes, (s_visible_cluster_collection *)g_visibility_query_buffer);
	visibility_query_allocate(&g_visibility_light_query, &light_sizes,
		(s_visible_cluster_collection *)(g_visibility_query_buffer + sizeof(s_visible_cluster_collection)));
}

// Frees the two visibility queries and their shared buffer.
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

/* Moves the objects whose render model has vertex lighting data to the front of the object list. */
// @retail 0x134240
void visibility_move_lit_models_first(s_bit_vector_pool *data)
{
	long kept = 0;
	for (long i = 0; i < data->lists[2]->count; i++)
	{
		long object_index = data->lists[2]->item_indices[(short)i];
		if (object_index == NONE)
		{
			continue;
		}
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		if (!object || object->definition_index == NONE)
		{
			continue;
		}
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
		if (!definition || definition->model_tag_index == NONE)
		{
			continue;
		}
		s_model_tag_view *model =
			(s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_model_tag_index_mask].bytes;
		if (!model || model->render_model_index == NONE)
		{
			continue;
		}
		s_render_model_tag_view *render_model =
			(s_render_model_tag_view *)g_tag_instances[model->render_model_index & k_model_tag_index_mask].bytes;
		if (render_model->light_transfer_count > 0)
		{
			if (i != kept)
			{
				data->lists[2]->swap((short)i, (short)kept);
			}
			kept++;
		}
	}
}

static inline real transition_cosine(real x)
{
	real t;
	if (0.0f > x)
	{
		t = 0.0f;
	}
	else if (x > 1.0f)
	{
		t = 1.0f;
	}
	else
	{
		t = x;
	}
	return (real)(0.5f - cos(t * k_pi) * 0.5f);
}

// Maps a value from 0 to 1 onto a smooth cosine curve, with the result kept between 0 and 1.
// @retail 0x134c50
real cosine_transition_evaluate(real x)
{
	return 0.0f > transition_cosine(x) ? 0.0f : (transition_cosine(x) > 1.0f ? 1.0f : transition_cosine(x));
}

/* Tells which sides of the query's plane a sphere touches. Both sides count if the sphere touches or crosses
   the plane or the query has none. */
// @retail 0x132fd0
void visibility_get_plane_sides(s_bit_vector_pool const *data, point3f const *center, bool *behind, bool *in_front, real radius)
{
	if (data->query_flags & k_visibility_query_has_plane_flag)
	{
		real distance = plane_distance_to_point(&data->plane, center);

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


// Copies lighting, shadow, plane-side and sky flags into their render positions. The two planar fog flags
// are independent. Geometry can carry both when the view draws the fog without separate layers.
// @retail 0x1332f0
dword visibility_get_geometry_flags(s_bit_vector_pool const *data, word flags)
{
	dword result = ((((flags >> 2) & 0x2c00) | (flags & k_visible_item_is_in_front_flag)) >> 9) |
		((flags & k_visible_item_is_in_sky_flag) << 5);

	if (QUERY_KEEPS_ALL(data))
	{
		result |= VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit);
	}
	if (g_render_view_storage.view_context.mode == _fog_mode_plane)
	{
		// Mark geometry outside the fog only when the viewer is outside too and bit 1 of the plane fog tag is clear.
		if (g_render_view_storage.view_context.planar_fog_index != NONE &&
			g_render_view_storage.view_context.planar_fog_blend == 0.0f &&
			!(flags & k_visible_item_is_in_planar_fog_flag) &&
			!(*g_tag_instances[g_render_view_storage.view_context.planar_fog_index & 0xffff].bytes & 2))
		{
			result |= VISIBLE_ENTRY_FLAG(_visible_entry_is_outside_planar_fog_bit);
		}
		if (!g_render_view_storage.view_context.uses_layered_planar_fog || (flags & k_visible_item_is_in_planar_fog_flag))
		{
			result |= VISIBLE_ENTRY_FLAG(_visible_entry_is_in_planar_fog_bit);
		}
	}

	return result;
}

/* The highest of an object's flags */
#define OBJECT_HAS_LIGHTMAP_MODELS(object) TEST_FIELD_BIT(((s_visibility_object_flags const *)&(object)->object_flags)->has_lightmap_models)
struct s_visibility_object_flags
{
	dword : 31;
	dword has_lightmap_models : 1;
};

// section is the cluster's position in the query. Sky objects skip the portal frustum test. Only objects
// with lightmap models that need further part tests get a cluster mask. Later sightings add clusters to
// that mask and can set the fog and sky flags.
// @retail 0x133050
void visibility_add_object(s_bit_vector_pool *data, long object_index, short section, bool is_in_planar_fog, bool is_in_sky)
{
	if (g_object_masks_storage.marks[object_index & 0xffff] != g_object_masks_storage.stamp)
	{
		bool is_lit = true;
		bool casts_shadow = true;
		bool contained = true;
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		// The objects that the filter's query found
		c_entry_list *filter = (c_entry_list *)data->filter;
		if (filter)
			filter = ((s_bit_vector_pool *)filter)->lists[2];
		// A camera looks at the sphere of the object, a light or a shadow at the one for lights.
		point3f const *center;
		real radius;
		if (!data->mode)
		{
			center = &object->bounds_center;
			radius = object->bounds_radius;
		}
		else
		{
			center = &object->dynamic_light_sphere_center;
			radius = object->dynamic_light_sphere_radius;
		}
		bool visible = visibility_sphere_check_against_query(data, center, radius, filter, object_index,
			section, is_in_sky, &contained, &is_lit, &casts_shadow) || QUERY_KEEPS_ALL(data);
		if (data->mode && casts_shadow)
			casts_shadow = !(object->object_flags & k_object_shadow_disabled);
		if (visible)
		{
			bool in_front;
			bool behind;
			visibility_get_plane_sides(data, center, &behind, &in_front, radius);
			dword flags = visibility_pack_entry_flags(is_lit, casts_shadow, is_in_planar_fog, is_in_sky, contained, behind, in_front);
			long mask_index = NONE;
			if (!(flags & k_visible_item_is_contained_flag) && OBJECT_HAS_LIGHTMAP_MODELS(object))
				mask_index = visibility_new_cluster_mask(data, section);
			if (data->lists[2]->add(object_index, (short)flags, 0, (short)mask_index))
				object_mark_once(object_index);
		}
	}
	else
	{
		// It is in the list already: this cluster goes into its mask.
		c_entry_list *list = data->lists[2];
		short index = NONE;
		bool found = false;
		for (long i = 0; i < list->count && !found; i++)
		{
			found = list->item_indices[(short)i] == object_index;
			index = (short)i;
		}
		if (!(list->entry_flags[index] & k_visible_item_is_contained_flag))
		{
			short mask_index = list->cluster_mask_indices[index];
			if (mask_index != NONE)
				data->entries[mask_index][section >> 5] |= 1 << (section & 31);
		}
		if (is_in_planar_fog)
		{
			list = data->lists[2];
			for (long i = 0; i < list->count; i++)
			{
				if (list->item_indices[(short)i] == object_index)
				{
					short *flags = &list->entry_flags[(short)i];
					*flags |= k_visible_item_is_in_planar_fog_flag;
					break;
				}
			}
		}
		if (is_in_sky)
		{
			list = data->lists[2];
			for (long i = 0; i < list->count; i++)
			{
				if (list->item_indices[(short)i] == object_index)
				{
					short *flags = &list->entry_flags[(short)i];
					*flags |= k_visible_item_is_in_sky_flag;
					break;
				}
			}
		}
	}
}

// Adds the found clusters to the visible geometry. The size on the screen, in pixels, is that of the sphere around
// the cluster's box at the depth of its center, which counts as positive and as 0.1 units at least.
// @retail 0x133390
void visibility_submit_clusters(s_bit_vector_pool const *data)
{
	c_entry_list *cluster_list = data->lists[0];
	for (long list_index = 0; list_index < cluster_list->count; list_index++)
	{
		dword geometry_flags = visibility_get_geometry_flags(data, cluster_list->entry_flags[(short)list_index]);
		long cluster_index = cluster_list->item_indices[(short)list_index];
		short found_index = ((signed char const *)data->indices)[(short)cluster_index];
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
		real view_depth = center.y * g_render_view_storage.projection.camera.up.k +
			center.x * g_render_view_storage.projection.camera.right.k +
			center.z * g_render_view_storage.projection.camera.forward.k +
			g_render_view_storage.projection.camera.position.z;
		if (!(view_depth >= 0.0f))
			view_depth = 0.0f - view_depth;
		if (!(view_depth > 0.1f))
			view_depth = 0.1f;
		real screen_size = (g_render_view_storage.projection.scale.y / view_depth) * bounding_radius * 2.0f;
		visible_geometry_add(cluster_index, geometry_flags | VISIBLE_ENTRY_FLAG(_visible_entry_tests_parts_bit),
			NONE, NONE, 0, NONE, 0, NULL,
			found_index, 0xff, NULL, NONE, screen_size, NONE, NONE, false, false,
			false, 0.0f, 0.0f, 0.0f, 0, g_real_math_origin3d, 0.0f);
		cluster_list = data->lists[0];
	}
}

// Adds the found instances of level geometry to the visible geometry. They fade out as their size on the screen
// falls from 32 to 25 pixels. Those with a radius below 0.13 units count as 1.75 times as large.
// @retail 0x133520
void __stdcall visibility_submit_instances(s_bit_vector_pool *data)
{
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	long list_index = 0;
	while (list_index < data->lists[3]->count)
	{
		long instance_index = (short)data->lists[3]->item_indices[(short)list_index];
		s_structure_geometry_instance *instance = &bsp->instances[(short)instance_index];
		dword geometry_flags = visibility_get_geometry_flags(data, data->lists[3]->entry_flags[(short)list_index]);
		point3f const *bounds_center = &instance->center;
		real view_depth = bounds_center->z * g_render_view_storage.projection.camera.forward.k +
			bounds_center->y * g_render_view_storage.projection.camera.up.k +
			bounds_center->x * g_render_view_storage.projection.camera.right.k +
			g_render_view_storage.projection.camera.position.z;
		if (!(view_depth >= 0.0f))
			view_depth = 0.0f - view_depth;
		if (!(view_depth > 0.1f))
			view_depth = 0.1f;
		real screen_size = (instance->radius / view_depth) * g_render_view_storage.projection.scale.y * 2.0f;
		short cluster_mask_index = data->lists[3]->cluster_mask_indices[(short)list_index];
		if (instance->radius < 0.13f)
			screen_size *= 1.75f;
		real opacity = (screen_size - 25.0f) * (1.0f / 7.0f);
		if (0.0f > opacity)
			opacity = 0.0f;
		else
		{
			real unclamped_opacity = opacity;
			opacity = 1.0f;
			if (!(unclamped_opacity > 1.0f))
				opacity = unclamped_opacity;
		}
		byte opacity_byte = (byte)(long)(opacity * 255.0f);
		if (!(data->lists[3]->entry_flags[(short)list_index] & k_visible_item_is_contained_flag))
			geometry_flags |= VISIBLE_ENTRY_FLAG(_visible_entry_tests_parts_bit);
		else
			geometry_flags |= VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit);
		if (opacity_byte > 0)
		{
			visible_geometry_add(0, geometry_flags | VISIBLE_ENTRY_FLAG(_visible_entry_is_instance_bit) |
				VISIBLE_ENTRY_FLAG(_visible_entry_has_cluster_mask_bit),
				NONE, 0xffffffff, 0, instance_index,
				0, NULL, cluster_mask_index, opacity_byte, instance, NONE, screen_size, NONE, NONE,
				false, false, false, 0.0f, 0.0f, 0.0f, 0, bounds_center, instance->radius);
		}
		else
			data->lists[3]->entry_flags[(short)list_index] |= k_visible_item_is_faded_out_flag;
		list_index++;
	}
}

// The same as c_entry_list::add, for the one place where the original has it inline
__forceinline bool visibility_append(c_entry_list *list, long index, short flags, short cluster_mask_index)
{
	if ((word)list->count < list->maximum_count - 1)
	{
		list->item_indices[(word)list->count] = index;
		list->entry_flags[(word)list->count] = flags;
		list->unused_values[(word)list->count] = 0;
		list->cluster_mask_indices[(word)list->count] = cluster_mask_index;
		list->count++;
		return true;
	}
	return false;
}

static inline c_entry_list *visibility_filter_instance_list(s_bit_vector_pool const *data)
{
	if (!data->filter)
		return NULL;
	return data->filter->lists[3];
}

// Fills in the lists of clusters and instances from the found clusters. All of those are marked in flags and
// indices, but only clusters with geometry enter the list. If the filter's query has not found such a cluster, its
// instances are skipped too.
// @retail 0x134390
void __stdcall visibility_gather_clusters_and_instances(s_bit_vector_pool *data)
{
	if (data->query_flags & k_visibility_query_skips_geometry_flag)
		return;
	for (long i = 0; (short)i < data->context->cluster_count; i++)
	{
		s_visible_cluster_volumes *item = &data->context->clusters[(short)i];
		s_level_cluster *cluster = &g_loaded_level_section->clusters[item->index];
		data->flags[item->index >> 5] |= 1 << (item->index & 31);
		((byte *)data->indices)[item->index] = (byte)i;
		// The cluster itself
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
			visibility_get_plane_sides(data, &center, &behind, &in_front, sqrt(length_sq3f(&extent)));
			if (data->filter && (data->query_flags & k_visibility_query_has_filter_flag))
			{
				c_entry_list *list = data->filter->lists[0];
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
			short flags = (cluster_contains_fog(cluster_index, g_render_view_storage.view_context.planar_fog_index) ? k_visible_item_is_in_planar_fog_flag : 0) |
				(behind ? k_visible_item_is_behind_flag : 0) | (k_visible_item_is_lit_flag | k_visible_item_casts_shadow_flag);
			c_entry_list *list = data->lists[0];
			if ((word)list->count < list->maximum_count - 1)
			{
				list->item_indices[(word)list->count] = cluster_index;
				list->entry_flags[(word)list->count] = (in_front ? k_visible_item_is_in_front_flag : 0) | flags;
				list->unused_values[(word)list->count] = 0;
				list->cluster_mask_indices[(word)list->count] = NONE;
				list->count++;
			}
		}
		// The instances in it. One that was found in another cluster before only gets its mask and its flags brought
		// up to date.
		for (long j = 0; j < cluster->instance_count; j++)
		{
			word instance_index = cluster->instance_indices[j];
			s_structure_bsp_tag *current_bsp = g_loaded_level_section;
			s_structure_geometry_instance *instance = &current_bsp->instances[instance_index];
			s_structure_instance_definition *definition = TABLE_ENTRY(s_structure_instance_definition, current_bsp->instance_definitions, instance->definition_index);
			if (g_cluster_marks_storage.instance_visit_stamps[(short)instance_index] != g_cluster_marks_storage.current_instance_stamp)
			{
				c_entry_list *filter = visibility_filter_instance_list(data);
				if (definition->section.info.subpart_count > 0)
				{
					bool contained, is_lit, casts_shadow;
					if (visibility_sphere_check_against_query(data, &instance->center, instance->radius,
					filter, instance_index, (short)i, false, &contained, &is_lit, &casts_shadow) ||
					QUERY_KEEPS_ALL(data))
					{
						long mask_index = NONE;
						bool behind;
						bool in_front;
						visibility_get_plane_sides(data, &instance->center, &behind, &in_front, instance->radius);
						short flags = (cluster_contains_fog(item->index, g_render_view_storage.view_context.planar_fog_index) ? k_visible_item_is_in_planar_fog_flag : 0) |
							(in_front ? k_visible_item_is_in_front_flag : 0) | (casts_shadow ? k_visible_item_casts_shadow_flag : 0) | (is_lit ? k_visible_item_is_lit_flag : 0) |
							(contained ? k_visible_item_is_contained_flag : 0) | (behind ? k_visible_item_is_behind_flag : 0);
						if (!(flags & k_visible_item_is_contained_flag))
							mask_index = visibility_new_cluster_mask(data, (short)i);
						if (visibility_append(data->lists[3], instance_index, flags, (short)mask_index))
							g_cluster_marks_storage.instance_visit_stamps[(short)instance_index] = g_cluster_marks_storage.current_instance_stamp;
					}
				}
			}
			else
			{
				c_entry_list *list = data->lists[3];
				short index = NONE;
				bool found = false;
				for (long k = 0; k < list->count && !found; k++)
				{
					found = list->item_indices[(short)k] == instance_index;
					index = (short)k;
				}
				if (!(list->entry_flags[index] & k_visible_item_is_contained_flag))
				{
					short mask_index = list->cluster_mask_indices[index];
					data->entries[mask_index][(short)i >> 5] |= 1 << ((short)i & 31);
				}
				if (cluster_contains_fog(item->index, g_render_view_storage.view_context.planar_fog_index))
					data->lists[3]->entry_flags[index] |= k_visible_item_is_in_planar_fog_flag;
			}
		}
	}
}

#include <xmmintrin.h>
#include "object_lifecycle.h"

enum { k_first_person_light_query_limit = 4 };

/* A link of a cluster partition */
struct s_visibility_link
{
	long salt;
	long object_index;
	long next;
};

/* Returns the current object or light and advances the link. An empty chain returns NONE. */
__forceinline long visibility_next(s_record_pool *pool, long *next)
{
	long result;
	if (*next != NONE)
	{
		s_visibility_link *link = (s_visibility_link *)(pool->data + (*next & 0xffff) * pool->size);
		long following = link->next;
		if (following != NONE)
			_mm_prefetch((char const *)(pool->data + (following & 0xffff) * pool->size), _MM_HINT_T0);
		*next = following;
		result = link->object_index;
	}
	else
		result = NONE;
	return result;
}

// Collects objects from both cluster partitions. Only the camera collects lights, including first-person
// lights that follow it outside all clusters. Once a cluster is found, the view's sky index can supply
// another cluster whose objects skip the frustum test.
// @retail 0x132220
void __stdcall visibility_gather_objects_and_lights(s_bit_vector_pool *data)
{
	short sky_cluster = NONE;
	for (long i = 0; i < data->context->cluster_count; i++)
	{
		s_visible_cluster_collection *context = data->context;
		s_visible_cluster_volumes *entry = &context->clusters[i];
		long cluster = entry->index;
		bool is_in_planar_fog = cluster_contains_fog(cluster, g_render_view_storage.view_context.planar_fog_index);
		long next;
		long index;
		// The machines-only restriction applies just to the colliding partition.
		if (!(data->query_flags & k_visibility_query_skips_objects_flag))
		{
			next = g_partition_colliding_storage.cluster_first_data_references[cluster];
			for (index = visibility_next(g_partition_colliding_storage.data_references, &next);
				index != NONE; index = visibility_next(g_partition_colliding_storage.data_references, &next))
			{
				if (!(data->query_flags & k_visibility_query_only_machines_flag) ||
					OBJECT_DATUM_AT(index)->object_type == _object_kind_machine)
					visibility_add_object(data, index, (short)i, is_in_planar_fog, false);
			}
			next = g_partition_noncolliding_storage.cluster_first_data_references[entry->index];
			for (index = visibility_next(g_partition_noncolliding_storage.data_references, &next);
				index != NONE; index = visibility_next(g_partition_noncolliding_storage.data_references, &next))
				visibility_add_object(data, index, (short)i, is_in_planar_fog, false);
		}
		// The lights
		if (data->mode == _visibility_query_camera && !(data->query_flags & k_visibility_query_skips_lights_flag))
		{
			next = g_light_visibility_clusters.cluster_first_data_references[entry->index];
			for (index = visibility_next(g_light_visibility_clusters.data_references, &next);
				index != NONE; index = visibility_next(g_light_visibility_clusters.data_references, &next))
				visibility_add_light(data, index, i, false);
		}
		if (sky_cluster == NONE && data->mode == _visibility_query_camera &&
			g_render_view_storage.view_context.kind && g_render_view_storage.view_context.sky_index != NONE &&
			g_scenario_loaded_structure != NONE)
		{
			s_structure_bsp_tag *bsp = g_loaded_level_section;
			if (bsp->sky_cluster_count > 0)
				sky_cluster = bsp->sky_clusters[g_render_view_storage.view_context.sky_index];
		}
	}

	if (data->mode == _visibility_query_camera && !(data->query_flags & k_visibility_query_skips_lights_flag) &&
		data->location.cluster_index != NONE)
	{
		long indices[k_first_person_light_query_limit];
		long count = lights_collect_first_person(g_render_view_storage.view_context.player_index,
			indices, k_first_person_light_query_limit);
		for (long i = 0; i < count; i++)
		{
			long index = indices[i];
			s_light_datum *light = &((s_light_datum *)g_lights->data)[index & 0xffff];
			if (((s_light_datum *)g_lights->data)[index & 0xffff].location.cluster_index == NONE &&
				light_is_bright_enough(index) && light->stamp != g_light_marks_storage.stamp)
			{
				if (data->lists[1]->add(index, 0, 0, NONE))
					light_mark_visited(index);
			}
		}
	}
	if (sky_cluster != NONE && !(data->query_flags & k_visibility_query_skips_objects_flag))
	{
		long next = g_partition_colliding_storage.cluster_first_data_references[sky_cluster];
		long index;
		for (index = visibility_next(g_partition_colliding_storage.data_references, &next);
			index != NONE; index = visibility_next(g_partition_colliding_storage.data_references, &next))
			visibility_add_object(data, index, NONE, false, true);
		next = g_partition_noncolliding_storage.cluster_first_data_references[sky_cluster];
		for (index = visibility_next(g_partition_noncolliding_storage.data_references, &next);
			index != NONE; index = visibility_next(g_partition_noncolliding_storage.data_references, &next))
			visibility_add_object(data, index, NONE, false, true);
	}
}

struct s_view;
struct s_view_frustum;
struct s_projection_clip_bounds;

/* The number of view volumes of a found cluster for a camera, and the first of them, reached from the start of the
   record to match the original's code. The cluster index comes first, followed by six counts and six heads. Each head
   indexes the first volume for that camera. */
#define CLUSTER_VOLUME_COUNT(cluster, camera) (((short const *)(cluster))[(camera) + 1])
#define CLUSTER_FIRST_VOLUME(cluster, camera) (((short const *)(cluster))[(camera) + 7])

// Cuts the view volumes of a query and of its filter in one shared cluster with each other and records the
// overlaps for one camera of the query. Returns whether there was one, or false when the records are full. The
// first volume of the filter is always taken from camera 0, which is also the only one the caller asks for.
// @retail 0x132780
bool visibility_volumes_clip_in_cluster(s_visible_cluster_collection const *filter_context, s_visible_cluster_collection const *query_context,
	long query_order, long filter_camera, long maximum_count, long filter_order, long query_camera, s_volume_overlap_records *overlaps)
{
	// These statements do nothing but match the original's code.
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
			s_view_volume const *filter_volume = TABLE_ENTRY(s_view_volume const, filter_context->volumes,
				CLUSTER_FIRST_VOLUME(filter_cluster, 0) + filter_volume_index);
			if (overlaps->record_count >= maximum_count)
				return false;
			s_volume_overlap *overlap = TABLE_ENTRY(s_volume_overlap, overlaps->records, overlaps->record_count);
			if (frustum_project_onto_view((s_view_frustum const *)filter_volume,
				(s_view *)TABLE_ENTRY(s_planar_camera const, query_context->cameras, query_volume->camera_index),
				(s_projection_clip_bounds const *)query_volume, (s_projected_frustum *)overlap->projected_frustum, false))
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

// Walks the clusters that a query shares with its filter and records where their view volumes overlap. Both
// lists are sorted by cluster, so one walk through them is enough.
// @retail 0x132900
void visibility_intersect_queries(s_bit_vector_pool *data, s_visible_cluster_collection const *query_context, s_visible_cluster_collection const *filter_context)
{
	// These statements do nothing but match the original's code.
	(void)&data;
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
					if (((short const *)query_cluster->counts)[query_camera] > 0)
						visibility_volumes_clip_in_cluster(filter_context, query_context, query_order, 0,
							data->sizes.record_count, filter_order, query_camera, &data->overlaps);
				}
			}
			query_order++;
			filter_order++;
		}
	}
}

// Finds what a camera sees, a light reaches or an object's shadow may fall on. Only the sphere search
// tests distance from center against radius. Lights and shadows share a query. A cluster of NONE is looked
// up from center, but the search by level visibility bits uses the supplied cluster and finds nothing for NONE.
// @retail 0x1320f0
s_bit_vector_pool *visibility_query_run(long mode, long flags, s_planar_camera const *cameras, long camera_count,
	point3f const *center, real radius, s_bit_vector_pool *filter, bool use_plane, real plane_offset, long cluster)
{
	s_bit_vector_pool *data = &g_visibility_camera_query;
	if (mode)
		data = &g_visibility_light_query;
	long type = visibility_query_begin(data, mode, cameras, cluster, camera_count, flags,
		filter, center, radius, use_plane, plane_offset);
	g_material_records_storage.positions.state = data;
	visibility_query_clear(data);
	switch (type)
	{
	case _visibility_query_through_portals:
		visibility_find_clusters_through_portals(camera_count, cameras, data->location.cluster_index, data->context);
		if (data->filter)
			visibility_intersect_queries(data, data->context, data->filter->context);
		break;
	case _visibility_query_in_sphere:
		visibility_find_clusters_in_sphere(data);
		break;
	case _visibility_query_from_level:
		visibility_find_potential_clusters(cluster, data->context, cameras);
		break;
	}
	g_cluster_marks_storage.current_instance_stamp++;
	g_cluster_marks_storage.is_instance_walk_active = true;
	visibility_gather_clusters_and_instances(data);
	g_cluster_marks_storage.is_instance_walk_active = false;
	g_object_masks_storage.stamp++;
	g_object_masks_storage.active = true;
	g_light_marks_storage.stamp++;
	g_light_marks_storage.active = true;
	visibility_gather_objects_and_lights(data);
	g_object_masks_storage.active = false;
	g_light_marks_storage.active = false;
	return data;
}

s_bit_vector_pool g_visibility_camera_query;

s_bit_vector_pool g_visibility_light_query;
