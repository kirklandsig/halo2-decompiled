// @flags /O2 /arch:SSE /Gr
#include "object_masks_storage.h"
#include "partition_colliding_storage.h"
#include "projection_storage.h"
/* UNKNOWN_1689B0.CPP: collision queries (0x1689b0..0x16b569): the flag
   conversions between the query flags and the collision tests' own, and the
   test of a surface against the query */

#include "unknown_11c920.h"
#include "segment_sphere.h"
#include "globals.h"
#include "unknown_0259d0.h"
#include "vehicle_ray.h"
#include "vector_products.h"
#include "normalize3d.h"

#define FLAG(bit) (1 << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

/* a collision result, as read here */
struct s_collision_surface_entry
{
	byte unknown0[4];
	dword flags;
};

struct s_collision_result_view
{
	byte unknown00[0x98];
	long surface_count;
	s_collision_surface_entry *surfaces;
};

struct s_collision_index_block
{
	byte unknown00[0x40];
	long count;
	short *indices;
};

struct s_match_globals_collision_view
{
	byte unknown00[0xc4];
	long block_count;
	s_collision_index_block *blocks;
};

// @retail 0x1689b0
bool collision_surface_test(s_collision_result_view const *result, long surface_index, dword flags)
{
	bool valid = true;

	if (result->surface_count <= 0 || (result->surfaces[result->surface_count - 1].flags & 0x10))
	{
		valid = false;
	}
	else if (flags & 0x40000)
	{
		s_match_globals_collision_view *globals = (s_match_globals_collision_view *)g_4e0348;

		if (globals->block_count > 0 && globals->blocks)
		{
			s_collision_index_block *block = globals->blocks;

			if (surface_index < 0 || surface_index >= block->count || block->indices[surface_index * 2] == NONE)
			{
				valid = false;
			}
		}
	}
	return valid;
}

// @retail 0x168ae0
inline dword collision_flags_to_test_flags(dword flags)
{
	dword result = 0;

	SET_FLAG(result, 0, TEST_FLAG(flags, 23));
	SET_FLAG(result, 1, TEST_FLAG(flags, 24));
	SET_FLAG(result, 2, TEST_FLAG(flags, 25));
	SET_FLAG(result, 3, TEST_FLAG(flags, 26));
	SET_FLAG(result, 4, TEST_FLAG(flags, 27));
	SET_FLAG(result, 5, TEST_FLAG(flags, 28));
	return result;
}

// @retail 0x16b500
word collision_flags_to_object_flags(dword flags)
{
	word result = 0;

	SET_FLAG(result, 0, true);
	SET_FLAG(result, 1, TEST_FLAG(flags, 19));
	SET_FLAG(result, 2, TEST_FLAG(flags, 18));
	SET_FLAG(result, 3, TEST_FLAG(flags, 30));
	SET_FLAG(result, 4, TEST_FLAG(flags, 20));
	SET_FLAG(result, 5, TEST_FLAG(flags, 22));
	SET_FLAG(result, 6, TEST_FLAG(flags, 21));
	return result;
}

/* the object header and object fields the collision filters read */
struct s_collision_object_header
{
	byte unknown00[2];
	byte flags;
	byte type;
	byte unknown04[4];
	struct s_collision_object *object;
};

struct s_collision_object
{
	byte unknown000[4];
	dword unknown_bit0 : 1;
	dword unknown_bits1 : 19;
	dword bit20 : 1;
	dword bit21 : 1;
	dword bit22 : 1;
	dword unknown_bits23 : 8;
	dword bit31 : 1;
	byte unknown008[4];
	long next_object;
	long field_xf86fb0;
	byte unknown014[0x40 - 0x14];
	point3f center;
	real radius;
	byte unknown050[0xaa - 0x50];
	char type;
	byte unknown0ab[0x10a - 0xab];
	word unknown10a_bits0 : 2;
	word bit10a_2 : 1;
	word unknown10a_bits3 : 13;
	byte unknown10c[0x12c - 0x10c];
	dword unknown12c_bit0 : 1;
	dword bit12c_1 : 1;
	dword unknown12c_bits2 : 30;
	byte unknown130[0x348 - 0x130];
	word unknown348_bits0 : 3;
	word bit348_3 : 1;
	word unknown348_bits4 : 12;
};

// @retail 0x168a10
bool collision_object_test(long object_index, s_collision_object_header const *header, s_collision_object const *object, dword flags,
	long ignore_object_index, long ignore_object_index2)
{
	bool result = false;
	s_collision_object const volatile *observed = object;

	if (object_index != ignore_object_index && object_index != ignore_object_index2 && !(header->flags & 0x10) &&
		!(*(dword const *)((byte const *)object + 4) & 1))
	{
		word type = header->type;

		if ((flags & (1 << (type + 4))) &&
			!((flags & 0x80000) && TEST_FIELD_BIT(observed->bit20)) &&
			!((flags & 0x40000) && !TEST_FIELD_BIT(observed->bit22)) &&
			!((flags & 0x40000000) && !TEST_FIELD_BIT(observed->bit31)))
		{
			if (type == 0)
			{
				if (!((flags & 0x100000) && TEST_FIELD_BIT(object->bit10a_2)) && !((flags & 0x400000) && TEST_FIELD_BIT(object->bit348_3)))
				{
					result = true;
				}
			}
			else if (type != 0xb || !((flags & 0x200000) && TEST_FIELD_BIT(object->bit12c_1)))
			{
				result = true;
			}
		}
	}
	return result;
}

// @retail 0x16b430
word collision_object_flags(long object_index)
{
	s_collision_object_header *header = &((s_collision_object_header *)g_4e0300->data)[object_index & 0xffff];
	s_collision_object *object = header->object;
	long type = object->type;
	word result = 0;

	if ((header->flags & 0x10) || (*(dword *)((byte *)object + 4) & 1))
	{
		result = 1;
	}
	SET_FLAG(result, 1, TEST_FIELD_BIT(object->bit20));
	SET_FLAG(result, 2, !TEST_FIELD_BIT(object->bit22));
	if (!TEST_FIELD_BIT(object->bit31))
	{
		result |= FLAG(3);
	}
	if (type == 0)
	{
		SET_FLAG(result, 4, TEST_FIELD_BIT(object->bit10a_2));
		SET_FLAG(result, 5, TEST_FIELD_BIT(object->bit348_3));
	}
	else if (type == 0xb)
	{
		SET_FLAG(result, 6, TEST_FIELD_BIT(object->bit12c_1));
	}
	return result;
}

/* the lookup of 0x1efb40 (unknown_1efac0.cpp) */
struct s_lookup
{
	long handle;
	void *tag_a;
	void *tag_b;
	void *pointer_a;
	void *pointer_b;

	bool initialize(long object_handle);
};

struct s_table_holder;
void *function_1efd80(s_table_holder *holder, dword position);

bool function_1efdc0(s_lookup *lookup, point3f const *point);
bool object_or_parent_hidden(long object_index);

// @retail 0x168e20
bool __stdcall function_168e20(long object_index, bool skip_test, dword flags,
	point3f const *point, long ignore_object_index, long ignore_object_index2)
{
	// The recursive call passes these arguments on the stack.
	(void)&object_index;
	(void)&skip_test;
	do
	{
		s_collision_object_header *header = &((s_collision_object_header *)g_4e0300->data)[object_index & 0xffff];
		s_collision_object *object = header->object;
		if (!skip_test)
		{
			if (!collision_object_test(object_index, header, object, flags, ignore_object_index, ignore_object_index2))
				goto next;
			real x = object->center.x - point->x;
			real y = object->center.y - point->y;
			real z = object->center.z - point->z;
			real radius = object->radius;
			real distance_squared = x * x;
			distance_squared += y * y;
			distance_squared += z * z;
			if (!(distance_squared <= radius * radius))
				goto next;
		}
		{
			s_lookup lookup;
			s_lookup *lookup_pointer = &lookup;
			if (lookup_pointer->initialize(object_index) && function_1efdc0(lookup_pointer, point))
				return true;
		}
		if (!(flags & 0x20000))
		{
			long child = object->field_xf86fb0;
			if (child != NONE && !object_or_parent_hidden(child) &&
				function_168e20(child, false, flags, point, ignore_object_index, ignore_object_index2))
				return true;
		}
	next:
		object_index = object->next_object;
	} while (object_index != NONE);
	return false;
}

/* defined in unknown_183ee0.cpp */
struct s_slot_entry_list;
extern s_slot_entry_list *g_4e0340;

/* a collision result's surface reference, as read here */
struct s_collision_reference
{
	long type;
	byte unknown04[0x3c - 0x4];
	long permutation_index;
	long object_handle;
	byte unknown44[4];
	dword position;
};

struct s_168ce0_section
{
	byte unknown00[0x70];
	byte data[0xc8 - 0x70];
};

struct s_168ce0_permutation
{
	byte unknown00[0x34];
	short section_index;
	byte unknown36[0x58 - 0x36];
};

struct s_168ce0_bsp_view
{
	byte unknown000[0x13c];
	s_168ce0_section *sections;
	byte unknown140[4];
	s_168ce0_permutation *permutations;
};

// @retail 0x168ce0
inline void *collision_reference_get_data(s_collision_reference const *reference)
{
	void *result = NULL;

	switch (reference->type)
	{
	case 1:
		result = g_4e0340;
		break;
	case 3:
	{
		s_168ce0_bsp_view *bsp = (s_168ce0_bsp_view *)g_4e0348;

		result = bsp->sections[bsp->permutations[reference->permutation_index].section_index].data;
		break;
	}
	case 4:
	{
		s_lookup lookup;

		if (lookup.initialize(reference->object_handle))
		{
			result = function_1efd80((s_table_holder *)&lookup, reference->position);
		}
		break;
	}
	}
	return result;
}
struct s_bsp3d;
long function_14a280(s_bsp3d *bsp, long index, point3f *point);
point3f *function_142700(transform4x3f const *matrix, point3f const *point, point3f *out);

struct s_168d60_instance;
struct s_168d60_bsp_view
{
	byte unknown000[0x13c];
	byte *sections;
	byte unknown140[4];
	struct s_168d60_instance *instances;
};

/* the structure's instanced geometry, as the point test reads it */
struct s_168d60_instance
{
	transform4x3f matrix;
	short section_index;
	byte unknown36[0x3c - 0x36];
	point3f center;
	real radius;
	byte unknown4c[0x58 - 0x4c];
};

// @retail 0x168d60
bool collision_point_inside_instance(long instance_index, point3f const *point, dword flags)
{
	bool result = false;
	s_168d60_bsp_view *bsp = (s_168d60_bsp_view *)g_4e0348;
	s_168d60_instance *instance = &bsp->instances[instance_index];
	byte *section = bsp->sections + instance->section_index * 0xc8;

	if (collision_surface_test((s_collision_result_view const *)section, instance_index, flags))
	{
		vector3f delta;

		vector3d_from_points3d(point, &instance->center, &delta);
		if (delta.j * delta.j + delta.k * delta.k + delta.i * delta.i <= instance->radius * instance->radius)
		{
			point3f local_point;

			function_142700(&instance->matrix, point, &local_point);
			if (function_14a280((s_bsp3d *)(section + 0x70), 0, &local_point) == NONE)
				result = true;
		}
	}
	return result;
}

/* a surface found by a collision test, before it is transformed */
struct s_168b40_surface
{
	long unknown00;
	plane3f const *plane;
	long unknown08;
	long unknown0c;
	dword flags;
	byte unknown14;
	byte unknown15;
	short unknown16;
};

/* the surface part of a collision result */
struct s_168b40_result
{
	byte unknown00[4];
	long unknown04;
	byte unknown08[0x28 - 0x8];
	plane3f plane;
	byte unknown38[0x4c - 0x38];
	long unknown4c;
	long unknown50;
	dword flags;
	byte unknown58;
	byte unknown59;
	short unknown5a;
};

static inline vector3f *transform4x3f_apply_normal(transform4x3f const *matrix, vector3f const *vector, vector3f *out)
{
	real x = vector->i, y = vector->j, z = vector->k;
	out->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	out->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	out->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
	return out;
}

/* out = -plane, normal and distance; 0x1652e0 (src/unknown_163110.cpp) negates its two clip planes with it as well */
PRIVATE __forceinline void plane_negate_168b40(plane3f const *plane, plane3f *out)
{
	out->i = 0.0f - plane->i;
	out->j = 0.0f - plane->j;
	out->k = 0.0f - plane->k;
	out->d = 0.0f - plane->d;
}

// @retail 0x168b40
void function_168b40(s_168b40_result *result, s_168b40_surface const *surface, transform4x3f const *matrix)
{
	result->unknown04 = surface->unknown00;
	if (matrix)
	{
		plane3f const *plane = surface->plane;

		real x = plane->i;
		real y = plane->j;
		real z = plane->k;
		result->plane.i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
		result->plane.j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
		result->plane.k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
		point3f const *position = &matrix->position;
		real distance = position->z * result->plane.k + plane->d * matrix->scale;
		distance += position->y * result->plane.j;
		distance += result->plane.i * position->x;
		result->plane.d = distance;
		if (surface->flags & 0x8000)
		{
			plane_negate_168b40(&result->plane, &result->plane);
		}
	}
	else if (surface->flags & 0x8000)
	{
		plane3f const *plane = surface->plane;

		result->plane.i = 0.0f - plane->i;
		result->plane.j = 0.0f - plane->j;
		result->plane.k = 0.0f - plane->k;
		result->plane.d = 0.0f - plane->d;
	}
	else
	{
		result->plane = *surface->plane;
	}
	result->unknown4c = surface->unknown08;
	result->unknown50 = surface->unknown0c;
	result->flags = surface->flags;
	result->unknown58 = surface->unknown14;
	result->unknown59 = surface->unknown15;
	result->unknown5a = surface->unknown16;
}

/* a collision result (0x5c bytes) */
struct s_collision_location
{
	long leaf_index;
	short cluster_index;
	short bsp_index;
};

struct s_collision_result_1697c0
{
	long type;
	real t;
	point3f point;
	s_collision_location start_location;
	s_collision_location end_location;
	short material_type;
	byte unknown26[2];
	plane3f plane;
	long instance_index;
	long unknown3c;
	long unknown40;
	byte unknown44[0x4c - 0x44];
	long bsp_surface_reference[3];
	byte bsp_surface_flags[2];
	short bsp_surface_index;
};

/* the structure bsp's test of a vector (lane C's 0x1de630), as read here */
struct s_collision_bsp_test_vector_result
{
	real t;
	plane3f const *plane;
	long surface_reference[3];
	byte surface_flags[2];
	short surface_index;
	long leaf_count;
	long leaves[0x100];
};

/* the structure bsp, as the vector test reads it */
struct s_1697c0_material
{
	byte unknown00[8];
	short material_type;
	byte unknown0a[0x14 - 0xa];
};

struct s_1697c0_leaf
{
	short cluster_index;
	byte unknown02[6];
};

struct s_1697c0_instanced_plane
{
	byte unknown00[2];
	short material_type;
	plane3f plane;
	byte unknown14[0x18 - 0x14];
};

struct s_1697c0_cluster
{
	byte unknown00[0x70];
	char instanced_plane_reference;
	byte unknown71[0x98 - 0x71];
	long instance_count;
	short *instances;
	byte unknowna0[0xb0 - 0xa0];
};

struct s_1697c0_bsp
{
	byte unknown00[0x10];
	s_1697c0_material *materials;
	byte unknown14[0x30 - 0x14];
	s_1697c0_leaf *leaves;
	byte unknown34[0x68 - 0x34];
	s_1697c0_instanced_plane *instanced_planes;
	byte unknown6c[0xa0 - 0x6c];
	s_1697c0_cluster *clusters;
};

/* an object's reference in a cluster (the object cluster iterator's) */
struct s_object_cluster_reference
{
	byte type;
	byte unknown01;
	word flags;
	point3f center;
	real radius;
};

struct s_object_cluster_iterator
{
	long next;
};

struct s_bsp3d;
inline dword collision_flags_to_test_flags(dword flags);
word collision_flags_to_object_flags(dword flags);
bool function_1de630(dword test_flags, s_slot_entry_list *bsp, s_collision_bsp_test_vector_result *result, real maximum_t,
	long maximum_leaf_count, byte const *arg_c9e1f7, point3f const *point, vector3f const *vector);
bool function_244980(long cluster_index, point3f const *point, vector3f const *vector, dword flags,
	dword test_flags, s_collision_result_1697c0 *result);
long function_b8940(long cluster_index, s_object_cluster_reference **reference, s_object_cluster_iterator *iterator);
long function_b89b0(s_object_cluster_reference **reference, s_object_cluster_iterator *iterator);
bool __stdcall function_169510(long object_index, bool a, dword flags, dword test_flags, point3f const *point,
	vector3f const *vector, long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result);

struct s_lookup_ray_hit_ad
{
	real t;
	plane3f const *plane;
	long surface_reference[3];
	byte surface_flags[2];
	short surface_index;
	long leaf_count;
	long leaves[256];
};

struct s_lookup_ray_result
{
	dword position;
	short node;
	short item;
	s_lookup_ray_hit_ad hit;
};

bool function_1eff40(s_lookup *lookup, long flags, point3f const *point,
	vector3f const *direction, s_lookup_ray_result *result);
short *function_d8ae0(long object_index, long region_index, short *material);

// Matched in a full build with stand-in SDK headers (was 12): the material type is stored through a pointer to the
// field, and the material buffer is two words with the second passed (retail passes esp+0x1a, the second word of a
// 4-byte cell; the first word is never written, so the exact type of the local is a guess).
// Before:
// score 12 (was 26): the material local sits at esp+0x18 where retail has
// esp+0x1a, and the material store is scheduled after the hit copies; tried
// the local declared first, between found and lookup, in the inner block and
// as a one-element array, all 12.
// @retail 0x169510
bool __stdcall function_169510(long object_index, bool a, dword flags, dword test_flags, point3f const *point,
	vector3f const *vector, long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result)
{
	bool found = false;
	s_lookup lookup;
	s_lookup_ray_result hit;
	short material[2];
	do
	{
		s_collision_object_header *header = &((s_collision_object_header *)g_4e0300->data)[object_index & 0xffff];
		s_collision_object *object = header->object;
		s_collision_object *saved_object = object;
		if (a || (collision_object_test(object_index, header, object, flags, ignore_object_index, ignore_unit_index) &&
			function_11e5e0(point, vector, (point3f const *)((byte *)object + 0x40), *(real *)((byte *)object + 0x4c))))
		{
			s_lookup *lookup_pointer = &lookup;
			if (lookup_pointer->initialize(object_index) && function_1eff40(lookup_pointer, test_flags, point, vector, &hit) && result->t > hit.hit.t)
			{
				result->type = 4;
				short *material_type = (short *)&result->material_type;
				*material_type = *function_d8ae0(lookup.handle, hit.hit.surface_index, &material[1]);
				result->instance_index = NONE;
				result->unknown3c = NONE;
				*(short *)result->unknown44 = hit.item;
				*(short *)(result->unknown44 + 2) = hit.node;
				*(dword *)(result->unknown44 + 4) = hit.position;
				result->unknown40 = object_index;
				function_168b40((s_168b40_result *)result, (s_168b40_surface const *)&hit.hit,
					(transform4x3f const *)lookup.pointer_b + hit.node);
				found = true;
				if (flags & 0x10000000) goto done;
			}
			if (!(flags & 0x20000))
			{
				long child_index = *(long *)((byte *)saved_object + 0x10);
				if (child_index != NONE && function_169510(child_index, false, flags, test_flags, point, vector,
					ignore_object_index, ignore_unit_index, result))
				{
					found = true;
					if (flags & 0x10000000) goto done;
				}
			}
		}
		object_index = *(long *)((byte *)saved_object + 0xc);
	} while (object_index != NONE);
done:
	return found;
}

struct s_biped_ground_collision;
struct s_location;
extern short g_4686c4;
void function_11bed0(s_location *location, point3f const *point);

PRIVATE inline void collision_location_reset_1696d0(s_collision_location *location)
{
	location->leaf_index = NONE;
	location->cluster_index = NONE;
	location->bsp_index = g_4686c4;
}

PRIVATE inline void point_along_vector_1696d0(point3f const *point, vector3f const *vector, real t, point3f *result)
{
	result->x = vector->i * t + point->x;
	result->y = vector->j * t + point->y;
	result->z = vector->k * t + point->z;
}

// @retail 0x1696d0
bool function_1696d0(long flags, s_biped_ground_collision *output, long object_index,
	point3f const *point, vector3f const *vector, long ignore_object_index, long ignore_unit_index)
{
	/* retail keeps the point on the stack */
	point3f const *const *point_reference = &point;
	s_collision_result_1697c0 *collision = (s_collision_result_1697c0 *)output;
	collision->type = 0;
	collision->t = 1.0f;
	collision_location_reset_1696d0(&collision->start_location);
	collision_location_reset_1696d0(&collision->end_location);
	bool found = false;
	collision->instance_index = NONE;
	collision->unknown3c = NONE;
	collision->unknown40 = NONE;
	if ((flags & 8) && !(flags & 0x1fff0)) flags |= 0x1fff0;
	if (!object_or_parent_hidden(object_index) &&
		function_169510(object_index, false, flags, collision_flags_to_test_flags(flags),
			*point_reference, vector, ignore_object_index, ignore_unit_index, collision))
		found = true;
	point_along_vector_1696d0(*point_reference, vector, collision->t, &collision->point);
	function_11bed0((s_location *)&collision->end_location, &collision->point);
	return found;
}
struct s_location;
void function_11bed0(s_location *location, point3f const *point);

extern short g_4686c4;
extern short g_47d8e0;
extern byte *g_4ed280;
#include "cluster_marks_storage.h"
#include "instance_marks_storage.h"
extern s_bsp3d *g_4e033c;

static inline long collision_leaf_cluster(long leaf_index)
{
	long result;

	if (leaf_index != NONE)
	{
		result = ((s_1697c0_bsp *)g_4e0348)->leaves[leaf_index].cluster_index;
	}
	else
	{
		result = NONE;
	}
	return result;
}

struct s_material_168f40
{
	byte unknown00[0xc];
	short material;
	byte unknown0e[2];
};

struct s_palette_168f40
{
	byte unknown000[0x34c];
	s_material_168f40 *materials;
};

// `inline`: retail's callers keep no XMM value across this call (0xf6670 re-makes its zero after it, where a
// plain definition lets the caller hold it in XMM7); the function stays out of line and matches either way.
// @retail 0x168f40
inline bool __stdcall function_168f40(long flags, s_vehicle_ray const *ray,
	long ignore_object_index, long ignore_object_index2)
{
	bool result = false;
	point3f const *point = &ray->point;
	long leaf = function_14a280(g_4e033c, 0, (point3f *)point);
	if (leaf == NONE)
		result = true;
	else if ((flags & 2) || (flags & 0xc))
	{
		s_1697c0_bsp *bsp = (s_1697c0_bsp *)g_4e0348;
		long cluster_index = bsp->leaves[leaf].cluster_index;
		if (flags & 2)
		{
			s_1697c0_cluster *cluster = &bsp->clusters[cluster_index];
			if (cluster->instanced_plane_reference != NONE)
			{
				char reference = cluster->instanced_plane_reference;
				if (reference & 0x80)
				{
					s_1697c0_instanced_plane *entry = &bsp->instanced_planes[reference & 0x7f];
					if (entry->material_type != NONE)
					{
						real distance = entry->plane.k * point->z;
						distance += entry->plane.j * point->y;
						distance += entry->plane.i * point->x;
						distance -= entry->plane.d;
						if (0.0f > distance)
							result = true;
					}
				}
				else if (((s_palette_168f40 *)g_4e0350)->materials[reference & 0x7f].material != NONE)
					result = true;
			}
		}
		if ((flags & 4) && !result)
		{
			s_1697c0_cluster *cluster = &bsp->clusters[cluster_index];
			for (long i = 0; i < cluster->instance_count; ++i)
			{
				long instance_index = cluster->instances[i];
				if (collision_point_inside_instance(instance_index, point, flags))
				{
					result = true;
					break;
				}
			}
		}
		if ((flags & 8) && !result)
		{
			s_object_cluster_reference *reference = NULL;
			word object_flags = collision_flags_to_object_flags(flags);
			word types = (word)(((dword)flags >> 4) & 0x1fff);
			s_object_cluster_iterator iterator;
			for (long object_index = function_b8940(cluster_index, &reference, &iterator);
				object_index != NONE; object_index = function_b89b0(&reference, &iterator))
			{
				if ((types & (1 << reference->type)) && !(reference->flags & object_flags))
				{
					real x = reference->center.x - point->x;
					real y = reference->center.y - point->y;
					real z = reference->center.z - point->z;
					real radius = reference->radius;
					real distance = x * x;
					distance += y * y;
					distance += z * z;
					if (distance <= radius * radius && object_index != ignore_object_index && object_index != ignore_object_index2 &&
						function_168e20(object_index, true, flags, point, ignore_object_index, ignore_object_index2))
					{
						result = true;
						break;
					}
				}
			}
		}
	}
	return result;
}

// @retail 0x1697c0
bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *collision)
{
	vector3f const * *vector_reference = &vector;
	point3f const * *point_reference = &point;
	s_1697c0_bsp *bsp;
	bool result = false;
	dword test_flags;
	s_collision_bsp_test_vector_result bsp_result;
	bsp = (s_1697c0_bsp *)g_4e0348;

	if (!(flags & 0x1800000))
	{
		flags |= 0x1800000;
	}
	collision->t = 1.0f;
	collision->type = 0;
	collision_location_reset_1696d0(&collision->start_location);
	collision_location_reset_1696d0(&collision->end_location);
	collision->instance_index = NONE;
	collision->unknown3c = NONE;
	collision->unknown40 = NONE;
	test_flags = collision_flags_to_test_flags(flags);
	if (function_1de630(test_flags, g_4e0340, &bsp_result, 3.4028235e38f, 0x100, g_4ed280 + g_4686c4 * 0x20 + 1, (*point_reference),
		(*vector_reference)) && (flags & 1))
	{
		short surface_index = bsp_result.surface_index;
		short const *material_type;

		collision->type = 1;
		if (surface_index != NONE)
		{
			material_type = &bsp->materials[surface_index].material_type;
		}
		else
		{
			material_type = &g_47d8e0;
		}
		collision->material_type = *material_type;
		collision->instance_index = NONE;
		collision->unknown3c = NONE;
		collision->unknown40 = NONE;
		collision->t = bsp_result.t;
		if (bsp_result.surface_reference[2] & 0x8000)
		{
			collision->plane.i = 0.0f - bsp_result.plane->i;
			collision->plane.j = 0.0f - bsp_result.plane->j;
			collision->plane.k = 0.0f - bsp_result.plane->k;
			collision->plane.d = 0.0f - bsp_result.plane->d;
		}
		else
		{
			collision->plane = *bsp_result.plane;
		}
		collision->bsp_surface_reference[0] = bsp_result.surface_reference[0];
		collision->bsp_surface_reference[1] = bsp_result.surface_reference[1];
		collision->bsp_surface_reference[2] = bsp_result.surface_reference[2];
		collision->bsp_surface_flags[0] = bsp_result.surface_flags[0];
		collision->bsp_surface_flags[1] = bsp_result.surface_flags[1];
		collision->bsp_surface_index = surface_index;
		result = true;
	}

	if (bsp_result.leaf_count > 0)
	{
		long leaf_index;

		leaf_index = bsp_result.leaves[0];
		collision->start_location.leaf_index = leaf_index;
		collision->start_location.cluster_index = (short)collision_leaf_cluster(leaf_index);
		collision->start_location.bsp_index = g_4686c4;
		leaf_index = bsp_result.leaves[bsp_result.leaf_count - 1];
		collision->end_location.leaf_index = leaf_index;
		collision->end_location.cluster_index = (short)collision_leaf_cluster(leaf_index);
		collision->end_location.bsp_index = g_4686c4;

		if ((flags & 0xe) && (!result || !(flags & 0x10000000)))
		{
			long leaf;

			g_4e7414++;
			g_4e7411 = true;
			if (flags & 4)
			{
				g_4e7c1c++;
				g_4e7c18 = true;
			}
			if (flags & 8)
			{
				g_4de2fc++;
				g_4de2f8 = true;
				if (!(flags & 0x1fff0))
				{
					flags |= 0x1fff0;
				}
			}
			for (leaf = 0; leaf < bsp_result.leaf_count; leaf++)
			{
				long cluster_index = collision_leaf_cluster(bsp_result.leaves[leaf]);

				if (g_4e7418[(short)cluster_index] == g_4e7414)
				{
					continue;
				}
				g_4e7418[(short)cluster_index] = g_4e7414;
				s_1697c0_cluster *cluster = &bsp->clusters[cluster_index];

				if (flags & 2)
				{
					long reference = cluster->instanced_plane_reference;

					if ((char)reference != NONE && (reference & 0x80))
					{
						long plane_index = cluster->instanced_plane_reference & 0x7f;
						s_1697c0_instanced_plane *instanced_plane = &bsp->instanced_planes[plane_index];

						if (instanced_plane->material_type != NONE)
						{
							real point_distance = plane_distance_to_point(&instanced_plane->plane, (*point_reference));
							real vector_distance = dot3f((*vector_reference), &instanced_plane->plane.n);

							if ((point_distance > 0.0f) != (vector_distance > 0.0f))
							{
								real vector_length = (real)fabs(vector_distance);

								if (vector_length > (real)fabs(point_distance) && vector_length >= 0.0001f)
								{
									real t = 0.0f - point_distance / vector_distance;

									if (collision->t > t)
									{
										bool behind = 0.0f > point_distance;

										collision->type = 2;
										collision->t = t;
										collision->material_type = instanced_plane->material_type;
										collision->plane = instanced_plane->plane;
										if (behind)
										{
											plane_negate_168b40(&collision->plane, &collision->plane);
										}
										collision->instance_index = plane_index;
										collision->unknown3c = NONE;
										collision->unknown40 = NONE;
										result = true;
									}
								}
							}
						}
					}
					if (result && (flags & 0x10000000))
					{
						break;
					}
				}
				if (flags & 4)
				{
					if (function_244980(cluster_index, (*point_reference), (*vector_reference), flags, test_flags, collision))
					{
						result = true;
					}
					if (result && (flags & 0x10000000))
					{
						break;
					}
				}
				if (flags & 8)
				{
					s_object_cluster_reference *reference = NULL;
					word object_flags = collision_flags_to_object_flags(flags);
					word type_mask = (word)(((dword)flags >> 4) & 0x1fff);
					s_object_cluster_iterator iterator;
					long object_index;

					for (object_index = function_b8940(cluster_index, &reference, &iterator); object_index != NONE;
						object_index = function_b89b0(&reference, &iterator))
					{
						long object_mark_index = object_index & 0xffff;

						if (g_4de300[object_mark_index] == g_4de2fc)
						{
							continue;
						}
						g_4de300[object_mark_index] = g_4de2fc;
						if ((type_mask & (1 << reference->type)) && !(reference->flags & object_flags) &&
							function_11e5e0((*point_reference), (*vector_reference), &reference->center, reference->radius) &&
							object_index != ignore_object_index && object_index != ignore_unit_index &&
							function_169510(object_index, true, flags, test_flags, (*point_reference), (*vector_reference), ignore_object_index,
								ignore_unit_index, collision))
						{
							result = true;
						}
						if (result && (flags & 0x10000000))
						{
							break;
						}
					}
					if (result && (flags & 0x10000000))
					{
						break;
					}
				}
			}
			if (flags & 8)
			{
				g_4de2f8 = false;
			}
			if (flags & 4)
			{
				g_4e7c18 = false;
			}
			g_4e7411 = false;
		}
	}

	point_along_vector_1696d0((*point_reference), (*vector_reference), collision->t, &collision->point);
	if (result && (flags & 0x20000000))
	{
		s_bsp3d *surface_bsp;

		if (collision->type != 1)
		{
			surface_bsp = (s_bsp3d *)collision_reference_get_data((s_collision_reference const *)collision);
		}
		else
		{
			surface_bsp = NULL;
		}
		if ((collision->end_location.leaf_index == NONE ||
			function_14a280(g_4e033c, 0, &collision->point) == collision->end_location.leaf_index) &&
			(!surface_bsp || collision->bsp_surface_reference[0] == NONE ||
			function_14a280(surface_bsp, 0, &collision->point) == collision->bsp_surface_reference[0]))
		{
			goto done;
		}

		point_along_vector_1696d0(&collision->point, (vector3f const *)&collision->plane, 0.000244140625f, &collision->point);
		function_11bed0((s_location *)&collision->end_location, &collision->point);
		if (collision->end_location.leaf_index == NONE ||
			surface_bsp && function_14a280(surface_bsp, 0, &collision->point) == NONE)
		{
			real normal_speed = collision->plane.k * (*vector_reference)->k;
			normal_speed += collision->plane.j * (*vector_reference)->j;
			normal_speed += (*vector_reference)->i * collision->plane.i;
			real step;

			if (normal_speed != 0.0f)
			{
				step = 0.000244140625f / (real)fabs(normal_speed);
			}
			else
			{
				step = 0.03125f;
			}
			do
			{
				real t = collision->t - step;

				collision->t = t > 0.0f ? t : 0.0f;
				point_along_vector_1696d0((*point_reference), (*vector_reference), collision->t, &collision->point);
				function_11bed0((s_location *)&collision->end_location, &collision->point);
			}
			while (!(collision->t <= 0.0f) && (collision->end_location.leaf_index == NONE ||
				surface_bsp && function_14a280(surface_bsp, 0, &collision->point) == NONE));
		}
	}

done:
	return result;
}

bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result);

/* retail calls this out of line (0xcf040, 0x1c8df0, 0x24da18, 0x24e59f) */
__declspec(noinline) bool function_16a040(long flags, point3f const *point0, point3f const *point1, long ignore_object_index,
	long ignore_unit_index, s_collision_result_1697c0 *result);

/* ray_cast_test between two points */
// @retail 0x16a040
bool function_16a040(long flags, point3f const *point0, point3f const *point1, long ignore_object_index,
	long ignore_unit_index, s_collision_result_1697c0 *result)
{
	vector3f vector;

	vector.i = point1->x - point0->x;
	vector.j = point1->y - point0->y;
	vector.k = point1->z - point0->z;
	return function_1697c0(flags, point0, &vector, ignore_object_index, ignore_unit_index, result);
}

bool function_1691a0(long object_index, dword flags, dword test_flags, point3f const *point, vector3f const *vector,
	s_collision_result_1697c0 *collision);

/* retail calls this out of line from its one caller (0xdf880) */
__declspec(noinline) bool collision_test_vector_object(dword flags, s_collision_result_1697c0 *collision,
	long object_index, point3f const *point, vector3f const *vector);

/* tests a vector against one object */
// @retail 0x169430
bool collision_test_vector_object(dword flags, s_collision_result_1697c0 *collision, long object_index,
	point3f const *point, vector3f const *vector)
{
	/* retail keeps the point on the stack */
	point3f const *const *point_reference = &point;
	collision->type = 0;
	collision->t = 1.0f;
	collision_location_reset_1696d0(&collision->start_location);
	collision_location_reset_1696d0(&collision->end_location);
	bool found = false;
	collision->instance_index = NONE;
	collision->unknown3c = NONE;
	collision->unknown40 = NONE;
	if ((flags & 8) && !(flags & 0x1fff0)) flags |= 0x1fff0;
	if (function_1691a0(object_index, flags, collision_flags_to_test_flags(flags), *point_reference, vector, collision))
		found = true;
	point_along_vector_1696d0(*point_reference, vector, collision->t, &collision->point);
	function_11bed0((s_location *)&collision->end_location, &collision->point);
	return found;
}

real function_30bf0(vector3f *v);

/* moves a point toward another until it hits something, stopping just short */
// @retail 0x16a7c0
bool function_16a7c0(point3f const *from, point3f const *to, long ignore_object_index,
	long ignore_unit_index, point3f *result)
{
	vector3f vector;
	s_collision_result_1697c0 collision;
	bool moved;

	vector.i = to->x - from->x;
	vector.j = to->y - from->y;
	collision.material_type = NONE;
	moved = false;
	vector.k = to->z - from->z;
	if (function_1697c0(0x2490000f, from, &vector, ignore_object_index, ignore_unit_index, &collision))
	{
		if (collision.end_location.cluster_index != NONE)
		{
			vector3f direction;

			direction.i = from->x - collision.point.x;
			direction.j = from->y - collision.point.y;
			direction.k = from->z - collision.point.z;
			function_30bf0(&direction);
			result->x = direction.i * 0.01f + collision.point.x;
			result->y = direction.j * 0.01f + collision.point.y;
			result->z = direction.k * 0.01f + collision.point.z;
			moved = true;
		}
	}
	else
	{
		moved = true;
		*result = *to;
	}
	return moved;
}

void function_141590(transform4x3f const *in, transform4x3f *out);
byte *function_183fc0(long index);
struct s_1de2c1 { long field_0; long field_4[256]; };
struct s_1de2c2
{
    s_1de2c1 field_0, field_404, field_808, field_c0c;
};
bool function_1dde10(s_bsp3d const *bsp, short count, dword const *mask,
    point3f const *point, real radius, s_1de2c2 *hits);
struct s_245aa0;
struct s_source_245400;
struct s_collection_245270;
void function_245aa0(s_245aa0 const *hits, s_source_245400 const *source,
    transform4x3f const *matrix, real height, real thickness,
    long object_index, long position, s_collection_245270 *collection);

PRIVATE __forceinline void sweep_transform_point(transform4x3f const *matrix, point3f const *point, point3f *out)
{
    real x = point->x, y = point->y, z = point->z;
    if (matrix->scale != 1.0f)
    {
        x *= matrix->scale;
        y *= matrix->scale;
        z *= matrix->scale;
    }
    out->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
    out->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
    out->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
}
PRIVATE __forceinline void sweep_transform_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *out)
{
    real x = vector->i, y = vector->j, z = vector->k;
    if (matrix->scale != 1.0f)
    {
        x *= matrix->scale;
        y *= matrix->scale;
        z *= matrix->scale;
    }
    out->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
    out->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
    out->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
}

// @retail 0x16a0a0
void function_16a0a0(long instance_index, dword flags, point3f const *point, real radius,
    real height, real thickness, s_collection_245270 *collection)
{
    real const &local_a47c5e = radius;
    s_168d60_bsp_view *bsp = (s_168d60_bsp_view *)g_4e0348;
    s_168d60_instance *instance = &bsp->instances[instance_index];
    byte *section = bsp->sections + instance->section_index * 0xc8;
    if (collision_surface_test((s_collision_result_view const *)section, instance_index, flags))
    {
        real extent = instance->radius + local_a47c5e;
        real dx = instance->center.x - point->x;
        real dy = instance->center.y - point->y;
        real dz = instance->center.z - point->z;
        real distance_squared = dz * dz;
        distance_squared += dx * dx;
        distance_squared += dy * dy;
        if (distance_squared <= extent * extent)
        {
            transform4x3f inverse;
            function_141590(&instance->matrix, &inverse);
            point3f local_point;
            real scale = inverse.scale;
            real x = point->x, y = point->y, z = point->z;
            if (scale != 1.0f)
            {
                x *= scale; y *= scale; z *= scale;
            }
            local_point.x = inverse.forward.i * x;
            local_point.x += inverse.left.i * y;
            local_point.x += inverse.up.i * z;
            local_point.x += inverse.position.x;
            local_point.y = inverse.forward.j * x;
            local_point.y += inverse.left.j * y;
            local_point.y += inverse.up.j * z;
            local_point.y += inverse.position.y;
            local_point.z = inverse.forward.k * x;
            local_point.z += inverse.left.k * y;
            local_point.z += inverse.up.k * z;
            local_point.z += inverse.position.z;
            s_1de2c2 hits;
            s_bsp3d const *geometry = (s_bsp3d const *)(section + 0x70);
            if (function_1dde10(geometry, 8, (dword const *)function_183fc0(instance_index),
                &local_point, scale * local_a47c5e, &hits))
                function_245aa0((s_245aa0 const *)&hits, (s_source_245400 const *)geometry,
                    &instance->matrix, height, thickness, NONE, NONE, collection);
        }
    }
}

// @retail 0x1691a0
bool function_1691a0(long instance_index, dword flags, dword test_flags, point3f const *point,
    vector3f const *vector, s_collision_result_1697c0 *collision)
{
    bool found = false;
    s_168d60_bsp_view *bsp = (s_168d60_bsp_view *)g_4e0348;
    s_168d60_instance *instance = &bsp->instances[instance_index];
    byte *section = bsp->sections + instance->section_index * 0xc8;
    if (collision_surface_test((s_collision_result_view const *)section, instance_index, flags) &&
        function_11e5e0(point, vector, &instance->center, instance->radius))
    {
        transform4x3f inverse;
        function_141590(&instance->matrix, &inverse);
        point3f local_point;
        vector3f local_vector;
        sweep_transform_point(&inverse, point, &local_point);
        sweep_transform_vector(&inverse, vector, &local_vector);
        s_collision_bsp_test_vector_result hit;
        if (function_1de630(test_flags, (s_slot_entry_list *)(section + 0x70), &hit, collision->t,
            8, function_183fc0(instance_index), &local_point, &local_vector))
        {
            collision->type = 3;
            short surface_index = hit.surface_index;
            short const *material_type;
            if (surface_index != NONE)
                material_type = &((s_1697c0_bsp *)g_4e0348)->materials[surface_index].material_type;
            else
                material_type = &g_47d8e0;
            collision->material_type = *material_type;
            collision->instance_index = NONE;
            collision->unknown3c = instance_index;
            collision->unknown40 = NONE;
            function_168b40((s_168b40_result *)collision, (s_168b40_surface const *)&hit, &instance->matrix);
            found = true;
        }
    }
    return found;
}

void __stdcall function_df5f0(long object_index, point3f *center, real *height, real *radius);
struct s_line_list;
void function_244ca0(real height, real radius, s_line_list *list, long a, long b, long c,
    byte d, byte e, point3f const *position, short f);
bool __stdcall function_1f0230(s_lookup *lookup, point3f const *point, real radius,
    real height, real thickness, s_collection_245270 *collection);

// @retail 0x16a280
void __stdcall function_16a280(long object_index, dword flags, point3f const *point,
    real radius, real height, real thickness, long ignore_object_index, long ignore_object_index2,
    s_collection_245270 *collection)
{
    do
    {
        s_collision_object_header *header = &((s_collision_object_header *)g_4e0300->data)[object_index & 0xffff];
        s_collision_object *object = header->object;
        if (collision_object_test(object_index, header, object, flags, ignore_object_index, ignore_object_index2))
        {
            real extent = object->radius + radius;
            real dx = object->center.x - point->x;
            real dy = object->center.y - point->y;
            real dz = object->center.z - point->z;
            real distance_squared = dx * dx;
            distance_squared += dy * dy;
            distance_squared += dz * dz;
            if (distance_squared <= extent * extent)
            {
                switch (object->type)
                {
                case 0:
                {
                    point3f center;
                    real object_height, object_radius;
                    function_df5f0(object_index, &center, &object_height, &object_radius);
                    center.z += object_height;
                    function_244ca0(object_height + height, object_radius + thickness,
                        (s_line_list *)collection, object_index, NONE, NONE, 0, 0xff, &center, NONE);
                    break;
                }
                case 1:
                case 6:
                case 7:
                case 8:
                case 11:
                {
                    s_lookup lookup;
                    s_lookup *lookup_pointer = &lookup;
                    if (lookup_pointer->initialize(object_index))
                        function_1f0230(lookup_pointer, point, radius, height, thickness, collection);
                    break;
                }
                default:
                    break;
                }
                if (!(flags & 0x20000) && object->field_xf86fb0 != NONE)
                    function_16a280(object->field_xf86fb0, flags, point, radius, height, thickness,
                        ignore_object_index, ignore_object_index2, collection);
            }
        }
        object_index = object->next_object;
    }
    while (object_index != NONE);
}

struct s_shapes;
struct s_shape_counts
{
    short count[3];
};

#include <xmmintrin.h>
#include <string.h>

PRIVATE __forceinline long shape_cluster_next(s_record_pool *pool, long *next)
{
    long result;
    if (*next != NONE)
    {
        long size = pool->size;
        byte *data = pool->data;
        byte *entry = data + (*next & 0xffff) * size;
        long following = *(long *)(entry + 8);
        if (following != NONE)
            _mm_prefetch((char const *)(data + (following & 0xffff) * size), _MM_HINT_T0);
        *next = following;
        result = *(long *)(entry + 4);
    }
    else
        result = NONE;
    return result;
}

// @retail 0x16a440
bool __stdcall function_16a440(dword flags, point3f const *position, real extent, real height,
    real radius, long ignore_object, long ignore_parent, s_shapes *shapes)
{
    s_shape_counts *counts = (s_shape_counts *)shapes;
    *counts = s_shape_counts();
    dword test_world = flags & 1;
    byte query_requested = test_world;
    query_requested = query_requested || (flags & 0xc);
    if (query_requested)
    {
        s_1de2c2 hits;
        extent += 0.0625f;
        bool found = function_1dde10((s_bsp3d *)g_4e0340, 256,
            (dword const *)(g_4ed280 + g_4686c4 * 32 + 1), position, extent, &hits);
        if (found && test_world)
            function_245aa0((s_245aa0 const *)&hits, (s_source_245400 const *)g_4e0340,
                0, height, radius, NONE, NONE, (s_collection_245270 *)shapes);
        if ((hits.field_c0c.field_0 > 0 && (flags & 4)) || (flags & 8))
        {
            ++g_4e7414;
            g_4e7411 = true;
            if (flags & 4) { ++g_4e7c1c; g_4e7c18 = true; }
            if (flags & 8)
            {
                ++g_4de2fc;
                g_4de2f8 = true;
                if (!(flags & 0x1fff0)) flags |= 0x1fff0;
            }
            s_1697c0_bsp *bsp = (s_1697c0_bsp *)g_4e0348;
            for (long leaf = 0; leaf < hits.field_c0c.field_0; ++leaf)
            {
                long cluster = collision_leaf_cluster(hits.field_c0c.field_4[leaf]);
                if (g_4e7418[(short)cluster] == g_4e7414) continue;
                g_4e7418[(short)cluster] = g_4e7414;
                if (flags & 4)
                {
                    s_1697c0_cluster *entry = &bsp->clusters[cluster];
                    for (long i = 0; i < entry->instance_count; i++)
                    {
                        long instance = entry->instances[i];
                        if (g_4e7c20[(short)instance] == g_4e7c1c) continue;
                        g_4e7c20[(short)instance] = g_4e7c1c;
                        function_16a0a0(instance, flags, position, extent, height, radius,
                            (s_collection_245270 *)shapes);
                    }
                }
                if (flags & 8)
                {
                    long next = ((long *)g_4de2e0)[(short)cluster];
                    for (long object = shape_cluster_next((s_record_pool *)g_4de2e4, &next); object != NONE;
                        object = shape_cluster_next((s_record_pool *)g_4de2e4, &next))
                    {
                        long index = object & 0xffff;
                        if (g_4de300[index] == g_4de2fc) continue;
                        g_4de300[index] = g_4de2fc;
                        function_16a280(object, flags, position, extent, height, radius,
                            ignore_object, ignore_parent, (s_collection_245270 *)shapes);
                    }
                }
            }
            if (flags & 8) g_4de2f8 = false;
            if (flags & 4) g_4e7c18 = false;
            g_4e7411 = false;
        }
    }
    return counts->count[0] != 0 || counts->count[1] != 0 || counts->count[2] != 0;
}

struct s_shape_header
{
	long unknown00;
	long unknown04;
	long unknown08;
	byte unknown0c;
	byte unknown0d;
	short unknown0e;
};
struct s_prism
{
	s_shape_header header;
	plane3f plane;
	real thickness;
	short axis;
	byte side;
	byte unknown27;
	long point_count;
	point2f points[8];
};
struct s_ray_shape_result
{
	s_shape_header header;
	real time;
	point3f position;
	plane3f plane;
};
struct s_camera_shapes_16a8e0
{
	short counts[3];
	byte field_6[2];
	byte field_8[0x4c00];
	s_prism prisms[256];
};
bool function_2469b0(s_shapes const *shapes, point3f const *start,
	vector3f const *direction, s_ray_shape_result *result);

real *function_120790(real const *plane, real const *point, short axis, byte side, real *out);
real magnitude3d(vector3f const *v);

// score 209 (was 326): 2868/2882 bytes, frame 0xb964, first +0x2e. The vertex cursor is EBX for EBP. The
// perpendicular cross folds five normal loads into multiplies. Only the face exit is one instruction short,
// folding the z load into its multiply. The inside branch, negative ray and both averages still differ.
// 0x120790 takes its output last, which 0x17dd80 needs to match. The reorder alone is 516 here. With it: the middle point
// as positive + negative, the prism normal through a pointer for the edge x normal cross, dot3f(&side, &normal); each is match-only by itself.
// Earlier 343 (was 358): 2896 B against 2882 (frame 0xb964 as retail, 635/629 insns, first +0x2e): the three ray-miss
// fallbacks through the existing vector3f_add and the middle point through the existing real_point3d_set (plain check,
// 0x24cf66 and 0x1c4590 still MATCH). Remaining: the two counts stored ahead of the two radii (retail interleaves count,
// radius, count, radius), the nearest distance and the inside flag stored late, the vertex cursor in EBX for retail's
// EBP, the negative point's z left in memory at the middle (its range ranks 64 at cost 0 and is never coloured; retail
// keeps x, y, z in XMM0..2 and adds the positive point into them) and the exits.
// Earlier 358 (was 418): 2898 B against 2882 (frame 0xb95c vs 0xb964, exact 629/629 insns, al 105, mk 34); zero-based edge loop with named successor `next`, `vector3d_from_points3d(&positive, &middle, &half)` + existing `magnitude3d(&half)` (matches all 20 half-distance insns verbatim), and plain `sum / count` average divisions (matches all 44 exit insns verbatim), plain-confirmed with all 20 file peers, 0x24590 and 0x120790/0x2469b0/0x17a380 MATCH; remaining: 8-byte frame delta (0xb95c vs 0xb964) from cross/dot spill packing (`clamped`/`negative`/`sums`/`hit`/`face_hit`), vertex cursor EBX vs EBP, and perpendicular cross operand coloring. Earlier 418 (was 518): 2871 B against 2882 (frame 0xb954 vs 0xb964, al 241, mk 82); if (use_normal) arm first matches retail's raycast CFG (0x16af7c..0x16b199), cutting 100 diffs (198 aligned, 137 masked); frame 0xb964, zero-based edge loop and average divisions still differ. Earlier 518 (was 551): 2880 B against 2882 (aligned 552 vs 567, frame 0xb954 vs 0xb964); existing shared helpers replace hand-written bodies (plane_distance_to_point, point_offset_along_vector, vector3d_from_points3d, normalize_inline, distance3d, inline radius * radius and 0.0f - radius). Earlier 551 (was 580): frame 0xb964, plane.j cursor, ESI query zero and initial sum homes agreed; count/clearance homes, zero-based edge loop, normal arm layout, and average divisions still differ.
// The projected and first point now have retail's stack homes.
// MiniMax C (11-19): no new form, no lower score (551): the two surface sums grouped with their counts and radii, in
// either order, give 551 (2877 B) on the reduced image; the count and clearance homes and the radius square after the
// loop guard still differ.
// Earlier status line, merged in r127 (551, was 551): Frame 0xb964 and the sum, projected point, prism cursor and query-zero homes agree.
// Count and clearance homes differ, and the radius square precedes the nonempty branch. The axis reload
// and early remainder also differ. Earlier scores 606, 610, 637, 640 and 552.
// Earlier 580.
// Earlier at 551 (was 580; a second score line, merged in round 211): frame 0xb964, plane.j cursor, ESI query zero and initial sum homes agree.
// Earlier at 551 (was 551; a stacked score line, merged in lane 8 round 201): frame 0xb964, plane.j cursor and ESI query zero agree; projected and first point now at retail's homes. Sum homes, axis reload and early remainder still differ. Earlier scores 606, 610, 637, 640 and 552.
// Earlier at 551 (was 580): initial sum homes also agree.
// Count, clearance and prism-index homes differ. The square precedes the nonempty branch.
// The axis reload and early remainder also differ. Earlier scores 606, 610, 637, 640 and 552.
// Earlier at 551 (was 551; a stacked score line, merged in lane 8 round 201): frame 0xb964, plane.j cursor and ESI query zero agree. The initial sums,
// Earlier at 551 differences (was 551): frame 0xb964, plane.j cursor and ESI query zero agree. The initial sums,
// projected point and first point use retail slots. Count, clearance and prism-index homes differ.
// The square precedes the nonempty branch. The axis reload and early remainder also differ.
// Earlier scores 580, 606, 610, 637, 640 and 552.
// MiniMax I (11-16): no new form, no lower score (606): the first difference is still the early exit's target at +0x2e.
// Retail saves ESI and walks the prisms from &prism->plane.j (the plane's i at [esi-4], the point count at [esi+0x14])
// where ours saves EBX and walks from &prism->point_count (the plane's i at [esi-0x18]); the first accumulator has
// retail's homes (+0x5c, +0x64, +0x68) and the second sits four bytes high (+0x54, +0x58, +0x60 against retail's
// +0x50, +0x54, +0x60). The successor index and the second point's address taken before the first reconstruction were
// not re-tried: both move a one-use value ahead of a call.
// m3 lane 3 r250 (fast with 0x16a440/0x120790/0x2469b0/0xc2d00/0x17a380, control 606): the nearest reset ahead of the
// plane distance 605 (one store moves); `real offset = 0.0f - distance;` named for the three projected rows 617 (2905 B);
// the nearest reset and `inside` both at the top of the prism loop 605; relative and edge both through the existing
// vector3d_from_points3d 612 (2884 B); the two sum initialisations swapped (face first) 609.
// Earlier first line: score 610 (was 610), the same status.
// b2C (11-06) retail walk, statement by statement against 0x16a8e0: every condition, field, constant, callee and argument order agrees (entry `radius > 0`, signed clamp to 8 and
// signed `% point_count`, side/perpendicular/along/separation sums in retail's order, inside and 0.01/0.0001 tests, normal path when the length is <= 0.01, ray hits at +0x14, `0 - radius` opposite ray,
// face sum below edge sum). Two fidelity fixes, both with retail evidence: the point reconstructions call the existing 0x120790 (retail inlines it: the two word table loads at 0x16aab5/0x16aabc and
// the axis and side re-read for the second point at 0x16ab14..0x16ab22) instead of a hand-copied body, and the accepted counts are 32-bit (`inc dword ptr` 0x16b274/0x16b2ca, `test eax, eax; jle` 0x16b2fa/0x16b367,
// `cvtsi2ss` of the register, no `movzx`). Neither changes behaviour (the counts stay below 32768); score 552 -> 640 (2917 bytes), helper alone 651, long counts alone 572.
// Still differs: retail re-reads the axis after the first point's stores (ours keeps it in a register), starts the `%` before the first reconstruction, and the sum homes (face +0x50, nearest +0x5c, edge +0x60).
// Tried with the helper: pair struct for first/second 662, `next` index named first (+ long counts) 676.
// MiniMax C (11-05): no new form, no lower score; retail's prism loop walks &prism->plane.j (plane.i at [esi-4], the point count at [esi+0x14]) where ours walks &prism->point_count (plane.i at [esi-0x18]), and our accumulator homes sit sixteen bytes above retail's.
// Earlier at 637 (was 640; a second score line, merged in round 185): earlier 552; frame 0xb964 agrees; sum/zero homes, axis re-read and early idiv remain.
// frame 0xb964 agrees; sum/zero homes, axis re-read and early idiv remain.
// frame 0xb964 agrees; sum homes and EBX/ESI zero carrier remain.
// Round 30 (lane D): the permuter's best variant reorders some declarations and swaps the face-sum
// product (540 -> 539 on the reduced image, one point, below the retention margin). Retail multiplies
// the face sum by the inverse (mulss xmm1, xmm0), the order this body already uses, so the swap is
// not retail's form. Original body kept.
// Earlier: frame 0xb964 agrees; sum homes and EBX/ESI zero carrier remain; the prism cursor is
// anchored at point_count (retail at plane.j, prism + 0x14: every prism displacement differs by 0x14).
// Retail keeps the zero in ESI (pushed first, reused as the prism pointer, based at plane.j where
// ours bases it at the point count) and counts the accepted shapes in 32-bit counters (test/jle,
// cvtsi2ss). Round 152: separate face/edge sum points 594; long counters 572 (2890 bytes); plane
// pointer local for all plane reads 554 (compile-only probe moves the base to plane.k); both long
// counters and separate sums 578. The seven no-op parameter-address lines dropped (identical, kept).
// sum homes and zero register; accumulation loops 597;
// average loops 554; midpoint loop 554; branch-local ray results 552;
// face classification from normal selection 553.
// frame 0xb964 agrees; sum/counter homes and EBX/ESI zero carrier still differ.
// Result-first edge cap 625; long inside 600; long normal selection 552; projected entry lifetime 552; independent sums with word counters 594; shared initial point 553.
// frame 0xb964 agrees; sum homes and query zero register differ. Signed
// accepted counts 552; selected endpoint pointer 653; vertex cursor 628; shared inverse 552; early
// opposite radius 647; word-count shared reconstruction and early successor 686.
// Entry direction 552; prism-scope contact points 552; contact/half role names 552;
// sum memcpy 552; full-width reconstruction axis 593 at retail length.
// DL134: short/long projection indices 621/553; polygon count 555; normal component 647;
// axis at use 744; coordinate inputs 651; short indices/inputs 686; polygon/plane inputs 660.
// Native projected point, relative/edge vectors, side, perpendicular, candidate,
// separation vector, contact midpoint/half and all native producers: 552 each. All restored.
// Round 227: Native prism/query-origin/initial-sum values, their pairs/all,
// all with CRT prism construction 779/758/554/886/779/758/886/886. All restored.
// Round 369: actual clamped point candidate/first/second defaults 628/623/628; with nearest result 629/624/629; candidate/second with completed face result 627/627. All restored.
// Round 235: query/candidate/contact consumption scopes, all seven combinations 552 each; midpoint-half consumption scope 552.
// Round 201: byte inside/face/normal decisions, all seven nonempty subsets, and all three signed
// bytes 552 each (2898/2882). Original canonical bools, accepted word counts and geometry restored.
// Round 226: Plain component loops for paired edge inputs/contact direction/residuals and
// their pairs/all [672, 594, 556, 680, 674, 594, 682]; all with the three ray scales 660. All restored.
// Round 174: reconstruction prism/point/output reference contracts in all seven
// subsets 552; all with the actual point value 712 and frame 0xb970; original helper restored.
// Frame 0xb964, sum homes and EBX/ESI query zero discrepancy remain.
// DL167: Existing scaled-add projected/candidate and shared ray-fallback add producers, seven
// subsets 553/552/553/609/610/609/632; all with in-place vector sums 623. Original
// producers, real inputs, word counts and helper restored (fast control/full baseline 552).
// Round 249: shared final accepted-sum pointer with word/short/long/dword count
// 612/612/612/619; native sum value with those domains 602/602/602/598.
// Original separate averaging branches, count domains and all geometry restored.
// Round 225: projected offset/candidate displacement/both/squared lengths/offset-lengths/
// displacement-lengths/all/all with three shared ray scales 618/555/553/554/618/555/617/553.
// Original expression producers and all geometry/helper inputs restored.
// Round 267: query count long/short 577/623; outer prism cursor live/long/short
// 638/662/662; unsigned ordinal live/long/short 552/581/623. Original
// query-count observations, signed outer ordinal and complete geometry restored.
// Round 415: native plane value and staged side/perpendicular crosses, seven subsets
// 734/553/734/603/707/603/707; all with complete normalization/ray assignments 707.
// Original plane observations, product producers and complete geometry restored.
// Round 424: complementary polygon/normal/contact decisions, seven subsets
// 553/552/553/554/555/554/555; all with full-width polygon 600. Original
// decision values, geometry and helper calls restored; sum homes and query zero remain.
// Round 434: nearest-edge/radii/squared-limit scalar lexical homes, all seven
// subsets 552 each; complete names with accepted radii before accumulator storage 551
// (one-point gain rejected). Original scalar homes, word counts and geometry restored.
// Round 238: point-count-owned upper cap with word/face-long/edge-long/both-long
// accepted counts 605/561/567/587; each with readonly prism 605/561/567/587.
// Original cap, accepted word counts, prism view and complete geometry restored.
// Ray-result-owned positive/negative endpoints and shared ray, seven subsets, then original endpoints with one
// query result: 613/600/638/571/634/619/661/581. Original complete executable source restored.
// Round 47 (lane 10, fast with 0x120790 listed): long counters each declared beside its radius (edge then face)
// 572, face then edge 571; word counters beside their radii 552 (same code); the count clamped by `if (count > 8)`
// 605; the distance through the existing plane_distance_to_point 620; both 614, and a plane pointer local for the
// distance with the `if` clamp 614: these two give retail's plane.j cursor anchor (compile-only agrees: neither
// alone does, and no spelling or term order of the distance moves it) but drop the frame to 0xb958 and keep the
// dot product summed (x*i + z*k) + y*j (all 48 term orders compile the same) where retail has (x*i + y*j) + k*z;
// retail also keeps the ternary clamp's select (`mov ecx, 8; jg; mov ecx, eax`).
// J218: Native point setters for paired sum initialization/averages/accumulations, seven subsets, then result before query storage: 646/552/646/553/646/553/646/646. Original complete body restored.
// Round 53 (lane 10, fast with 0xc2d00/0x17a380/0x16a440/0x2469b0/0x120790): retail keeps the sums apart
// (face at +0x54, the nearest distance at +0x60, edge at +0x64), counts and radii as dwords at +0x88..+0x94,
// computes `(edge_index + 1) % point_count` at the top of the edge loop (stored as the next index) and
// reloads the axis and side for each point reconstruction. Every prism read straight from
// `shapes.prisms[index]` (no prism pointer) 686 (2956 bytes); only the plane reads that way 587 (2892, cursor
// still at the point count); the next index named at the top of the edge loop 602 (2909); both
// reconstructions through the existing 0x120790 (inlined: retail's word loads of the two table indices and the
// second point's +0x9c home, but the first point's home and the axis register differ) 651 (2925); that with
// the next index named first 686 (2955).
// Round 43 (lane 14, fast): long face/edge counts (retail's `test eax, eax; jle; cvtsi2ss`) 572 (2890 bytes,
// re-measured), as edge count/radius, face count/radius pairs 572, face pair first 571; the edge loop's next
// index named at the loop top before the first point (retail's early inc/idiv) 602 (2909), with long counts 597.
// Round 211: existing double-factor scaler for both averages/paired direction rays/normal
// and combinations 668/651/591/670/660/629/638; all plus count-produced result 661.
// Complete products reach 2882 bytes at 638 but disturb matched callers. Original word
// counts, sums, ray producers, result, include and body restored; sum/query-zero homes remain.
// Round 66 (lane 9, fast): retail's four 4-byte count/radius homes sit together as count, radius, count, radius
// (frame 0x88-0x94) and the prism cursor is based at plane.j. Tried: the prism fields read as
// `shapes.prisms[index].field` with no prism pointer 686 (2956 bytes, zero to EBP, no cursor); the distance through
// the existing plane_distance_to_point 620 (frame 0xb958); long counters declared count/radius by kind 571 (2890
// bytes); word counters declared that way 551 (one point); the loop without the `counts[2] > 0` guard 555.
// Round 298: Independent sums/shared normalization with long counts, point-count-first cap and
// shared plane distance, masks 0..7: 591/575/593/579/613/605/551/569. One-point gain rejected;
// original sums, word counts, normalization, cap, plane producer and body restored.
// Sum/query-zero/cursor homes remain.
// Round 30 (lane D): the permuter's best variant reorders some declarations and swaps the face-sum
// product (540 -> 539 on the reduced image, one point, below the retention margin). Retail multiplies
// the face sum by the inverse (mulss xmm1, xmm0), the order this body already uses, so the swap is
// not retail's form. Original body kept.
// Round 55 (lane 10, fast; 0x120790 and 0x16a440 listed, unchanged): both point reconstructions through the
// existing 0x120790 (retail inlines it here) 651 (2925 bytes); with long counters 640 (2917); with the distance
// through plane_distance_to_point 644 (2918); with both 634 (2910); long counters and plane_distance_to_point on
// this body 610 (2887 bytes, frame changes at +0x1).
// Round 441: shared two-use initial sum pointer/radius-result/edge-first accumulation subsets
// 553/552/553/552/553/552/553; complete graph with native long accepted counts 572.
// Original complete body restored; sum homes and query zero ownership remain.
// Round 445: Native double radius-minimum/nearest-separation/normalization result domains,
// seven subsets and full-width-count graph: 651/641/678/621/643/681/697/763.
// Original complete executable body restored.
// Round 451: Edge-reconstruction endpoint declarations at entry/radius/prism/producer
// scopes, original and complete endpoint role names: 552/552/552/552/552/552/552/552. Original declarations, names and
// complete body restored; sum homes, query zero and prism anchor remain.
// Round 241: Native cross-product/point-difference/edge-query direction storage,
// singles/pairs/all 580/552/553/580/581/553/581; all with long accepted counts 592.
// Original vector storage, accepted word counters, helper and complete geometry restored.
// Round 464: bounded short/word/char/byte inner-edge ordinals with cached/live caps:
// 602/602/593/593/619/619/627/627. All regress; original long ordinal, cap sample, word counts and geometry restored.
// Round 38 (m3 lane 2, fast): retail keeps the sums at F+0x44 and F+0x54 with the nearest distance between
// them at F+0x50. Separate face/edge sum locals 594 (2896 bytes; the first sum at retail's F+0x54, the second
// 4 bytes high); that with the edge sum renamed to sort first 594 and with the declarations swapped 594 (same
// code each: names and declaration order do not move these slots); the nearest distance declared in the
// prism loop at its reset 552 (same code), with separate sums 594.
// Round 51 (m3 lane 13, fast): the count clamp as `point_count < 8 ? point_count : 8` 552 (same code), as
// `count = 8; if (point_count <= 8) count = point_count;` 625 (2912 bytes); `inside = true` before the nearest
// reset 552 (same code); a const prism pointer 552 (same code); closest declared before the inside flag 552
// (same code). Retail's clamp is a select into a second register (`mov ecx, 8; jg; mov ecx, eax`).
// Round 528: paired radius result selections, point-before-nearest commit and both
// 552/552/552; with long accepted counts 572/572/572; both with
// independent sums 594; independent sums and long counts 578. Original whole body restored.
// AC499: Both count-zero producers after query, word/short/long/dword, declarations
// at producer or uninitialized before query: 552/552/572/585/552/552/572/585. Query zero stays EBX;
// original counters, producer boundary, geometry, helper and complete body restored.
// Round 129 (m3 lane 8, fast): retail's plane distance follows the text order (x*i, y*j, then z*k) and loads plane.j
// early for the projected y; ours reassociates to x*i, k*z, j*y. The count clamp as an if statement 605 (2902 bytes);
// the distance's third product written point-first 552 (same code); the nearest distance declared in the prism loop
// 552; the existing plane_distance_to_point for the distance 620 (2895); count/radius declarations interleaved
// (edge count, edge radius, face count, face radius) 552. Original body restored.
// Round 64 (lane 10, fast only, under a CAVEAT for callee 0x16a440, so these are not plain scores): retail's table reads are 0x120790's inlined shape, `(edge_index + 1) % count` runs before the first reconstruction and axis
// is read again for the second. The existing 0x120790 for both points 651 (2925, masked aligned 206, against 194 here); with long counters 640 (2917, masked
// 202); the distance through plane_distance_to_point 620 (2895, masked 222); every prism read through shapes.prisms[index] 686 (2956, cursor still point_count);
// a plane pointer local 554 (2896, masked 199); j product first 552 (same code); a point cursor for the first reconstruction 629 (2924); count before the inside flag 552 (masked 195).
// Round 59 (m3 lane 13, fast): retail's direction length sums i*i, k*k, j*j after an fstp of k (ours keeps k on the x87
// stack and starts with it in every form). The direction normalize through the existing normalize_inline 554; that
// with the direction through vector3d_from_points3d 554; through normalize3d 554; vector3d_from_points3d for the
// relative, edge, difference, direction and half vectors 680 (2951 bytes); for the half alone 554; the difference
// alone 553; relative and edge 671 (2947). Original body restored.
// AC504: Radial/side/nearest loop continuations, masks 1/2/4/3/5/6/7:
// 552 each; complete continuation graph with native long accepted counts 572.
// Original full body restored; sum homes, query zero and prism anchor remain.
// AC512: Aggregate-declaration sum initialization with word/long accepted counts,
// counts after/before construction 553/553/573/573; independent point declaration
// initialization 594/594/578/578. All restored; native sum homes/query zero/prism
// anchor remain. Coordinate-table owner stays matched in every trial.
// AC515: Direction-length-owned normal-path decision bool/byte/short/long, with length at
// direction phase or uninitialized radius scope: 613/613/613/613/613/613/613/613.
// NOT kept: unmatched decision/storage graph; original flags, normalization and complete geometry restored.
// AC519: Standard forward/backward edge/face/both initial-sum transfers, then
// both with overlap-safe fallback copies: 655/650/591/655/650/591/623/623.
// NOT kept: all regress and lengthen; original sum inputs and complete body restored.
// AC524: Standalone count-produced success bool/byte/short/long before averaging,
// then after output: 654/657/653/654/630/654/660/657. NOT kept: all regress and
// move extent away from retail; original result, word counts, geometry and body restored.
// AC526: Entry-radius admission bool/byte/short/long, then complementary exclusion:
// 620/620/620/620/619/619/619/619. NOT kept: all regress, frame shrinks to 0xb958 versus
// 0xb964; original body/helper restored; sum homes, query zero and prism anchor remain.
// M3 lane 12 r90 (fast, base 552, masked 446): the cursor anchor follows which fields are read, not their order: no point-count read in the cap 613 (anchor prism+0x20),
// no read in the modulo 620 (still point_count), neither 618 (anchor plane.k), a local points pointer 598 (axis), the named index with no cap read 621, retail's anchor plane.j not reached; distance with the j term first and
// `shapes.prisms + index` 552 (same code). The cap reading the count once 554, as `if (count > 8)` 605; (edge_index + 1) % point_count named before both reconstructions, retail's early idiv, 602
// (2909, masked 400), with the single read 602; short index locals in the reconstruction 621; combinations 622/662/661/657; a long axis 593 at retail's 2882 bytes. Retail's sum homes are not contiguous
// (+0x5c/+0x64/+0x68, +0x50/+0x54/+0x60), but plain scalar sums 630 (2897), face first 630, with the named index 619/630, two point3f locals 594.
// AC537: Complete near-plane/interior direction-admission truth, positive and
// complementary bool/byte/short/long: 553/553/553/553/553/553/553/553. NOT kept: no match; original
// normal selection, sums, word counters, geometry and whole body restored.
// AC539: Nearest-edge improvement result, positive bool/byte/short/long 553 each,
// complementary forms 554 each (control 552). NOT kept: unmatched decision storage;
// original nearest commits, sums, word counts, geometry and full body restored.
// AC542: Existing paired normalization/contact and edge/separation squared-length producers,
// paired side/projection dot producers, seven subsets and full-width accepted counts: 554/552/554/554/554/554/554/573.
// NOT kept: no byte equality for changed reduction associations; original full body restored.
// AC544: Exact-association plane-dot offset, paired root operands and perpendicular-dot
// negation boundaries, seven subsets then immutable parts: 554/554/554/553/554/554/554/554.
// NOT kept: all regress; original reductions, counters, observations and whole body restored.
// M3 lane 9 r88 (fast; masked+stack = aligned count with registers and stack homes masked, base 310): retail has no count guard (`cmp word ptr [esp+0x16c], si`, then the index store, then `jle`) and computes
// radius * radius inside the loop (hoisted to the preheader): plain `for` with the product inside 554 (2901, entry shape as retail), the product inside alone 555. The next index named before the first point with
// 0x120790 for both points 686 (2955, masked+stack 280: retail's axis re-reads, table reads and early idiv appear), with the file's helper 602 (293), plain for + next + 0x120790 669 (2942, 282), + the file's helper
// 606 (294), plain for + 0x120790 without next 654 (342); 0x120790 alone 651 (339). Lead: those three together fix most of the inner edge loop; what remains first is the zero in ESI (retail) against EBX and the cursor at plane.j.
// Round 75 (m3 lane 10, fast with 0xc2d00/0x17a380/0x16a440/0x2469b0/0x120790; control 552): retail's prism reads at the
// loop head are plane.i, plane.j (the cursor base), plane.j again, point_count, plane.k, plane.d; ours plane.i, plane.k,
// point_count (our base), plane.j, plane.d. The count clamp before the distance 553, after it 553; the projected
// point through a named negated distance 618 (2911 bytes); `inside` set before the nearest default 552; a const prism
// pointer 552 (same code). No read order tried moves the cursor base.
// M3 lane 11 r72 (fast, control 552; "masked" = register/immediate-masked aligned count, control 309): both points through the existing
// 0x120790 re-measured 651 (2925, masked 334: retail's word table reads appear, but ours reads the axis once into BX where retail re-reads it per
// point); long counts renamed so the names sort as retail's dword homes 572 (same code as plain long counts: ours edge radius +0x5c, edge count
// +0x7c, face count +0x80, face radius +0x84; retail face count +0x80, edge radius +0x84, edge count +0x88, face radius +0x8c); no anonymous struct,
// `point3f face_sum; real nearest_squared_local; point3f edge_sum;` 594 (2896: edge sum at retail's +0x5c, face sum +0x50 against +0x4c, nearest
// stays +0x6c against +0x58); long counts + 0x120790 for both points + no outer guard + `radius * radius` in the test 640 (2918, masked 335);
// projected declared ahead of distance 552 (same code); `return true`/`return false` with no result local 593 (2901, first difference +0x13).
// AC552: Existing reconstruction output as real pointer/array reference, point/real pointer
// return and point/array reference return: six at 552; native value result ordinary/forced 769/709.
// NOT kept: no gain; value results 2740/2975 bytes, frame 0xb97c versus 0xb964. Original helper/body restored.
// AC554: Paired reconstruction plane-axis degeneracy truth in bool/byte/char/signed-char/
// short/word/int/long 553/553/553/553/553/553/553/553. NOT kept: no exact test-producer repair;
// original helper and body restored.
// AC556: Complete output-path-produced returned status in bool/byte/char/signed-char/
// short/word/int/long: 589/635/635/635/652/652/647/647. NOT kept: all regress and
// lengthen; original entry result, fallback writes, geometry, word counts and full body restored.
// AC558: Complete post-query prism-presence/rejection results in bool/byte/short/long:
// eight at 553, 2898 bytes (control 552). NOT kept: unmatched one-consumer outcomes;
// original signed count guard, all live count reads, sums and full body restored.
// m3 lane 3 r227 (fast; plain for the kept form): kept the two sums as separate point3f locals in place of the anonymous
// two-member grouping 640 -> 637 (2915 bytes, plain-confirmed). Retail computes `(edge_index + 1) % point_count` at the top of the
// edge loop (EAX = edge_index + 1, shared with the increment and spilled at +0xd0) and holds the remainder in EDX through the
// first reconstruction; that pressure is what makes it re-read the axis and side for the second point. Measured on the grouped
// base: separate sums with no outer guard (product in the test) 640 (2918); the named next index with separate sums 625 (2922,
// frame changes at +0x1, aligned 735 -> 587), with no guard too 626; the second point's address first with separate sums and no
// guard 617 (2908); no guard alone 644; the named next index alone 676 (2947). The next index and the point address are one-use
// values moved ahead of a call: match-only. On the kept form: the two-use points pointer 630 (2909: lines -1, length -6, frame
// +0x1; re-measure of the listed 622 form); the point count read once for the cap and the modulo 637 (same code).
// Then on the kept form (fast): no outer guard with radius_squared still named before the loop 639 (2918); the near-plane test
// written `fabs(distance) >= 0.01f || !inside` 640, the length test `fabs(magnitude) >= 0.0001f` 640; separation as
// `inside ? 0.0f : nearest` after the closest copy 642; `face = false` after both edge rays 661 (2939). The second point's
// address first with no guard gives retail's entry exactly (frame 0xb964, ESI zero, `cmp word ptr [esp + 0x16c], si`): the zero
// register follows the edge loop's pressure from the early remainder.
// Round 163 (m3 lane 6, fast; aligned/masked = difflib counts with addresses, or also registers and stack offsets,
// masked; control 735/337): the call list already agrees (0x120790 inlined in both). Retail starts the `%` and the
// next index (`inc eax`, stored for the back edge) at the loop top and re-reads axis and side for the second point.
// Both point pointers taken before the two reconstructions (`point2f const *start = &prism->points[edge_index];`,
// `end` likewise with the `%`) 620 (2902 B, 684/319: retail's idiv placement and axis/side re-read; one-use
// pointers, kept only with a byte match); on it the plane distance terms written k, j, i 620 and projected y as
// `(0.0f - distance) * plane.j` 620 (both same code: the sum order follows the prism cursor's anchor, ours at the
// point count, retail at plane.j); the reconstructed points renamed edge_start/edge_end 620 (same slots). The
// listed `next` index named first re-measured 676 (2947 B, 616/275: retail's loop-head sequence exactly, but the
// side/perpendicular rows spill two XMM values). Scores below split as differing lines + length term (base 605 + 35):
// the distance through the existing plane_distance_to_point 634 (606 + 28, frame kept); that with a two-use
// `point2f const *points = prism->points;` before the edge loop 629 (2903 B, frame 0xb960); that local alone 622 plain
// (607 + 15: the drop is the length term only; it removes retail's spilled point cursor `lea ebp, [esi + 0x18]` at
// +0x98 and its slot, frame 0xb960 versus 0xb964, not kept); the local at the prism's scope 597 (587 + 10, 2872 B,
// frame 0xb954, aligned 793/masked 388, not kept); X1's pointers count 600 + 20. A `next` index used for the `%`
// and as the loop step (`edge_index = next`) 652 (2929 B, 640/296, frame kept); only the `end` pointer taken first
// 620 (same code as both pointers). Outside the edge loop: the direction magnitude through sqrtf 641; the midpoint
// rows as `0.5f * (negative + positive)` 640 (same code); radius_squared declared before the query call 624 (607 + 17:
// the product moves ahead of the call where retail forms it after the count test, the zero moves to EBX; not kept);
// the magnitude through length_sq3f 640 and the midpoint through real_point3d_set 640 (both same code). All restored.
// Lane 10 r91 (fast; masked = aligned lines with registers and stack offsets masked, control 637 [337]): retail lays out the ray
// part as edge-positive cast, the normal-path cast, then the edge-positive fallback (`point + ray`) and the negative cast (ours
// keeps the edge arm whole before the normal arm). The nearest reset at the top of the prism loop 636 [336], `inside` there 637,
// both 636; on the nearest-first body, `edge` computed before `relative` 603 (2875 B, frame 0xb958 [340]: the drop is the length
// term, not more agreeing lines), with the side test's arms swapped 590 (2877 B [365]), the clamped point as a pointer to
// first/second/candidate 633 (2860 B [374]). On 603: the clamped pointer 672, the endpoints declared at prism scope 603, edge
// first alone on this body 604. On 590: the clamped pointer 673, without the nearest move 591, `inside` first too 590. All are
// statement moves or arm swaps (kept only with a match), and the masked count rises, so the body is restored.
// R229 (m3 lane 3, fast with 0x16a440/0x120790/0x2469b0): re-measure of the listed face classification from the normal
// selection (553 then) on the current body: the separate face flag dropped and the final test made on `use_normal` (the
// flag only ever mirrored it) 637 (2915 bytes; now a tie, kept as a clean-up, plain 637); one `ray` vector declared for
// both ray arms (close to the listed shared-ray subsets) 629 (2896 bytes, but aligned 717 -> 778: positional only, and a
// declaration merge picked by score: not kept); one hit record for all three ray calls (close to the listed one query
// result) 652 (2920); the two root sums written i, j, k 637 each (same code); `available` through the existing
// distance3d(&positive, &middle) 637 (2915), the three rays through the existing vector3f_scale 637 (2914), both 637.
// Round 185 (m3 lane 4, fast with 0xc2d00/0x17a380/0x16a440/0x2469b0/0x120790): existing helpers in place of
// hand-written bodies. The perpendicular as `cross3f(&edge, &prism->plane.n, &perpendicular)` 637 -> 628 (2908 bytes),
// the side cross through cross3f too 628 (same code; alone 637); the side test as `dot3f(&prism->plane.n, &side) <
// 0.0f` 628 -> 610 (2890 bytes, aligned 459 -> 409, register-masked 299 -> 255: the prism cursor moves to retail's
// plane.j anchor and the side test is retail's instruction sequence). Re-measured on the 637/610 base (the cursor anchor
// and code changed, so AC542's, R163's, R229's, Round 59's and DL167's results no longer apply): the amount through
// dot3f, `length_sq3f(&edge)` and the separation through length_sq3f 610 (a tie, kept), the magnitude through
// length_sq3f, the normalize and the three rays through vector3f_scale 610 (kept); relative and edge through
// vector3d_from_points3d 613 (2885, aligned 482), the difference 614, the half 623, the distance through
// plane_distance_to_point 623, the ray fallbacks through vector3f_add 627. New on 610: `available` through length_sq3f
// 610 (kept); the projected point through this file's point_along_vector_1696d0 635, the candidate 629, both 627; the
// two averages through vector3f_scale 610 (same code), the accumulations through vector3f_add 622 (aligned 393); no
// `opposite` local 614; no inverse local in the normalize 614; the normal arm's call test negated with the arms
// swapped 610; the accumulation arms swapped 610; use_normal declared first 610 (same code); negative declared before
// positive 610 (same code). Match-only on 610: `(edge_index + 1) % prism->point_count` named at the loop top 610 (2912,
// fully masked 151 -> 114: retail's early idiv), the second point's address taken first 549 (2876, fully masked 138),
// both one-use values moved ahead of a call; `negative = *point;` ahead of the normal arm's ray 606 (2887, aligned 398, a
// statement order). Left: the early remainder, the face/edge sum and count homes, the zero in EBX for ESI and the
// scheduling around the two ray arms.
// Round 188 (m3 lane 4, fast with 0xc2d00/0x17a380/0x16a440/0x2469b0/0x120790; aligned/masked = difflib counts, control
// 409/253): the ray arms as `if (use_normal) { normal } else { edge }` 608 (2872 B, 380/219: retail's block order exactly,
// edge-positive cast, normal arm, edge-positive fallback, negative cast, because the threaded flag test pulls the first
// edge cast up and the rest follows the IL order; an arm swap, so match-only). On it, re-measured: the next index named at
// the loop top 595 (2903 B, 325/213: retail's loop head exactly, the clamp select, `xor eax, eax`, early inc/idiv, the
// zero in ESI; frame 0xb968), and with that no outer guard plus `radius * radius` at its use 547 (2888 B, 304/205; the
// last alone 612, with the swap only 603, with the next index only 595). On that 547 composite the frame's extra 4 bytes
// are one XMM spill in the side cross (relative.i and relative.j take each other's registers); there scalar sum locals
// 618 (0xc2d00 and 0x17a380 break), `relative` through vector3d_from_points3d 591, `edge` through it 600. On the kept
// body: `edge` alone through vector3d_from_points3d 628 (2907); `relative` alone 591 (2885, positional only: frame 0xb94c,
// 463/287, and one of two parallel vectors, not kept); the side cross as `cross3f(&relative, &edge, &side)` tested `>
// 0.0f` 609 (same 420/253); `direction` through vector3d_from_points3d 627; the arm swap with relative and edge through
// it 612. On the kept body (fast): `separation` zeroed in the `inside` arm 610 (code differs); `half` as positive - middle
// 599 at 2882 B (positional: 3 fewer differing lines, aligned 405/masked 256, and retail computes middle - positive);
// `magnitude > 0.01f` tested after the normalize block 630; `amount = dot3f(...)` with rows `projected.x -
// perpendicular.i * amount` 644; projected rows `point->x - distance * prism->plane.i` 602 (2887 B, positional: 420/267,
// and retail forms 0 - distance); same code as the body (610): candidate rows projected first, the radius minimums as
// ternaries, fallback z rows `point->z + ray.k`, midpoint rows positive first, `separation < nearest_squared_local`,
// the magnitude through dot3f, projected as an aggregate initializer. Code-changing on the body: a separate opposite_ray
// 651 (2919 B); face_hit for the negative cast 610; hit for the normal arm 629; `closest = projected` before the edge
// loop with `separation = inside ? 0.0f : nearest_squared_local` 603 (2887 B, 598 differing lines; retail copies only
// when inside); the distance as `dot3f(&prism->plane.n, (vector3f const *)point) - prism->plane.d` 623; length_sq3f(&edge)
// named before the clamp chain 623; the nearest update's statements swapped 610; the edge-positive fallback through
// point_along_vector_1696d0 689; the counts incremented before the radius updates 627. Same code: dot3f arguments
// swapped in the side test and the amount, the two hit records swapped. Left: the composite needs two match-only forms
// (the arm swap and the early next index); no untried natural form found for the side-cross register choice or the
// sum homes.
// T95: Twice-used successor for modulo and back edge on the retained shared-cross graph,
// long/int/short/word in plain for and while traversals: 643/643/641/641/643/643/641/641.
// NOT kept: every form regresses, changes incoming argument registers at +0x13 and
// lengthens to 2920/2922; original signed bounds, geometry and body restored.
// T97: One shared fallback owned by the existing return result, bool/byte/char/signed-char/short/word/int/long:
// 645/619/619/619/614/614/616/616. NOT kept: all regress; original separate fallback paths,
// geometry, counter observations and complete body restored. Sum homes and ESI zero still differ.
// T100: Actual first/second/paired/projected/candidate/clamped/closest/all coordinate
// array receivers with complete library point transfers: 614/614/613/614/614/614/614/613.
// NOT kept: all lengthen and leave native sums/query-zero/early remainder unresolved.
// Original point workspaces, helper calls, geometry and complete body restored.
// P443: Scaled-difference edge/contact pairs, complete normalizer, separation/half setters,
// complete along differences/candidate products, native-count result and radius-owned result:
// 611/620/637/614/623/623/646/630. NOT kept: no native sum/zero/remainder repair; original geometry and helpers restored.
// P446: Actual lower and upper endpoint admissions in bool/byte/short/long, preserving short-circuit edge-length evaluation;
// 623/623/623/623/623/623/623/623. NOT kept: no eligible native-shape gain or byte equality; original complete body restored.
// M3 lane 10 r101 (fast with 0xc2d00/0x17a380/0x16a440/0x2469b0/0x120790; brackets = difflib counts exact / registers masked /
// registers and stack offsets masked, control 610 [584/398/285], 634 instructions against retail's 629): nothing kept. Lane 4's
// composite re-measured on this body: the ray arms as `if (use_normal) { normal } else { edge }` 608 (2872 B) [497/327/209]; with
// the next index named at the edge loop's top 595 (2903 B) [394/300/144]; with no outer count guard and `radius * radius` at its
// use as well 547 (2888 B) [363/295/128], 629 instructions as retail. New: 0 to 7 unused longs ahead of that composite
// (symbol-count phase scan) 547/593/593/593/582/585/585/585, and ahead of this body 610/623/623/623/613/614/614/614: phase 0 is
// the best phase of both, so the remaining float rows are not a phase effect. Without 0xc2d00 and 0x17a380 in the fast list the
// callee 0x16a440 changes convention (23 -> 187) and this function's call code with it. Frame homes relative to ESP after
// the stack probe: retail face sum 0x44, nearest 0x50, edge sum 0x54, face count 0x84, edge radius 0x88, edge count 0x8c, face
// radius 0x90; a no-link compile of this file (frame table from the assembly listing) puts ours as face sum, edge sum, edge
// radius, edge count, face radius, face count, nearest in one run, whatever the names or declaration order.
// P449: Face/edge radius-improvement and final face/edge count-admission results in bool/long:
// eight 623s. NOT kept: no native accumulator-home repair or byte equality; full original body restored.

// P452: Conditional endpoint value, face/edge real divisors, closest/clamped/query-position/normal-input memmoves, native prism endpoint traversal:
// 620/623/623/719/682/649/610/641. NOT kept: no gain; native accumulator/query-zero homes remain. Original record copies, counts, geometry, helpers and full body restored.
// P454: Isolated function storage for side/perpendicular/candidate/clamped/difference/direction/middle/half
// on the retained long-count/shared-cross graph: eight 610s. NOT kept: no sum/zero/remainder repair;
// every original producer, declaration and helper restored.
// m3 lane 7 r159 (plain; fast prints a reduced-image CAVEAT here): kept, the `shapes.counts[2] > 0` guard that repeated the
// prism loop's own test removed 606 (aligned 584 -> 574). Tried on that: the nearest-distance local declared where the prism
// loop sets it 610 (same code, on the original body); the two sums declared with their initializers 606 (same code); the reach
// test as `separation < radius_squared` 606 (same code); the one-use `opposite` folded into its vector3f_scale call 610 (2895 B);
// the two counts declared after the shape-query call 590 (2874 B; a moved declaration, not kept without a match); one ray-result
// local for both branches 627 (frame changes). The zero carrier stays EBX (retail ESI) and the sums sit 4 bytes off.
// P477: Standard first-product-seeded side/amount/edge-length/separation/direction-root/available-root reductions, paired minima and paired sum transforms:
// 661/751/681/697/644/673/639/637. NOT kept: all regress and lengthen, with no native accumulator/zero repair; all four matched controls survive. Original observations, kernels, geometry and complete body restored.
// M3 lane 6 r179 (fast with 0x16a440, 0x120790, 0xc2d00, 0x17a380, 0x2469b0; control 606). LEAD, match-only: the second
// vertex's address taken ahead of the first reconstruction, `real const *second_vertex = (real const *)&prism->points[(edge_index
// + 1) % prism->point_count];` used in the second call, 544 (2876 bytes): ESI becomes the zero carrier with retail's push order,
// the clamp becomes retail's `mov ecx, 8; jg; mov ecx, eax`, the edge index lives in EAX (`xor eax, eax; test ecx, ecx`), the
// `%` runs at the loop top and the axis is read again for the second point, all as retail (a one-use pointer ahead of a store,
// so kept only with a match). Both vertex pointers named 544, with a named next index too 544 (same code); the next index alone
// named 610 (2912 bytes, the frame grows), with the first vertex pointer 610. On the 544 form, `radius * radius` at its one use
// 556 at retail's 2882 bytes (the square moves after the loop-entry test as retail, the plane-distance sum's terms reorder);
// 1-7 unused longs on that (phase scan, diagnostic) 542/542/543/543/543/538/538. Left there: frame homes (first point 0x3c,
// second 0x98 for retail's 0x70, 0x9c, the edge cursor not spilled at 0x98), the axis read after the `%` (retail first), the
// second vertex kept as a pointer in EDI (retail keeps the `%` result in EDX), and the reconstruction's two `out[axis]` stores
// not merged (retail copies the zero into XMM0 and shares one store). Also: `radius * radius` at its use on this body 612 (2895
// bytes); the clamp as `point_count < 8 ? point_count : 8` 606 (same code).
// m3 lane 9 r124 (fast with 0x120790/0x16a440/0xc2d00/0x17a380/0x2469b0, all unchanged). LEAD (7 points, under the
// keep bar): retail's inlined 0x120790 copies share one `out[axis]` store (`movaps xmm0, xmm2; jmp` to one movss), so
// 0x120790's tail as one assignment `out[axis] = fabs(plane[axis]) < k_real_epsilon ? 0.f : <solve>;` keeps 0x120790
// matched and gives 600 here through the existing solve helper, 599 (2884 B, plain-confirmed, 0x17dd80 453 unchanged)
// with the plane solve written in the ternary (the if/else with the solve written out loses 0x120790, 9). Both restored.
// On the one-store 0x120790: the next index named at the loop top 619 (2904 B); the second vertex pointer named first 591
// (2855 B); `radius * radius` at its use 608; next index plus the square at its use 573; vertex pointer plus the square
// 552 (2867 B). Left on it: retail reads the axis with `movsx edi, word` again for the second point (ours keeps it in
// BX across both reconstructions), starts the `%` at the loop top, and stores the nearest FLT_MAX before the projection.
// P520: Standard radius/polygon-cap/side/endpoint/nearest/reach/near-plane-normalization/count predicates:
// 680/648/681/762/683/663/728/668. NOT kept: no exact native storage/provider recovery; original complete body and helpers restored.
// P522: Real half-span root/near-plane absolute/direction-length absolute, seven domains then complete real API graph:
// 606/606/606/608/608/608/608/606. NOT kept: no exact native sum/zero recovery; original complete body and helpers restored.
// M3 lane 7 r165 (plain with 0x120790 and 0x17dd80; 0x120790 matched and 0x17dd80 453 in each): lane 9 r124's one-store
// 0x120790 (`out[axis] = fabs(plane[axis]) < k_real_epsilon ? 0.f : function_120791(...).field_0;`) re-measured 600 (2885 B,
// aligned 598). On it: the separation as `inside ? 0.0f : nearest_squared_local` 600; the midpoint through vector3f_add and
// vector3f_scale 600; the radius minimums as `r = r > available ? available : r` 600 (same code each); `negative = *point;`
// ahead of the normal ray 595 (2897 B, aligned 547; retail copies the point after the ray call, so not retail's order).
// That copy order on main's 0x120790 603 (2887 B). Body and 0x120790 unchanged.
// P524: Actual prism count long/int, axis short/word, side byte/signed-char/char, complete native fields:
// 606/606/606/606/606/606/606/606. NOT kept: no exact native storage recovery; original record declarations, helpers and full body restored.
// P536: Three original ray-call truth producers, positive/complementary
// bool/byte/short/long: 619/619/619/619/619/619/619/619 (control 606).
// NOT kept: one-use call results remain unmatched and lengthen to 2905 bytes;
// original records, calls, geometry, counters and entire body restored.
// P538: Unrounded direction-root/contact-root/paired absolute API producers, subsets
// 1/2/4/3/5/6/7 then complete immutable: 667/667/667/669/667/667/659/659.
// NOT kept: frame and extent move away; original real consumers, observations, helpers and full geometry restored.
// M3 lane 16 r127 (fast with 0x16a440/0x120790/0xc2d00/0x17a380/0x2469b0, control 606): composites of the listed match-only
// forms. Lane 6's second-vertex pointer first re-measured 544; with the ray arms as `if (use_normal) { normal } else { edge }`
// 525 (2867 B); that plus `radius * radius` at its use 577; plus 0x120790's one-store ternary tail 598 (0x120790 still matched,
// 0x17dd80 453 unchanged); plus the nearest reset right after the distance 522; on that, a named next index in place of the
// vertex pointer 595 (frame changes at +0x1); `inside = true` set before the distance 521. Left on 521: retail reads the axis
// before the early `inc`/`idiv` and keeps the remainder as an index in EDX (the pointer form takes EDI), loads plane.j
// early for projected.y (load-first product), and the sum homes (face, nearest, edge) still differ.
// P583: Consumed first-vertex postincrement/second-vertex preincrement with
// long/int/short/word edge ordinals: 607/607/616/616/598/598/609/609. NOT kept: no exact native early
// remainder, accumulator or query-zero recovery; original full body and increments restored.
// M3 lane 7 r172 (fast with 0x16a440/0x120790/0xc2d00/0x17a380/0x2469b0; control 606, aligned 574, masked 397): nothing kept.
// The counts and radii declared interleaved (edge count, edge radius, face count, face radius) 606, face pair first 606 (same
// code each); the sums by one chained assignment `face_sum = edge_sum = *g_468788;` 608; `nearest_squared_local` declared
// between the two sums (retail's face/nearest/edge homes) 606 (same code); both square roots through the existing out-of-line
// magnitude3d (0x24590, plain check, LTCG inlines it) 606 (same code: the inlined copy still starts with k on the x87 stack);
// both squared sums written j, k, i 606 (k still first). Retail stores k with fstp and sums i, k, j from memory.
// M3 lane 13 r104 (fast with 0x16a440/0x120790/0x2469b0/0xc2d00/0x17a380; control 606): the two count declarations
// moved after the 0x16a440 query 590 (2874 B), the two radius declarations moved there instead 590 (same listing; retail
// stores both counts and both radii before the call, at interleaved homes count/radius/count/radius, so the gain is a
// declaration move and not kept); the two sum copies after the query 614 (0xc2d00 and 0x17a380 break in the fast
// image); counts and radii declared as edge/face pairs 606 (same code); `++count` ahead of the radius minimum 623.
// M3 lane 3 r256 (fast with 0x16a440, 0x120790, 0x2469b0, 0xc2d00, 0x17a380; control 606, the four matched callees stay
// MATCH): `radius * radius` written at its use 612 (2895 B); the squared radius declared at the top of the prism loop
// body 606 (other code, same count); a redundant `if (0 < shapes.counts[2])` around the prism loop with the squared
// radius inside it 610 (the square then follows the count test as in retail, but the test reloads the count into AX
// and the zero stays in EBX), with the square at its use 614 (2895 B); the edge loop as `for (edge_index = 0; edge_index
// < count; )` with `long next_index = edge_index + 1;` at the top (the modulo's input) and `edge_index = next_index;` at
// the end 637 (2922 B). Reading: retail's edge loop keeps the index in EAX from the back-edge compare into the loop
// head, so `inc`/`idiv` run first and the successor is stored at once; ours keeps the successor in EBP across the body.
// Retail tests the edge count and zeroes the index with fresh literals (`test ecx, ecx`, `xor eax, eax`), so its
// function-level zero dies into the prism cursor (ESI) while ours keeps it in EBX for the edge loop's start.
// AC564: End-pointer walks, edge < and != 678/678, prism < and != 670/650,
// both < or != in prism/edge order (<,<), (<,!=), (!=,<), (!=,!=) 726/726/660/660.
// NOT kept: all increase the score and length. Face-sum home, query-zero register
// and early signed remainder remain.
// The sum homes and early remainder still differ with frame 0xb964.
// Inside accumulated with logical or compound AND 654/645. Outside accumulated with logical or compound OR
// 661/636. A skip of the exterior edge gives the same respective scores.
// NOT kept: outside logical OR recovers ESI query zero but moves the outer saves and grows to 2940 bytes.
// One-based successor for/direct while, preceding ordinal, first-vertex cursor: long
// 579/579/621/605; short 555/555/617/610. NOT kept: plane-dot reassociation or an extra
// short-width extension, or no qualifying gain. Long successor with shared plane distance
// 606, named X/Y sum 606, sequential plane sum 580.
// Keep the one-based long successor and sequential plane sum: ESI query zero and
// the original plane-dot association agree. The endpoint remainder still comes late.
// B460: Endpoint array with direct calls and original/early successor 701/641.
// Paired vertex-index loop with indexed/cursor/separate outputs 607/607/630.
// Paired vertex-pointer loop with those outputs 538/538/536. NOT kept: one-use vertex
// pointers and grouped endpoint outputs in the first two forms. The third has retail's
// frame, length and ESI query zero, but still has different sum/endpoint homes.
// Direct one-based end ordinal, early remainder, and test increment 579/623/579.
// Zero-based advance before/between/within the calls 582/598/607. NOT kept: the
// 579 and 598 forms still divide after the first reconstruction, and 582 changes
// the frame. Sum homes, early signed remainder and axis schedule remain. Original body restored.
// M3 lane 8 r184 (fast and plain with 0x16a440/0x120790/0x2469b0/0x17dd80): kept 0x120790's one-store ternary tail (lane 9
// r124's lead; retail's two inlined copies here store out[axis] once after the join) 580 -> 551 (2877 B; 0x120790 still
// matched, 0x17dd80 453 unchanged). On it, match-only: the ray arms as `if (use_normal) { normal } else { edge }` with a
// 0-based edge loop, `(edge_index + 1) % point_count` named at its top and `radius * radius` at its use 573 (2879 B, frame
// 0xb968: retail's edge-loop head exactly, but relative.i takes XMM0 where retail has XMM5 and the side cross spills one
// more value); plus the nearest reset right after the distance 573 (retail's store place); on that, edge computed before
// relative 581 (2850 B), relative through vector3d_from_points3d 597, both vectors through it 590.
// Projected-point setter 598, scaled vector sum 629, direct component loop 570,
// copied origin with component updates 639, separate scaled displacement and add 619,
// in-place displacement and add 631, in-place scaled sum from copied origin 649,
// setter with early nearest reset 597. NOT kept: the 570 form grows to 2893
// bytes and leaves the projected-point homes and late remainder.
// Component loop with a shared projection scale 614.
// Count and clearance homes still differ before the query, with the frame and ESI zero intact.
// Accepted-count names 551; clearance names 551; both 551; both with prism-index name 551.
// Chained count initialization 551; chained clearance initialization 551; both 553; both with paired names 553.
// Count and radius homes, nearest-distance storage and signed remainder timing still differ.
// Tried scalar face sums 601; scalar edge sums 554; scalar face and edge sums 622;
// scalar sums initialized at the original reads 622; scalar sums initialized through one origin pointer 622;
// scalar sums with axis-first names 622; component loops for initial sum copies 623;
// coordinate aggregates for initial sums 643.
// NOT kept: All eight scores rise. The original sum copies agree with retail.
// M3 lane 7 r180 (fast with 0x16a440/0x120790/0xc2d00/0x17a380/0x2469b0; control 551, register-masked aligned 449): the plain
// zero-based edge loop (`points[edge_index]`, `points[(edge_index + 1) % point_count]`) 602 (2885 B); `bool inside = true;`
// right after the plane distance 549; the nearest reset right after the plane distance 548 (masked 443; both moves under the
// keep bar); the plane distance through dot3f 567 (2893 B); the squared radius ahead of the shape query 616 (2857 B).
// M3 lane 5 r203 (fast with 0x16a440, 0x120790, 0xc2d00, 0x17a380 and 0x2469b0; control 551): both square roots (direction,
// half) of the sum written `(i*i + k*k) + j*j` 551 (the x87 sums then run k, i, j; retail i, k, j at both sites); the sums
// accumulated in a double i, k, j 634 (2902 B: retail's order, but the frame grows); the vertex clamp as `count =
// point_count; if (count > 8) count = 8;` 552; the final averages written inverse first 551 (same code); the ray arms as
// `if (use_normal) { normal } else { edge }` alone 547 (2868 B, an arm swap under the keep bar).
// M3 lane 4 r215 (fast, control 551; aligned/masked = difflib-aligned exact/register-masked counts, control 363/139): the
// edge loop from 0 with `long next_vertex = (vertex + 1) % prism->point_count;` named at its top 619 (2904 B, frame
// 0xb968, aligned 361, masked 115: the clamp, the early inc/idiv and the loop tail are then retail's shape); with
// `radius * radius` written in the test (no radius_squared local) 601 (2888 B, aligned 344, masked 114: the product is
// computed after the guard and `push ebx` as retail; the frame keeps one compiler temporary too many). On that form:
// the modulo inline in the second reconstruction 600 (frame 0xb964 as retail, but aligned 423, masked 137);
// radius_squared named in the prism loop 617 (2900 B); first/second declared at prism scope 601 (same code).
// Lead: the 601 form is the closest structure yet; what is left is one frame temporary and the cursor/point EBX/EBP swap.
// Separate count/clearance assignments in edge-first or face-first pairs 550/551,
// edge-first with declarations before the copies or face declarations first 550/550,
// paired initialization beside each sum or counts beside sums with clearances last 550/551,
// prism index before the square or square in the admitted loop 551/548.
// NOT kept: the count and clearance homes remain, and the three-point gain is below the threshold.
// Squared radius at prism admission 553; nearest measure scoped to the prism 551;
// one separation for the edge search and interior path 557. Carried wrapped successor
// with live or retained point count 601/601; first-endpoint cursor 581.
// Existing point setter for both accumulated sums or both output means 552/551.
// The count and clearance homes and signed remainder schedule still differ.
// M3 lane 4 r219 (fast with 0x120790 and 0x2469b0, both MATCH each time; control 551): the edge loop from 0 with
// `long next_vertex = (vertex + 1) % prism->point_count;` at its top 619 (2904 B, frame 0xb968; re-measure), with
// `radius * radius` in the test 601 (2888 B), plus the nearest reset after the plane distance 601, plus `inside` there 600.
// Main's body with the nearest reset and `bool inside = true;` both right after the plane distance (retail stores the float maximum
// right after the distance's last `subss`, then `inside` from DL) 545; with `radius * radius` in the test 547 (2883 B);
// with `radius_squared` declared at the top of the prism loop (retail squares it after the loop guard) 542, also 542
// declared after `inside`. Not kept: the gain comes only from moved declarations and a moved statement. On that 542 form:
// the 0-based edge loop 617 (2904 B); the nearest local declared at its reset 542 (same code); the ray arms as
// `if (use_normal) { normal } else { edge }` 539 (2868 B, a swap picked by score). The arm swap alone on main 547.
// Diagnostic: 1..7 dead initialised locals on main 558/558/558/555/554/553/553 and on the 542 form
// 553/553/553/546/545/544/544, so the operand sides here are not a symbol-count state.
// Grouped surface sums with aggregate or separate initialization 538/538, grouped counts
// and clearances 567, counts before initial sum copies 551, shared plane components 540,
// named projection products 565, early nearest reset and common projection scale 564,
// prism ordinal before the query 553. NOT kept: grouping moves the sum slots, and cached
// plane components eliminate retail coefficient reloads and move the prism cursor.
// Shared count reciprocal 598, with common clearance store 598, selected sum with split clearance
// 567, selected sum and clearance 591, early sum selection 589, selected sum through point setter
// 591, selected coordinates 619, and class-specific assignments for all three inputs 603.
// NOT kept: shared output selection shortens the function and displaces the pre-query stack homes.
// M3 lane 5 r211 (fast with 0x16a440/0x120790/0xc2d00/0x17a380/0x2469b0, control 551; the four matched ones stay MATCH):
// a redundant `if (0 < count)` around the edge loop 599 (2894 B); the nearest-edge scan (nearest reset, `inside`, clamp
// and edge loop) as a forceinline helper returning `inside` 556 (2878 B: the plane distance's y and z products then load
// the plane first); the clamped count read through a `long const &` 565 (2893 B); the three ray casts (hit position or
// the ray's end) through one three-caller forceinline helper 588 (2898 B); the two averages through one two-caller
// forceinline helper 552 (2879 B; the same averaging code: ours still copies the inverse and folds each sum component,
// retail loads the component and multiplies by the inverse).
// M3 lane 11 r125 (fast with 0x120790 and 0x2469b0, both MATCH; control 551, difflib-aligned 564, register-masked 238):
// `real radius_squared = radius * radius;` declared right before its one use in the prism loop's test 543 (2878 B, aligned
// 501, masked 223: the square is then hoisted after the loop guard and `push ebx` as retail, with the prism index stored
// after the shape query; NOT kept, a moved declaration and a one-use local without a match); the product written in the
// test with no local 553 (2883 B, not hoisted); the face count and radius then the edge count and radius as pairs with the
// square at the top of the prism loop 548; the prisms walked by a pointer stepped with the index 552; the vertex clamp as
// `point_count < 8 ? point_count : 8` 551 (same code); both sums copied through one const origin pointer 558 (2889 B).
// M3 lane 15 r109 (fast with 0x16a440/0x120790/0x2469b0/0xc2d00/0x17a380, the four matched ones stay matched; control 551).
// Lane 6 r179's lead re-measured on this body (it predates r184's 0x120790 tail): the second vertex's pointer named ahead of
// the first reconstruction, `real const *second_vertex = (real const *)&prism->points[next_vertex % prism->point_count];`,
// 536 (2867 B); with a zero-based edge loop (`points[vertex]`, `(vertex + 1) % point_count`) 591 (2855 B); with `radius *
// radius` at its one use 540 (2876 B); with the square declared at the top of the prism loop 530; with the nearest reset and
// `bool inside = true;` right after the plane distance 530; both moves together 524 (2867 B). All match-only (a one-use pointer
// and moved declarations), restored. Left on the 524 form: the side-test cross products and the in-plane projection run
// in other registers and order (retail spills side.i to 0x124 and side.k's operand to 0xec), and 15 bytes short.
// Signed query count with indexed or cursor traversal gives 570/568 or 574/572
// for square before/in the loop. End-pointer forms give 647/647 with a bounded
// extent and 623/623 with positive-count advancement. NOT kept: all regress.
// The in-loop square reaches retail +0xd4 after the count branch, with a widened
// initial count test and different ordinal home. Count and clearance homes remain.
// Live signed prism count by field reference, array pointer, typed count header,
// or header reference, indexed 547/547/551/547 and with an entry cursor
// 555/554/551/554. NOT kept: the four-point indexed leads remain above 30;
// the count and clearance homes and pre-branch radius square still differ.
// M3 lane 8 r201 (fast with 0x16a440/0x120790/0x2469b0/0xc2d00/0x17a380; control 551, difflib-aligned 564, register-masked
// 311). Homes read from the head stores and the tail (frame offsets with no pushes): retail keeps the face count at
// 0x78, the edge radius 0x7c, the edge count 0x80, the face radius 0x84, the prism index 0x98 and the nearest square at
// 0x50 between the two sums (face 0x44, edge 0x54); ours keeps the edge radius 0x7c, the face radius 0x80, the edge
// count 0x84, the face count 0x88, the prism index 0x8c and the nearest square 0x78. The four locals renamed so their
// names sort in retail's home order 551, in the reverse order 551 (same code each: these homes do not follow names).
// The projection offset `0.0f - distance` named and used in the three rows 565 (2893 B); the rows as `point - distance *
// plane` 595 (2899 B, aligned 534). The four declared in retail's home order (face count, edge radius, edge count, face
// radius) 550 (one point: the head stores come out count, radius, count, radius as retail's, at the old homes), in the
// reverse order 551. Body unchanged.
// Signed word prism ordinal with square before the loop, at prism entry or at clearance admission
// 602/600/584, end-step while 602. Unsigned word ordinal 620/620/623/620. NOT kept: all raise the score.
// The late signed square reaches its retail slot but displaces the ESI zero and prism cursor. The count
// and clearance homes remain displaced.
// M3 lane 13 r127 (fast with 0x16a440 23, 0x120790, 0xc2d00, 0x17a380, 0x2469b0, unchanged each time; control 551). The along
// sum is emitted (z + y) + x here and (x + z) + y in retail: its five other term orders 551 each (same code: the order is
// canonicalised); retail also stores the candidate's rows x, z, y where ours stores z, x, y: the candidate rows in the
// orders x z y 570 (2900 B), y x z 574, y z x 611, z x y 585, z y x 567, the amount written first in the three products 551
// (same code); the projected point through the existing vector3f_add_scaled 604 (2906 B), the candidate through it 582,
// both 597; the perpendicular as cross3f(&plane.n, &edge) (the same values, both signs cancel) 557, with the side cross
// as cross3f(&relative, &edge) tested `> 0.0f` too 574; the two averages as three divisions by the count (one stored
// reciprocal) 573 for the face average, 578 for both. Body unchanged.
// MiniMax B (11-20): no new form, no lower score (551): the count and clearance homes are still displaced and the
// radius square is still computed before the clearance branch where retail computes it after; the four-point indexed
// leads stay above 30 and the live-count forms tie at 547 or 551.
// M3 lane 7 r199 (fast with 0x120790/0x2469b0, both MATCH): the counts and radii declared as edge pairs then face pairs
// (edge count, edge radius, face count, face radius: retail's store order at the head) 550 (the head stores come out
// count, radius, count, radius at our homes 0xb0/0xa8/0xb4/0xac against retail's 0xac/0xa8/0xa4/0xb0); that with
// `radius * radius` at its one use and no square local 552 (2883 B); with the four declared first and assigned in that
// order 550; with the prism index declared after them 550; with the nearest distance declared after them 550 (all
// one point, moved declarations: not kept).
// Face/edge/both average returns 575/589/628, admitted-radius/rejected-radius/both
// fallback returns 569/585/635, face/edge count as the result test 620/563.
// NOT kept: all raise the score and leave the count and clearance homes displaced.
// In-place averages by named component for face/edge/both 604/602/642, through the
// coordinate arrays 620/618/660. Indexed accumulation with native/indexed in-place averages
// 669/692. NOT kept: all grow the body and leave the count and clearance homes displaced.
// M3 lane 14 r133 (fast with 0x120790/0xc2d00/0x17a380/0x2469b0, all MATCH, 0x16a440 23; control 551): the per-prism
// separation as `inside ? 0.0f : nearest` after the closest-point test 552; the nearest distance declared at its per-prism
// initialisation 551 (same code); the radius minimum tests as `available < radius` 551 (same code); `++face_count` ahead
// of the face radius minimum 566 (2885 B); the averages' reciprocal as `1.0f / (real)count` 551 (same code). The
// averages multiply `inverse * sum` from memory where retail loads each sum and multiplies by the inverse, x, y, z in order.
// Prism while, ordinal before the fill, square at prism entry or clearance, edge while, both while
// loops, and both with the square at prism entry or clearance 551/553/548/543/551/551/548/543.
// Last-index prism bound with square at entry 573. Named square at clearance with the original for
// loop 543 reduced and 543 ordinary.
// NOT kept: the clearance-local square was already rejected as a moved one-use local without a
// match. Its alternate loop forms produce the same score and square slot. The count and clearance
// homes still differ.
// First or second reconstructed point through the returned address 555/553, both 551,
// second point copied from the return 617. Early signed successor with the first,
// second or both returns 603/603/616, between both reconstructions 558.
// NOT kept: all tie or regress. The early forms change the 0xb964 frame.
// Face, edge or both as vector accumulators with scalar updates 618/620/613.
// Shared vector updates for face, edge or both 623/625/624; both with aggregate initializers
// or shared output scaling 643/624. NOT kept, higher scores and two controls changed with both vectors.
// M3 lane 11 r142 (fast with 0x120790/0x2469b0, both MATCH; control 551, aligned 564, masked 311): in post-call offsets retail
// homes the second count (sharing the prism index's slot) at 0x88, the first radius 0x8c, the first count 0x90 and the
// second radius 0x94, ours the radii at 0x8c/0x90 and the counts at 0x94/0x98. Names do not order these slots:
// `face_count` renamed to sort first, or the edge and face names exchanged, 551/551 (same code). `if (shapes.counts[2] > 0)`
// around the square and the prism loop 550 (aligned 511: the square moves after the guard as retail, but the guard's
// compare stays separate from the loop's; a redundant guard, match-only); the fallback arms storing the radius first 552;
// the two sums initialised at their declarations 551 (aligned 568); `radius * radius` at its one use 553 (2883 B).
// Body unchanged.
// Earlier at 551 (was 551; stacked header merged here in m3 lane 16 r172): The first count and clearance stores and the prism ordinal still miss their retail homes.
// The first count and clearance stores and the prism ordinal still miss their retail homes.
// Squaring after plane distance, projection or the vertex bound 548/548/548, after the edge walk 543.
// Minimum first 570, count first 576, minimum and count first 570, count and minimum first 570.
// NOT kept: 548 gains only three points. The 543 form reproduces the already-rejected late
// one-use square, and the accumulator orders grow and raise the score.
// M3 lane 12 r167 (h2m fast with 0x120790 and 0x2469b0, MATCH in each; control 551): the side vector through the existing
// cross3f_staged 553; the perpendicular through cross3f_staged 553; relative and edge through vector3d_from_points3d 599
// (2873 B); the side test as `0.0f > dot3f(...)` 551 and with the side vector as the dot's first operand 551 (same code
// each). Retail's edge loop computes the successor `i + 1` at its top for the idiv and stores it at once (+0xd0), the first
// vertex walked by a pointer spilled at +0x98. Body unchanged.
// The 0xb964 frame and query setup agree. Count and clearance homes, pre-branch radius square and late
// signed remainder still differ. Tried interval projection dot with aggregate displacement 553,
// interval projection dot with shared point difference 559, projected-separation x/z/y dot 551,
// direction-length x/z/y dot 568, half-span x/z/y dot 552, both square roots through x/z/y dot 568,
// projected separation and both roots through x/z/y dot 570, interval projection dot with retail
// signed-side product grouping 560. NOT kept: The projection and x/z/y product forms tie or raise
// the score.
// signed-side product grouping 560. NOT kept: The projection and x/z/y product forms tie or raise the
// score.
// Count and clearance homes and the pre-branch square still differ. Conditional update
// destinations for sum, clearance, count, sum/clearance, sum/count, clearance/count and all
// three 656/597/588/649/678/593/653; branch-selected update pointers 655.
// NOT kept: every form shortens the body away from retail and raises the score.
// M3 lane 8 r218 (H2M_FAST with 0x16a440/0x120790/0xc2d00/0x17a380/0x2469b0; control 551, the four matched ones MATCH
// each run): the vertex clamp as `count = 8; if (point_count <= 8) count = point_count;` 572 (2878 B); both averages as
// three divisions by the count with no inverse local 578 (2891 B: the tail is then retail's instruction for instruction,
// one reciprocal, each sum loaded and multiplied by it in x, y, z order, but the plane distance's rows flip operand sides
// and the cross-product region churns); that with the distance's y row plane first 578; that with the zero-based edge
// loop 620 (2902 B); with `radius * radius` at its use as well 612 (2898 B). Body unchanged.
// M3 lane 12 r169 (h2m fast with 0x120790 and 0x2469b0, both MATCH; control 551): the face count, radius and sum renamed
// 551 (identical code: names do not break these homes' ties); `relative` computed j, k, i 567 (2882 B); the second point
// reconstructed before the first 569 (2869 B, retail's clamp select but the second point stored first); the nearest reset
// moved to just after the plane distance 548 (the FLT_MAX load and store at retail's place); with `inside = true` moved
// up as well 545 (statement moves, a lead only); on 545 the edge loop zero-based 599 (2885 B), on main's body 602 (its
// `vertex = 0` start becomes a loop-invariant zero in EBX where retail makes the index's zero fresh). Body unchanged.
// M3 lane 16 r172 (H2M_FAST with 0x120790 and 0x2469b0, both MATCH each run; control 551): each average through a
// three-use float divisor (`real divisor = (real)count; out->x = sum.x / divisor;`, P452's real divisors re-measured on this
// body) 571 (2889 B); the half vector through vector3d_from_points3d 558 (2889 B); the clamped difference through it 552
// (2879 B); the direction through it 584 (2891 B); the plane distance through plane_distance_to_point 567 (2893 B); one
// `ray` scratch shared by both ray arms 592 (2865 B, first difference +0x1). Body unchanged.
// Shared point setter for the projection, candidate, midpoint, all miss endpoints,
// projection and candidate, miss endpoints and midpoint, or all points 558/553/551/571/558/570/588.
// Shared vector setter for clamped and midpoint separations 552. NOT kept: the midpoint ties.
// The count and clearance spills and radius-square schedule still differ.
// M3 lane 11 r151 (H2M_FAST with 0x16a440, 0x120790 and 0x2469b0, the two matched ones MATCH each run; control 551): the
// normal test as `!(inside && fabs(distance) < 0.01f)` 555; the separation started at the nearest distance and zeroed in
// the inside arm 550 (2878 B); the clamp's second test written length first 551, the side test written zero first 551,
// `0.01f < magnitude` 551 (same code each). Body unchanged.
// More r151 forms: the zero store ahead of the closest copy in that arm 550 (same as above); the inside arm zeroing
// nearest_squared_local with the radius test reading it (no separation local) 557 (2879 B).
// M3 lane 14 r145 (H2M_FAST with 0x16a440, 0x120790, 0x2469b0, 0x17a380 and 0xc2d00, unchanged in every run; control 551; body
// unchanged). Second metric "masked": aligned rows with general registers, XMM registers and ESP offsets masked, so a 4-byte frame
// shift does not hide structure (control 235 of 629 rows). 48 combinations of the radius square (named before the loop / in the
// test / named at the top of the prism loop) x the nearest reset and `inside` right after the plane distance x a named second-
// vertex pointer x counts and clearances initialised as pairs x the normal ray arm first: best 503 (2858 B, all five on; the
// pointer takes the length 24 B under retail's). 120 combinations of those x the edge loop 1-based, zero-based with `long
// next_vertex = (vertex + 1) % prism->point_count;` at its top, or zero-based with the modulo in the second reconstruction, by
// masked count: normal arm first 217 -> 135 on average, zero-based with the named successor 180 -> 155 (unnamed modulo 182), the
// square at the top of the prism loop 179 -> 171, the reset after the distance 179 -> 173, paired initialisation 177 -> 175; the
// closest form is all of these without the pointer: masked 107, positional 584 at 2895 B, frame 0xb968 (retail 0xb964). Retail's
// own listing has that shape (`mov ecx, 8; jg; mov ecx, eax; xor eax, eax; test ecx, ecx` for the clamp and guard, `inc eax; cdq;
// idiv` at the top of the edge loop, the normal arm laid out first). Not kept: the positional score rises and the form is made of
// moved declarations and an arm swap (the swap alone 547); saved as build/r145/lead-16a8e0-structural.patch. Diagnostic on it:
// 1..7 dead initialised locals at four positions give the same result at every position (masked 107, 108, 113, 106, 106, 106, 105;
// K = 7: 545 positional at 2880 B), so its product sides follow the whole function's symbol count and no phase clears them. Left
// on the lead: one frame temporary too many, the plane-distance and side-test product sides (retail keeps plane.j in XMM7 across
// the projection and loads the plane first in two products) and the second ray's set-up schedule.
// M3 lane 15 r132 (H2M_FAST with 0x16a440, 0x120790 and 0x2469b0; control 551): retail's homes (loop frame) are face_count
// 0x84, edge_radius 0x88, edge_count 0x8c, face_radius 0x90, the prism index 0xa4; ours edge_radius 0x88, face_radius 0x8c,
// edge_count 0x90, face_count 0x94, index 0x98 (all four have equal reference counts). Forms: `radius * radius` at its one
// use with no square local 553 (2883 B; the head is retail's, index store and `jle` ahead of the square, but the three
// distance products flip to plane-first); that with the distance operands swapped in the source 553 (same code); the
// four declared face_count, edge_radius, edge_count, face_radius 550, with the square at its use 552; the `opposite`
// local written into its call 552 (2879 B), with the square at its use 553. Body unchanged.
// M3 lane 2 r139 (H2M_FAST with 0x16a440, 0x120790 and 0x2469b0; control 551, aligned 363, register-masked 289). Retail
// stores the four tallies before the query call in the order edge count, edge radius, face count, face radius (frame
// 0x8c, 0x88, 0x84, 0x90). Declared in that order 550, face pair first 551, each radius ahead of its count 551, chained
// `edge_count = face_count = 0; edge_radius = face_radius = radius;` 553, the other chain order 553 (no home moves in any).
// Both averages as three divisions by the count (no inverse) re-measured 578 (2891 B, aligned 337, masked 272); the
// diagnostic 1 to 7 dead initialised locals at the top on it 578, 573, 590, 590, 590, 579, 580 (no phase brings the
// distance and cross rows back). Body unchanged.
// M3 lane 6 r234 (h2m fast; control 551, aligned-equal 487 of 629 masked rows): the edge loop zero-based with
// `long next_vertex = (vertex + 1) % prism->point_count;` at its top, measured alone, 619 (2904 B, aligned-equal 504):
// the clamp, guard, `inc eax; ...; cdq; idiv` head and the `jl` bottom are then retail's instruction for instruction
// (ebx and ebp exchanged), but the frame grows to 0xb968 because xmm7 is spilled once more in the cross-product rows;
// the successor named without the modulo (`long next_vertex = vertex + 1;`, modulo at the call) 615 (2900 B, z1's code:
// the add folds into the late index); the two loop names over four by four spellings 619 each (registers only, inert);
// the named successor with `radius * radius` at its one use 601 (2888 B, frame still 0xb968); with the nearest reset
// and `inside` moved up after the distance 618. Diagnostic on the named-successor form, restored: 1 to 10 dead
// initialised longs at the top 619, 620, 609, 610, 611, 611, 576, 619, 619, 619 (frame 0xb968 in every one). Body
// unchanged.
// M3 lane 4 r256 (h2m fast with 0x16a440, 0x120790, 0x2469b0, 0xc2d00 and 0x17a380; control 551 at 2877 B, aligned 363,
// register-masked 191; body unchanged). The named-successor edge loop (zero-based, `(vertex + 1) % point_count` named at
// its top) re-measured 619 (2904 B, frame 0xb968). Diagnostic grid, one no-op float multiply on the `opposite` scale
// against 0 to 7 unused longs at the top: on main 553, 560, 560, 560, 557, 556, 555, 555, on the named-successor loop
// 619, 619, 620, 609, 610, 611, 611, 576 (the multiply is inert here: each column equals the unused-long sweep
// alone, and no cell brings the frame back). The side test's dot as dot3f(&side, &plane normal) 551, the perpendicular
// dot as dot3f(&relative, &perpendicular) 551, both 551 (same code each). The projection's `0.0f - distance` in a
// three-use named local 565 (2893 B: the three projected rows then share one negated value, but the distance and cross
// rows reorder), with the side test's dot swapped 554 (2883 B), with the perpendicular dot swapped 565, with both 554;
// 1 to 7 unused longs on the named-local form with the side dot swapped (diagnostic) 565, 565, 564, 555, 555, 555, 543
// (2878 B, aligned 348).
// Out-of-reach prism continue 551; candidate-default clamp 584; shared scaled-vector candidate 582;
// shared along-edge subtraction and i-k-j dot 559; shared separation and midpoint subtraction 558;
// both staged crosses 552; shared ray-miss sums 576; inside-first normal test 555.
// NOT kept: none recovers the count and clearance homes or the post-branch square.
// M3 lane 8 r232 (h2m fast with 0x120790, 0x2469b0, 0xc2d00 and 0x17a380, all MATCH each run; control 551 at 2877 B, aligned
// rows with registers and ESP offsets masked 233; body unchanged). Frame reading: a frame this large has its homes
// sorted by references x 1000 / size, the densest lowest, and equal densities come out in an unstable order that
// changes with the number of homes, so the four tallies (4 references each, equal with five 12-byte vectors of 12) cannot
// be placed by declaration order alone. Main's frame has eleven 4-byte cells, as retail's 0xb964 does; lane 14's
// structural form (zero-based edge loop with the named successor, the square in the prism loop, the reset ahead of the
// projection, the tally order, the normal arm first) re-measured 584 at 2895 B, masked 108, has twelve: the successor's
// home goes and two compiler temporaries come, one of them a float spill in the cross-product rows, which is the
// 0xb968 frame; every positional row then sits 4 bytes off, so no count falls until that spill goes. The zero-based loop
// alone re-measured 619 (2904 B, masked 207). On the structural form: the side cross through cross3f_staged 585 (masked
// 109), the perpendicular cross through it 585 (109), both 584 (108); the plane distance as one expression 584 (masked
// 99); as `dot3f(point, &plane normal) - d` 584 (masked 116); without the tally order 584 (110), without the early reset
// 585 (114), with the square ahead of the loop 585 (116), with the ray arm first 617 (2904 B, masked 191). Frame 0xb968
// in every one.
// Empty query return 656; immediate face or edge result 575/589; empty query with separate
// result returns 677; signed last-index bound 573; complete normal selection 551;
// plane reference across all consumers 558; midpoint and average point setters 551.
// Tied forms keep the split counter and clearance homes and the pre-branch square.
// Initial-radius local for the clearance seeds, with query, square, both,
// reverse ray, query and ray, square and ray, or all three
// 562/562/560/560/560/560/558/558. NOT kept: all grow to 2889 bytes;
// the tally homes and pre-branch square remain.
// M3 lane 4 r260 (h2m fast with 0x120790 and 0x2469b0, both MATCH each run; control 551 at 2877 B, aligned 363; body
// unchanged). A 96-cell screen of six retail-evidenced forms together: A the four tallies declared edge count, edge
// radius, face count, face radius; B the square at its one use (1) or named at the top of the prism loop (2); C the
// nearest reset and `inside` right after the plane distance; D the edge loop zero-based with the successor
// `(vertex + 1) % point_count` named at its top; E the normal ray arm first (`if (use_normal)`); F both averages as
// three divisions by the count (no inverse local). New against earlier screens is F together with the others. F alone
// 578 (2891 B); E + F 537 at retail's 2882 B and frame 0xb964 (aligned 297, first difference +0x92: the head through
// the first distance row is retail's); C + E + F 531; A + C + E + F 530; B2 + C + E + F 528; A + B2 + C + E + F 527
// (2882 B, aligned 292; saved as build/r260/lead-16a8e0-527.patch, E + F alone as lead-16a8e0-537.patch). Every cell
// with D has frame 0xb968; the best of them is all six, 541 at 2897 B (aligned 293), and B1 + C + D + E + F 537 at
// 2893 B (aligned 275). Not kept: E is an arm swap, A, B2 and C are moved declarations and D names a one-use value,
// all match-only, and F without E raises the count. Left on the 527 form: the two rows that read plane.j (retail
// multiplies point->y by it from memory in the distance and loads it into XMM7 ahead of the projection's y row, ours
// the reverse of each), the edge loop's head (retail's zero-based form with `inc; cdq; idiv` at its top, which costs
// the extra frame cell in every D cell) and the cross-product rows behind it. Operand-rank reading on main: the three
// point loads rank 6, 4, 4 and every load through the prism pointer 0, so all three distance rows come out point
// first where retail has plane.k first in the z row; with one shared level for the prism's loads, retail's mix
// (plane.j second in one row and first in another) needs plane.j to reach the projection as something other than a
// plain load.
// Zero-clamped short range 609, long range 608, each with < or != and the square before or inside.
// The inside forms recover the +0xd4 square slot with an extra count test.
// Projection j captured after the y term, z term or complete distance 567 each; separate
// point y after the y term 565. Those four with a shared displacement 596 each. NOT kept:
// the captures lengthen the body and raise the score. The count and clearance slots and
// signed admission before the radius square still differ.
// M3 lane 12 r189 (reduced-image screen with 0x16a440, 0x120790, 0x2469b0, 0xc2d00 and 0x17a380; control 551 at 2877 B).
// plane_negate_168b40 is now called from 0x1652e0 too (same text, external linkage; 551 here, 0x168b40 and 0x1697c0
// still match).
// Diagnostic grid on main's body, 0-7 unused initialised locals ahead of the two sums x 0-3 redundant float pairs on the
// squared radius (32 builds; the grid that found 0x1652e0's rank phase): 551/545/547/547, 558/565/567/567 at one, two and
// three locals alike, 555/553/555/555, 554/555/557/557, 553/555/557/557 at six and seven. No cell drops: the ranks of
// this body's loads move only between two states with the local count and one step with the pairs, so the leftover
// here is the frame cell and the loop forms of the earlier leads, not a rank phase. Body unchanged.
// Lane AO r3 (fast with 0xc2d00/0x17a380/0x2469b0, all MATCH; control 551 at 2877 B): the projection through
// vector_products.h's vector3f_add_scaled 604 (2906 B); the candidate through it 582 (2892 B); both 597 (2899 B); the
// opposite radius as `-radius` 551 (same code); the cap as `point_count <= 8 ? point_count : 8` 551 (same code); the
// opposite ray scaled by `0.0f - radius` with no local 552 (2879 B); both sums accumulated through vector3f_add 571 (2889
// B); both averages through vector3f_scale 551 (same code). Reading: retail's four count/radius homes pair as count +0x88
// with radius +0x94 (one arm) and radius +0x8c with count +0x90 (the other), nested, where ours keeps both radii below
// both counts. Body unchanged.
// The acceptance counts and clearance homes differ. Retail loads the normal's j coefficient twice before projection.
// Plane/normal address 560/561, normal vector snapshot 764, and single j coefficient shared across the two stages 581.
// Shared projection offset with scalar coefficients/normal vector/normal address/plane address 543/760/611/601;
// normal snapshot and shared scaled addition 760. NOT kept: the 543 form merges the coefficient reads, moves the
// prism cursor from plane.j to plane.k and still squares radius before the nonempty prism branch.
// M3 lane 7 r231 (H2M_FAST with 0x120790/0x2469b0, both MATCH, and 0x16a440; control 551): the four tallies renamed so
// their names sort in retail's address order (face count, edge radius, edge count, face radius) and in the reverse order
// 551 both (same code: this frame is density-sorted, names do not break the ties); the averages written `inverse * sum`
// 551 (same code); as three divisions by `(real)count` 578 (2891 B); that with the tallies declared edge count, edge
// radius, face count, face radius 577; that with the normal-ray arm first (`if (use_normal)`) 536 at 2882 B (an arm swap:
// lead only, held as a patch); that with `radius * radius` at its one use 543 (2886 B). Body unchanged.
// M3 lane 4 r265 (fast screen, control 551 at 2877 B): `result = true` first in both average arms 536 (a statement
// move: lead only; the tail's count and output loads take retail's scratch registers); the clamps and count
// increments ahead of the sum adds in both arms 570 (2887 B); the prism index declared with the tallies 551 (same
// code); `face_sum = edge_sum = *g_468788;` 551 (same code); the final tests as `>= 1` 549 (2879 B); the averages
// as the sum scaled in place by vector3f_scale and then copied out, result last or first, 642 (2940 B, the copy
// stays); the midpoint rows z, y, x 551 (same code); the half rows k, j, i 552; the sum adds z, y, x 551 (same
// code). Retail colours the midpoint's x, y, z into XMM0, XMM1, XMM2 at the sum adds, ours the other way round.
// Body unchanged.
// M3 lane 6 r250 (fast screen with 0x120790 and 0x2469b0, both MATCH; control 551): the nearest-distance local declared
// where the prism loop sets it 551, the shapes buffer declared inside the radius test 551, `closest` declared ahead of
// the nearest reset 551 (all the same code); the plane distance as `dot3f(point, &plane normal) - d` on main's body 565
// (2893 B); the prism loop and its square inside `if (count > 0)` (a redundant guard) 550 (2878 B: the square then
// follows the `jle` as in retail, but the index store stays ahead of it and the frame cells keep their places).
// M3 lane 7 r239 (H2M_FAST with 0x120790 and 0x2469b0, both MATCH; control 551): the plane's i, j and k read once into
// locals used by the distance and the projection, with `offset = 0.0f - distance` for the three projected rows, 553
// (2880 B); that with the distance as one expression 550 (2875 B); the coefficient locals without the offset 552;
// `projected = *point;` then each row's scaled offset added in place 615 (2910 B); both averages as the sum divided by a
// named `real count` 571 (2889 B). Body unchanged.
// M3 lane 1 r180 (fast; control 551; "aligned/masked" = differences left after aligning the two instruction
// streams, plain and with registers and stack offsets masked: control 564/238). LEAD, not kept (every step is a moved
// statement or declaration, an arm swap or a one-use successor named ahead of a call: match-only): the zero-based edge
// loop with `long next_vertex = (vertex + 1) % prism->point_count;` at its top 619 (2904 B, frame 0xb968, aligned
// 489/210); the averages as `face_sum.x / face_count` (no reciprocal local) 578 (509/264); both 623 (471/185); plus the
// nearest reset and `inside` right after the plane distance 622 (464/179); plus the squared radius at the prism loop's
// top 621 (458/171); plus the edge vector computed ahead of the relative vector 560 (2877 B, frame 0xb964 again:
// the extra cross-row spill goes, 383/158); plus the face arm first as `if (use_normal)` 568 (2868 B, 273/75). Left on
// that lead: the low cells (retail: projected lowest, face sum, nearest, edge sum, first point; ours: first point
// lowest), the point cursor and the point word exchanging EBX and EBP in the edge loop, plane.j preloaded in retail's
// projected row, and a few operand sides (`ray.k + point->z` loads the point first here). On the lead: the third
// distance term written point first, nearest declared between the sums, the y row written `(0 - distance) * plane.j`,
// `inside` ahead of the nearest reset 568 each (same code); a diagnostic grid of 0-7 unused locals x 0-3 float paren
// pairs on the distance's first term gives no low cell (best masked 66 at two pairs; one to four locals move the
// frame). Body unchanged.
// M3 lane 13 r172 (fast screen with 0x120790 and 0x2469b0, both MATCH; control 551 at 2877 B, register- and stack-masked
// aligned 238): the prism count read once into a named local for the loop test 571 (2879 B, masked 253); the point count's
// cap as `count = point_count; if (count > 8) count = 8;` 552 (masked 236); the edge loop's counter as a `short` 581
// (2873 B, masked 231); the nearest test written `separation < nearest` 551 (same code); the closest point copied row by
// row 611 (2906 B). Body unchanged.
// M3 lane 5 r263 (reduced-image screens with 0x120790 and 0x2469b0, both MATCH; control 551, aligned 363, masked 142). Frame reading
// (slot packing and the back end's quicksort reproduced): retail's density-1000 cells hold the nearest distance at
// +0x50, the face count, edge radius, edge count and face radius at +0x78..+0x84 and a strength-reduced point cursor at
// +0x88, which the sort gives only for the creation order nearest, face count, cursor, edge count, face radius, edge
// radius; here the counter, the nearest distance and the four tallies reach their four references in that order only
// if the counts gain a reference. Retail's entry stores the tallies edge count, edge radius, face count, face radius.
// Forms: the tallies declared in that order 550 (retail's store order; cells unchanged; a declaration move, under the
// bar); on it: the zero-based edge loop with the successor written in the second call 602 (2885 B, masked 139); the
// available radius through distance3d re-measured 559; the along-edge value through vector3d_from_points3d and dot3f
// 587 (2895 B); `return true`/`return false` with no result local re-measured 630 (2866 B); the zero-based loop with
// the successor named at the loop top (retail divides there, before the first point) 619 (2904 B, masked 125). Body
// unchanged.
// M3 lane 15 r164 (reduced-image screens with 0x120790 and 0x2469b0, both MATCH; control 551). Forms: one average scale declared
// ahead of the sums and assigned in each average arm 552 (2879 B; the averages still copy the inverse and multiply the
// sums from memory, z before y, where retail loads each sum and multiplies by the inverse x, y, z); the plane distance
// as one expression in all six term orders 550 each (2878 B, the same code for every order); the side test's dot
// product with its operands swapped 551, the perpendicular dot swapped 551, the point-count cap written
// `point_count < 8 ? point_count : 8` 551 (same code each). Body unchanged.
// M3 lane 13 r178 (one-object link-time screen of this file with the 0x120790 and 0x2469b0 objects, about 1 s a form;
// it gives this body 540, the reduced-image screen 551, same code; about 10,000 combinations searched, best ones
// confirmed on the reduced image with 0x120790 and 0x2469b0 MATCH). Forms singly, one-object counts (main 540,
// aligned 363, registers and stack offsets masked 142): the direction, half, difference, relative, edge, relative
// and edge through vector3d_from_points3d 574/546/543/551/571/589; the distance through plane_distance_to_point
// 549, as one expression 540 (masked 129); the projection through vector3f_add_scaled 579, with a named three-use
// `0.0f - distance` 549; the candidate through vector3f_add_scaled 571; the side or perpendicular cross through
// cross3f_staged 543 each; the direction normalized by normalize3d 543, normalize_inline 545; `radius * radius` at
// its one use 546; the opposite ray scale written into its call 543; the along value through a named offset and
// dot3f 574; the zero-based loop with the modulo in the second call 598; the averages as divisions 563 and the normal
// arm first 527 (both listed above). Best of accepted forms only
// (existing helpers, the one-use square and opposite written in place, the three-use offset): relative and edge,
// difference, half and direction through vector3d_from_points3d, the distance through plane_distance_to_point, the
// named offset, normalize_inline, the square and opposite in place 524 on the reduced image (2885 B, frame 0xb954,
// first +0x1; masked aligned 241 against main's 238), with the along sum as i, j, k 521: the count falls only in
// combination (each form alone raises it) while the frame and the aligned distance move away from retail, so not
// kept. Structural lead (match-only: moved declarations, the named successor, the arm swap): the tallies in retail's
// store order, the square at the prism loop's top, the nearest reset and `inside` right after the distance, the
// zero-based edge loop with the successor named at its top, first and second declared at prism scope, closest at
// function scope, the edge vector first, the normal arm first, the averages as divisions, `-radius`, and the helper
// forms above (projection through vector3f_add_scaled, the along sum as i, j, k) 184 on the reduced image (2879 B,
// frame 0xb964, first +0x2e; masked aligned 39 against 238), held as a patch; a second lead with the distance as one
// expression and both crosses through cross3f_staged 294 (masked 40). Left on the 184 lead: the first point's home
// (+0x3c against +0x70), the side cross's operand sides and the inside byte's store placement. Body unchanged.
// M3 lane 1 r191 (fast screen with 0x120790 and 0x2469b0, both MATCH; control 551, masked aligned-equal 487 of 629;
// the reduced image builds 0x16a440 differently, as before). The prism loop as a `while` with the index stepped at
// the body's end 551 (same code); the radius square declared at the prism loop's top 548 (2877 B, masked 491: the
// head is then retail's up to the index home, 0x98 against 0xa4, and radius in XMM4 against XMM5; a declaration
// move, under the bar); on it: the tallies declared face count, edge count, face radius, edge radius 548 (same
// code), the index declared ahead of the query call 548 (same code), the plane distance as one expression 548
// (2878 B, masked 504). Body unchanged.
// M3 lane 8 r263 (fast screen with 0x120790 and 0x2469b0, both MATCH; control 551): the tallies declared edge count,
// edge radius, face count, face radius with the radius square at the prism loop's top 547 (declaration moves only); the
// nearest distance declared where it is reset 551; closest at function scope 551; the nearest reset and `inside` right
// after the plane distance 545; that with the tallies and the square 541, with closest at function scope too 541 (moves
// only, so match-only: not kept). Body unchanged.
// M3 lane 11 r196 (fast screen with 0x120790 and 0x2469b0, both MATCH; control 551): the two sums cleared in one chained
// assignment 551 (same code); the direction scaled by `1.0f / magnitude` with no inverse local 552 (2879 B); the prism
// pointer `const` 551 (same code); the shapes buffer declared inside the radius test 551 (same code); the side test
// written `>= 0.0f` with the edge arm first and `inside = false` in the else 550 (2878 B, an arm swap, not kept). Body
// unchanged.
// M3 lane GB r54 (fast screen with 0x120790, 0x2469b0, 0x3ea30 and 0x24590 all MATCH; control 551 at 2877 B, fr=0xb964,
// +0x2e, al=598, mk=235): clean forms on main: `magnitude3d(&half)` 551 (same code); `normalize_inline(&direction)` +
// `magnitude3d(&half)` 554 (2879 B, al=586); cross-TU `subtract_points3f` across all five / + norm+mag / rel+edge /
// dir+half+norm+mag 606/606/599/581 (fr=0xb954 on the first three). Match-pursuit on lane 13 r178's structural lead
// (none kept, held as patches): adding `vector3f_add_scaled` on `candidate` restores fr=0xb964 (`307`, 2879 B, al=330,
// mk=72); changing distance to one expression (`x*i + y*j + k*z - d`), projection to a named `offset = 0.0f - distance`,
// and `bool inside = true;` ahead of `distance` reaches `209` (2884 B, 629/629 insns, al=246, mk=25; zero masked diffs
// in lines 0..168 and 462..629, but `first.z` is read twice so `first` has 13 refs and jumps to +0x3c); computing
// `relative` ahead of `edge` on that form loads `first.z` once into XMM7 (12 refs, density 1000) and puts ALL 27 stack
// homes at retail's exact offsets (`first` +0x70, `projected` +0x3c, `negative` +0x48, `face_sum` +0x54, `nearest` +0x60,
// `edge_sum` +0x64), `497` (2886 B, 630/629 insns, al=210, mk=35: 319 tail insns match except three tiny operand/schedule
// pairs, and one extra `plane.i` load in `perpendicular` shifts the middle). Also tried on that lead: `subtract_points3f`
// (same code as vector3d_from_points3d), plain/named/point_along projection or candidate, sequential distance (`257` at
// 2882 B), `along` as i+k+j, `cross3f_staged` (mk=31/33), `function_30bf0` (655), manual/inline norm, `distance3d`,
// `vector3f_add` ray fallbacks, `opposite` local, prism-scope `nearest`/`closest`/endpoints, and a 1..7 diagnostic
// dead-local sweep (k=2 on the all-slots-exact form drops to `171` at 2882 B, al=188, mk=62, still leaving `xmm1`/`xmm2`,
// `ebx`/`ebp`, and the `side` spill slot). Body unchanged.
// M3 lane 2 r184 (H2M_FAST with 0x120790 and 0x2469b0, both MATCH; control 551 at 2877 B). The two sums initialised face
// first 557; the two clearance radii declared face first 551; the squared radius `real const` 551; the arm test written
// `use_normal != false` 551; the final count tests written `!= 0` 551 (the same code each but the first). Body unchanged.
// M3 lane 12 r223 (fast screen with 0x120790 and 0x2469b0, both MATCH; control 551, aligned 340, masked 132; kept
// candidates confirmed plain). HELD LEAD, costs matched 0x24cf66 (a layout flipper: MATCH -> 2 in the same plain build),
// held as a patch: the existing shared helpers in place of their hand-written bodies, i.e. relative, edge, difference,
// half and direction through vector3d_from_points3d, the direction's normalization through normalize_inline (the same
// code alone: retail sums i, k, j and tests 0.0001 then 0.01), the distance through plane_distance_to_point, the
// projection through vector3f_add_scaled, and `radius * radius` and `0.0f - radius` written at their one use: 525 plain
// (2884 B, frame 0xb954, first +0x1, aligned 372, masked 131), every function in the file and both callers still
// matching. The count falls only with the whole set: the five vector3d_from_points3d sites 606 (2890 B), with
// normalize_inline 606 (same code), with plane_distance_to_point 608; the projection's `0.0f - distance` named once in
// place of vector3f_add_scaled 524 plain, that without the square in place 574, without the named offset 586, without
// the distance helper 590, without normalize_inline 594, without the opposite in place 525; the square and opposite in
// place alone 554; the distance helper, the named offset, the square and the opposite 562 (aligned 316, masked 123,
// frame unchanged). On the 525 form: the candidate through vector3f_add_scaled 580 (with the named offset 600),
// magnitude3d(&half) 525 (same code), the three ray fallbacks through vector3f_add 587. Lane 13 r178's two leads
// rebuilt on this tree: 184 (aligned 128, masked 24) and 294 (aligned 94, masked 23). Body unchanged.
// M3 lane 7 r267 (fast screen with 0x120790, 0x2469b0, 0x16a440, 0xc2d00 and 0x17a380, all MATCH; control 551 at 2877 B,
// register-masked aligned 311). Lane 12 r223's existing-helper set without vector3f_add_scaled (the projection's
// `0.0f - distance` named once) re-measured 525 fast and plain (2886 B, frame 0xb954, first +0x1, masked aligned 321): it
// still costs the matched 0x24cf66 (MATCH -> 2) in the same plain build, held as before. Forms on main: the separation
// as `inside ? 0.0f : nearest_squared_local` after the closest copy 552 (2877 B); the two averages written
// `inverse * sum` 551 (same count and size; retail loads each sum and multiplies by the inverse, ours copies the
// inverse and multiplies by the sum); the use-normal flag assigned `!(magnitude > 0.01f)` 576 (2876 B); the midpoint
// sums written positive first 551 (same count and size). Reading: retail's middle and half rows reuse the 0.5
// constant's register for half.i (stored j, i, k), ours keeps the constant and stores i, j, k. Body unchanged.
// M3 lane 13 r193 (reduced-image screens with 0x120790, 0x2469b0, 0x3ea30 and 0x24590, all MATCH; control 551; 49 new
// builds, all on lane GB r54's held match-only leads, rebuilt 497 (2886 B, aligned 113), 209 (edge first, 2884 B,
// aligned 108) and 171 (the first with two unused locals, 2882 B, aligned 100)). Two-phase grid on the 497 lead
// (diagnostic; 0-7 unused initialised locals x 0-3 redundant parenthesis pairs on the distance's first product): no
// pairs 497, 497, 171, 598, 598, 500, 500, 499; one pair 590, 590, 582, 602, 602, 572, 572, 571; two 590, 590, 570,
// 615, 615, 570, 570, 569; three 584, 584, 576, 604, 604, 571, 571, 570 (no cell under 171). On the 171 form: the first
// vertex walked by a named `point2f const *` cursor stepped in the loop header with 0, 1, 2 unused locals 634 (2918 B)
// / 571 / 576 (the cursor still takes EBX, retail EBP); as a `real const *` stepped by 2 the same code;
// post-incremented in the first reconstruction's argument 578 / 579 / 588 (2867-2869 B); the direction's normalization
// written out (i, k, j root, a named inverse, rows `direction.i * inverse`) 425 (2880 B, aligned 164), with the first
// row `inverse * direction.i` 425 (same code: the side follows rank); the negative ray's scale as a named `real
// opposite = 0.0f - radius` 598 (2885 B), as `0.0f - radius` in the call 171 (same code), with the written-out
// normalization 425; the direction normalized by the out-of-line 0x30bf0 638 (2845 B). Reading (allocator traces and a
// forced-ranking search over 36 single decisions on the 171 form): the search's best is 153 with the edge cursor
// coloured EBP for EBX and 140 with the tie between two of the cross block's values turned (1512 each); no match from
// one decision, at least three are left. The cursor is a strength-reduced pointer born in the second colouring pass,
// where EBX carries no penalty, and naming it in the source does not move it to the first pass. Operand ranks in the
// cross block: the relative vector's values rank above all three of the edge's (0x3da0, 0x3f40, 0x6000 against 0x15e0,
// 0x16a0, 0x1760) where retail's product sides need edge.j and edge.k above the relative vector and edge.i below it; in
// the normalization and the negative ray retail multiplies `scale * direction.i` with the scale first and the other two
// rows direction first, ours direction first in all three (direction.i ranks 504 against the inverse's 498 and the
// negated radius's 501). Body unchanged.
// M3 lane 12 r228 (reduced-image screens with 0x120790, 0x2469b0, 0x16a440, 0xc2d00 and 0x17a380, all MATCH; control 551
// at 2877 B, aligned 564 of 629; body unchanged). New forms on main's body: the clamped point chosen through a
// `point3f const *` set in the three arms and copied once 582 (2856 B, aligned 589); the same choice as one nested
// conditional expression 582 (the same code as the pointer form); the edge loop as a `do`/`while` under an
// `if (count >= 1)` guard 555 (2877 B, aligned 566); the tiny-magnitude test written `fabs(magnitude) >= 0.0001f`
// 570 (2879 B, aligned 566: the comparison's sense moves the normalization block); the edge loop counted down by a
// second `remaining` counter with the vertex index stepped beside it 586 (2892 B, aligned 565: the second counter
// takes a frame home and the index still is not retail's zero-based EAX with the cursor spilled at +0x98). Nothing
// lower, nothing kept.
// M3 lane GD r2 (40 fast trials + 1 full check with 0x120790, 0x2469b0, 0x3ea30, 0x24590, 0x1689b0, 0x1696d0,
// 0x1697c0, all MATCH; control 551 at 2877/2882 B, fr=0xb964, al=567, mk=313). KEPT 551 -> 518 (-33 fast and full
// plain check; 2880/2882 B, fr=0xb954, al=552, mk=348; 0 lost against HEAD, gains 0x24cf66): replacing hand-written
// bodies with existing shared helpers only -- plane_distance_to_point, point_offset_along_vector on both projected
// and candidate, vector3d_from_points3d on relative/edge/difference/direction, normalize_inline, distance3d(&positive,
// &middle), and inline radius * radius and 0.0f - radius (no moved decls, no arm swaps, no new helpers). Other clean
// helper variants: point_offset_along_vector alone on main 597 (fr=0xb964); helper set with half+length_sq3f 580 (with
// main candidate 525, with distance3d + main candidate 528, with main sequential distance + distance3d 519, with i+k+j
// half root 583, with basis_dot_xzy on perpendicular and along_vec 589, with vector3f_add on ray misses 613, + sum
// adds 627). Match-pursuit leads on lane GB r54's all-27-homes-exact structural base (not kept, match-only moves/arm
// swap): replacing perpendicular dot with existing basis_dot_xzy(&perpendicular, &relative) and along with
// vector3d_from_points3d(&first, &candidate, &along_vec) + basis_dot_xzy(&along_vec, &edge) fixes BOTH lane 13 r193's
// cross-block operand order (all 6 multiplies of edge x relative match retail: edge.j, .k > relative.* > edge.i) AND
// the negative ray order (opp * direction.i, direction.j * opp, direction.k * opp) AND edge length_sq3f ((j+i)+k),
// matching 299 of the last 304 instructions byte for byte (leaving only 1 normalize_inline mul and 4 average-division
// muls in the second half): with vector3f_add_scaled projected 572 (exact 2882 B, fr=0xb964, al=203, esi at plane.k);
// with written projected (no offset local) 562 (2879 B, fr=0xb964, esi at plane.j, al=156, mk=67; point-first 562);
// with sequential distance 561 (2875 B, fr=0xb964, al=152; with point_offset_along_vector candidate 561, dot3f along
// 561, vector3f_scale avg 563, distance3d 562, dot3f distance 560, 2-step distance 562, edge-first 558, written along
// i+j+k 559 at mk=57, written along i+k+j + offset projected 596 at mk=58, written candidate 590 at fr=0xb950, dot3f
// perpendicular 622 at fr=0xb968); with offset local on written projected 643-654 (fr=0xb968).
// M3 lane 7 r271 (reduced-image screens with 0x120790, 0x2469b0, 0x16a440 and 0x17a380, all MATCH; control 518 at
// 2880 B, aligned 521; body unchanged). The structural lead rebuilt on this tree from the description above (tallies
// in retail's store order, the square at the prism loop's top, `inside` ahead of the one-expression distance and the
// nearest reset after it, a named offset with written projected rows, first and second at prism scope, closest at
// function scope, the zero-based edge loop with the successor named at its top, the edge vector first, the candidate
// through vector3f_add_scaled, along i, j, k, the normal arm first, the averages as divisions, `-radius`): 211 at
// retail's 2882 B and 629 rows (aligned 199), held as a patch. Reading from the frame packer's counts on it: the low
// cells are sorted by references x 1000 / size, and retail's order (projected, negative, face sum, nearest, edge sum,
// first, clamped) is the one the sort leaves when the first vertex has 12 references; ours has 13, the extra one a
// second memory read of first.z in the cross block (retail loads it once into XMM7 after copying projected.y out), so
// the low-cell order follows from that block's register allocation and no declaration move reaches it. On the 211
// lead: the relative vector ahead of the edge vector 496 (2884 B, aligned 159; every low cell retail's, first vertex
// at +0x70); the two declarations alone swapped 211 (same code); the perpendicular dot through basis_dot_xzy 231;
// that with along through vector3d_from_points3d and basis_dot_xzy 537 (2912 B); along written i, k, j 501. Diagnostic
// grid on the relative-first form (0-7 unused initialised locals x 0-3 parenthesis pairs on the distance's first
// product): best 171 at four locals and no pairs (2880 B, aligned 124; lane 13 r193's state), the other cells 492-614;
// both xzy forms on it with 0-7 unused locals 642, 642, 642, 600, 600, 492, 641, 642. Left on the 171 cell: the
// distance sum and the float zero exchange XMM1 and XMM2 from the prism loop's top on, the vertex cursor and the point
// word exchange EBX and EBP, the cross block's product sides (retail needs edge.j and edge.k above the relative vector
// and edge.i below it, and edge.k above the plane's i load with edge.j below it), and the half vector's squares summed
// x, z, y.
// M3 lane 13 r196 (fast with 0x120790, 0x2469b0, 0x16a440 and 0x17a380, all MATCH; control 518 at 2880 B, frame
// 0xb954; body unchanged): separation started at the nearest value and zeroed in the inside arm 522 (2882 B);
// use_normal initialised from the distance and inside test and set from the normalised length 558; the point-count
// clamp as an if 587; one ray-hit record for all three casts 563 (2887 B, fr 0xb930); one ray vector for both arms
// 597 (2866 B). Retail's averages load each sum component and multiply by the inverse in XMM0 (ours copies the inverse
// and multiplies by the sum in memory).
// M3 lane 8 r278 (fast with 0x120790, 0x2469b0, 0x16a440 and 0x17a380, all MATCH; control 518, aligned 521). Retail's
// averages load each sum component and multiply it by the inverse (the sum ranks first), ours copies the inverse. Forms:
// the averages as `sum.x * (1.0f / count)` per row 609 (2897 B, frame 0xb960, aligned 482); that with the shapes buffer
// declared inside the radius test 609; the shapes buffer there alone 518 (same code); the inverse from an explicit
// `(real)` count 518 (same code); the half distance measured from the negative end 522 (2885 B). Body unchanged.
// M3 lane 2 r196 (fast with 0x120790, 0x2469b0, 0x16a440 and 0x17a380, all MATCH; control 518). Lane 7 r271's
// structural lead (held as a patch) re-measured 211 at 2882 B (+0x3e) and its four-dead-locals cell 171. On the 211
// form the plane distance takes XMM2 and the float zero XMM1 (retail the reverse); a forced-ranking search over both
// priorities (down, up, top, bottom) leaves 211 or 223, so that exchange is not a ranking. The lead with main's
// existing helpers in place of its written-out rows: the distance through plane_distance_to_point 522 (2891 B); the
// projection through point_offset_along_vector 573 (2871 B); both 568 (2865 B); both with the relative vector ahead of
// the edge vector 409 (2885 B); that with the candidate through point_offset_along_vector too 409; both helpers and
// that candidate without the reorder 568. Body unchanged.
// M3 lane GD r11 (30 compiled fast trials across 3 batches with 0x120790, 0x2469b0, 0x16a440, 0x17a380, 0x1689b0,
// 0x1696d0 and 0x1697c0 all MATCH; control 518 at 2880/2882 B, fr=0xb954, al=439, mk=219; body unchanged): plain
// average divisions `sum / count` match retail's `movss sum; mulss inv` order at both exits (609, fr=0xb960, al=378,
// mk=178; + `magnitude3d` half 622, + `basis_dot_xzy` perp 608 / both 587, + `-radius` 609, + `vector3f_add` ray
// misses 637, + `separation` set in both arms 609 at al=367/mk=174, + `vector3f_add_scaled` candidate/projected 609/609,
// + zero-based edge loop 590 at fr=0xb964/+0x2e, + `if (use_normal)` arm first 596 at al=287/mk=84). Combining plain
// divisions + zero-based loop + `if (use_normal)` while keeping main's shared helpers (`plane_distance_to_point`,
// `point_offset_along_vector`, `cross3f`, `dot3f`) hits fr=0xb964 (+0x2e, 583, al=320, mk=82; without divisions 616;
// + `separation` in both arms 585, mk=78); adding `long next = (vertex + 1) % prism->point_count` cuts aligned diffs
// to 160 (mk=62, score 602, fr=0xb958; + `edge` before `relative` 547, al=157; + `cross3f_staged` perp 603; +
// `basis_dot_xzy` 641); plus `(i*i + k*k) + j*j` half-distance restores fr=0xb964 (+0x2e) and reaches **al=146, mk=57**
// (591, 2897 B, held as a patch; with retail tally order and prism-scope vertices 589, al=148, mk=59). Written-out
// distance/projection on that base regress (`599..632`, al=201..478; with `edge` first 554, al=188).
// M3 lane 12 r234 (fast with 0x120790, 0x2469b0, 0x16a440, 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0, all MATCH;
// control 518 at 2880/2882 B, frame 0xb954). Retail stores the tallies count, radius, count, radius (homes +0x8c,
// +0x88, +0x84, +0x90, prism index +0xa4); ours count, count, radius, radius (+0x90, +0x94, +0x88, +0x8c, index +0x98).
// Forms on main: the tallies declared edge count, edge radius, face count, face radius 517 (2880 B; retail's store
// order with our homes, a one-point move, not kept); face count, face radius, edge count, edge radius 518; the nearest
// reset between the plane distance and the projection 518 (its constant load moves ahead of the projection as in
// retail, but into XMM1 and stored at once); the point-count clamp written `point_count <= 8 ? point_count : 8` 518
// (same code; retail loads 8 first and copies the count under `jg`); the edge loop zero-based with `(vertex + 1) %
// point_count` 630 (2900 B), with that clamp too 630. Body unchanged.
// M3 lane GC r14 (42 fast trials across 4 batches with 0x120790, 0x2469b0, 0x16a440, 0x1689b0, 0x1696d0 and 0x1697c0
// all MATCH; control 518 at 2880/2882 B, fr=0xb954, +0x1; body unchanged): clean on main: ikj half magnitude 583
// (2872 B, fr=0xb960, mk=169), + normalize3d 594, dot3f along 652 (fr=0xb964), cross3f_staged 518. Match-only helper
// leads (held as a patch): plain `static inline` prism helper stays out of line (1565-1604 B, 1905-1945); `__forceinline`
// prism helper alone 621 (2861 B, fr=0xb958, mk=54; edge-first 575, xzy 601/621, bool return 601, + ray/mid helpers
// 640/643, shared helpers 579 at fr=0xb964); pairing `__forceinline` prism and segment closest-point helpers on the
// relative-first structural base restores exact fr=0xb964 (+0x2e), exact all 27 stack homes AND retail's xmm1/xmm2 split
// with zero dead locals at 475 (2867 B, al=190, mk=56; matches lines 0..102 and most of 281..569 byte for byte; sequential
// half_sq or param reorder 476 at al=184, prism ptr 475, ret_sep 566, only_clamp 610, recompute_edge 693, xzy 562/580,
// norm3d 607, inv avg 564/579), and edge-first on that two-helper base reaches 269 (2866 B, fr=0xb964, +0x2e, al=215,
// mk=45; with (i+k)+j half 299). Left on the two-helper lead: ebx/ebp vertex cursor, perpendicular cross operand sides,
// normalize_inline first multiply and average multiply sides.
// M3 lane GA r80 (20 compiled untried fast trials across 3 batches + plain confirmation with all 23 peers MATCH;
// control 518 at 2880/2882 B, +0x1, fr=0xb954, al=439, mk=219): KEPT if (use_normal) arm first matching retail's
// raycast CFG (0x16af7c..0x16b199), confirmed plain 518 -> 418 (-100, 2871/2882 B, fr=0xb954, al=241, mk=82, all 23
// peers MATCH). Other untried trials: on 418 base: retail tally order + separation in both arms 417 (al=239, mk=78),
// -radius + vector3f_add_scaled candidate 418 (same code), separation init nearest_squared_local 422 (2872 B),
// basis_dot_xzy half 572, basis_dot_xzy perp/along 596, edge before relative 617, vector3f_add ray misses 635 (fr=0xb960),
// zero-based without next 595 (fr=0xb958), zero-based with next 569 (2882/2882 B, fr=0xb964, +0x96, al=149, mk=58),
// + edge before relative 539 (2875 B, fr=0xb964, +0x2e, al=146, mk=59), + early nearest + vector3f_add_scaled 539 (al=145),
// + retail tally/prism-scope first/second/func-scope closest/-radius 537 (al=144, mk=56; + v3as projected 537),
// + plain sum/count divisions 540/541 (2866 B, fr=0xb958, al=111, mk=37). Two-helper match-pursuit variants (match-only):
// segment helper taking candidate/first/second/edge with sum/count 332 (fr=0xb964, al=130, mk=58), taking perp too 346,
// + basis_dot_xzy 331, relative-first 622 (fr=0xb968).
// w5a r1327 (fast with 0x120790 and 0x2469b0, both MATCH; control 418 at 2871 B, the 23 peers MATCH in the baseline
// run; body unchanged). The tallies declared edge count, edge radius, face count, face radius 417 (2871 B; the same -1
// as lane 12 r234's 517, so left alone); of the 24 declaration orders only that one and (face count, edge radius, edge
// count, face radius) and (face count, edge radius, face radius, edge count) reach 417, the rest 418 (the last four,
// radius first, not run). `separation` set in both arms 418 (same code); nearest reset right after the plane distance
// 418, with the tally order 417; `result = true` first in both average arms 420, with the tally order 419; the averages
// as `sum / count` 596 (2879 B); `inverse * sum` 417 (same code as the tally order); the point-count clamp as `count =
// 8; if (point_count <= 8) count = point_count` 561, as `count = point_count; if (count > 8) count = 8` 585. The 11
// missing bytes follow the frame (0xb954 here, retail 0xb964); no plain form tried restores it.
// M3 lane 13 r206 (H2M_FAST on the function alone; control 418 at 2871 B; body unchanged). Leads rebuilt (match-only):
// the two `__forceinline` helpers (prism closest point, segment clamp) relative-first 475 (2867 B, fr=0xb964, every
// stack home as retail), edge-first 269 (2866 B); lane 7 r271's helper-free form edge-first 211 (2882 B), relative-first
// 496. On the 475 lead: 0-7 dead locals x 0-3 parenthesis pairs, the plain cell is best (others 476-638); first/second
// declared per iteration 475 (same code); successor index written in the second call 567; an explicit vertex pointer
// stepped with the counter 539; successor index between the two reconstructions 580; the second reconstruction from
// `(real const *)&prism->plane` 475 and the inside test as dot3f 475 (same code each); cross3f_staged 476; amount
// through basis_dot_xzy 573; available through distance3d 566; the side test inside the segment helper 632 (2933 B);
// a named pointer to the 2-D points 600 (2858 B); the count clamp as `count = point_count; if (count > 8) count = 8`
// 579. On main: zero-based loop with a successor index 569 (2882 B, fr=0xb964, +0x96); `closest` at function scope
// 418; inside first with the nearest reset after the plane distance 418. Reading (a forced-ranking search on the 475
// lead): the perpendicular's candidate one priority point lower gives 207; the vertex cursor in EBP gives 458; the
// cursor is coloured in a later pass than its rival, after EBX's benefit has gone, so the cursor's own count does not
// reach it. Next: a plain form that lowers the perpendicular's count by one reference.
// M3 lane 3 r362 (fast screen with 0x120790 and 0x2469b0, MATCH each run; control 418 at 2871 B). Retail's edge loop
// counts from zero and stores the successor `i + 1` for the modulo and the next pass (`inc eax; mov [esp+0xd0], eax;
// cdq; idiv`). On main's normal-arm-first form: the zero-based loop with the successor named at its top 592 (2887 B,
// first difference +0x2e); with `(vertex + 1) % count` written in the call 616 (2891 B); the named successor with the
// averages as divisions 618 (2892 B); with the tallies declared face count, edge radius, edge count, face radius 592
// (same code); with the edge vector ahead of the relative vector 596 (2888 B). Body unchanged.
// M3 lane GC r19 (18 compiled untried fast trials across 2 batches with 0x120790, 0x2469b0, 0x16a440, 0x17a380,
// 0x1689b0, 0x1696d0 and 0x1697c0 all MATCH; control 418 at 2871/2882 B, +0x1, fr=0xb954, al=320, mk=89; body
// unchanged): clean on 418: vector3f_add_scaled for projected and candidate 418 (same code), block-scoped hit and
// face_hit 418 (same code), separation ternary with closest = projected in if 418 (mk=86), normalize3d 578 (2882 B,
// al=311), fabs(distance) >= 0.01f || !inside 557, available via vector3d_from_points3d + sqrt(basis_dot_xzy) 572
// (mk=86), vector3f_scale averages 593 (2867 B, fr=0xb960, 629/629 insns, al=293, mk=74), along via
// vector3d_from_points3d + basis_dot_xzy or dot3f 645 (2940 B, fr=0xb964, +0x2e), cross3f_staged perpendicular 416
// (2871 B, mk=87, -2 under keep bar), swapped cross3f(&prism->plane.n, &edge, &perpendicular) 419 (opposite cross sign).
// On the two-helper 475 lead (match-only): direct perpendicular dot/add fields 579 (2896 B, fr=0xb968, 629/629, al=276,
// mk=64), scalar pi/pj/pk with retail cross operand order 625 (fr=0xb960; on 269 edge-first lead 601), in-place
// vector3f_scale + vector3f_add 630, candidate copy + += 651, swapped cross3f(plane_normal, edge, &perpendicular) 252
// (2864 B, fr=0xb964, +0x2e, al=134, mk=41, hits lane 13 r206's perpendicular-lower coloring with opposite cross sign;
// adding vector3f_scale averages + distance3d perturbs coloring to 563 at al=156, mk=51).
// M3 lane GA r87 (43 compiled untried fast trials across 4 batches + plain confirmation over all 21 file @retail
// functions, 0x24590, 0x120790, 0x2469b0, 0x17a380 and all layout flippers, all matched peers/flippers MATCH; control
// 418 at 2871/2882 B, fr=0xb954, +0x1): KEPT minimal 3-change improvement 418 -> 358 (-60 plain-confirmed, 2898/2882 B,
// fr=0xb95c, exact 629/629 insns, al=105, mk=34): zero-based edge loop with `long next = (vertex + 1) % prism->point_count`,
// `vector3f half; vector3d_from_points3d(&positive, &middle, &half); real available = magnitude3d(&half);` (matches all 20
// half-distance insns verbatim and restores `plane_distance_to_point` `xmm1`/`xmm0` order with zero extra loop-entry
// `jmp`/`movss xmm3`), and plain `sum / count` average divisions (matches all 44 exit insns verbatim). Other untried
// trials on the relative-first zero-based `next` base: early `nearest_squared_local` 569 (`2882 B, fr=0xb964, +0x96`),
// + retail tally order 567 (`2882 B, +0x103`, + `vector3f_add_scaled` projected/candidate 567), + `sum / count` 602
// (`fr=0xb958, al=113, mk=37`), + `vector3f_scale` exits 598, + `(i*i+k*k)+j*j` half 585 (`+ sum / count` 587 at
// `fr=0xb964, al=114, mk=36`; `half.j*half.j + (half.i*half.i + half.k*half.k)` 587; + `separation` in both arms 587 at
// `al=111, mk=33`; `basis_dot_xzy` half 598 at `al=108, mk=35`; `edge` before `relative` 516 at `2883 B, fr=0xb964,
// al=102`, + prism-scope `nearest` + `sep` in both arms 515 at `al=100, mk=34`; `vector3f_scale` exits 573; `long next =
// vertex + 1` 594/586; `dot3f(&edge,&edge)` + `basis_dot_xzy` perp 583/578; `cross3f_staged` perp 580; `dot3f` plane
// distance fwd/rev 572/572; `r196` `along i,j,k` + prism vertices + `-radius` 600/582/580 at `mk=33`). Ablations on the
// kept `magnitude3d(&half)` base (`358`, `356` with `sep` in both arms + early `nearest`, `al=102, mk=31`, kept minimal
// `358` without statement/decl moves): `along i,j,k` 610 (`al=93, mk=29`), `edge` first 542 (`fr=0xb958, mk=31`),
// `cross3f_staged` perp 604 (`mk=31`), prism-scope `first`/`second` + `-radius` 356, `vector3f_add_scaled` both 356,
// `basis_dot_xzy` perp 598, `1.0f / count` exits 579, `magnitude3d(&half)` on 1-based HEAD 572 (+ `sum / count` 604).
// M3 lane 16 r245 (reduced-image screen with 0x120790 and 0x2469b0, MATCH each run; control 358 at 2898 B, frame
// 0xb95c): the two hit records declared in their own arms 358; the clamp's edge length through dot3f(&edge, &edge) 358;
// the middle rows written positive first 358; both radius minima as conditional expressions 358; the half vector in a
// block of its own around the available length 358 (each the same code; the frame stays 0xb95c). Body unchanged.
// M3 lane 13 r209 (reduced-image screen with 0x120790 and 0x2469b0, MATCH each run; control 358). Frame reading on this
// body: ten cells tie at density 1000 and come out face sum +0x54, edge radius +0x6c, face count +0x70, face radius
// +0x74, edge sum +0x78, where retail's exits read face sum +0x44, edge sum +0x54, edge radius +0x7c, face radius +0x84
// (the homes past 0x80 take four-byte displacements: the 16 extra bytes). Forms: the edge sum declared ahead of the
// face sum 358 (same code), the two sums initialised face first 355, the tallies declared face first 358, the radii
// declared ahead of the counts 358, the nearest distance declared ahead of the sums 358. Body unchanged.
// M3 lane GC r27 (36 compiled untried fast trials across 5 batches with 0x120790, 0x2469b0, 0x16a440, 0x17a380,
// 0x1689b0, 0x1696d0 and 0x1697c0 all MATCH; control 358 at 2898/2882 B, +0x1, fr=0xb95c, ins=629/629, al=332, mk=254;
// body unchanged). Root cause of the 8-byte frame delta (`0xb95c` vs `0xb964`): replacing `dot3f(&prism->plane.n, &side)`
// with inline `prism->plane.n.i * side.i + prism->plane.n.j * side.j + prism->plane.n.k * side.k` drops `358 -> 199`
// (2878/2882 B, +0x2e, exact `fr=0xb964`, `ins=629/629`, `al=175, mk=67`; reversed operands 199), spilling `side.i` at
// `+0x124`, snapping every stack home (`hit` `+0xf4`, `edge.k` `+0x138`, `face_hit` `+0x13c`, `shapes` `+0x168`), and
// matching `side` cross+dot (`k,j,i` sum) and all 261 insns after `function_2469b0` verbatim (NOT kept: writing out an
// existing helper's body is match-only; held as a lead). On that 199 lead: `nearest_squared_local = FLT_MAX` before
// `projected` 196 (`al=163, mk=60`; before `distance` 196); + `inside = true` before `projected`, `edge_radius` before
// `face_count` and `separation` in both arms 187 (`2878 B, 629/629, al=157, mk=54`; + `edge` before `relative` 186 at
// `mk=57`; + `cross3f_staged` for `side` or `perpendicular` 485 at `2884 B, 631/629, al=100, mk=43`, matching `O[0:62]`,
// `O[98:211]`, `O[271:364]` and `O[370:629]`; `vector3f_add_scaled` on `projected`/`candidate` 196 each; `basis_dot_xzy`
// perp 512/514; inlining both dots 606/607 at `fr=0xb958`; inlining `plane_distance_to_point` 517; inlining `perpendicular`
// 600 at `fr=0xb968`; `normal` ptr 563; `edge` first + `cross3f_staged` perp 500 at `2882 B`). Forced `k,j,i` side dot
// spellings (`k+j+i`, `i+(k+j)`, `i+(j+k)`, `+=` `k,j,i`, `kj` local) all hit `fr=0xb964` at `513..543` (`mk=66..99`;
// `+=` `k,j,i` + `nearest` + `basis_dot_xzy` 252 at `2876 B, mk=64`). Helper-preserving forms on HEAD 358: `__forceinline`
// `dot3f` diagnostic 358, `cross3f` returning `vector3f *` chained into `dot3f` 358, swapped `dot3f` args (side / both)
// 358/358, `nearest` before `projected` alone 358, `normal` ptr 602 (`fr=0xb958`), clean orders bundle 356 (-2, under bar).
// Body unchanged.
// M3 lane GC r29 (22 compiled untried fast trials across 2 batches with 0x120790, 0x2469b0, 0x16a440, 0x17a380,
// 0x1689b0, 0x1696d0 and 0x1697c0 all MATCH; control 358 at 2898/2882 B, +0x1, fr=0xb95c, ins=629/629, al=162, mk=149;
// body unchanged). Existing shared helpers on HEAD 358: `vector3f_add` on all 3 ray miss fallbacks (either operand
// order) 357 (`2908 B, +0x2e, fr=0xb964, ins=637/629, al=127, mk=86`: snaps exact `0xb964` frame and `side.i` `+0x124`
// spill while keeping `dot3f(&prism->plane.n, &side)`, but `(vector3f *)&positive/&negative` cast adds 8 spill insns;
// positive-only 534 at `fr=0xb964, 639/629`); `basis_dot_xzy(&prism->plane.n, &side)` 585 (`fr=0xb964, 633/629`);
// `cross3f_staged` on `side` / both 604/604 (`fr=0xb958, 627/629`; + `basis_dot_xzy` side 586 at `fr=0xb964`);
// `dot3f >= 0.0f` arm flip 629; `0.0f > dot3f` 358; `normalize3d` 626; `dot3f - plane.d` distance 361; `vector3f_add`
// on sums 358 (same code); `middle` via `vector3f_add` + `vector3f_scale` 379 (+ sums 516 at `fr=0xb964, 624/629`);
// `real_point3d_set` on ray misses / `middle` / misses+sums 632/605/618 (`fr=0xb958`); `along` via
// `vector3d_from_points3d` + `dot3f` / `basis_dot_xzy` 625/623 (`fr=0xb968`). Diagnostics: `dot3f` taking `const &`
// 358 (`fr=0xb95c`), pass-by-value 833 (`fr=0xb980`); 199 inline-dot lead + `basis_dot_xzy` perp 512. Body unchanged.
// M3 lane GA r96 (64 compiled untried fast trials across 5 batches with all 7 peers 0x120790, 0x2469b0, 0x16a440,
// 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0 MATCH throughout; control 358 at 2898/2882 B, +0x1, fr=0xb95c): HELD
// `vector3f_add` on the 3 ray-miss fallbacks + positive-first `middle = (positive + negative) * 0.5f` -> 143 (-215,
// 2876/2882 B, +0x2e, exact `fr=0xb964`, exact 629/629 insns, `side.i` spill at `[esp+0x124]`, `edge.k` spill at
// `[esp+0x138]`, all 261 trailing insns byte-exact including `negative` in `xmm0..xmm2`, `jmp` tail-merge and both
// exits). Other untried trials: `point_offset_along_vector` / `point_along_vector_1696d0` recomputing `n*radius` 569
// (`fr=0xb974`); with `(&ray, 1.0f)` 343 (`fr=0xb964, 635/629`, + positive-first `middle` 222 at `2864 B, 627/629`,
// + interleaved tallies/early `nearest`/`inside`/`separation` 200, + `cross3f_staged` both 198, + explicit `1.0f/count`
// exits 599; positive-only 534, negative-only 358); typed `point_add_vector_16a8e0` helper (match-only) 357 (+
// positive-first `middle` 143, + orders 121); on HEAD 358: interleaved tallies / scoped `hit`/`face_hit` 358, named
// `side_dot` 601, `basis_dot_xzy` diff / perp / both 596 / 598 / 599, single `ray` local 601; on `vector3f_add` +
// positive-first `middle` 143: adding retail tally/init/separation order 121 (2876 B, 629/629; not kept: statement/decl
// moves; + `inside` before `distance` 134, + `dot3f` swapped args / `edge` decl before `relative` 121, + `cross3f_staged`
// side/perp/both 198, + `vector3f_add` sums 200, + `basis_dot_xzy` perp 573/574 at `630/629`, snaps `[esp+0xec]`
// `relative.j` spill and `dot3f(plane.n, side)` schedule with 1 extra `movaps`, + `edge` before `relative` 536);
// `middle` via `vector3f_add` + `vector3f_scale` 464 (447 with orders, 460 with `point_offset_along_vector` 1.0f).
// HELD by machine 3: vector3f_add on the fallbacks is a real form, but the positive-first middle is a two-term sum
// reorder (match-only), so the 143 bundle waits for a byte match; next: measure vector3f_add alone. Body unchanged.
// M3 lane GA r97 (fast with 0x120790/0x2469b0/0x16a440/0x17a380/0x1689b0/0x1696d0/0x1697c0 MATCH; control 358 at
// 2898/2882 B, +0x1): `vector3f_add` on the 3 fallbacks alone (no middle reorder) scores 357 (2908/2882 B, +0x2e,
// -1 under keep bar and longer; same 357 with `&ray` first). Body unchanged.
// M3 lane GD r38 (30 compiled untried fast trials across 4 batches with 0x120790, 0x2469b0, 0x16a440, 0x17a380,
// 0x1689b0, 0x1696d0 and 0x1697c0 all MATCH; control 358 at 2898/2882 B, fr=0xb95c, +0x1; body unchanged): calling
// existing `vector3f_scale(v, 1.f / m, v)` inside `normalize_inline`'s `(i*i+k*k)+j*j` body reproduces retail's exact
// `movaps xmm1, xmm0; mulss xmm1, [esp+0x18]` direction normalization (`0x16af32..0x16af7a`) and drops HEAD 358 -> 346
// (-12, 2897/2882 B, fr=0xb95c, 629/629, `relative.j` at `[esp+0xec]`; NOT kept here because a one-caller copy is
// match-only and changing shared `normalize_inline` affects 10 other callers; `inv * v->k` and inline `(1.f / m)` stay
// 358); on GA r96's held `vector3f_add` + positive-first `middle` + retail tally/init/sep `121` lead, it drops `121 ->
// 114` (`2875/2882 B, fr=0xb964, +0x2e, 629/629, al=91, mk=26`, matching all 319 trailing instructions 317..635 byte for
// byte). Other trials on the `121` / `114` leads: `inside` after `projected` 124; `nearest`+`inside` before `distance`
// 127; `basis_dot_xzy` perp 573 (`630/629, [esp+0xec]`; swapped args on `114` 574); `cross_170` (`a*b-a*b`) perp/both
// 114/114 (same code); swapped `cross3f(&prism->plane.n, &edge)` on `114` 503 (`cross_170` 503; + `ikj` dot 622); inline
// `ikj` perp dot on `114` 624 (`fr=0xb95c, [esp+0xec]`), via inline helper `dot_ikj` / `dot_kji+dot_ikj` 114/114 (+
// `edge` before `relative` 506); swapped `side` cross `> 0.0f` 117 (`mk=24`); `cross3f_staged` perp/side/both 191 each;
// `b*a` perp inline 619 (+ `basis_dot_xzy` 390, + `ikj` 596, both `b*a` 607); `inv * v->i; v->j * inv; v->k * inv` 121;
// `vptr` local 476; inline side dot + `cross3f_staged` on `114` 495; `prism`+`segment` / `segment`-only `__forceinline`
// helpers on `121` 556/614; inline `magnitude3d` + `vector3f_scale` without `normalize_inline` wrapper 612 (HEAD 613; +
// `ikj`/swapped crosses/`normal` copy 545..711).
// M3 lane 15 r208 (reduced-image screens with 0x120790, 0x2469b0, 0x16a440, 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0,
// MATCH each run; control 358, frame 0xb95c). The edge count as `long count = prism->point_count; if (count > 8) count
// = 8;` 619 (2901 B, frame 0xb958); the sums initialised `face_sum = edge_sum = *g_468788;` 626 (2911 B); the closest
// the closest point declared ahead of `inside` 358 (same code); the nearest distance declared at its initialiser in the
// prism loop 358 (same code); the shapes declared after the result 358 (same code). Body unchanged.
// M3 lane GA r104 (24 compiled untried fast trials across 2 batches with 0x120790, 0x2469b0, 0x16a440, 0x17a380,
// 0x1689b0, 0x1696d0 and 0x1697c0 all MATCH throughout; control 358 at 2898/2882 B, +0x1, fr=0xb95c, ins=629/629;
// body unchanged): on HEAD 358: `if (...) { inside = false; continue; }` without `else` 358, `vertex_point` ptr local
// 358, swapped `dot3f(&relative, &perpendicular)` 358, file's `point_along_vector_1696d0` on projected/candidate 358,
// prism-scope `first`/`second`/`relative`/`edge` 358 (all five same code); `vector3f_add` on the 3 fallbacks +
// `0.5f * (negative + positive)` 357 (`2908 B, fr=0xb964, 637/629`). On GD r38's held `114` match-pursuit lead (exact
// `fr=0xb964`, `629/629`, matching all 319 trailing insns 317..635 verbatim): moving `bool inside = true;` ahead of
// `real distance = ...` (keeping `nearest_squared_local` after `distance`) drops `114 -> 112` (`2875/2882 B, +0x2e,
// al=90, mk=41`), snapping the remaining prism-prologue store order so all 101 opening insns 0..100 AND all 319
// trailing insns 317..635 match retail verbatim (NOT kept: rests on held match-only `middle` reorder, statement/decl
// moves, and local `normalize` copy; remaining vertex-loop diffs are the `ebx`/`ebp` cursor swap and `relative.i`
// `[esp+0xe8]` vs retail `relative.j` `[esp+0xec]` spill cascading through `perpendicular`/`candidate`/`along`/
// `length_sq3f(&edge)`). Other trials on `114`: `continue` without `else`, swapped `dot3f(&relative, &perpendicular)`,
// `point_along_vector_1696d0`, `inside` before `nearest_squared_local`, unary `-`, `vector3f_add_scaled` both, and
// prism-scope `first`/`second`/`relative`/`edge` all tie 114 (same code); `vertex_point` ptr 476 (`631/629`); `along`
// `i,j,k` 474 (`630/629`); `along` via `vector3d_from_points3d(&first, &candidate, &delta)` + `dot3f(&edge, &delta)` /
// `dot3f(&delta, &edge)` / `basis_dot_xzy(&delta, &edge)` 620/620/619 (`fr=0xb958`); `edge` computed before `relative`
// 506; shared `normalize3d(&direction)` 576 (`632/629`); `count` before `projected` 143; inline retail-mul `side` diag
// 123 (still spills `relative.i` at `[esp+0xe8]`). Body unchanged.
// M3 lane GC r42 (19 compiled untried fast trials across 2 batches with 0x120790, 0x2469b0, 0x16a440, 0x17a380,
// 0x1689b0, 0x1696d0 and 0x1697c0 all MATCH throughout; control 358 at 2898/2882 B, +0x1, fr=0xb95c, 629/629 insns;
// body unchanged): on HEAD `358`: `vector3f_add` on the 3 ray fallbacks + `real_point3d_set(&middle, ...)` or
// `vector3f_add` on `face_sum`/`edge_sum` `343`/`343` (`2896 B, +0x2e, fr=0xb964, al=205, mk=75, 635/629` -- NOT kept:
// regresses both exits from `movss; mulss` to `movaps; mulss` and adds 6 spill insns; all three together `490` at
// `2880 B, 631/629`); `vector3f_add` fallbacks + `real points[8][2]` `357` (`2908 B, fr=0xb964, al=187, mk=56`), +
// `distance3d(&positive, &middle)` `534`, + `vector3f_scale` exits `611`, + `plane3f const *plane` `682` (`fr=0xb968`);
// `real points[8][2]` alone `358` (same code); `function_120790` return pointers `p0`/`p1` `504` (`2884 B, fr=0xb964,
// +0x2e, mk=56`); `vector3d_from_points3d(&first, &candidate, &span)` + `i,k,j` `along` `521` (`fr=0xb964`); `plane3f
// const *plane` alone `628` (`fr=0xb968`); `else`-scoped `vector3f normal = prism->plane.n;` `750` (`fr=0xb968`). On
// the held `119` (`fr=0xb964, 629/629, mk=27`) match-pursuit lead: `real points[8][2]` `119` (same code); `i,j,k`
// staged `cross3f` `196` (`2864 B`); `function_120790` return pointers `356` (`fr=0xb95c`); `span` + `i,k,j` `along`
// `487`; `j,k,i` `relative` `634` (`fr=0xb968`); `else`-scoped `normal` `693`. Body unchanged at 358.
// M3 lane 15 r209 (reduced-image screens with 0x120790, 0x2469b0, 0x16a440, 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0,
// MATCH each run; control 358, frame 0xb95c). The held leads rebuilt on today's tree: GD r38's 114 (2875 B, frame
// 0xb964, aligned 91, masked 26) and GA r104's 112 (aligned 89, masked 24). Symbol count on the 112 lead (diagnostic,
// 1 to 32 unused initialised locals at the top): 388, 388, 476, 477, 475, 477, 477, 164, 607, 606, 473, 474, 473, 473,
// 470 (2882 B), 119 (aligned 86, masked 22), 607, 606, 470, 467 (2882 B, first difference +0x19e), 470, 470, 470, 102
// (2875 B, aligned 75, masked 14), 605, 344, 474, 471 (2882 B, +0x19e), 489, 488, 478, 162. So the frame follows the
// count modulo 8 (9, 10, 17, 18, 25, 26 leave retail's frame; the multiples of 8 keep the lead's shape) and the vertex
// loop's sides follow it modulo 32; 24 is the best cell and still has the points cursor in EBX for EBP and the
// perpendicular's products with the edge copied first. Rank reading of the 112 lead (a traced compile): the six
// products of the perpendicular cross take the edge member first because the plane normal's three loads sit on the
// lowest slot of the load grid (weight 0x0008) under the edge members (0x18c0, 0x1980, 0x1a40); retail's
// `movss xmm, [normal]; mulss xmm, edge` needs those loads on any of the seven other slots, that is one float
// temporary more or fewer ahead of them, which no count of integer locals gives. Forms on the 112 lead: the offset
// along the perpendicular passed without the `amount` local 474 (2883 B); the next vertex index written at its use
// 588 (2887 B); both 588; the point count named and used for the cap and the modulo 620 (2905 B, frame changed);
// that without `amount` 575. On main's body: without `amount` 358 (same code); the next index at its use 590.
// Body unchanged.
// M3 lane GA r114 (15 compiled untried fast trials with 0x120790, 0x2469b0, 0x16a440, 0x17a380, 0x1689b0,
// 0x1696d0 and 0x1697c0 all MATCH, 0 caveats; control 358 at 2898/2882 B, +0x1, fr=0xb95c, ins=629/629; body
// unchanged): on HEAD 358: unary `-distance`, `real neg_distance = 0.0f - distance`, `vector3f_add_scaled` on
// both `projected`/`candidate`, and flipped `separation`/`nearest_squared_local`/`face_radius`/`edge_radius`
// compares all tie 358 (same code); `real radius_squared = radius * radius` before prism loop 603 (`fr=0xb958`),
// + `vector3f_add` fallbacks 661 (`fr=0xb95c`); De Morgan `fabs(distance) >= 0.01f || !inside` 579; `span` +
// `basis_dot_xzy(&edge, &span)` 623 (`fr=0xb968`); explicit `inv = 1.0f / count` exits 545 (`fr=0xb964`). On
// GA r104's held 112 lead (repro 112 at 2875 B, `fr=0xb964`, al=87, mk=41): `neg_distance` ties 112; `real
// side_dot = dot3f(&prism->plane.n, &side)` 622 (`fr=0xb95c`: confirms the float load-grid effect by flipping
// all three perpendicular cross products to retail's `movss xmm, [normal]; mulss xmm, edge`, while shifting
// frame via +1 symbol); `radius_squared` 625 (`fr=0xb95c`), + `side_dot` 610 (`fr=0xb958`); `span` +
// `basis_dot_xzy(&edge, &span)` 620 (`fr=0xb958`). Checked matched `normalize_inline` callers: `0x28f0e0`
// relies on `v->k * inv` in `unknown_0259d0.h`, so shared `normalize_inline` stays unchanged. Body unchanged at 358.
// M3 lane GC r49 (32 compiled untried fast trials across 2 batches with 0x120790, 0x2469b0, 0x16a440, 0x17a380,
// 0x1689b0, 0x1696d0 and 0x1697c0 all MATCH throughout; control 358 at 2898/2882 B, +0x1, fr=0xb95c, ins=629/629;
// body unchanged): pairing `+1` float (`side_dot` or `radius_squared`) with `-1` symbol removal on the held 112
// (`fr=0xb964, al=87, mk=41`, exact repro 112; swapped `face_sum`/`edge_sum` order 120) and 119 leads: `side_dot` +
// no `amount` 579 (`2880 B, fr=0xb964`; on 119 578 at `2882/2882 B`; + swapped `edge`/`relative` 539 at `fr=0xb964`),
// `side_dot` + no outer `separation` 587 (`fr=0xb964`), `side_dot` + no `next` 605 (`fr=0xb964`), and `radius_squared`
// + no `amount` 585 (`2880 B, fr=0xb964`) all preserve `fr=0xb964` and flip 5/6 `perpendicular` products to retail's
// `movss xmm, [normal]; mulss xmm, edge`, while simultaneously flipping `plane_distance_to_point` and keeping
// `relative.i` `[esp+0xe8]`; `side_dot`/`radius_squared` + single `ray` 597/601 (on 119 596; all four 620, `fr=0xb958`),
// + no `difference` 625/628 (on 119 626, `fr=0xb95c`, `relative.j` `[esp+0xec]`), + no `prism` ptr 670 (`fr=0xb968`).
// On exact 112: inline `projected` 565 (`fr=0xb95c, [esp+0xec]`), inline `relative` 636 (`fr=0xb968`), inline `edge`
// 473 (`fr=0xb964`), inline `relative`+`edge` 628 (`fr=0xb968`), inline `side` cross 467 (`fr=0xb964`), inline `side`
// dot 609 (`+ var` 641, `fr=0xb968`; + inline `perp` dot 620, `fr=0xb958`), `neg_distance` + no `amount` 474
// (`fr=0xb964`), `edge_len_sq` + no `amount` 575 (`fr=0xb964`), single shared `hit` 611 (`+ side_dot` 600, `fr=0xb934`,
// confirming retail keeps separate `hit` and `face_hit`). On HEAD 358: `side_dot` + single `ray` / no `amount` 595/608
// (`fr=0xb958`), single shared `hit` 615 (`fr=0xb934`), `vector3f_add` + `radius_squared` + single `ray` 619
// (`fr=0xb958`), `edge_len_sq` 600 (`fr=0xb958`), `prism_count` 575 (`fr=0xb958`). Body unchanged at 358.
// M3 lane GC r51 (16 compiled untried fast trials + 1 repro across 2 batches with 0x120790, 0x2469b0, 0x16a440,
// 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0 all MATCH except the outlined prism helper; control 358 at 2898/2882 B,
// +0x1, fr=0xb95c; body unchanged): on the held `vector3f_add` + positive-first `middle` + retail tally/init + local
// `vector3f_scale`-based normalize base (repro `117` at `2875 B, fr=0xb964, +0x2e, 629/629, al=91, mk=47`): a
// vertex-loop `vector3f const *normal = &prism->plane.n` pointer `520` (`2902 B, fr=0xb964, rel=0xec`: preserves
// `fr=0xb964` and retail's `plane_distance_to_point` order while snapping `relative.j` to `[esp+0xec]` and flipping
// all six `perpendicular` products to `[normal]`-first, adding a reload in `dot3f`; same `520` without `amount`,
// `521` at `mk=119` with swapped `side > 0.0f`, `655` at `fr=0xb968` without inner `separation`; scoped to `side`/
// `perpendicular` only `584` at `fr=0xb964, rel=0xe8`, inside `else` only `606` at `fr=0xb95c`, prism-scope `normal`
// or `plane` after `projected` `646`/`646` at `fr=0xb968`); `point3f const *clamped` without a copy `681` (`2800 B,
// fr=0xb958`, shifts the points cursor from `ebx` to retail's `ebp`); a 3-caller file-local ray-cast-or-endpoint
// helper `335` (`2882/2882 B, fr=0xb964, +0x3e`; on HEAD `455` at `2915 B, fr=0xb964`), a file-local midpoint-distance
// helper `447` (`2871 B, fr=0xb964`), a file-local prism-loop helper `1944` (`1566 B`, outlines), `points` pointer
// before the vertex loop `584` (`fr=0xb958`), inline `candidate` rows `572` (`fr=0xb94c`), and swapped `side > 0.0f`
// `120` (`mk=33`). Body unchanged at 358.
// M3 lane GC r53 (14 compiled untried fast trials with 0x120790, 0x2469b0, 0x16a440, 0x17a380, 0x1689b0, 0x1696d0 and
// 0x1697c0 all MATCH throughout; control 358 at 2898/2882 B, +0x1, fr=0xb95c; body unchanged): on the held
// `vector3f_add` + positive-first `middle` + `face_sum`-first + `inside`-before-`distance` + local `vector3f_scale`-
// based normalize lead (`139`, `2875 B, fr=0xb964, +0x2e, 629/629, al=108, mk=36`): `point2f const *next_pt =
// &prism->points[next]` `496` (`2883 B, fr=0xb964, al=124, mk=46`), `distance3d(&positive, &middle)` `496` (`2883 B,
// fr=0xb964, al=136, mk=52`), direct `bool use_normal = (fabs(distance) < 0.01f && inside)` `588` (`2876 B,
// fr=0xb964`), 3-statement `along` accumulation `589` (`2888 B, fr=0xb964`), `long prism_count = shapes.counts[2]`
// `578` (`2892 B, fr=0xb95c`), `vector3f_scale`+`vector3f_add` for `candidate` `611` (`2873 B, fr=0xb958`) and for
// `projected` `622` (`2908 B, fr=0xb95c`), `real edge_sq = length_sq3f(&edge)` keeping `amount` `617` (`2905 B,
// fr=0xb95c`), and a `__forceinline` prism-face closest helper returning `separation` `654` (`2935 B, fr=0xb968`,
// snaps `relative.j` to `[esp+0xec]`). On HEAD `358`: `inside` before `distance` ties `358` (`2898 B, fr=0xb95c`),
// 3-statement `along` `612` (`fr=0xb958`), direct `use_normal` `613` (`fr=0xb958`), and `vector3f_scale`+`vector3f_add`
// for `projected` `652` (`fr=0xb968`). All keep the points cursor in `ebx`. Body unchanged at 358.
// M3 lane GB r118 (19 compiled untried fast trials + 1 repro across 2 batches with 0x120790, 0x2469b0, 0x16a440,
// 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0 all MATCH except the outlined prism-closest helper; control 358 at
// 2898/2882 B, +0x1, fr=0xb95c; body unchanged): on HEAD `358` (5 trials), `vector3f_add` on fallbacks + `middle`
// with component-wise `*= 0.5f` `493` (`2884 B, fr=0xb964, 631/629`), sibling `0x2469b0`-style `v0`/`v1` `point2f
// const *` locals `581` (`2856 B, fr=0xb960, 627/629`, shifts the points cursor to retail's `ebp` without spilling it
// because `v1` holds `edi`), nested `if (along > 0.0f)` `612` (`fr=0xb958`), early-return exits `646` (`fr=0xb958`),
// swapped `cross3f(&relative, &edge, &side)` `> 0.0f` `598` (`fr=0xb958`). On the held `114` (`fr=0xb964, 629/629,
// al=68, mk=16`, exact repro `114`) match-pursuit lead (14 trials): `dot3f(&side, &prism->plane.n)` ties `114`;
// `prism->point_count < 8 ? prism->point_count : 8` `117`; `v0`/`v1` `point2f const *` locals `567` (`2855 B,
// fr=0xb960, 627/629, cur=ebp`; + inline `next` `567`, + `side_dot` `566` at `fr=0xb960`, + `radius_squared` `563`
// at `fr=0xb960`, + vertex-loop `plane` or `normal` pointer `560`/`560` at `fr=0xb960`); vertex-loop `plane3f const
// *plane = &prism->plane` `522` (`2902 B, fr=0xb964, rel=0xec`, matches `normal` pointer); `vector3f_add` `middle` +
// `*= 0.5f` `475`; nested `if (along > 0.0f)` `593`; early-return exits `646`; non-forceinline `static inline`
// segment-closest helper `918` (`2589 B`, outlines) and prism-closest helper `1945` (`1565 B`, outlines, breaks
// `0x17a380`). Body unchanged at 358.
// M3 lane 13 r217 (fast screen with 0x120790, 0x2469b0, 0x16a440, 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0, MATCH each
// run; control 358 at 2898 B, register-masked aligned rows 70): the prism pointer const 358; the two sums initialised as
// one chained assignment 626 (2911 B); the edge count const 358; the plane distance const 358; the prism formed as
// `shapes.prisms + index` 358 (the 358s the same code). Body unchanged.
// M3 lane 2 r214 (fast screen with 0x120790, 0x2469b0, 0x16a440, 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0, MATCH each
// run; control 358 at 2898 B, aligned exact/offset-masked/register-masked 231/116/43). Existing helpers on HEAD: the
// three ray-miss fallbacks through vector3f_add 357 (2908 B, frame 0xb964 as retail, 105/98/39); that with the middle
// through real_point3d_set 343 (2896 B, 120/113/53), with the two tallies through vector3f_add 343 (the same code;
// tallies alone 358, same code; middle alone 605, 2876 B). The project's own fast check agrees (343). NOT kept: the 343 is
// not on the path to the held 143 (fallbacks + the middle's sums written positive first, re-measured 143 at 2876 B,
// 84/78/26): with the middle or the tallies through the helpers that path gives 222 (2864 B, 101/95/42), and the
// middle alone is 605, so the -15 comes from the pair, not from either form. On the 343 form: the middle's factor
// first (`0.5f * (...)`) 343, the fallbacks with the ray first 343, the tallies with the middle first 343 (the 343s the
// same code); the half vector taken from the middle to the positive end 331 (2887 B); the middle written positive
// first on HEAD alone 358 (same code); with the half reversed on the tallies form 327 (2855 B). Body unchanged.
// M3 lane 14 r217 (fast screen with 0x120790, 0x2469b0, 0x16a440, 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0, MATCH each
// run; control 358 at 2898 B, aligned 336). The three ray-miss fallbacks as a copy of the point with the ray added in
// place 641 (2991 B); the fallbacks' third row written point first like the other two 358 (same code); the separation
// as a conditional expression after the inside test 356 (aligned 333, under the bar); the clamp's amount and the
// projection's distance negated with unary minus 358 each (same code). Body unchanged.
// M3 lane 5 r313 (fast screen with 0x120790, 0x2469b0, 0x16a440, 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0, MATCH each
// run; control 358 at 2898 B, aligned 231, masked 162). Kept: the three ray-miss fallbacks through the existing
// vector3f_add and the middle point through the existing real_point3d_set 343 (2896 B, frame 0xb964 as retail, aligned
// 147, masked 75; plain check 343 with 0x24cf66, 0x1c4590 and 0xc2d00 still MATCH); the fallbacks alone 357 (2908 B).
// On 343: the middle's arguments written positive first 222 (2864 B; a sum's operand order, lead only), the hand-written
// middle written positive first (the earlier 143 lead) 143 (2876 B; lead only); the middle's factor first 343 (same
// code); both tallies through vector3f_add 490 (2880 B); the edge radius declared after the edge count 341 (a
// declaration order under the bar). Allocator reading on 343: the negative point's z range ranks 64 at cost 0 and is
// never coloured, while x and y (112) take XMM1 and XMM2; retail keeps all three in XMM0..2.
// M3 lane 6 r310 (H2M_FAST with 0x120790, 0x2469b0, 0x16a440 and 0x17a380, all MATCH; control 343): the 143 lead (the
// middle rows written positive first) re-measured 143 (2876 B); the middle brace-initialised negative first 357
// (2908 B), positive first 143 (the lead's code); on the lead both reconstruction points as `prism->points + index` 143
// (same code), the second point reconstructed first 585 (2861 B), `inside` set ahead of the nearest reset 143 (same
// code). A forced-ranking search on the lead (16 single decisions) found nothing below 143. Body unchanged.
// M3 lane 16 r258 (fast screen with 0x120790, 0x2469b0, 0x16a440 and 0x17a380, all MATCH; control 343 at 2896 B).
// Retail's edge arm keeps the negative point in XMM0..2 as the sum's destination (`addss xmm0, xmm3`), with the
// negative copy and the negative hit sharing one tail; ours adds into a copy of the positive point and leaves the
// negative z in memory. Forms: `negative` declared ahead of `positive` 343 (same code); the normal arm's `negative =
// *point;` ahead of its ray 409 (2893 B), with the declarations swapped as well 409; the nearest distance seeded from
// the existing FLT_MAX global 343 (same code); the tallies initialised count then radius per kind (edge count, edge
// radius, face count, face radius) 341 (a declaration order under the bar). Body unchanged.
// M3 lane AO r16 (fast screen with 0x16a440, 0x120790, 0x2469b0 and 0x17a380, all MATCH; control 343 at 2896 B). Retail
// stores the FLT_MAX reset right after the plane distance, ahead of the projection: the reset moved there 328, with
// `inside = true` after it 325 (the reset's store then sits at retail's row; only the inside store and the face/edge
// tally stores stay swapped), `inside` ahead of it 325, the reset declared there as a loop local 325, the reset at the
// prism loop's top 343 (NOT kept: order, 18 under but not a match); both averages through a named reciprocal 640 (2921 B,
// frame moves); with the reset form 639; the reset form plus the middle written positive first 204 (2864 B; both are
// order leads, held). Body unchanged.
// M3 lane 15 r217 (H2M_FAST with 0x16a440, 0x120790, 0x2469b0 and 0x17a380, all MATCH each run; control 343 at
// 2896 B). Retail's prologue stores the tallies edge count, edge radius, face count, face radius, and the nearest
// reset right after the plane distance. Forms: the tallies per kind (count then radius) with the reset right after the
// plane distance 326; that with `inside = true` ahead of the projection 323; with `inside = true` at the prism loop's
// top 321 (the prism loop's opening exact); the middle computed in place of the negative end 616 on that form, 617 on
// main (2917 B); the 321 form with the middle's sums written positive first 200 (2864 B; arms, middle, half and
// tallies exact; left: the vertex-loop cursor in EBX against retail's EBP with its cross and candidate XMM colours, and
// the exits' reciprocal products load the reciprocal first where retail loads the sum first); that with both exits
// through vector3f_scale by the reciprocal of the count 579 (2877 B). A forced-ranking search on the 321 form (16
// single decisions of 2837) found none under 321. The 321 and 200 forms are order and operand-order leads (not a
// match), so not kept. Body unchanged.
// M3 lane 13 r224 (H2M_FAST with 0x16a440, 0x120790, 0x2469b0 and 0x17a380, all MATCH each run; control 343 at
// 2896 B). The radius test as an early return ahead of the tallies (the point and radius stored, false returned) 648
// (2899 B, first difference +0x13); both average arms storing the radius ahead of the three components 343 (2896 B,
// first difference unchanged); each component multiplied by an inline reciprocal of the count 611 (2909 B); the
// normal flag assigned from the direction's magnitude compare 617 (2918 B); the negative end set to the point ahead
// of the arm test (the normal arm without its copy) 465 (2903 B). Body unchanged.
// M3 lane 16 r263 (H2M_FAST with 0x16a440, 0x120790, 0x2469b0 and 0x17a380, all MATCH each run; control 343 at 2896 B,
// register-masked aligned 75). Lead rebuilt on today's body: the tallies count then radius per kind, the nearest reset
// right after the plane distance and `inside` at the prism loop's top 321 (2896 B, masked 65); with the middle written by
// hand positive first (no real_point3d_set) 124 (2876 B, masked 31); with the direction normalized through a local copy
// of normalize_inline that scales through vector3f_scale 117 (2875 B, masked 28; everything but the vertex loop and its
// exit reloads byte for byte). On 124: the normalize through normalize3d 576 (2889 B). On 117: a one-use pointer to the
// vertex's point 474 (2883 B, the cursor still in EBX); pointers to both points 567 (2855 B); a normal pointer for the
// side dot and the perpendicular 584 (2894 B); the side dot's arguments swapped 117 (same code); the side dot written
// out 609 (2907 B). Unused initialised locals at the top (diagnostic), 1 to 8: on 343 longs 524, 524, 526, 525, 527,
// 542, 541, 344 (9 to 16: 630, 631, 631, 528, 529, 523, 527, 344); on 124 longs 402, 402, 474, 475, 473, 475, 475,
// 175; on 117 reals 390, 390, 475, 476, 474, 476, 476, 168. A forced-ranking search on 117: the vertex cursor in EBP
// (ours EBX; the coordinate load takes EBP because EBX carries a 2600 neighbour score) gives 97; the rest is the vertex
// loop's XMM colours. Not kept (declaration and statement orders, a sum's operand order, a hand-written middle and a
// one-caller normalize copy, all match-only); held as a patch. Body unchanged.
// M3 lane 1 r238 (H2M_FAST with 0x16a440, 0x120790, 0x2469b0 and 0x17a380, all MATCH each run; control 343 at 2896 B).
// Lane 16 r263's 117 lead rebuilt 117 (2875 B). Allocator reading on it: the vertex cursor is coloured in a second
// pass after the reconstruction candidates, with EBX and EBP both free and unscored, so it takes EBX by register
// order; retail's EBX goes to the coordinate copy (a scratch temporary coloured later). Forms on main: `edge_sum`
// declared ahead of `face_sum` 343 (same code); the middle through the existing vector3f_add of negative and positive
// and then vector3f_scale by 0.5 464 (2872 B); the two sums set by one chained copy (`edge_sum = face_sum = *g`) 612
// (2909 B), the other way round 606 (2909 B); `nearest_squared_local` declared ahead of the sums 343 (same code). Body
// unchanged.
// M3 lane 5 r320 (fast screen with 0x120790, 0x2469b0, 0x16a440 and 0x17a380, all MATCH each run; control 343 at
// 2896 B, aligned 147, masked 75; lane 16 r263's held 117 lead rebuilt 117 at 2875 B, aligned 93, masked 28, all left in
// the vertex loop's cross and dot registers). On main: both averages through vector3f_scale by `1.0f / count` 611
// (2909 B); the radius square named before the prism loop and read by the radius test 663 (2938 B, first +0x1); the
// negative ray as the positive ray scaled in place by -1 603 (2905 B). On the 117 lead: the averages through
// vector3f_scale 580 (2876 B); the radius square named before the loop 625 (2909 B); the negative ray scaled in place
// 573 (2884 B). Body unchanged.
// M3 lane 1 r240 (H2M_FAST with 0x16a440, 0x120790, 0x2469b0 and 0x17a380, all MATCH each run; control 343 at 2896 B).
// Forms on main: the edge rays written inside the normalize test (`use_normal = false;` then both rays there, the
// normal rays under `if (use_normal)` after the block) 383 (2884 B); the tally arms as `if (!use_normal)` edge first
// 343; the nearest test written `separation < nearest_squared_local` 343 (both the same code); the clamped end chosen
// as a pointer to first, second or candidate 645 (2833 B, first +0x1); the available span as distance3d of the
// positive end and the middle 520 (2904 B). A forced-ranking search on main (12 single decisions) found nothing
// under 343. Body unchanged.
// M3 lane 6 r316 (fast screens with 0x120790, 0x2469b0, 0x16a440 and 0x17a380; control 343). Forms: the separation
// assigned in each arm of the inside test (zero inside, the nearest value outside, the closest copy in the inside arm)
// 338 (2896 B: the inside test now sits ahead of the radius reload at the loop exit; an initialiser moved into a
// branch and under the bar, so not kept); both averages through the existing point-set helper 343 (same code); the
// separation started at the nearest value and zeroed in the inside arm 355 (2897 B); the separation as a conditional
// on `inside` with the closest copy in its own test 347. On lane 16 r263's 117 lead the both-arm separation gives 112
// (2875 B; all left in the vertex loop's cursor and XMM colours). Body unchanged.
// M3 lane 1 r241 (fast screen with 0x16a440, 0x120790, 0x2469b0 and 0x17a380, all MATCH each run; control 343 at 2896 B).
// Prism-loop head on main: the nearest reset right after the plane distance (ahead of the projection) 328; `inside`
// declared ahead of the plane distance 340; both (inside first, then the distance and the nearest reset, then the
// projection) 323 (2896 B, first +0x2e); the clamped count ahead of the nearest reset and `inside` 350; the projection
// through the existing vector3f_scale and vector3f_add 646 (2923 B, first +0x1). The 323 and 328 forms are statement
// and declaration moves (match-only): leads, not kept. Body unchanged.
// M3 lane GB r120 (11 untried compiled fast trials with 0x120790, 0x2469b0, 0x16a440, 0x17a380, 0x1689b0, 0x1696d0 and
// 0x1697c0 all MATCH, 0 caveats; control 343 at 2896/2882 B, +0x2e, 635/629 insns, aligned 162, masked 90; body
// unchanged): on main, placing the two edge rays inside the normalize test with `use_normal = false` after both rays
// 397 (2893 B, 635/629, aligned 262); existing `cross3f_staged` on `perpendicular` 343 (same code) and on both `side`
// and `perpendicular` 352; swapped `dot3f(&side, &prism->plane.n)` 343 (same code); nested `if (along > 0.0f)` clamp
// 606 (2909 B); existing `vector3f_negate_ab(&ray, &ray)` for the negative edge ray 583 (2892 B); `if (!inside)` first
// 352; existing `vector3f_assign` for `relative` and `edge` 542 (2915 B). On the held 112 match-pursuit lead (count
// then radius per kind, `inside` before `distance`, early `nearest_squared_local`, both-arm `separation`, a file-local
// vector-scaling normalizer and hand-written positive-first `middle`): edge rays inside the normalize test (`use_normal
// = false` before rays) 350 (2884 B, 632/629, aligned 230, confirming retail's separate `if (use_normal)` / `else`
// raycast arms); `if (!inside)` first 121 (2875 B, 629/629); existing `vector3f_assign` for `relative` and `edge` 482
// (2883 B, 631/629). Body unchanged.
// M3 lane 5 r323 (fast screen with 0x120790, 0x2469b0, 0x16a440 and 0x17a380, all MATCH each run; control 343 at
// 2896 B; lane 16 r263's held 117 lead rebuilt 117 at 2875 B, its first difference the vertex cursor in EBX for
// retail's EBP, then the side cross's operand order and XMM colours). Declaration and loop forms on the 117 lead, aimed
// at the order the vertex loop's candidates are created: `second` declared ahead of `first` 117; `edge` declared ahead
// of `relative` (computed in the same order) 117; `side` declared at the loop body's top 117; the successor index
// declared after the two points 117; the vertex loop as a `while` with the counter declared ahead of it and stepped at
// the body's end 117 (the 117s the same code: the cursor and the coordinate copy keep their registers). Body unchanged.
// M3 lane GD r65 (18 compiled untried fast trials plus 1 repro across 2 batches with 0x120790, 0x2469b0, 0x16a440,
// 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0 all MATCH, 0 caveats; control 343 at 2896/2882 B, +0x2e, frame 0xb964,
// 635/629 insns, aligned 141, masked 68; body unchanged): standalone on main: file-local `a->j*b->k - a->k*b->j`
// cross helper at `side` and `perpendicular` 343 (same code); existing `basis_dot_xzy` at `amount`, `along` and
// `separation` 628 (2908 B, frame 0xb958; with the cross helper 628); `edge` computed ahead of `relative` 525 (2894 B);
// `next` computed after the first `function_120790` call 581 (2900 B, shifts vertex cursor out of EBX into EDI). On
// the held `112` lead (repro 112 at 2875 B, 629/629 insns, aligned 84, masked 24, 78 differing rows all inside the
// vertex loop): `a->j*b->k - a->k*b->j` cross helper at `side` or both 112 each (same code); `edge` computed ahead of
// `relative` 504 (2873 B; with cross helper 504); `basis_dot_xzy` at all three sites 604 (frame 0xb958; + `edge` first
// 625 at 2860 B); `point2f const *` base pointer for `prism->points` 584 (2885 B, frame 0xb958); `next` computed after
// the first `function_120790` call 588 (2879 B, vertex cursor in EDI); hand-written plane-first `perpendicular` 620
// (2907 B, frame 0xb968); `cross3f(&relative, &edge, &side)` with `> 0.0f` 115 (2875 B, 629/629 insns, masked 22);
// direct component-wise `relative`/`edge` 628 (2909 B, frame 0xb968); `vector3d_from_points3d` + `dot3f` for `along`
// 621 (2862 B, frame 0xb958); a pointer to the first vertex formed ahead of `next` 474 (2883 B, cursor stays in EBX). Body
// unchanged at 343.
// M3 lane GB r127 (18 compiled untried fast trials plus 1 repro across 2 batches with 0x120790, 0x2469b0, 0x16a440,
// 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0 all MATCH, 0 caveats; control 343 at 2896/2882 B, +0x2e, frame 0xb964,
// 635/629 insns, aligned 151, masked 79; body unchanged): standalone on main: `if (dot < 0.0f) { inside = false;
// continue; }` 343, plain `(i, k, j)` dot/squared-length at `amount`, `edge` and `difference` 343, file-local `b`-first
// cross helper at `side` and `perpendicular` 343, `&prism->plane.i` and `&prism->points[...].x` at `function_120790`
// 343, and existing `vector3f_add_scaled` on `projected` and `candidate` 343 (all same code); inline squared-distance
// helper dropping `difference` 534 (2916 B, 639/629 insns). On the held 112 lead (repro 112 at 2875 B, 629/629 insns,
// aligned 93, masked 28): `continue` instead of `else` 112, plain `(i, k, j)` dot/squared-length 112, and `const &`
// prism reference 112 (all same code); `relative` computed in `(k, j, i)` order 642 (2920 B, frame 0xb95c); unstaged
// `side` cross in `(k, j, i)` order 493 (2892 B) or `(j, i, k)` order 494 (2892 B, matches `amount`/`edge` dot schedule
// by spilling both `side.j` and `side.i`, confirming `side` stays `(i, j, k)`); force-inline helper for the edge-closest
// `else` arm 635 (2916 B, frame 0xb968), for the edge test from `relative`/`edge` 600 (2901 B), and for the whole vertex
// step 471 (2868 B, 628/629 insns, vertex cursor stays in EBX and `relative.i` still spills); ternary `clamped` 601
// (2885 B, frame 0xb95c); `along` in `(i, j, k)` order 472 (2878 B); `if (count > 8) count = 8;` 591 (2896 B). Body
// unchanged at 343.
// M3 lane GD r68 (17 compiled untried fast trials plus 1 repro across 2 batches with 0x120790, 0x2469b0, 0x16a440,
// 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0 all MATCH, 0 caveats; control 343 at 2896/2882 B, +0x2e, 635/629 insns;
// body unchanged): on main (8 trials), `relative` computed ahead of the second `function_120790` call (or using its
// return value directly) 623 each (`2903 B, +0x1`), inlining `amount` into `point_offset_along_vector` 520 (`2904 B`),
// stepping a `point2f const *` pointer after the first reconstruction 602 (`2901 B, +0x13`), reordering `0x120790`
// parameters to `(point, plane, axis, side, out)` across both callers 520 (`2904 B`, `0x120790` stays MATCH and
// `0x17dd80` unchanged at `403`); swapped `dot3f(&relative, &perpendicular)`, `dot3f` for `length_sq3f` on `edge` and
// `difference`, and prism-scope vector declarations all tie 343 (same code). On the held 112 lead (repro 112 at
// `2875 B, 629/629 insns, al=82, mk=27`; 9 trials): `relative` ahead of second reconstruction (direct or via return
// value) 349 each (`2886 B, +0x1`), inlining `amount` 474 (`2883 B`), stepping `point2f const *` 511 (`2876 B, +0x13`),
// reordering `0x120790` parameters 474 (`2883 B`), `(j, i, k)` `edge` squared length + swapped `amount` dot 575
// (`2888 B`), while swapped `amount` dot, `dot3f` for `length_sq3f`, and prism-scope vector declarations all tie 112
// (same code). Body unchanged at 343.
// M3 lane 3 r384 (H2M_FAST with 0x120790, 0x2469b0, 0x16a440 and 0x17a380, all MATCH each run; control 343 at 2896 B).
// Allocator reading on main: the vertex cursor (7 references) is coloured after the costs are recomputed, once the
// second reconstruction's coordinate copy has taken EBP (EBX carries a 2600 score for it), so the cursor takes EBX.
// Forms: the separation's difference taken from the clamped end to the projected point 350 (2894 B); the edge arm's
// negative ray cast ahead of the positive one 580 (2885 B); the perpendicular as cross3f of the plane normal and the edge
// (the same candidate) 544 (2904 B); the radius test written `separation < radius * radius` 343 (same code); the
// closest copy stored ahead of the nearest distance 347. Body unchanged.
// M3 lane GA r132 (62 untried compiled fast trials + 1 repro across 3 batches with 0x16a440, 0x1689b0, 0x1696d0 and
// 0x1697c0 all MATCH, full 8-peer control 343 at 2896/2882 B, +0x2e, 0 caveats; body unchanged). On HEAD (343):
// `cross3f_staged` on `side`, `vector3f_add_scaled` on `candidate` or `projected`, alphabetical local renames, and
// a pointer-arg i/j/k dot helper on `amount` all tie 343 (same code); `middle` via `vector3f_add` + `vector3f_scale`
// 464 (2872 B), + `distance3d` 455, `distance3d` alone 520, `normalize3d` 606, `radius_squared` / `point_count` /
// `edge_len_sq` / dropping `prism` 663/663/663/684, inline i/j/k dot 618 (all three 649), `basis_dot_xzy` 605,
// `vector3d_from_points3d` + `dot3f` on `along` 618. On the held 112 lead (re-measured 112 at 2875/2882 B, +0x2e,
// 629/629 insns, masked 16): `vector3f_add_scaled` on `candidate` or `projected`, reverse renames, plain casts,
// swapped `dot3f`, and pointer-arg i/j/k, i/k/j, or j/i/k dot and swapped-operand cross helpers all tie 112 (same
// code); `cross3f_staged` on `side` or `perpendicular` 189 (2863 B), swapped `cross3f(&plane.n, &edge)` 502 (both
// 503), `middle` via `vector3f_add` + `vector3f_scale` 446, `distance3d` 474, `edge` before `relative` 504 (628/629),
// pointer cursor 511, `endpoints[2]` / inline `next` / `<`/`>` `along` 588/588/593, `edge_len_sq` / `point_count` /
// `radius_squared` / no `prism` 620/620/625/647, inline i/j/k or i/k/j `amount` drops `relative`'s 12-byte home to
// frame 0xb958 (609/625, + j/i/k `edge` 314). `basis_dot_xzy(&perpendicular, &relative)` keeps retail's exact 0xb964
// frame and reproduces retail's `[esp+0xec]` `relative.j` spill and `dot3f`/`amount` schedule verbatim (574 at 2876 B
// across cross/dot variants; 540 with `edge` first), leaving only the `perpendicular` i/j register swap and cursor
// `EBX`/`EBP` swap. Body unchanged at 343.
// M3 lane GC r70 (30 untried compiled fast trials + 1 repro across 2 batches with 0x16a440, 0x1689b0, 0x1696d0 and
// 0x1697c0 all MATCH, full 8-peer control 343 at 2896/2882 B, +0x2e, fr=0xb964, 0 caveats; body unchanged): on HEAD
// (343): `vector3f_assign` on `middle` ties 343 (same code); `i,j,k` `along` 475 (`2899 B`); a file-local 3-statement
// `i,k,j` `amount` dot helper 605 (`2909 B, fr=0xb964, rel=0xec`); a file-local 3-statement `k,j,i` `side` dot helper
// 623 (`2921 B, fr=0xb964`); `point2f const &` references for both vertices 576 (`2898 B, fr=0xb960`, cursor in `ebp`);
// by-value `point2f` vertex copies 750 (`2997 B, fr=0xb970`, cursor in `edi`). On the rebuilt 112 lead (`2875/2882 B,
// +0x2e, fr=0xb964, cur=ebx, rel=0xe8`): `(real *)&first` and `(real const *)&prism->plane` casts tie 112 (same code);
// `vector3f_assign` positive-first `middle` 189 (`2863 B`); `point2f const &` for vertex 0 only 474 (`2883 B, fr=0xb964,
// cur=ebx`) and for both vertices 567 (`2855 B, fr=0xb960, cur=ebp`); by-value `point2f` copies 714 (`735` with
// `basis_dot_xzy`, `fr=0xb970`); `basis_dot_xzy` variants (`a->k*b->k`, 3-statement `i,k,j`, unary `-`, `a`-first or
// `b`-first perpendicular cross) all stay 574 (`2876 B, fr=0xb964, rel=0xec`; + `vector3d_from_points3d`/`basis_dot_xzy`
// `along` 602 at `fr=0xb958`); pairing a file-local 3-statement `k,j,i` `side` dot helper with `basis_dot_xzy` on
// `amount` keeps exact `fr=0xb964`, `2875/2882 B` and `[esp+0xec]` `relative.j` spill while flipping all six
// `perpendicular` cross products to `[normal]`-first (`466`, same with swapped dot args, `a->k*b->k`, or
// `cross3f_staged` on `perpendicular`; + `edge` first `494`, + vertex-0 reference `498`, + both vertex references `581`
// at `fr=0xb960, cur=ebp`, + 3-statement `j,i,k` `edge` squared length `580`); 3-statement `k,j,i` `side` dot alone
// `581` (`590` with 3-statement `i,k,j` `amount` or `j,i,k` `edge` squared length). Body unchanged at 343.
// M3 lane GD r75 (34 untried compiled fast trials + 1 repro across 2 batches with 0x16a440, 0x1689b0, 0x1696d0 and
// 0x1697c0 all MATCH every run, 0 caveats; 8-peer control 343 at 2896/2882 B, +0x2e, fr=0xb964, all 7 peers MATCH;
// body unchanged): on main (7 trials), `s_prism const *` ties 343 (same code); `point2f const &` for vertex 1 only 525
// (2908 B, fr=0xb964, cur=ebx); 3-statement `j,k,i` `side` dot 623; 1-expression `k,j,i` or `j,k,i` `side` dot 610
// each; `z,x,y` `difference` with `(i,k,j)` squared length 618; unstaged `j,i,k` `perpendicular` cross 505. On the
// rebuilt 112 lead (repro 112 at 2875 B, 629/629, al=148, mk=24; 6 trials): `point2f const &` for vertex 1 only 474
// (fr=0xb964, cur=ebx); 3-statement `j,k,i` `side` dot 581 (+ `basis_dot_xzy` 466 at 2875 B, rel=0xec); `z,x,y`
// `difference` 588; unstaged `j,i,k` `perpendicular` cross 495 (2882 B, +0x103; + `basis_dot_xzy` 571 at rel=0xec). On
// the `T13` lead (3-statement `k,j,i` `side` dot + `basis_dot_xzy` `amount`, 466 at 2875 B, fr=0xb964, rel=0xec; 21
// trials): unstaged `j,i,k` `perpendicular` cross (standard or `b`-first, or with `a`-first `side` cross) drops 466 ->
// **164** (2867 B, fr=0xb964, cur=ebx, rel=0xec, al=137 < 112's 148, mk=35), matching lines 170..186 (`first.x` in
// `xmm0`), `[esp+0xec]` `relative.j` spill, and lines 202..217 (`edge.k` in `xmm0`) verbatim while swapping `perp.j`
// into `xmm1` and `perp.i` into `xmm2` (+ 3-statement `j,i,k` `edge` squared length 569; + 3-statement `i,k,j` `along`
// 583); `i,k,j` / `k,j,i` / `j,k,i` / `k,i,j` `perpendicular` cross 577/605/608/578 (frames 0xb958..0xb968); staged
// `i,j,k` or `j,i,k` `perpendicular`, `b`-first `i,j,k` `perpendicular`, `a`-first `side`, and `cross3f_staged` `side`
// all tie 466 (`edge.k` in `xmm2`); vertex-1 ref 498; `i,k,j` `candidate` 607 (`fr=0xb950`); `j,i,k`/`j,k,i` `relative`
// + `edge` 494/641; 3-statement `i,k,j` `along` 590. Body unchanged at 343.
// M3 lane GA r137 (28 untried compiled fast trials + 2 repros across 2 batches with 0x120790, 0x2469b0, 0x16a440,
// 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0 all MATCH, 0 caveats; control 343 at 2896/2882 B, +0x2e, fr=0xb964,
// cur=ebx, rel=0xe8; body unchanged): on HEAD (343, 11 trials): block-scoped `face_hit`/`hit` and `if (face_count)` /
// `else if (edge_count)` tie 343 (same code); De Morgan `fabs(distance) >= 0.01f || !inside` 408 (`2898 B`); `short
// vertex` 589 (`2908 B`); 1-expression parenthesized `(i+k)+j` `amount` (or all 3 dots, inline or force-inline) 606
// (`2909 B, fr=0xb964, rel=0xec`); `(j*j+i*i)+k*k` `edge` squared length 606 (`2909 B`); shared `if (!result)` failure
// output 620 (`2870 B`); `real_point3d_set` for `projected` 646 (`2925 B, fr=0xb958`); single shared `hit` 655
// (`2935 B, fr=0xb934`). On held 112 lead (repro 112, `2875 B, al=90, mk=25`) and the `164` lead (repro 164, `2867 B,
// fr=0xb964, cur=ebx, rel=0xec, al=79, mk=36`): on `164`, swapped `basis_dot_xzy(&relative, &perpendicular)` ties 164,
// `x,z,y` `candidate` offset 165 (`al=80`), all five remaining `side` cross orders (`i,k,j` 172, `k,i,j` 184, `k,j,i`
// 454 at `2882 B`, `j,i,k` 456 at `2882 B`, `j,k,i` 464), `(j*j+i*i)+k*k` `edge` squared length 568 (`2880 B, 630/630`;
// + parenthesized `along` 583), single `hit` 599 (`fr=0xb934`); on `112`, 1-expression parenthesized `(i+k)+j` `amount`
// or `(j*j+i*i)+k*k` `edge` squared length 575 each, 1-expression `(k+j)+i` `side` dot + `basis_dot_xzy` 583 (`586` with
// `j,i,k` `perpendicular`), + 1-expression `(i+k)+j` `amount` 597 (`600` with `j,i,k` `perpendicular`, hoisting
// preheader loads while cursor stays `EBX`). Body unchanged at 343.
// M3 lane GD r78 (15 untried compiled fast trials with 0x120790, 0x2469b0, 0x16a440, 0x17a380, 0x1689b0, 0x1696d0
// and 0x1697c0 all MATCH throughout, 0 caveats; control 343 at 2896/2882 B, +0x2e, fr=0xb964, cur=ebx, rel=0xe8,
// 635/629 insns, aligned 205, masked 75; body unchanged): on main (6 trials): `real_point3d_set` on both `face_sum`
// and `edge_sum` tallies 337 (`2884/2882 B, fr=0xb964, cur=ebx, rel=0xe0, 632/629 insns, al=251, mk=86`, -6 under
// keep bar and worsens aligned/masked diffs); dropping the `count` local 606 (`2898 B, fr=0xb964, cur=ebx`); a
// file-local four-statement `k,j,i` `side` dot + `basis_dot_xzy` `amount` 617 (`2917 B, rel=0xec`), + unstaged
// `j,i,k` `perpendicular` cross 566 (`2901 B, rel=0xe4`); `real_point3d_set` on `candidate` 594 (`fr=0xb94c,
// rel=0xec`); `basis_dot_xzy(&difference, &difference)` ties 343 (same code). On the held `112` base with the
// four-statement `k,j,i` `side` dot + `basis_dot_xzy` `amount` (9 trials): unstaged `j,i,k` `perpendicular` cross
// 556 (`2872 B, fr=0xb964, cur=ebx, rel=0xe4, 629/629 insns, mk=100`; `vector3f_add_scaled` on `candidate`,
// `basis_dot_xzy` on `difference`, and retail's 5-plane-first + 1-edge-first `j,i,k` `perpendicular` operands all
// tie 556); `i,j,k` `perpendicular` with retail's exact operand order 554 (`2874 B, mk=94`); dropping `count` local
// 616 (`2854 B, rel=0xec`); two-statement `(k+j)+i` `side` dot + `basis_dot_xzy` `amount` gives 343 with `j,i,k`
// `perpendicular` (`2871 B, fr=0xb964, cur=ebx, rel=0xe4`) and 581 with `cross3f` (`2888 B, fr=0xb964, cur=ebx,
// rel=0xec, mk=53`); `point3f const *clamped` shifts cursor to `ebp` at 697 (`2788 B, fr=0xb958`). Body unchanged
// at 343.
// M3 lane GC r79 (14 untried compiled fast trials + 1 repro with 0x120790, 0x2469b0, 0x16a440, 0x17a380, 0x1689b0,
// 0x1696d0 and 0x1697c0 all MATCH throughout, 0 caveats; control 343 at 2896/2882 B, +0x2e, fr=0xb964, cur=ebx,
// rel=0xe8, 635/629 insns; body unchanged): on main (5 trials): pointer-returning copies of the four inline vector/point
// writers (un-chained, chained at `side`/`perpendicular`/`difference`, or with `t`-first offset multiply) all tie 343
// (same code); prism-scope shared `real separation` 520 (`2904 B, fr=0xb964, cur=ebx, rel=0xe8`); `bool side` + named
// `prism_count` 524 (`2925 B, fr=0xb95c, cur=ebx, rel=0xec`). On the held `112` lead (repro 112 at `2875/2882 B,
// fr=0xb964, cur=ebx, rel=0xe8, 629/629 insns, al=105, mk=25`; 9 trials): pointer-returning copies of the four inline
// writers (un-chained or chained) and block-scoped `hit`/`face_hit` inside the ray arms all tie 112 (same code);
// prism-scope shared `real separation` 474 (`2883 B, fr=0xb964, cur=ebx, rel=0xe8`); `bool side` + named `prism_count`
// 388 (`2892 B, fr=0xb95c, cur=ebx, rel=0xec`); a file-local inline prism-vertex reconstruction wrapper around
// `function_120790` 369 (`2891 B, fr=0xb95c, cur=ebx, rel=0xec`); `j,k,i` `relative` alone (`edge` still `i,j,k`) 548
// (`2884 B, fr=0xb964, cur=ebx, rel=0xe8`); 3-statement `k,j,i` `side` dot + 3-statement `i,k,j` `amount` (with
// `cross3f` or `a`-first `i,j,k` `perpendicular`) 590 each (`2893 B, fr=0xb964, cur=ebx, rel=0xec`). Body unchanged
// at 343.
// M3 lane GA r143 (18 untried compiled fast trials + 2 repros with same-file peers 0x16a440, 0x1689b0, 0x1696d0 and
// 0x1697c0 all MATCH every run, 8-peer control 343 at 2896/2882 B, +0x2e, fr=0xb964, cur=ebx, rel=0xe8, al=205, mk=75,
// 0 caveats; body unchanged): on HEAD (6 trials): unary `-` on `distance`/`amount`/`radius` and declaring `face_hit`
// ahead of `hit` both tie 343 (same code); flipped `vector3d_from_points3d(&middle, &positive, &half)` 331 (`2887 B`,
// NOT kept: against retail's `middle - positive` and worsens `al=221, mk=94`); `vector3f_add` for `face_sum` and
// `edge_sum` tallies 490 (`2880 B, rel=0xec`); shared `vector3f ray` 640 (`2919 B, fr=0xb958`); `short index` outer
// prism loop 646 (`2933 B, +0x13`). On held `112` (repro 112 at `2875/2882 B, al=148, mk=24`), `T13`, and `164` (repro
// 164 at `2867/2882 B, fr=0xb964, rel=0xec, ek=xmm0, al=137, mk=35`; 12 trials): on `112`, `vector3f_add` tallies 191
// (`2863 B`), shared `ray` 601 (`fr=0xb958`), `short index` 614 (`+0x13`); on `T13`, retail-operand `i,j,k`
// `perpendicular` ties 466 (`2875 B, ek=xmm2`), pre-evaluating `n.j * edge.k` (alone `580`, or with `edge.k * n.i`
// `590`, also `590` with 3-statement `j,k,i` `side` dot) still keeps `ek=xmm2`; on `164`, unary `-basis_dot_xzy` ties
// 164, 3-statement `j,k,i` `side` dot 172 (`al=145`), `cross3f(&relative, &edge, &side)` with `> 0.0f` 177 (`al=153`),
// 2-statement `along` 568 (`2880 B, ek=xmm0`), and both `point2f const &` vertex refs 593 (`2843 B, fr=0xb960, cur=ebp`).
// Body unchanged at 343.
// M3 lane GB r146 (15 valid untried compiled fast trials + 1 repro with all 7 matched peers 0x120790, 0x2469b0,
// 0x16a440, 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0 MATCH throughout, plus 0x17dd80 / 0x195070 / 0x4f7e0 on their
// trials, 0 caveats on 0x16a8e0; control 343 at 2896/2882 B, +0x2e, fr=0xb964, cur=ebx, rel=0xe8, 635/629 insns; body
// unchanged): positive-first `(positive + negative) * 0.5f` (or `0.5f * (positive + negative)`) inside existing
// `real_point3d_set(&middle, ...)` drops 343 -> **222** (`2864/2882 B, +0x2e, fr=0xb964, cur=ebx, rel=0xe8, 627/629
// insns, al=204, mk=114`, matching all 124 ray, `negative.z`, `middle`, `half` and tally instructions verbatim while
// retaining `real_point3d_set`; held as a patch, NOT kept: sum operand order is match-only); reordering `function_120790`
// parameters to `(point, plane, axis, side, out)` keeps `0x120790` MATCH (`0x17dd80` `403`) and scores 520 on HEAD
// (`2904 B, cur=ebx`) / 474 on the rebuilt `112` lead (`2883 B, cur=ebx`, repro 112 at `2875 B, al=105, mk=27`), and
// typing its parameters `(point2f const *, plane3f const *, short, bool, point3f *)` keeps `0x120790` MATCH (`0x17dd80`
// `402`) at 663 HEAD / 637 `112` (`fr=0xb968, cur=ebx, rel=0xec`); `normalize_inline` with `v->j * inv` or `s * v->*`
// keeps `0x195070` MATCH (`0x4f7e0` `317`) and ties 343 (same code); `if (count > 8) count = 8;` 615 HEAD / 591 `112`;
// flipped `else if (along < length_sq3f(&edge))` 606 HEAD / 575 `112`; explicit `(real)` casts on average divisions tie
// 343; `bool side` in `s_prism` ties 343 HEAD / 112 `112` (same code). Body unchanged at 343.
// M3 lane GC r85 (16 untried compiled fast trials + 1 repro across 2 batches with 0x120790, 0x2469b0, 0x16a440,
// 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0 all MATCH every run, 0 caveats; control 343 at 2896/2882 B, +0x2e,
// fr=0xb964, cur=ebx, rel=0xe8; body unchanged): on HEAD, explicit `real inverse = 1.0f / (real)count` average
// multiplies 640 (`2921 B, fr=0xb958`); `vector3f const *normal = &prism->plane.n` across all six uses 633 (`2936 B`);
// direct negative-first `middle` without `real_point3d_set` 357 (`2908 B, al=123, mk=56`); file-local `magnitude3d` +
// `vector3f_scale` normalizer alone 605 (`2908 B`). On the `112` lead with that `magnitude3d` normalizer (`575` at
// `2888 B`; with 3-statement `k,j,i` `side` dot + `basis_dot_xzy` + unstaged `j,i,k` `perpendicular` `568` at
// `ek=xmm0`): `use_normal` false-initialized 193 (`2868 B, 629/629 insns, cur=ebx`); `long use_normal` 577 (`2887 B,
// cur=ebx`, removing the `BL` constraint still keeps cursor in `EBX`); explicit inverse-count average multiplies 615
// (`2901 B, fr=0xb95c`); staged `j,i,k` `perpendicular` written `i,j,k` 581 (`ek=xmm2`); pre-computed `n.j * edge.k` +
// `j`-first `perpendicular` 466 (`2875 B, 629/629 insns, mk=37, ek=xmm2`, and `581` with plain `dot3f` `amount`). On
// the exact `112` lead (repro 112 at `2875/2882 B, 629/629 insns, al=84, mk=24`): `use_normal` false-initialized 570
// (`2882 B, cur=ebx`); on `164`, staged `j,i,k` `perpendicular` written `i,j,k` 466 (`2875 B, mk=37, rel=0xec,
// ek=xmm2`), pre-computed `n.j * edge.k` `perpendicular` 581 (`2888 B, ek=xmm2`, and `467` on `112` with plain `dot3f`
// `amount` at `2875 B, rel=0xe8`), and `vector3f const *normal = &prism->plane.n` 551 (`2883 B, ek=xmm2`). Body
// unchanged at 343.
// M3 lane 2 r231 (343, body unchanged; 0x16a440, 0x1689b0, 0x1696d0, 0x1697c0, 0x120790, 0x2469b0 and 0x17a380
// MATCH in every run; control 343 at 2896/2882 B). The scheduler emits stores of equal priority in source order,
// and that explains the head of the function. On HEAD:
// the four tally initialisers as edge count, edge radius, face count, face radius (declared in that order, or
// declared in main's order and assigned in that order) 341: the four stores before the query then match retail's
// count, radius, count, radius, and the homes do not move. Face pair first 345, main's order written as
// assignments 343, radii crossed 343.
// With that tally order: the nearest reset and `inside` ahead of the distance 336 (either order, or ahead of the
// prism pointer), the reset alone there 341, `inside` alone there 338, both plus the count ahead of the distance
// 357; reset and `inside` ahead of the distance with main's tally order 338.
// `inside`, then the distance, then the nearest reset, then the projection 321 (2896 B): the head matches retail
// down to the edge loop (retail stores `inside` before the distance and loads the reset constant into XMM0 after
// the plane dot's last add, before the plane offset is subtracted). Distance, reset, `inside`, projection 323
// (`inside` stored after the distance); distance, reset, projection, `inside` 326; distance, `inside`, reset,
// projection 323; distance, reset, `inside`, count, projection 352; the 323 order with main's tallies 325.
// NOT kept: declaration and statement order, and the function does not match with them. They are worth 22 on
// HEAD and touch only the prism head, apart from the regions of the held 112, 164 and 222 forms.
// Two ranking searches on HEAD (20 single decisions nearest the first difference) changed nothing or lost points.
// M3 lane GB r153 (16 compiled untried fast trials + 1 repro with all 7 matched peers 0x120790, 0x2469b0, 0x16a440,
// 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0 MATCH every run, 0 caveats; control 343 at 2896/2882 B, +0x2e, fr=0xb964,
// cur=ebx; body unchanged): on HEAD (343, 8 trials): replacing `counts[3]` with `s_shape_counts`, post-increment on
// both loops and tallies, and declaring only `first` and `second` at prism scope all tie 343 (`2896 B`, same code);
// `dot3f(&prism->plane.n, (vector3f const *)point) - prism->plane.d` in place of `plane_distance_to_point` scores 375
// (`2896 B`, shifting the prism anchor off `plane.j`); swapped `!(inside && fabs(distance) < 0.01f)` 606 (`2909 B`);
// single-pointer outer prism loop 644 (`2903 B`); pre-storing default `*out`/`*out_radius` at entry 649 (`2864 B`);
// single-exit `result_point`/`result_radius` locals 660 (`2915 B`). On the held `112` lead (repro 112 at `2875/2882 B,
// +0x2e, fr=0xb964`; 6 trials): post-increment loops/tallies and prism-scope `first`/`second` tie 112 (`2875 B`, same
// code); `dot3f - plane.d` scores 152 (`2875 B, fr=0xb964`, shifting anchor to `[esi+0x14]`, cursor still `ebx`);
// swapped `!(inside && fabs(distance) < 0.01f)` 575 (`2888 B`); single-pointer outer prism loop 615 (`2882 B,
// fr=0xb964, cur=ebx`); single-exit locals 633 (`2889 B`). On GD r75's `164` lead (2 trials): `dot3f - plane.d`
// scores 207 (`2867 B, fr=0xb964, rel=0xec, cur=ebx`); `y,x,z` `candidate` offset order scores 613 (`2869 B, fr=0xb950,
// cur=ebx`). Body unchanged at 343.
// M3 lane GB r156 (16 compiled untried fast trials + 2 repros with all 7 matched peers 0x120790, 0x2469b0, 0x16a440,
// 0x17a380, 0x1689b0, 0x1696d0 and 0x1697c0 MATCH every run, 0 caveats; control 343 at 2896/2882 B, +0x2e, fr=0xb964,
// cur=ebx; body unchanged): on HEAD (12 trials): calling existing `vector3f_scale` inside a file-local normalizer copy
// drops 343 -> 335 (`2895/2882 B, fr=0xb964, al=322`, matching all 14 direction-normalization insns verbatim; NOT kept:
// one-caller normalizer copy is match-only and matched `0x28f0e0` relies on shared `normalize_inline`'s `v->k * inv`);
// edge-first `(i, k, j)` `along` and a cast-free union `points[8]` member tie 343 (`2896 B`, same code); edge-first
// `(i, j, k)` `along` 475 (`2899 B`); symmetric unstaged `(j, i, k)` or `(i, k, j)` cross helper at both `side` and
// `perpendicular` 561 (`2917 B`) / 387 (`2896 B`); `(i, k, j)` `relative` and `edge` 661 (`fr=0xb968`); `dot >= 0.0f`
// arm flip 607 (`2910 B`); explicit `if (shapes.counts[2] > 0)` guard 615 (`2909 B, ek=xmm0`); `middle` via
// positive-first `vector3f_add` + `vector3f_scale` or through a separate sum local 464 each (`2872 B, 629/629`);
// negative-first `middle` `+=` / `*= 0.5f` 677 (`fr=0xb970`). On rebuilt `112` lead (repro 112 at `2875 B, 629/629`;
// 2 trials): `(i, k, j)` `relative`+`edge` 634 (`fr=0xb968`), symmetric `(j, i, k)` cross 519 (`2896 B`). On rebuilt
// `164` lead (repro 164 at `2867 B, fr=0xb964, rel=0xec, ek=xmm0`; 2 trials): retail 5-plane-first + 1-edge-first
// `(j, i, k)` `perpendicular` + edge-first `along` ties 164; adding inline edge-first `side` cross gives 465
// (`2882/2882 B, +0x1a3, fr=0xb964, rel=0xec, ek=xmm0`). Body unchanged at 343.
// M3 lane GB r158 (14 untried compiled fast trials with all 7 matched peers 0x120790, 0x2469b0, 0x16a440, 0x17a380,
// 0x1689b0, 0x1696d0 and 0x1697c0 MATCH every run, plus 0xc2d00 MATCH in control, 0 caveats; control 343 at
// 2896/2882 B, +0x2e, fr=0xb964, cur=ebx; body unchanged): on HEAD (9 trials): loop indices declared ahead of both
// `for` loops, existing `point_along_vector_1696d0` on `projected`/`candidate`, plain `real points[8][2]` in `s_prism`,
// and two-statement `next` modulo all tie `343` (`2896 B`, same code); copy-initialized sums and an outer
// `face_count > 0 || edge_count > 0` exit both score `349` (`2896`/`2900 B`); separate `positive_hit`/`negative_hit`
// ray results `567` (`2921 B, fr=0xb994`, confirming the two non-normal casts share one result); chained sum zero init
// `606` (`2909 B`); uninitialized `use_normal` set in both arms `611` (`2909 B`). On the held match-only leads (5
// trials): on the 3-statement `k,j,i` `side` dot + `basis_dot_xzy` base, inline direct or brace-initialized retail-operand
// `i,j,k` `perpendicular` scores `376` (`2870 B, fr=0xb964, rel=0xe4, ek=xmm5`), and `vector3f_assign` `perpendicular`
// scores `590` (`2893 B, rel=0xec, ek=xmm2`); on `164`, pre-declared loop indices + `real points[8][2]` + two-statement
// `next` ties `164` (`cur=ebx, rel=0xec, ek=xmm0`); on `112`, both-arm `use_normal` + outer-or exit scores `599`
// (`2900 B`). Body unchanged at 343.
// M3 lane GA r157 (18 untried compiled fast trials + 1 repro checking same-file matched peers 0x16a440, 0x1689b0,
// 0x1696d0 and 0x1697c0 MATCH every run, 8-peer control with 0x120790, 0x2469b0, 0xc2d00 and 0x17a380 MATCH and 0
// caveats; control 343 at 2896/2882 B, +0x2e, fr=0xb964, cur=ebx, rel=0xe8, ek=xmm1; body unchanged): on HEAD (12
// trials): real `s_shapes` replacing `s_camera_shapes_16a8e0` (dropping the four pointer casts), outer `while` prism
// loop, reverse-order `k,j,i` `side` dot, a file-local `b`-first cross helper on `side` and `perpendicular`, and late
// `positive`/`negative` with block-scoped `hit`/`face_hit` all tie `343` (`2896 B`, same code); `k,j,i` `along` `357`
// (`2896 B`); `copy_vector` on point copies `487` (`2902 B, rel=0xec`) and on sum init `590` (`2903 B, rel=0xe0,
// ek=xmm2`); dropping `separation` local into an inline ternary `522` (`2904 B`); false-initialized `use_normal` `599`
// (`2902 B`); `clamped` pre-initialized to `candidate` `624` (`2925 B`); ternary `clamped` `637` (`2914 B, fr=0xb95c`).
// On the held match-only leads (repro `112` at `2875 B, cur=ebx, rel=0xe8, ek=xmm1`; 6 trials): on `112`, real
// `s_shapes` and the `b`-first cross helper tie `112` (`2875 B`), ternary `clamped` `601` (`2885 B, fr=0xb95c`); on
// the 3-statement `k,j,i` `side` dot + `basis_dot_xzy` base, `b`-first `perpendicular` `466` (`2875 B, rel=0xec,
// ek=xmm2`) and a file-local `edge.k`-first `perpendicular` cross helper `590` (`2893 B, rel=0xec, ek=xmm2`); on `164`,
// `b`-first `side` cross ties `164` (`2867 B, rel=0xec, ek=xmm0`). Body unchanged at 343.
// M3 lane GC r98 (16 compiled untried fast trials with all 8 matched peers 0x120790, 0x2469b0, 0x16a440, 0x17a380,
// 0x1689b0, 0x1696d0, 0x1697c0 and 0xc2d00 MATCH every run, 0 caveats; control 343 at 2896/2882 B, +0x2e, fr=0xb964;
// body unchanged): on HEAD (12 trials), empty `if` + `else` for `fabs(distance) < 0.01f && inside` and `s_prism const
// &prism` tie 343 (`2896 B`, same code); existing `particle_vector_squared_2b` or `particle_direction_squared_2b` on
// `edge` 606 each (`2909 B`), `particle_vector_squared_2b` on `difference` 610 (`2909 B`); `real_point3d_set(out, ...)`
// with inline `1.0f / count` 611 (`2909 B`); `point2f const *points = prism->points` 621 (`2918 B, +0x1`); existing
// `dot3f_kij` on `side` (either arg order) 632 (`2935 B`), paired with `basis_dot_xzy` on `amount` 563 (`2922 B`);
// in-place `/=` or `*=` (`1.0f / count`) on `face_sum`/`edge_sum` followed by `*out = sum` 675 each (`2957 B`). On
// the rebuilt held `112` lead (4 trials): `particle_vector_squared_2b` on `edge` 575 (`2876 B`), `dot3f_kij` on `side`
// 592 (`2902 B`), paired with `basis_dot_xzy` 507 (`2889 B`), plus unstaged `j,i,k` `perpendicular` 603 (`2860 B`).
// Body unchanged at 343.
// M3 lane GA r161 (18 untried compiled fast trials + 2 repros checking same-file matched peers 0x16a440, 0x1689b0,
// 0x1696d0 and 0x1697c0 MATCH every run, plus 8-peer control with 0x120790, 0x2469b0, 0xc2d00 and 0x17a380 MATCH and
// 0 caveats on 0x16a8e0; control 343 at 2896/2882 B, +0x2e, fr=0xb964, cur=ebx, rel=0xe8; body unchanged): on HEAD
// (10 trials): `vector3f` `face_sum`/`edge_sum`, `(real const *)&prism->plane` on both `function_120790` calls,
// `/ 2.0f` inside `real_point3d_set(&middle, ...)`, and chaining `vector3f_scale(..., &ray)` directly into all three
// `function_2469b0` calls all tie 343 (`2896 B`, same code); `prism->point_count < 8 ? prism->point_count : 8` 346
// (`2896 B`); `vertex <= count - 1` 585 (`2882/2882 B, fr=0xb964, ek=xmm0, cur=ebx`); both exits via `vector3f_scale`
// or inline `sum * (1.0f / count)` 611 each (`2909 B, fr=0xb964`); nested `else` block-scoped `length_sq3f(&edge)`
// local 663 (`2938 B, fr=0xb95c, rel=0xec`); named `normalize_inline` result local 525 (`2926 B, fr=0xb95c, rel=0xec`).
// On held leads (repros `117` at `2875 B, 629/629, fr=0xb964, cur=ebx, rel=0xe8` and `168` at `2867 B, fr=0xb964,
// cur=ebx, rel=0xec, ek=xmm0`; 8 trials): on `117`, chaining `vector3f_scale` and `vector3f` sums tie `117`, inline
// `sum * (1.0f / count)` exits 580 (`2876 B`), named normalize result local 356 (`2898 B, fr=0xb95c, rel=0xec`), nested
// `else` `length_sq3f(&edge)` local 620 (`2905 B, fr=0xb95c, rel=0xec`); on `168`, chaining `vector3f_scale` ties `168`,
// nested `else` `length_sq3f(&edge)` local 596 (`2876 B, fr=0xb958, rel=0xec`), `vertex <= count - 1` 602 (`2853 B,
// fr=0xb964, cur=ebx`). Body unchanged at 343.
// M3 lane 16 r276 (reduced-image screens with 0x120790, 0x2469b0, 0x16a440 and 0x17a380, plus 0x1689b0, 0x1696d0 and
// 0x1697c0 for the first four, all MATCH each run; control 343 at 2896 B). The side test's dot as `dot3f(&side,
// &prism->plane.n)` 343 (same code); the side cross as relative x edge with the test `> 0.0f` 346; the two ray results
// named the other way round 343 (same code); the direction arm's negative cast tested `!hit` with the fallback first 348
// (2885 B: the normal arm's `*point` load is shared, the stores of the negative hit come out y first and the tail still
// does not merge); the middle's arguments positive first re-measured 222 (2864 B); that with the tallies interleaved
// (edge count, edge radius, face count, face radius) and the prism head as `inside`, distance, nearest reset, projection
// 200 (2864 B, a lead of order forms only; with these the average exits flip to the reciprocal first, retail's are sum
// first, about forty rows). Body unchanged.
// M3 lane 6 r327 (fast, control 343): the separation through the existing distance_sq3f(&projected, &clamped) 611
// (2914 B); `fabsf(distance)` in the use-normal test 606 (2909 B); both averages through real_point3d_set(out,
// sum.x / count, ...) 343 (same code); `s_prism const *prism` 343 (same code); direct `return true`/`return false`
// exits in place of the result flag 658 (2917 B, +0x13). Body unchanged at 343.
// M3 lane GB r167 (14 untried compiled fast trials across 2 batches with 0x120790, 0x2469b0, 0x1689b0, 0x1696d0 and
// 0x1697c0 MATCH every run, plus 8-peer control with 0x16a440, 0x17a380 and 0xc2d00 MATCH and 0 caveats; control 343
// at 2896/2882 B, +0x2e, fr=0xb964; body unchanged): uninitialized `real separation;` set to `0.0f` inside `if
// (inside)` (either order with `closest = projected`) drops 343 -> 338 (2896 B, matching all 5 post-loop
// `inside`/`radius` reload instructions verbatim; -5 under keep bar, NOT kept; reversed `if (!inside)` 347); `0.5f *
// (negative + positive)`, `vector3f_add(&ray, point)` in all three fallbacks, reversed `<` min-radius comparisons, and
// declaring `negative` ahead of `positive` all tie 343 (2896 B, same code); split add-then-multiply `middle` 363
// (2908 B); a 3-site file-local ray-cast-or-add helper sharing `hit` 549 (2909 B) or with a local `hit` 649 (2933 B);
// `point_offset_along_vector` ray fallbacks 569 (2978 B); false-initialized `use_normal` set `true` in both arms 599
// (2902 B); `radius <= 0.0f` early return keeping `result` for the rest 646 (2899 B); 3-component `for` loop on both
// average exits 658 (2934 B). Body unchanged at 343.
// M3 lane 15 r237 (H2M_FAST with 0x120790, 0x2469b0, 0x1689b0, 0x1696d0, 0x1697c0, 0x16a440 and 0x17a380, all
// MATCH; control 343): one `vector3f ray` declared ahead of the normal test for both arms 640 (2919 B, +0x1); the
// normal arm's negative end through `real_point3d_set(&negative, point->x, point->y, point->z)` 629 (2919 B); `hit`
// and `face_hit` declared the other way round 343 (same score); `middle` declared with the two ends 343 (same score);
// the half vector reversed (`vector3d_from_points3d(&middle, &positive, &half)`, positive - middle) 331 (2887 B; a
// lead only: retail computes middle - positive, `movaps xmm5, xmm0; subss xmm5, xmm3`, and the length is the same
// either way). Then: `point3f negative = *point;` at its declaration with the normal arm's copy removed 465 (2893 B),
// with `negative` declared ahead of `positive` 465 (2893 B), with the edge arm's negative fallback added onto
// `negative` itself 602 (2902 B); `half` declared with `middle` 343 (same score); the projection offset written
// `-distance` 343 (same score). Body unchanged at 343.
// M3 lane GA r169 (14 untried compiled fast trials with all 8 matched peers 0x120790, 0x2469b0, 0x1689b0, 0x1696d0,
// 0x1697c0, 0x16a440, 0x17a380 and 0xc2d00 MATCH every run, 0 caveats; control 343 at 2896/2882 B, +0x2e, fr=0xb964,
// cur=ebx; body unchanged): on HEAD (10 clean trials), `(real)sqrt(length_sq3f(&half))` and
// `(real)sqrt(basis_dot_xzy(&half, &half))` for `available` both tie 343 (`2896 B`, same code); named `prism_count`
// field in `s_camera_shapes_16a8e0` 524 (`2925 B, fr=0xb95c, +0x1`); `vector3f_negate_ab(&direction, ...)` before
// `vector3f_scale` 529 (`2928 B, fr=0xb95c, +0x1`); `basis_dot_xzy(&edge, &edge)` 604 (`2909 B`);
// `edge.j * edge.j + (edge.i * edge.i + edge.k * edge.k)`, `dot3f_kij` on `amount`, and `dot3f_kij(&edge, &edge)`
// 606 each (`2909 B`); reciprocal-first inline `(1.0f / count) * sum` exits 611 (`2909 B`); `vector3d_from_points3d`
// + `basis_dot_xzy` for `along` 617 (`2895 B, fr=0xb958`). On match-only / `112` lead probes (4 trials): direct
// component-wise positive-first `middle` alone on HEAD drops 343 -> 143 (`2876/2882 B, 629/629 insns, fr=0xb964,
// al=101, mk=39`, NOT kept: hand-written middle and sum operand order are match-only); on `112`, `basis_dot_xzy`
// `amount` + unparenthesized `j,i,k` `edge` squared length 574 (`2876 B`); adding 3-statement `k,j,i` `side` dot +
// retail-operand `i,j,k` `perpendicular` cross (with `cross3f` or retail-operand `side` cross) 466 each (`2875 B,
// 629/629 insns, mk=32`). Body unchanged at 343.
// M3 lane GB r174 (13 untried compiled fast trials across 2 batches with all 8 matched peers 0x120790, 0x2469b0,
// 0x1689b0, 0x1696d0, 0x1697c0, 0x16a440, 0x17a380 and 0xc2d00 MATCH every run except the double-scale exit trial,
// 0 caveats; control 343 at 2896/2882 B, +0x2e, fr=0xb964, al=147; body unchanged): non-compound `face_sum`/`edge_sum`
// and count additions 328 (`2884/2882 B, 632/629 insns, al=153`, NOT kept: commutes `face_sum` into `addss` onto
// `middle` where retail loads `face_sum` first, positional resync only); `<`-ordered min macro on `count`,
// `face_radius` and `edge_radius` 336 (`2888/2882 B, al=154`, NOT kept: under bar and against retail's `jg`/`jbe`
// compares); `>`-ordered min macro on both radii ties 343 (same code); two-sided `distance > -0.01f && distance <
// 0.01f` 427 (`2906 B`); 3-component `for` loops on `face_sum` and `edge_sum` tallies 491 (`2880/2882 B`); existing
// `vector3f_assign` on `difference`, `direction` and `half` 526 (`2915 B, al=144`); `dot3f_kij(&difference,
// &difference)` and nested `along > 0.0f` `<` clamp 610 each (`2909`/`2910 B`); `(real)sqrt(dot3f_kij(&half, &half))`
// 611 (`2909 B`); existing `real_point3d_set` on all three ray-miss fallbacks 631 (`2908 B, fr=0xb958`); existing
// `scaled_difference3f` for `half` 636 (`2915 B, fr=0xb958`); existing `scale_vector_by_double` on both average exits
// 642 (`2872 B, fr=0xb968`, breaks `0x17a380` and `0xc2d00`); `vector3d_from_points3d` + `dot3f_kij` on `along` 665
// (`2938 B, fr=0xb95c`). Body unchanged at 343.
// M3 lane 16 r285 (fast screens with 0x120790, 0x2469b0, 0x1689b0, 0x1696d0, 0x1697c0, 0x16a440, 0x17a380 and 0xc2d00,
// all MATCH each run; control 343 at 2896 B, +0x2e). Forms: the normalize test as `use_normal =
// !(normalize_inline(&direction) > 0.01f);` 614 (2914 B); the entry test negated with the fallback arm first (one
// fallback at the end dropped) 620 (2883 B, first +0x2c); both averages copied out and divided in place (`*out =
// face_sum; out->x /= face_count; ...`) 630 (2926 B); `amount` as `-dot3f(...)` 343 (same code); each tally's count
// ahead of its radius update 363 (2912 B). Body unchanged at 343.
// M3 lane GA r173 (14 untried compiled fast trials with all 8 matched peers 0x120790, 0x2469b0, 0x1689b0, 0x1696d0,
// 0x1697c0, 0x16a440, 0x17a380 and 0xc2d00 MATCH every run, 0 caveats; control 343 at 2896/2882 B, +0x2e, fr=0xb964,
// cur=ebx; body unchanged): on HEAD (9 trials), passing `&first.x`/`&second.x`/`&prism->plane.i` to `function_120790`,
// `byte use_normal`, `vector3f` `positive`/`negative`/`middle`, and `(dword)flags` with ternary radius minimums all
// tie 343 (`2896 B`, same code); file-local inline pointer-returning or void midpoint helpers (negative-first or
// positive-first) all score 465 (`2872 B, fr=0xb964, 629/629 insns`, tail-merging negative hit while keeping
// reciprocal-first average exits); `s_prism const *prisms = shapes.prisms` 524 (`2925 B, fr=0xb95c, rel=0xec`);
// reversed `shapes.counts[2] > index` and `count > vertex` loop bounds 606 (`2909 B`). On the held match-only `112`
// and `164` leads (5 trials): on `112`, `short use_normal` with `byte inside` 139 (`2875 B, 629/629 insns, cur=ebx`),
// `s_prism const *prisms` 388 (`2892 B, fr=0xb95c, rel=0xec`), and file-local pointer-returning or void positive-first
// midpoint helpers 447 each (`2871 B, 629/629 insns`); on `164`, the void midpoint helper with `count > vertex` 572
// (`2878 B, 630/629 insns, rel=0xec, cur=ebx`). Body unchanged at 343.
// M3 lane GA r176 (12 untried compiled fast trials with all 8 matched peers 0x120790, 0x2469b0, 0x1689b0, 0x1696d0,
// 0x1697c0, 0x16a440, 0x17a380 and 0xc2d00 MATCH every run, 0 caveats; control 343 at 2896/2882 B, +0x2e; body
// unchanged): a 2-site inline division average-output helper, a 2-site inline fallback-output helper, and inline
// `s_prism` count-clamp and next-vertex helpers all tie 343 (`2896 B`, same code); a 2-site inline tally-accumulate
// helper scores 490 (`2880 B, +0x2e`); a 2-site inline vertex-unprojection helper wrapping `function_120790` scores
// 519 (`2921 B, +0x1`); a `short vertex` inner loop counter scores 589 (`2908 B, +0x2e`); a 2-site inline
// reciprocal-multiply average-output helper scores 611 (`2909 B, +0x2e`); `along` via `vector3d_from_points3d` +
// `dot3f(&edge, &step)` scores 618 (`2895 B, +0x1`); uninitialized `separation` with the 2-site division average and
// tally helpers scores 624 (`2902 B, +0x1`); a 2-site inline ray-cast helper for the `else` arm's positive and
// negative casts scores 630 (`2928 B, +0x1`); a named reciprocal `scale` local on both average exits (alone or with
// uninitialized `separation`) scores 640 (`2921 B, +0x1`). Body unchanged at 343.
// On the 326 body (#2230; each dot's helper matches retail's own sum order at its site: `amount` i,k,j, side k,j,i):
// one helper for both dots is worse (both `basis_dot_xzy` 633, both `dot3f` 606; `along` through `basis_dot_xzy`
// 617-667). `real separation;` set in both arms of the inside test 321 (loop-bottom reload order becomes retail's;
// the same -5 as GB r167 on 343). Difference `dot3f` + edge `dot3f_kij` + both crosses `cross3f_staged` + face exit
// `vector3f_scale` + separation 320. Difference `basis_dot_xzy` + side `cross3f_staged` + face tally
// `real_point3d_set` + separation 304, but the listing is worse (aligned unmatched 116/119 against 110/116: the setter
// adds face_sum onto middle where retail loads face_sum first; a positional resync at 632 instructions). The middle
// through `vector3f_add` + `vector3f_scale` gives retail's middle block, including the tail-merged third negative-hit
// copy (629 instructions), but leaves the crosses-and-dots region one or two instructions long (an extra plane load or
// `movaps`): 395-460. `normalize_inline` + `fabsf` on the second ray scale 333. Face tally `vector3f_add` + face exit
// `vector3f_scale` halves the average-exit rows (26 -> 13) with the crosses region stuck near 81 rows. About 25k
// content combinations (all pairs and triples of 43 pieces, beams to depth 6) found no further drop of 8. Body
// unchanged at 326.
// M3 lane GB r183 (14 untried compiled fast trials + 1 repro checking all 8 matched peers 0x120790, 0x2469b0,
// 0x1689b0, 0x1696d0, 0x1697c0, 0x16a440, 0x17a380 and 0xc2d00 MATCH every run, 0 caveats; control 343 at 2896/2882 B,
// +0x2e, fr=0xb964, cur=ebx; body unchanged): on HEAD (11 trials), `basis_dot_xzy(&difference, &difference)`,
// `dot3f(&edge, &edge)` + `dot3f(&difference, &difference)`, declaring `nearest_squared_local` inside the prism loop,
// declaring `closest` outside the prism loop, `real points[8][2]` and `{ real i, j; } points[8]` in `s_prism`, and
// `s_prism const &prism` all tie 343 (`2896 B`, same code, `cur=ebx`); `dot3f - plane.d` for `distance` scores 375
// (`2896 B`, shifts prism anchor); `vector3f_negate_ab(&prism->plane.n, ...)` on `projected` scores 522 (`2918 B,
// fr=0xb958`); `basis_dot_xzy(&prism->plane.n, &side)` scores 632 (`2935 B`); `vector3f_scale` + `vector3f_add` on
// `projected` and `candidate` scores 677 (`2956 B, fr=0xb968`). On the rebuilt `117` match-pursuit lead (repro 117 at
// `2875/2882 B, 629/629 insns, cur=ebx, al=88, mk=28`; 3 trials): `real points[8][2]` and `s_prism const &prism` +
// loop-scoped `nearest_squared_local` both tie 117 (`cur=ebx`), and `basis_dot_xzy(&difference, &difference)` scores
// 193 (`2863 B, 627/629 insns`). Body unchanged at 343.
// M3 lane GA r189 (22 untried compiled fast trials across 3 batches on the 326 base with all 8 matched peers 0x120790,
// 0x2469b0, 0x1689b0, 0x1696d0, 0x1697c0, 0x16a440, 0x17a380 and 0xc2d00 MATCH every run, 0 caveats on 0x16a8e0;
// control 326 at 2896/2882 B, +0x2e, fr=0xb964, 635/629 insns; body unchanged): edge two-ray cast inside
// `if (normalize3d(&direction) > 0.01f)` followed by `if (use_normal)` normal cast 367 (`2883 B, 633 insns`, both
// scoped and unscoped `hit`/`face_hit`; + both-arm `separation` 362 at `2883 B, 633 insns`; + `vector3f_add`/
// `vector3f_scale` `middle` 492 at `2879 B, 632 insns`; + `vector3f_scale` exits 586 at `2889 B`; + `vector3f_add`
// tallies 601 at `2902 B`; + both-arm `separation` 609 at `2910 B`, same 609 with `dot3f(&edge, &edge)` +
// `basis_dot_xzy(&difference, &difference)`; + `vector3f_scale` exits & `vector3f_add` tallies on HEAD `middle` 638 at
// `fr=0xb958`; + `fabs(distance) >= 0.01f || !inside`, both-arm `separation` & `vector3f_scale` exits 606 at `2906 B`);
// on HEAD ray CFG: `dot3f - plane.d` distance + both-arm `separation` 354 (`2896 B, 635 insns`); `vector3f_add` +
// `vector3f_scale` `middle` 461 (`2871 B, exact 629/629 insns`, same 461 with both-arm `separation`; + both
// `cross3f_staged` 460 at `2872 B, 629 insns`; + `vector3d_from_points3d` & `basis_dot_xzy` `along` 439 at `2870 B,
// 629 insns`, + `cross3f_staged` `perpendicular` 442, + `basis_dot_xzy` `difference` 443; + both-arm `separation`,
// `vector3f_add` tallies & `vector3f_scale` exits 602 for either `middle` add order; + both-arm `separation` & named
// reciprocal multiply exits 582 at `2885 B`); inline `sum * (1.0f / count)` exits 611 (`2909 B`); named reciprocal
// multiply exits alone 639 (`2921 B, fr=0xb958`). Body unchanged at 326.
// M3 lane GA r193 (12 untried compiled fast trials on the 326 base with all 7 matched peers 0x1689b0, 0x1696d0,
// 0x1697c0, 0x16a440, 0x120790, 0x2469b0 and 0x17a380 MATCH every run, plus 0xc2d00 in the 8-peer control, 0 caveats
// on 0x16a8e0; control 326 at 2896/2882 B, +0x2e, fr=0xb964, cur=ebx, 635/629 insns; body unchanged): direct
// negative-first `middle` without `real_point3d_set`, `cross3f_staged` on `perpendicular` alone, and `cross3f_staged`
// on `side` alone all tie `326` (`2896 B, 635 insns`, same code); `vector3f_add` + `*= 0.5f` `middle` scores `461`
// (`2871 B, 629/629 insns`, matching `vector3f_add` + `vector3f_scale` `middle`), and pairing `vector3f_add` +
// `vector3f_scale` `middle` with `vector3f_scale` exits scores `574` (`2882/2882 B, 634 insns`, still flipping
// `projected` `y` before `x`); `vector3f_scale` on both average exits alone scores `611` (`2909 B, 640 insns`, same
// `611` with `vector3f` sums or with `s_shapes` replacing `s_camera_shapes_16a8e0`; + `vector3f_add` on both
// `vector3f` tallies `649` at `2933 B, fr=0xb958, +0x1`); match-only positive-first `middle` (either via
// `real_point3d_set` or direct) drops `326 -> 213` (`2864/2882 B, fr=0xb964, cur=ebx, 627/629 insns`, NOT kept: sum
// operand order is match-only; + both-arm `separation` and `vector3f_scale` exits `582` at `2885 B`). Body unchanged
// at 326.
// AC800, output last at 0x120790. The direct normal as in 0x17fd20 scores 461, both crosses staged with
// that field 460. Candidate displacement via vector3d_from_points3d and either basis_dot_xzy or dot3f 619
// (i,k,j as retail but frame 0xb958). Both squares via dot3f or the clamped square via basis_dot_xzy 209.
// Both averages via vector3f_scale 581, real_point3d_set 209, coordinate loops 603, floating divisors 589
// (2882 bytes but 631/629 instructions). Tallies via vector3f_add 282 or real_point3d_set 268.
// Passing vector3f_scale results to the rays 213. The file's point_along_vector_1696d0 on projection and
// candidate 209, on all three misses at unit scale or all five offsets 205 (negative ray exact, edge z load
// now folded too). All five via vector3f_add_scaled 205. All five offsets with direct normal 462.
// Both separation arms explicit 204 (empty loop and rows 311-324 exact), one nearest square 574, nearest
// as default 219, conditional in the radius test 208. With all five point offsets, nearest as default 215,
// both arms or conditional 200 (same 2863 bytes). NOT kept, the 200s need either the zero initializer
// moved into the inside arm or a repeated inside test. The independent gains of five and four fall short.
// M3 lane GB r195 (24 untried compiled fast trials across 2 batches on the 326 base with all 7 matched peers 0x1689b0,
// 0x1696d0, 0x1697c0, 0x16a440, 0x120790, 0x2469b0 and 0x17a380 MATCH every run, plus 0xc2d00 in the 8-peer control,
// 0 caveats on 0x16a8e0; control 326 at 2896/2882 B, +0x2e, fr=0xb964, cur=ebx, 635/629 insns; body unchanged): on the
// 326 base (16 trials), an a-first `i,j,k` cross, a b-first `i,j,k` cross, a b.k*a.j-first `i,j,k` cross,
// `vector3f_add_scaled` on `projected` and `candidate`, and `real_point3d_set` on both average exits all tie `326`
// (`2896 B, 635 insns`, same code); a staged b-first-i cross (`2896 B`) and `point_offset_along_vector` (`t=1.0f`) on
// all three ray-miss fallbacks (`2895 B`) each score `325`; `nearest_squared_local = FLT_MAX` ahead of `projected`
// drops `326 -> 313` (`2896 B, 635 insns`, NOT kept: statement order is match-only); `vector3f_add` +
// `scale_particle_vector_2b(0.5f)` `middle` `461` (`2871 B, 629/629 insns`, same tail-merge and +2 `perpendicular`
// insns as `vector3f_scale`); `vector3f_add` on both tallies alone `490` (`2880 B, 631 insns`); `distance3d` for
// `available` `516` (`2904 B`); `point2f const &` vertex/next refs `576` (`2898 B, fr=0xb960, cur=ebp`);
// `basis_dot_xzy - plane.d` `distance` `595` (`2891 B, fr=0xb958`); `normalize_inline` alone `605` (`2909 B`);
// `vector3d_from_points3d` + `dot3f(&step, &edge)` `along` `617` (`2895 B, fr=0xb958`); `*out = sum` +
// `scale_particle_vector_2b(1/count)` exits `627` (`2924 B`). On match-only order leads (8 trials): interleaved
// `edge_count`/`edge_radius`/`face_count`/`face_radius` + early `nearest_squared_local` + both-arm `separation` drops
// `326 -> 307` (`2896 B, 635 insns`, NOT kept: declaration/statement order is match-only), matching entry and
// loop-bottom reloads verbatim; adding `inside = true` ahead of `projected` drops to `304` (`2896 B, 635 insns`, same
// `304` with `0.5f * (negative + positive)` and `real_point3d_set` exits; NOT kept: match-only order); pairing `307`
// with `vector3f_add` + `vector3f_scale` `middle` and the a-first / b-first / staged b-first-i crosses scores
// `447`/`447`/`446` (`2871`/`2872 B, 629/629 insns`); pairing `304` with positive-first `real_point3d_set` `middle`
// drops to `191` (`2864/2882 B, fr=0xb964, cur=ebx, 627/629 insns`, matching ~240 consecutive tail instructions through
// the outer loop back-edge except 6 second-ray scale lines, NOT kept: declaration/statement/sum-operand order is
// match-only; + `point2f const &` vertex/next refs `574` at `2848 B, fr=0xb960, cur=ebp`). Body unchanged at 326.
// M3 lane 16 r294 (fast screens with 0x1689b0, 0x1696d0, 0x1697c0, 0x16a440, 0x120790, 0x2469b0, 0x17a380 and 0xc2d00
// MATCH each run; control 326 at 2896 B): a `point2f const &` for the first vertex only 521 (2908 B, frame 0xb964,
// cursor still in EBX), the same taken ahead of the next index 521; for the second vertex only 576 (2898 B, frame
// 0xb960, cursor in retail's EBP), the same code as with both vertices, and with the first taken ahead of the index
// 576. So the second vertex's reference alone moves the cursor to EBP and drops the four frame bytes. The next index
// wrapped by a comparison in place of `%` 622 (2915 B). Body unchanged.
// Score 209 (was 326): 0x120790 takes its output last, which 0x17dd80 needs to match. The reorder alone is 516 here. With it: the middle point
// as positive + negative, the prism normal through a pointer for the edge x normal cross, dot3f(&side, &normal); each is match-only by itself.
// @retail 0x16a8e0
bool __stdcall function_16a8e0(long flags, point3f const *point, real radius,
	long ignore_object, long ignore_parent, point3f *out, real *out_radius)
{
	s_camera_shapes_16a8e0 shapes;
	bool result = false;
	if (radius > 0.0f)
	{
		point3f face_sum;
		point3f edge_sum;
		real nearest_squared_local;
		edge_sum = *g_468788;
		face_sum = *g_468788;
		long edge_count = 0;
		long face_count = 0;
		real edge_radius = radius;
		real face_radius = radius;
		function_16a440(flags, point, radius, 0.0f, 0.0f, ignore_object, ignore_parent, (s_shapes *)&shapes);
		for (long index = 0; index < shapes.counts[2]; ++index)
		{
			s_prism *prism = &shapes.prisms[index];
			real distance = plane_distance_to_point(&prism->plane, point);
			point3f projected;
			point_offset_along_vector(point, &prism->plane.n, 0.0f - distance, &projected);
			nearest_squared_local = 3.4028234663852886e+38f;
			bool inside = true;
			long count = prism->point_count > 8 ? 8 : prism->point_count;
			point3f closest;
			for (long vertex = 0; vertex < count; ++vertex)
			{
				long next = (vertex + 1) % prism->point_count;
				point3f first;
				point3f second;
				function_120790(prism->plane.n.n, (real const *)&prism->points[vertex], prism->axis, prism->side, first.n);
				function_120790(prism->plane.n.n, (real const *)&prism->points[next], prism->axis, prism->side, second.n);
				vector3f relative;
				vector3d_from_points3d(&first, &projected, &relative);
				vector3f edge;
				vector3d_from_points3d(&first, &second, &edge);
				vector3f side;
				cross3f(&edge, &relative, &side);
				if (dot3f(&side, &prism->plane.n) < 0.0f)
				{
					inside = false;
				}
				else
				{
					vector3f perpendicular;
					vector3f const *normal = &prism->plane.n;
					cross3f(&edge, normal, &perpendicular);
					real amount = 0.0f - basis_dot_xzy(&perpendicular, &relative);
					point3f candidate;
					point_offset_along_vector(&projected, &perpendicular, amount, &candidate);
					real along = (candidate.x - first.x) * edge.i +
						(candidate.z - first.z) * edge.k + (candidate.y - first.y) * edge.j;
					point3f clamped;
					if (along <= 0.0f)
						clamped = first;
					else if (along >= length_sq3f(&edge))
						clamped = second;
					else
						clamped = candidate;
					vector3f difference;
					vector3d_from_points3d(&projected, &clamped, &difference);
					real separation = length_sq3f(&difference);
					if (nearest_squared_local > separation)
					{
						nearest_squared_local = separation;
						closest = clamped;
					}
				}
			}
			real separation = 0.0f;
			if (inside)
				closest = projected;
			else
				separation = nearest_squared_local;
			if (radius * radius > separation)
			{
				vector3f direction;
				point3f positive;
				point3f negative;
				s_ray_shape_result hit;
				s_ray_shape_result face_hit;
				bool use_normal = true;
				if (!(fabs(distance) < 0.01f && inside))
				{
					vector3d_from_points3d(point, &closest, &direction);
					if (normalize3d(&direction) > 0.01f)
						use_normal = false;
				}
				if (use_normal)
				{
					vector3f ray;
					vector3f_scale(&prism->plane.n, radius, &ray);
					if (function_2469b0((s_shapes *)&shapes, point, &ray, &face_hit))
						positive = face_hit.position;
					else
						vector3f_add((vector3f const *)point, &ray, (vector3f *)&positive);
					negative = *point;
				}
				else
				{
					vector3f ray;
					vector3f_scale(&direction, radius, &ray);
					if (function_2469b0((s_shapes *)&shapes, point, &ray, &hit))
						positive = hit.position;
					else
						vector3f_add((vector3f const *)point, &ray, (vector3f *)&positive);
					vector3f_scale(&direction, 0.0f - radius, &ray);
					if (function_2469b0((s_shapes *)&shapes, point, &ray, &hit))
						negative = hit.position;
					else
						vector3f_add((vector3f const *)point, &ray, (vector3f *)&negative);
				}
				point3f middle;
				real_point3d_set(&middle, (positive.x + negative.x) * 0.5f, (positive.y + negative.y) * 0.5f,
					(positive.z + negative.z) * 0.5f);
				vector3f half;
				vector3d_from_points3d(&positive, &middle, &half);
				real available = magnitude3d(&half);
				if (use_normal)
				{
					face_sum.x += middle.x;
					face_sum.y += middle.y;
					face_sum.z += middle.z;
					if (face_radius > available) face_radius = available;
					++face_count;
				}
				else
				{
					edge_sum.x += middle.x;
					edge_sum.y += middle.y;
					edge_sum.z += middle.z;
					if (edge_radius > available) edge_radius = available;
					++edge_count;
				}
			}
		}
		if (face_count > 0)
		{
			out->x = face_sum.x / face_count;
			out->y = face_sum.y / face_count;
			out->z = face_sum.z / face_count;
			*out_radius = face_radius;
			result = true;
		}
		else if (edge_count > 0)
		{
			out->x = edge_sum.x / edge_count;
			out->y = edge_sum.y / edge_count;
			out->z = edge_sum.z / edge_count;
			*out_radius = edge_radius;
			result = true;
		}
		else
		{
			*out = *point;
			*out_radius = radius;
		}
	}
	else
	{
		*out = *point;
		*out_radius = radius;
	}
	return result;
}

s_object_masks_storage g_object_masks_storage;
