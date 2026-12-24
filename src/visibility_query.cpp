// @flags /O2 /arch:SSE /Gr
/* The visibility query: finds the clusters of the level that a camera, a light or the shadow of an object
   reaches, then the geometry instances, objects and lights in them, and hands the clusters and instances to
   the list of visible geometry. */
#include "object_masks_storage.h"
#include "material_records_storage.h"
#include "light_visibility_storage.h"
#include "partition_colliding_storage.h"
#include "partition_noncolliding_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"
#include "instance_marks_storage.h"
#include "light_marks_storage.h"

#include "base_definitions.h"
#include "visibility_storage.h"
#include "real_math_types.h"
#include "globals.h"
#include "object_queries.h"
#include <math.h>
#include <string.h>
#include <xtl.h>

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

/* A found cluster: its index, and for up to six views the number of view volumes it is seen through and,
   after those, the index of the first volume. */
struct s_sort_entry
{
	short value;
	byte frustum_ranges[0x1a - 2];
};

/* The found clusters of a query, as visibility_find_clusters_through_portals fills them in. The first short
   is the number of views. order holds the places of the entries, sorted by cluster index. */
struct s_sort_context
{
	byte unknown000[0xa6c];
	short count;
	s_sort_entry entries[128];
	byte unknown176e[2];
	long order[0x200];
};

// Tells whether the first of two found clusters has the higher index, for the sort of the found clusters.
// @retail 0x134950
bool __stdcall visibility_cluster_sort_compare(long a, long b, void const *context)
{
	s_sort_context const *data = (s_sort_context const *)context;
	return data->entries[a].value > data->entries[b].value;
}

struct s_visibility_sphere_view
{
	s_sort_context *context;
	byte unknown04[4];
	short cluster_index;
	byte unknown0a[0x2a68 - 0xa];
	point3f point;
	real radius;
};

#include "cluster_marks_storage.h"
short __stdcall structure_flood_from_sphere(short cluster_index, point3f const *point, real radius, short maximum_count, short *clusters);
#include "array_sort.h"

// Fills the cluster list of a query with the clusters that its sphere reaches from its own cluster, and sorts
// it. With a radius of 0 that is only its own cluster. Clusters found this way have no view volumes.
// @retail 0x132d60
void visibility_find_clusters_in_sphere(s_visibility_sphere_view *data)
{
	real radius = data->radius;
	short clusters[0x200];
	short count = 0;

	if (data->cluster_index != NONE)
	{
		if (radius > 0.0f)
		{
			g_cluster_marks_storage.current_cluster_stamp++;
			g_cluster_marks_storage.is_cluster_walk_active = true;
			count = structure_flood_from_sphere(data->cluster_index, &data->point, radius, 0x200, clusters);
			g_cluster_marks_storage.is_cluster_walk_active = false;
		}
		else
		{
			count = 1;
			clusters[0] = data->cluster_index;
		}
		if (count > 0x200)
		{
			count = 0x200;
		}
	}

	data->context->count = count;
	for (long i = 0; i < data->context->count; i++)
	{
		s_sort_entry *entry = &data->context->entries[i];
		entry->value = clusters[i];
		*(short *)&entry->frustum_ranges[0] = 0;
		data->context->order[i] = i;
	}
	c_array_sorter sorter;
	sorter.sort_4byte(data->context->order, data->context->count, visibility_cluster_sort_compare, data->context);
}

/* A list of found items; the functions that are missing here are in frustum_projection.cpp. longs_a holds the
   index of the item, shorts_b its flags (visibility_pack_entry_flags) and shorts_d the index of its cluster
   mask, or NONE for an item that needs none. longs_c is always 0. One place of the list always stays free. */
class c_entry_list
{
public:
	c_entry_list(long maximum_count);
	~c_entry_list()
	{
		delete[] shorts_b;
		shorts_b = NULL;
		delete[] longs_a;
		longs_a = NULL;
		delete[] longs_c;
		longs_c = NULL;
		delete[] shorts_d;
		shorts_d = NULL;
	}
	void swap(short index0, short index1);
	bool add(long a, short b, long c, short d);
	short find(long a);

	long maximum_count;
	short count;
	short *shorts_b;
	long *longs_a;
	long *longs_c;
	short *shorts_d;
};

/* the size in bytes of the record of an overlap between two view volumes */
#define k_bit_vector_pool_record_size 0x9c

struct s_frustum_set_view;
bool frustum_set_test_sphere(s_frustum_set_view const *set, long section_index, point3f const *center, real radius, bool *contained);
long points_are_within_distance(point3f const *a, point3f const *b, real radius);
bool light_mark_visited(long index);
bool light_is_bright_enough(long index);
extern s_record_pool *g_lights;

struct s_visible_light_view
{
	byte unknown00[0xc];
	long stamp;
	byte unknown10[8];
	point3f center;
	real radius;
	byte unknown28[0x48 - 0x28];
	short cluster_index;
	byte unknown4a[0x110 - 0x4a];
};

// Adds a light to the query, if it is bright enough, not met yet in this query and in reach. section_index is
// the place of its cluster among the found ones, and visible skips the test of its sphere.
// @retail 0x132a30
void visibility_add_light(s_bit_vector_pool *data, long index, long section_index, bool visible)
{
	if (light_is_bright_enough(index))
	{
		s_visible_light_view *light = &((s_visible_light_view *)g_lights->data)[index & 0xffff];
		if (((s_visible_light_view *)g_lights->data)[index & 0xffff].stamp != g_light_marks_storage.stamp)
		{
			if (!visible)
			{
				visible = false;
				point3f center = light->center;
				real radius = light->radius;
				char intersects = true;
				if (data->query_type == 0)
					intersects = frustum_set_test_sphere((s_frustum_set_view *)data->context, section_index, &center, radius, &visible);
				else if (data->query_type == 1)
					intersects = (char)points_are_within_distance(&data->center, &center, data->radius + radius);
				if (!(char)intersects && ((char)data->query_flags >> 7) == 0)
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

// Tells whether the sphere of an item is in reach of the query. contained says that it lies in reach as a
// whole; for the camera, spheres with a radius of up to 2.5 pass as contained, which saves the test of their
// parts. first and second are false when there is a filter and its list does not have the item.
// @retail 0x132e60
bool visibility_sphere_check_against_query(s_bit_vector_pool *data, point3f const *center, real radius,
	c_entry_list *list, long index, short section, bool visible, bool *contained, bool *first, bool *second)
{
	bool result = true;
	*first = true;
	*second = true;
	*contained = false;
	if (data->query_type == 0)
	{
		if (!visible)
			result = frustum_set_test_sphere((s_frustum_set_view *)data->context, section, center, radius, contained);
		else
			result = true;
		if (result && !*contained && data->mode == 0 && radius <= 2.5f)
			*contained = true;
	}
	else if (data->query_type == 1)
	{
		real sum = radius + data->radius;
		vector3f delta;
		vector3d_from_points3d(&data->center, center, &delta);
		result = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k <= sum * sum;
		if (result)
			*contained = point_get_distance_in_doubles(&data->center, center) + radius <= data->radius;
	}
	if (result && list && (data->query_flags & 1))
	{
		bool found = list->find(index) != NONE;
		*second = found;
		*first = found;
	}
	return result;
}

/* A camera of a query (an s_planar_camera), with its near plane. */
struct s_visibility_view_volume
{
	byte unknown00[0x74];
	plane3f plane;
	byte unknown84[0x1bc - 0x84];
};

void location_find_for_position(s_location *location, point3f const *point);

// Stores the cameras, sphere, plane and filter of a query and returns how it finds its clusters (query_type).
// The camera with flag 0x80 goes by the visibility bits of the level. A query with a radius below 3 uses its
// sphere, unless flag 0x100 is set.
// @retail 0x132b80
long visibility_query_begin(s_bit_vector_pool *data, long mode, s_visibility_view_volume const *frusta,
	long cluster, long count, dword flags, void *filter, point3f const *center, real radius,
	bool use_plane, real plane_offset)
{
	s_location *location = &data->location;
	location->cluster_index = cluster;
	location->bsp_index = g_scenario_loaded_structure;
	location->leaf_index = NONE;
	data->mode = mode;
	data->query_flags = flags;
	data->frustum_count = (short)count;
	data->center = *center;
	data->radius = radius;
	data->plane_offset = plane_offset;
	if (use_plane)
		data->query_flags |= 0x200;
	else
		data->query_flags &= ~0x200;
	if (use_plane)
	{
		data->plane = frusta->plane;
		data->plane.d += plane_offset;
	}
	void *destination = (byte *)data->context + 4;
	if (frusta != destination)
		memcpy(destination, frusta, count * sizeof(s_visibility_view_volume));
	*(short *)data->context = (short)count;
	if (cluster == NONE)
		location_find_for_position(location, center);
	data->filter = filter;
	if (filter)
	{
		data->query_flags |= 1;
		/* The counters are an s_volume_overlap_records. Its first indices start at 0 and not at NONE, so
		   visibility_volumes_clip_in_cluster never sets them. */
		data->counters[0] = 0;
		for (long i = 0; i < 6; i++)
			data->counters[1 + i] = 0;
		for (long i = 0; i < 6; i++)
			data->counters[7 + i] = 0;
	}
	if (data->mode == 0 && (data->query_flags & 0x80))
		data->query_type = 2;
	else if (count && (!(3.0f > radius) || (data->query_flags & 0x100)))
		data->query_type = 0;
	else
		data->query_type = 1;
	return data->query_type;
}

/* Takes the memory for a number of bits from the query. When too little is left, the result is the start of
   that memory, which is then shared. It is NULL only for no bits. */
// @retail 0x1332b0
dword *visibility_allocate_bit_vector(long bit_count, s_bit_vector_pool *data)
{
	dword *result = NULL;
	if (bit_count > 0)
	{
		long count = (bit_count + 31) >> 5;
		result = data->pool;
		if (data->pool_used + count < 0x200)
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
	if (index >= 0 && index < 0x200)
	{
		data->entries[index][3] = 0;
		data->entries[index][2] = 0;
		data->entries[index][1] = 0;
		data->entries[index][0] = 0;
		data->entries[(short)index][bit >> 5] |= 1 << (bit & 31);
		return index;
	}
	data->entry_count = 0x200;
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
	for (long i = 0; i < 0x80; i++)
	{
		data->indices[i] = NONE;
	}
}

/* Packs the flags of a found item, in the order of the parameters: 0x1000 lit by the light, 0x2000 casts a
   shadow, 0x400 in a cluster with the planar fog of the view, 0x200 belongs to the sky, 0x800 in reach as a
   whole, 0x8000 behind the plane of the query and 0x4000 in front of it. */
// @retail 0x132b10
dword visibility_pack_entry_flags(bool d, bool c, bool f, bool g, bool e, bool a, bool b)
{
	return (b ? 0x4000 : 0) | (c ? 0x2000 : 0) | (d ? 0x1000 : 0) | (e ? 0x800 : 0) | (f ? 0x400 : 0) | (g ? 0x200 : 0) | (a ? 0x8000 : 0);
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

// Allocates the four item lists and the records of a query by the given sizes.
// @retail 0x134980
void visibility_query_allocate(s_bit_vector_pool *data, s_bit_vector_pool_sizes const *sizes, void *context)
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
	data->records = NULL;
	if (data->sizes.record_count)
	{
		data->records = (byte *)operator new(data->sizes.record_count * k_bit_vector_pool_record_size);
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
	operator delete(data->records);
	data->records = NULL;
}

/* One allocation with the contexts of both queries. The ai and the physics borrow it while no query needs
   it. */
extern byte *g_visibility_query_buffer;

// Allocates the shared buffer and the two queries, one for the camera and one for lights and shadows.
// @retail 0x131ff0
void visibility_allocate_queries(void)
{
	s_bit_vector_pool_sizes sizes0;
	s_bit_vector_pool_sizes sizes1;
	byte *buffer;

	sizes0.unknown0 = 1;
	sizes0.list_sizes[0] = 0x80;
	sizes0.list_sizes[1] = 0x40;
	sizes0.list_sizes[2] = 0x100;
	sizes0.list_sizes[3] = 0x180;
	sizes0.record_count = 0;
	sizes1.unknown0 = 6;
	sizes1.list_sizes[0] = 0x40;
	sizes1.list_sizes[1] = 1;
	sizes1.list_sizes[2] = 0x80;
	sizes1.list_sizes[3] = 0x60;
	sizes1.record_count = 0x100;

	buffer = (byte *)VirtualAlloc(NULL, 0x452e8, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	if (!buffer)
	{
		GetLastError();
	}
	g_visibility_query_buffer = buffer;

	visibility_query_allocate(&g_visibility_camera_query, &sizes0, g_visibility_query_buffer);
	visibility_query_allocate(&g_visibility_light_query, &sizes1, g_visibility_query_buffer + 0x22974);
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

struct s_found_object_tag_view
{
	long definition_index;
};

struct s_definition_object_header
{
	byte unknown00[8];
	s_found_object_tag_view *object;
};

/* Moves the objects whose render model has vertex lighting data to the front of the object list. */
// @retail 0x134240
void visibility_move_lit_models_first(s_bit_vector_pool *data)
{
	long kept = 0;
	for (long i = 0; i < data->lists[2]->count; i++)
	{
		long object_index = data->lists[2]->longs_a[(short)i];
		if (object_index == NONE)
		{
			continue;
		}
		s_found_object_tag_view *object = ((s_definition_object_header *)g_object_headers->data)[object_index & 0xffff].object;
		if (!object || object->definition_index == NONE)
		{
			continue;
		}
		byte *definition = g_tag_instances[object->definition_index & 0xffff].bytes;
		if (!definition || *(long *)(definition + 0x38) == NONE)
		{
			continue;
		}
		byte *model = g_tag_instances[*(long *)(definition + 0x38) & 0xffff].bytes;
		if (!model || *(long *)(model + 4) == NONE)
		{
			continue;
		}
		byte *render_model = g_tag_instances[*(long *)(model + 4) & 0xffff].bytes;
		if (*(long *)(render_model + 0x74) > 0)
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

/* Tells which sides of the query's plane a sphere touches. It is both when the sphere crosses the plane or
   the query has none. */
// @retail 0x132fd0
void visibility_get_plane_sides(s_bit_vector_pool const *data, point3f const *center, bool *behind, bool *in_front, real radius)
{
	if (data->query_flags & 0x200)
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


/* Turns the flags of a found item into render flags of the visible geometry: 0x1 all parts are visible, 0x2
   lit, 0x4 casts a shadow, 0x10 behind the plane, 0x20 in front of it, 0x4000 the sky. In view mode 3 the
   flags 0x80 and 0x100 depend on the view's planar fog and on whether the item lies in a cluster with it. */
// @retail 0x1332f0
dword visibility_get_geometry_flags(s_bit_vector_pool const *data, word flags)
{
	dword result = ((((flags >> 2) & 0x2c00) | (flags & 0x4000)) >> 9) | ((flags & 0x200) << 5);

	if (((char)data->query_flags >> 7) != 0)
	{
		result |= 1;
	}
	if (g_render_view_storage.view_context.mode == 3)
	{
		if (g_render_view_storage.view_context.planar_fog_index != NONE && g_render_view_storage.view_context.planar_fog_blend == 0.0f && !(flags & 0x400) && !(*g_tag_instances[g_render_view_storage.view_context.planar_fog_index & 0xffff].bytes & 2))
		{
			result |= 0x100;
		}
		if (!g_render_view_storage.view_context.uses_layered_planar_fog || (flags & 0x400))
		{
			result |= 0x80;
		}
	}

	return result;
}

bool object_mark_once(long object_index);

struct s_visibility_object
{
	long definition;
	union
	{
		dword flags;
		struct { dword low_flags : 31; dword has_lightmap_models : 1; };
	};
	byte unknown08[0x30 - 8];
	point3f center;
	real radius;
	byte unknown40[0x10];
	point3f alternate_center;
	real alternate_radius;
};
struct s_visibility_object_header
{
	byte unknown00[8];
	s_visibility_object *object;
};

// Adds an object in reach to the query, or marks one more cluster for an object that is already in it. flag_a
// says that the cluster has the view's planar fog, and flag_b that the object belongs to the sky and needs no
// test. An object with flag 0x10000 casts no shadow. Only objects with lightmap models get a cluster mask.
// @retail 0x133050
void visibility_add_object(s_bit_vector_pool *data, long object_index, short section, bool flag_a, bool flag_b)
{
	if (g_object_masks_storage.marks[object_index & 0xffff] != g_object_masks_storage.stamp)
	{
		bool first = true;
		bool second = true;
		bool contained = true;
		s_visibility_object *object = ((s_visibility_object_header *)g_object_headers->data)[object_index & 0xffff].object;
		c_entry_list *filter = (c_entry_list *)data->filter;
		if (filter)
			filter = *(c_entry_list **)((byte *)filter + 0x14);
		point3f const *center;
		real radius;
		if (!data->mode)
		{
			center = &object->center;
			radius = object->radius;
		}
		else
		{
			center = &object->alternate_center;
			radius = object->alternate_radius;
		}
		bool visible = visibility_sphere_check_against_query(data, center, radius, filter, object_index, section, flag_b, &contained, &first, &second) || ((char)data->query_flags >> 7) != 0;
		if (data->mode && second)
			second = !(object->flags & 0x10000);
		if (visible)
		{
			bool in_front;
			bool behind;
			visibility_get_plane_sides(data, center, &behind, &in_front, radius);
			dword flags = visibility_pack_entry_flags(first, second, flag_a, flag_b, contained, behind, in_front);
			long entry = NONE;
			if (!(flags & 0x800) && TEST_FIELD_BIT(object->has_lightmap_models))
				entry = visibility_new_cluster_mask(data, section);
			if (data->lists[2]->add(object_index, (short)flags, 0, (short)entry))
				object_mark_once(object_index);
		}
	}
	else
	{
		c_entry_list *list = data->lists[2];
		short index = NONE;
		bool found = false;
		for (long i = 0; i < list->count && !found; i++)
		{
			found = list->longs_a[(short)i] == object_index;
			index = (short)i;
		}
		if (!(list->shorts_b[index] & 0x800))
		{
			short entry = list->shorts_d[index];
			if (entry != NONE)
				data->entries[entry][section >> 5] |= 1 << (section & 31);
		}
		if (flag_a)
		{
			list = data->lists[2];
			for (long i = 0; i < list->count; i++)
			{
				if (list->longs_a[(short)i] == object_index)
				{
					short *flags = &list->shorts_b[(short)i];
					*flags |= 0x400;
					break;
				}
			}
		}
		if (flag_b)
		{
			list = data->lists[2];
			for (long i = 0; i < list->count; i++)
			{
				if (list->longs_a[(short)i] == object_index)
				{
					short *flags = &list->shorts_b[(short)i];
					*flags |= 0x200;
					break;
				}
			}
		}
	}
}

bool cluster_contains_fog(long cluster_index, long value);

struct s_visible_cluster
{
	byte unknown00[0x24];
	word surface_count;
	byte unknown26[0x54 - 0x26];
	real bounds[3][2];
	byte unknown6c[0x98 - 0x6c];
	long instance_count;
	word *instances;
	byte unknowna0[0xb0 - 0xa0];
};
struct s_visible_instance
{
	byte unknown00[0x34];
	short definition;
	byte unknown36[6];
	point3f center;
	real radius;
	byte unknown4c[0x58 - 0x4c];
};
struct s_visibility_bsp
{
	byte unknown00[0xa0];
	s_visible_cluster *clusters;
	byte unknowna4[0x13c - 0xa4];
	byte *definitions;
	long instance_count;
	s_visible_instance *instances;
};

short visible_geometry_add(long geometry, dword flags,
    long tag, dword key, long category, short instance, long material, byte *object, short mask, byte mode,
    void *context, long object_index, real intensity, long group, long group_type,
    bool outside, bool whole, bool first_component, real first_opacity, real second_opacity,
    real depth, word level, point3f const *position, real radius);

// Adds each found cluster to the visible geometry list with its size on the screen in pixels, taken from the
// sphere around its box. A cluster nearer than 0.1 units counts as 0.1 units away.
// @retail 0x133390
void visibility_submit_clusters(s_bit_vector_pool const *data)
{
	c_entry_list *cluster_list = data->lists[0];
	for (long list_index = 0; list_index < cluster_list->count; list_index++)
	{
		dword geometry_flags = visibility_get_geometry_flags(data, cluster_list->shorts_b[(short)list_index]);
		long cluster_index = cluster_list->longs_a[(short)list_index];
		short found_index = ((signed char const *)data->indices)[(short)cluster_index];
		s_visible_cluster const *cluster = &((s_visibility_bsp *)g_loaded_level_section)->clusters[cluster_index];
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
		real view_depth = center.y * g_render_view_storage.projection.camera.up.k + center.x * g_render_view_storage.projection.camera.right.k + center.z * g_render_view_storage.projection.camera.forward.k + g_render_view_storage.projection.camera.position.z;
		if (!(view_depth >= 0.0f))
			view_depth = 0.0f - view_depth;
		if (!(view_depth > 0.1f))
			view_depth = 0.1f;
		real screen_size = (g_render_view_storage.projection.scale.y / view_depth) * bounding_radius * 2.0f;
		visible_geometry_add(cluster_index, geometry_flags | 0x40, NONE, NONE, 0, NONE, 0, NULL,
			found_index, 0xff, NULL, NONE, screen_size, NONE, NONE, false, false,
			false, 0.0f, 0.0f, 0.0f, 0, g_real_math_origin3d, 0.0f);
		cluster_list = data->lists[0];
	}
}

// Adds each found instance to the visible geometry list. It fades out as its size on the screen falls from 32
// to 25 pixels, where instances with a radius below 0.13 count as 1.75 times as large. One that is gone gets
// the flag 1 in the list.
// @retail 0x133520
void __stdcall visibility_submit_instances(s_bit_vector_pool *data)
{
	s_visibility_bsp *bsp = (s_visibility_bsp *)g_loaded_level_section;
	long list_index = 0;
	while (list_index < data->lists[3]->count)
	{
		long instance_index = (short)data->lists[3]->longs_a[(short)list_index];
		s_visible_instance *instance = &bsp->instances[(short)instance_index];
		dword geometry_flags = visibility_get_geometry_flags(data, data->lists[3]->shorts_b[(short)list_index]);
		point3f const *bounds_center = &instance->center;
		real view_depth = bounds_center->z * g_render_view_storage.projection.camera.forward.k + bounds_center->y * g_render_view_storage.projection.camera.up.k + bounds_center->x * g_render_view_storage.projection.camera.right.k + g_render_view_storage.projection.camera.position.z;
		if (!(view_depth >= 0.0f))
			view_depth = 0.0f - view_depth;
		if (!(view_depth > 0.1f))
			view_depth = 0.1f;
		real screen_size = (instance->radius / view_depth) * g_render_view_storage.projection.scale.y * 2.0f;
		short cluster_mask_index = data->lists[3]->shorts_d[(short)list_index];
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
		if (!(data->lists[3]->shorts_b[(short)list_index] & 0x800))
			geometry_flags |= 0x40;
		else
			geometry_flags |= 1;
		if (opacity_byte > 0)
		{
			visible_geometry_add(0, geometry_flags | 0x1008, NONE, 0xffffffff, 0, instance_index,
				0, NULL, cluster_mask_index, opacity_byte, instance, NONE, screen_size, NONE, NONE,
				false, false, false, 0.0f, 0.0f, 0.0f, 0, bounds_center, instance->radius);
		}
		else
			data->lists[3]->shorts_b[(short)list_index] |= 1;
		list_index++;
	}
}

__forceinline bool visibility_append(c_entry_list *list, long index, short flags, short entry)
{
	if ((word)list->count < list->maximum_count - 1)
	{
		list->longs_a[(word)list->count] = index;
		list->shorts_b[(word)list->count] = flags;
		list->longs_c[(word)list->count] = 0;
		list->shorts_d[(word)list->count] = entry;
		list->count++;
		return true;
	}
	return false;
}

/* the instance list of the query's filter, or NULL without a filter */
static inline c_entry_list *visibility_filter_instance_list(s_bit_vector_pool const *data)
{
	if (!data->filter)
		return NULL;
	return *(c_entry_list **)((byte *)data->filter + 0x18);
}

// Adds the found clusters, and the instances in them that are in reach, to the lists of a query. With a
// filter, a cluster that has surfaces but is not in the filter's list is left out together with its
// instances.
// @retail 0x134390
void __stdcall visibility_gather_clusters_and_instances(s_bit_vector_pool *data)
{
	if (data->query_flags & 0x20)
		return;
	for (long i = 0; (short)i < ((s_sort_context *)data->context)->count; i++)
	{
		s_sort_entry *item = &((s_sort_context *)data->context)->entries[(short)i];
		s_visible_cluster *cluster = &((s_visibility_bsp *)g_loaded_level_section)->clusters[item->value];
		data->flags[item->value >> 5] |= 1 << (item->value & 31);
		((byte *)data->indices)[item->value] = (byte)i;
		if (cluster->surface_count > 0)
		{
			long cluster_index = item->value;
			s_visible_cluster *bounds = &((s_visibility_bsp *)g_loaded_level_section)->clusters[cluster_index];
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
			if (data->filter && (data->query_flags & 1))
			{
				c_entry_list *list = *(c_entry_list **)((byte *)data->filter + 0xc);
				short index = NONE;
				for (long j = 0; j < (word)list->count; j++)
				{
					if (list->longs_a[j] == cluster_index)
					{
						index = (short)j;
						break;
					}
				}
				if (index == NONE)
					continue;
			}
			short flags = (cluster_contains_fog(cluster_index, g_render_view_storage.view_context.planar_fog_index) ? 0x400 : 0) |
				(behind ? 0x8000 : 0) | 0x3000;
			c_entry_list *list = data->lists[0];
			if ((word)list->count < list->maximum_count - 1)
			{
				list->longs_a[(word)list->count] = cluster_index;
				list->shorts_b[(word)list->count] = (in_front ? 0x4000 : 0) | flags;
				list->longs_c[(word)list->count] = 0;
				list->shorts_d[(word)list->count] = NONE;
				list->count++;
			}
		}
		for (long j = 0; j < cluster->instance_count; j++)
		{
			word instance_index = cluster->instances[j];
			s_visibility_bsp *current_bsp = (s_visibility_bsp *)g_loaded_level_section;
			s_visible_instance *instance = &current_bsp->instances[instance_index];
			byte *definition = current_bsp->definitions + instance->definition * 0xc8;
			if (g_cluster_marks_storage.instance_visit_stamps[(short)instance_index] != g_cluster_marks_storage.current_instance_stamp)
			{
				c_entry_list *filter = visibility_filter_instance_list(data);
				if (*(word *)(definition + 0x24) > 0)
				{
					bool contained, first, second;
					if (visibility_sphere_check_against_query(data, &instance->center, instance->radius, filter, instance_index, (short)i, false, &contained, &first, &second) || ((char)data->query_flags >> 7) != 0)
					{
						long entry = NONE;
						bool behind;
						bool in_front;
						visibility_get_plane_sides(data, &instance->center, &behind, &in_front, instance->radius);
						short flags = (cluster_contains_fog(item->value, g_render_view_storage.view_context.planar_fog_index) ? 0x400 : 0) |
							(in_front ? 0x4000 : 0) | (second ? 0x2000 : 0) | (first ? 0x1000 : 0) |
							(contained ? 0x800 : 0) | (behind ? 0x8000 : 0);
						if (!(flags & 0x800))
							entry = visibility_new_cluster_mask(data, (short)i);
						if (visibility_append(data->lists[3], instance_index, flags, (short)entry))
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
					found = list->longs_a[(short)k] == instance_index;
					index = (short)k;
				}
				if (!(list->shorts_b[index] & 0x800))
				{
					short entry_slot = list->shorts_d[index];
					data->entries[entry_slot][(short)i >> 5] |= 1 << ((short)i & 31);
				}
				if (cluster_contains_fog(item->value, g_render_view_storage.view_context.planar_fog_index))
					data->lists[3]->shorts_b[index] |= 0x400;
			}
		}
	}
}

#include <xmmintrin.h>
#include "object_lifecycle.h"
long lights_collect_first_person(long object_index, long *indices, long maximum);

struct s_visibility_link
{
	long salt;
	long object_index;
	long next;
};
/* Returns the object or light of a link and moves on to the next link; NONE at the end of the chain. */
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

// Goes through the objects and lights of each found cluster and adds those in reach to the query. The camera
// also gets the lights of the player's first person view that lie in no cluster. The objects in the cluster
// of the view's sky belong to the sky and are always added.
// @retail 0x132220
void __stdcall visibility_gather_objects_and_lights(s_bit_vector_pool *data)
{
	short extra_cluster = NONE;
	for (long i = 0; i < ((s_sort_context *)data->context)->count; i++)
	{
		s_sort_context *context = (s_sort_context *)data->context;
		s_sort_entry *entry = &context->entries[i];
		long cluster = entry->value;
		bool selected = cluster_contains_fog(cluster, g_render_view_storage.view_context.planar_fog_index);
		long next;
		long index;
		if (!(data->query_flags & 0x40))
		{
			next = ((long *)g_partition_colliding_storage.cluster_first_data_references)[cluster];
			for (index = visibility_next((s_record_pool *)g_partition_colliding_storage.data_references, &next); index != NONE; index = visibility_next((s_record_pool *)g_partition_colliding_storage.data_references, &next))
			{
				if (!(data->query_flags & 0x400) || *((byte *)((s_visibility_object_header *)g_object_headers->data)[index & 0xffff].object + 0xaa) == 7)
					visibility_add_object(data, index, (short)i, selected, false);
			}
			next = ((long *)g_partition_noncolliding_storage.cluster_first_data_references)[entry->value];
			for (index = visibility_next((s_record_pool *)g_partition_noncolliding_storage.data_references, &next); index != NONE; index = visibility_next((s_record_pool *)g_partition_noncolliding_storage.data_references, &next))
				visibility_add_object(data, index, (short)i, selected, false);
		}
		if (data->mode == 0 && !(data->query_flags & 0x10))
		{
			next = ((long *)g_light_visibility_clusters.cluster_first_data_references)[entry->value];
			for (index = visibility_next((s_record_pool *)g_light_visibility_clusters.data_references, &next); index != NONE; index = visibility_next((s_record_pool *)g_light_visibility_clusters.data_references, &next))
				visibility_add_light(data, index, i, false);
		}
		if (extra_cluster == NONE && data->mode == 0 && g_render_view_storage.view_context.kind && g_render_view_storage.view_context.sky_index != NONE && g_scenario_loaded_structure != NONE)
		{
			byte *bsp = (byte *)g_loaded_level_section;
			if (*(long *)(bsp + 0xac) > 0)
				extra_cluster = (*(short **)(bsp + 0xb0))[g_render_view_storage.view_context.sky_index];
		}
	}
	if (data->mode == 0 && !(data->query_flags & 0x10) && data->location.cluster_index != NONE)
	{
		long indices[4];
		long count = lights_collect_first_person(g_render_view_storage.view_context.player_index, indices, 4);
		for (long i = 0; i < count; i++)
		{
			long index = indices[i];
			s_visible_light_view *light = &((s_visible_light_view *)g_lights->data)[index & 0xffff];
			if (((s_visible_light_view *)g_lights->data)[index & 0xffff].cluster_index == NONE && light_is_bright_enough(index) && light->stamp != g_light_marks_storage.stamp)
			{
				if (data->lists[1]->add(index, 0, 0, NONE))
					light_mark_visited(index);
			}
		}
	}
	if (extra_cluster != NONE && !(data->query_flags & 0x40))
	{
		long next = ((long *)g_partition_colliding_storage.cluster_first_data_references)[extra_cluster];
		long index;
		for (index = visibility_next((s_record_pool *)g_partition_colliding_storage.data_references, &next); index != NONE; index = visibility_next((s_record_pool *)g_partition_colliding_storage.data_references, &next))
			visibility_add_object(data, index, NONE, false, true);
		next = ((long *)g_partition_noncolliding_storage.cluster_first_data_references)[extra_cluster];
		for (index = visibility_next((s_record_pool *)g_partition_noncolliding_storage.data_references, &next); index != NONE; index = visibility_next((s_record_pool *)g_partition_noncolliding_storage.data_references, &next))
			visibility_add_object(data, index, NONE, false, true);
	}
}

/* Where the view volumes of a query overlap those of its filter: the number of overlaps in all and for each
   view of the query, the first one for each view, and the records, each with the overlap as seen in the
   query's view. */
struct s_volume_overlap_records
{
	long record_count;
	long view_overlap_count[6];
	long first_overlap_indices[6];
	byte *projected_frustums;
};

struct s_view;
struct s_view_frustum;
struct s_projection_clip_bounds;
struct s_projected_frustum;
bool frustum_project_onto_view(s_view_frustum const *source, s_view *view, s_projection_clip_bounds const *clip, s_projected_frustum *result, bool make_hull);

// Cuts the view volumes of a query and of its filter in one shared cluster with each other and records the
// overlaps for one view of the query. Returns whether there was one, or false when the records are full. The
// first volume of the filter is always taken from view 0, which is also the only one the caller asks for.
// @retail 0x132780
bool visibility_volumes_clip_in_cluster(s_sort_context const *filter_context, s_sort_context const *query_context, long query_order, long filter_view, long maximum_count, long filter_order, long query_view, s_volume_overlap_records *overlaps)
{
	// These statements do nothing but match the original's code.
	(void)&filter_context;
	(void)&query_context;
	(void)&query_order;
	(void)&filter_view;
	(void)&maximum_count;
	s_sort_entry const *filter_cluster = &filter_context->entries[filter_context->order[filter_order]];
	s_sort_entry const *query_cluster = &query_context->entries[query_context->order[query_order]];
	bool has_overlap = false;
	for (long query_volume_index = 0; query_volume_index < ((short const *)query_cluster)[query_view + 1]; query_volume_index++)
	{
		byte const *query_volume = (byte const *)query_context + 0x1974 + (((short const *)query_cluster)[query_view + 7] + query_volume_index) * 0x108;
		for (long filter_volume_index = 0; filter_volume_index < ((short const *)filter_cluster)[filter_view + 1]; filter_volume_index++)
		{
			byte const *filter_volume = (byte const *)filter_context + 0x1974 + (((short const *)filter_cluster)[7] + filter_volume_index) * 0x108;
			if (overlaps->record_count >= maximum_count)
				return false;
			byte *record = overlaps->projected_frustums + overlaps->record_count * 0x9c;
			if (frustum_project_onto_view((s_view_frustum const *)filter_volume, (s_view *)((byte const *)query_context + 4 + *(long const *)query_volume * 0x1bc), (s_projection_clip_bounds const *)query_volume, (s_projected_frustum *)record, false))
			{
				long record_index = overlaps->record_count++;
				*(long *)(record + 0x94) = ((short const *)query_cluster)[query_view + 7] + query_volume_index;
				*(long *)(record + 0x98) = query_view;
				if (overlaps->first_overlap_indices[query_view] == NONE)
					overlaps->first_overlap_indices[query_view] = record_index;
				overlaps->view_overlap_count[query_view]++;
				has_overlap = true;
			}
		}
	}
	return has_overlap;
}

// Walks the clusters that a query shares with its filter and records where their view volumes overlap. Both
// lists are sorted by cluster, so one walk through them is enough.
// @retail 0x132900
void visibility_intersect_queries(s_bit_vector_pool *data, s_sort_context const *query_context, s_sort_context const *filter_context)
{
	// These statements do nothing but match the original's code.
	(void)&data;
	(void)&filter_context;
	long query_order = 0;
	long filter_order = 0;
	while (query_order < query_context->count && filter_order < filter_context->count)
	{
		s_sort_entry const *query_cluster = &query_context->entries[query_context->order[query_order]];
		s_sort_entry const *filter_cluster = &filter_context->entries[filter_context->order[filter_order]];
		short cluster_index = query_cluster->value;
		if (filter_cluster->value > cluster_index)
			query_order++;
		else if (filter_cluster->value < cluster_index)
			filter_order++;
		else
		{
			if (*(short const *)filter_cluster->frustum_ranges > 0)
			{
				for (long query_view = 0; query_view < *(short const *)query_context; query_view++)
				{
					if (((short const *)query_cluster->frustum_ranges)[query_view] > 0)
						visibility_volumes_clip_in_cluster(filter_context, query_context, query_order, 0, *(short *)((byte *)data + 0x2ade), filter_order, query_view, (s_volume_overlap_records *)((byte *)data + 0x2a98));
				}
			}
			query_order++;
			filter_order++;
		}
	}
}

struct s_visible_cluster_collection;
void __stdcall visibility_find_clusters_through_portals(long camera_count, byte *cameras, long cluster_index, s_visible_cluster_collection *collection);
void visibility_find_potential_clusters(long cluster_index, s_visible_cluster_collection *collection, byte const *camera);

// Runs a visibility query and makes it the one whose results the renderer collects. mode is 0 for the camera,
// 1 for a light and 2 for the shadow of an object; the last two share a query. frusta holds count cameras,
// center and radius are the sphere of the query, and cluster is where it starts, or NONE to find it from the
// center. flags are the query_flags of s_bit_vector_pool.
// @retail 0x1320f0
s_bit_vector_pool *visibility_query_run(long mode, long flags, byte const *frusta, long count,
	byte const *center, real radius, void *filter, bool use_plane, real plane_offset, long cluster)
{
	s_bit_vector_pool *data = &g_visibility_camera_query;
	if (mode)
		data = &g_visibility_light_query;
	long type = visibility_query_begin(data, mode, (s_visibility_view_volume const *)frusta, cluster, count, flags,
		filter, (point3f const *)center, radius, use_plane, plane_offset);
	g_material_records_storage.positions.state = (s_visible_geometry_pass *)data;
	visibility_query_clear(data);
	switch (type)
	{
	case 0:
		visibility_find_clusters_through_portals(count, (byte *)frusta, data->location.cluster_index, (s_visible_cluster_collection *)data->context);
		if (data->filter)
			visibility_intersect_queries(data, (s_sort_context const *)data->context, *(s_sort_context const **)data->filter);
		break;
	case 1:
		visibility_find_clusters_in_sphere((s_visibility_sphere_view *)data);
		break;
	case 2:
		visibility_find_potential_clusters(cluster, (s_visible_cluster_collection *)data->context, frusta);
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
