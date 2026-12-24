// @flags /O2 /arch:SSE /Gr
/* The collision queries of the game: what a line hits first, whether a point is in something solid, and which
   shapes lie within a sphere. A query covers the level itself, its fog planes, the instances of its geometry
   and the objects, as its flags ask. */

#include "object_masks_storage.h"
#include "partition_colliding_storage.h"
#include "projection_storage.h"
#include "base_definitions.h"
#include "segment_sphere.h"
#include "globals.h"
#include "real_math_types.h"
#include "vehicle_ray.h"
#include "vector_products.h"
#include "normalize3d.h"

#define FLAG(bit) (1 << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

/* The flags of a query:
   0x1         the level itself
   0x2         the fog planes
   0x4         the instances of the level's geometry
   0x8         the objects
   0x1fff0     the types of objects, one bit each, from 0x10 for bipeds (type 0) to 0x10000 for creatures (12)
   0x20000     not the children of an object
   0x40000     require pathfinding for objects and, when the index block is present, instances
   0x80000     not the objects that object_set_collision_exclusion has marked
   0x100000    not the bipeds whose body is depleted
   0x200000    skip crates with flag bit 1, which crate_create can set from the tag or physics model
   0x400000    skip bipeds with state bit 3, copied from bit 1 of the biped definition
   0x800000    surfaces where the line goes from open into solid space
   0x1000000   surfaces where the line goes from solid into open space
   0x2000000   not the surfaces with open space on both sides
   0x4000000   not the surfaces with surface flag 2
   0x8000000   not the breakable surfaces (surface flag 8)
   0x10000000  any hit will do: stop at the first one found
   0x20000000  try to move the hit point into open space if its leaf differs from the expected leaf
   0x40000000  only objects with lightmap models */

/* the surfaces of a collision BSP; the byte flags of a surface are the lowest byte of flags */
struct s_collision_surface_entry
{
	byte unknown0[4];
	dword flags;
};

/* a section of the level's geometry (0xc8 bytes), whose collision BSP is at +0x70 */
struct s_collision_result_view
{
	byte unknown00[0x98];
	long surface_count;
	s_collision_surface_entry *surfaces;
};

/* The pathfinding data of the level. indices has two shorts for each instance; the first is NONE if there is
   nothing for the instance. */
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

// Tells whether an instance of the level's geometry (surface_index) takes part in a query. Its section
// (result) must have collision surfaces, and the last of them must not have the surface flag 0x10.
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
		s_match_globals_collision_view *globals = (s_match_globals_collision_view *)g_loaded_level_section;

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

// Takes the flags for the line test of a single BSP out of those of a query: 0x800000 to 0x10000000 become
// the bits 0 to 5.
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

// Returns the bits of collision_object_flags that rule an object out of a query with these flags.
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
	dword is_excluded : 1;
	dword bit21 : 1;
	dword has_pathfinding : 1;
	dword unknown_bits23 : 8;
	dword has_lightmap_models : 1;
	byte unknown008[4];
	long next_object;
	long first_child_index;
	byte unknown014[0x40 - 0x14];
	point3f center;
	real radius;
	byte unknown050[0xaa - 0x50];
	char type;
	byte unknown0ab[0x10a - 0xab];
	word unknown10a_bits0 : 2;
	word body_depleted : 1;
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

// Tells whether an object takes part in a query. Objects that are hidden (bit 0 at +4) or about to be deleted
// (header flag 0x10) never do. observed is there to match the original's code.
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
			!((flags & 0x80000) && TEST_FIELD_BIT(observed->is_excluded)) &&
			!((flags & 0x40000) && !TEST_FIELD_BIT(observed->has_pathfinding)) &&
			!((flags & 0x40000000) && !TEST_FIELD_BIT(observed->has_lightmap_models)))
		{
			if (type == 0)
			{
				if (!((flags & 0x100000) && TEST_FIELD_BIT(object->body_depleted)) && !((flags & 0x400000) && TEST_FIELD_BIT(object->bit348_3)))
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

// Returns the reasons for which queries leave an object out. They are kept with the object in each cluster,
// to be compared with collision_flags_to_object_flags. Bit 0 is hidden or about to be deleted, 1 marked by
// object_set_collision_exclusion, 2 without pathfinding, 3 without lightmap models, 4 a biped whose body is
// depleted, 5 and 6 the bipeds and the crates that query flags 0x400000 and 0x200000 leave out.
// @retail 0x16b430
word collision_object_flags(long object_index)
{
	s_collision_object_header *header = &((s_collision_object_header *)g_object_headers->data)[object_index & 0xffff];
	s_collision_object *object = header->object;
	long type = object->type;
	word result = 0;

	if ((header->flags & 0x10) || (*(dword *)((byte *)object + 4) & 1))
	{
		result = 1;
	}
	SET_FLAG(result, 1, TEST_FIELD_BIT(object->is_excluded));
	SET_FLAG(result, 2, !TEST_FIELD_BIT(object->has_pathfinding));
	if (!TEST_FIELD_BIT(object->has_lightmap_models))
	{
		result |= FLAG(3);
	}
	if (type == 0)
	{
		SET_FLAG(result, 4, TEST_FIELD_BIT(object->body_depleted));
		SET_FLAG(result, 5, TEST_FIELD_BIT(object->bit348_3));
	}
	else if (type == 0xb)
	{
		SET_FLAG(result, 6, TEST_FIELD_BIT(object->bit12c_1));
	}
	return result;
}

/* The collision model of an object: tag_a is its model, tag_b the collision model, region_permutations the permutation
   of each region and matrices_by_node the transforms of the nodes. */
struct s_lookup
{
	long handle;
	void *tag_a;
	void *tag_b;
	void *region_permutations;
	void *matrices_by_node;

	bool initialize(long object_handle);
};

struct s_table_holder;
void *collision_model_object_resolve_bsp_key(s_table_holder *holder, dword position);

bool collision_model_is_point_inside(s_lookup *lookup, point3f const *point);
bool object_or_parent_hidden(long object_index);

// Tells whether a point lies inside the collision model of an object, of its children or of the objects that
// follow it in the list. skip_test leaves out the tests of the flags and of the bounding sphere, for those
// that follow too.
// @retail 0x168e20
bool __stdcall collision_point_inside_objects(long object_index, bool skip_test, dword flags,
	point3f const *point, long ignore_object_index, long ignore_object_index2)
{
	do
	{
		s_collision_object_header *header = &((s_collision_object_header *)g_object_headers->data)[object_index & 0xffff];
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
			if (lookup_pointer->initialize(object_index) && collision_model_is_point_inside(lookup_pointer, point))
				return true;
		}
		if (!(flags & 0x20000))
		{
			long child = object->first_child_index;
			if (child != NONE && !object_or_parent_hidden(child) &&
				collision_point_inside_objects(child, false, flags, point, ignore_object_index, ignore_object_index2))
				return true;
		}
	next:
		object_index = object->next_object;
	} while (object_index != NONE);
	return false;
}

struct s_slot_entry_list;
extern s_slot_entry_list *g_structure_collision_bsp;

/* the part of a collision result that tells which BSP was hit; position is the packed key of an object's
   BSP */
struct s_collision_reference
{
	long type;
	byte unknown04[0x3c - 0x4];
	long permutation_index;
	long object_handle;
	byte unknown44[4];
	dword position;
};

struct s_structure_section_bsp_view
{
	byte unknown00[0x70];
	byte data[0xc8 - 0x70];
};

struct s_structure_instance_section_index
{
	byte unknown00[0x34];
	short section_index;
	byte unknown36[0x58 - 0x36];
};

struct s_structure_instance_sections_view
{
	byte unknown000[0x13c];
	s_structure_section_bsp_view *sections;
	byte unknown140[4];
	s_structure_instance_section_index *permutations;
};

// Returns the collision BSP that a result refers to: that of the level (type 1), of an instance's section (3)
// or of an object's collision model (4). It is null for the other types.
// @retail 0x168ce0
inline void *collision_reference_get_data(s_collision_reference const *reference)
{
	void *result = NULL;

	switch (reference->type)
	{
	case 1:
		result = g_structure_collision_bsp;
		break;
	case 3:
	{
		s_structure_instance_sections_view *bsp = (s_structure_instance_sections_view *)g_loaded_level_section;

		result = bsp->sections[bsp->permutations[reference->permutation_index].section_index].data;
		break;
	}
	case 4:
	{
		s_lookup lookup;

		if (lookup.initialize(reference->object_handle))
		{
			result = collision_model_object_resolve_bsp_key((s_table_holder *)&lookup, reference->position);
		}
		break;
	}
	}
	return result;
}

struct s_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);
point3f *matrix4x3_unapply_point(transform4x3f const *matrix, point3f const *point, point3f *out);

struct s_collision_geometry_instance;
struct s_collision_instances_view
{
	byte unknown000[0x13c];
	byte *sections;
	byte unknown140[4];
	struct s_collision_geometry_instance *instances;
};

/* an instance of the level's geometry: its place, its section and its bounding sphere */
struct s_collision_geometry_instance
{
	transform4x3f matrix;
	short section_index;
	byte unknown36[0x3c - 0x36];
	point3f center;
	real radius;
	byte unknown4c[0x58 - 0x4c];
};

// Tells whether a point lies in the solid space of an instance of the level's geometry.
// @retail 0x168d60
bool collision_point_inside_instance(long instance_index, point3f const *point, dword flags)
{
	bool result = false;
	s_collision_instances_view *bsp = (s_collision_instances_view *)g_loaded_level_section;
	s_collision_geometry_instance *instance = &bsp->instances[instance_index];
	byte *section = bsp->sections + instance->section_index * 0xc8;

	if (collision_surface_test((s_collision_result_view const *)section, instance_index, flags))
	{
		vector3f delta;

		vector3d_from_points3d(point, &instance->center, &delta);
		if (delta.j * delta.j + delta.k * delta.k + delta.i * delta.i <= instance->radius * instance->radius)
		{
			point3f local_point;

			matrix4x3_unapply_point(&instance->matrix, point, &local_point);
			if (bsp3d_find_leaf((s_bsp3d *)(section + 0x70), 0, &local_point) == NONE)
				result = true;
		}
	}
	return result;
}

/* A surface found by the line test of a BSP, in the space of that BSP. In flags, which holds the plane index,
   the bit 0x8000 tells that the surface faces against its plane. */
struct s_collision_surface_hit
{
	long fraction;
	plane3f const *plane;
	long leaf_index;
	long surface_index;
	dword flags;
	byte surface_flags;
	byte breakable_index;
	short material_index;
};

/* the surface part of a collision result */
struct s_collision_result_surface_view
{
	byte unknown00[4];
	long fraction;
	byte unknown08[0x28 - 0x8];
	plane3f plane;
	byte unknown38[0x4c - 0x38];
	long leaf_index;
	long surface_index;
	dword flags;
	byte surface_flags;
	byte breakable_index;
	short material_index;
};

static inline vector3f *transform4x3f_apply_normal(transform4x3f const *matrix, vector3f const *vector, vector3f *out)
{
	real x = vector->i, y = vector->j, z = vector->k;
	out->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	out->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	out->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
	return out;
}

/* Turns a plane around: the normal and the distance change their signs. */
PRIVATE __forceinline void plane_flip(plane3f const *plane, plane3f *out)
{
	out->i = 0.0f - plane->i;
	out->j = 0.0f - plane->j;
	out->k = 0.0f - plane->k;
	out->d = 0.0f - plane->d;
}

// Puts a surface that was hit into a collision result. matrix brings its plane into the world and is null if
// it is there already. The plane is turned around if the surface faces against it.
// @retail 0x168b40
void collision_result_set_surface(s_collision_result_surface_view *result, s_collision_surface_hit const *surface, transform4x3f const *matrix)
{
	result->fraction = surface->fraction;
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
			plane_flip(&result->plane, &result->plane);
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
	result->leaf_index = surface->leaf_index;
	result->surface_index = surface->surface_index;
	result->flags = surface->flags;
	result->surface_flags = surface->surface_flags;
	result->breakable_index = surface->breakable_index;
	result->material_index = surface->material_index;
}

/* where a point is: the leaf, the cluster and the structure */
struct s_collision_location
{
	long leaf_index;
	short cluster_index;
	short bsp_index;
};

/* The result of a query. type is what was hit: 0 nothing, 1 the level, 2 a fog plane, 3 an instance of the
   level's geometry, 4 an object. t is the fraction of the line. instance_index is the fog plane that was hit,
   and geometry_instance_index the instance; the indices of what was not hit are NONE. For an object,
   hit_region_index holds the region and the node as shorts and then the packed key of the BSP.
   bsp_surface_reference holds the leaf, the surface and the plane index, bsp_surface_flags the surface's
   flags and its breakable surface number, and bsp_surface_index its material. */
struct s_collision_test_result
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
	long geometry_instance_index;
	long struck_object_index;
	byte hit_region_index[0x4c - 0x44];
	long bsp_surface_reference[3];
	byte bsp_surface_flags[2];
	short bsp_surface_index;
};

/* what collision_bsp_trace_segment gives: the hit, with the fields of s_collision_surface_hit, and the leaves
   that the line went through */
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

/* the parts of the level that the queries read */
struct s_structure_collision_material
{
	byte unknown00[8];
	short material_type;
	byte unknown0a[0x14 - 0xa];
};

struct s_collision_leaf_view
{
	short cluster_index;
	byte unknown02[6];
};

struct s_level_fog_plane_material
{
	byte unknown00[2];
	short material_type;
	plane3f plane;
	byte unknown14[0x18 - 0x14];
};

struct s_collision_cluster_view
{
	byte unknown00[0x70];
	char instanced_plane_reference;
	byte unknown71[0x98 - 0x71];
	long instance_count;
	short *instances;
	byte unknowna0[0xb0 - 0xa0];
};

struct s_structure_collision_view
{
	byte unknown00[0x10];
	s_structure_collision_material *materials;
	byte unknown14[0x30 - 0x14];
	s_collision_leaf_view *leaves;
	byte unknown34[0x68 - 0x34];
	s_level_fog_plane_material *instanced_planes;
	byte unknown6c[0xa0 - 0x6c];
	s_collision_cluster_view *clusters;
};

/* What a cluster keeps of an object in it: its type, the bits of collision_object_flags and its bounding
   sphere. */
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
bool collision_bsp_trace_segment(dword test_flags, s_slot_entry_list *bsp, s_collision_bsp_test_vector_result *result, real maximum_t,
	long maximum_leaf_count, byte const *intact_surface_mask, point3f const *point, vector3f const *vector);
bool collision_trace_cluster_instances(long cluster_index, point3f const *point, vector3f const *vector, dword flags,
	dword test_flags, s_collision_test_result *result);
long cluster_first_collidable_object(long cluster_index, s_object_cluster_reference **reference, s_object_cluster_iterator *iterator);
long cluster_next_collidable_object(s_object_cluster_reference **reference, s_object_cluster_iterator *iterator);
bool __stdcall collision_trace_object_chain(long object_index, bool a, dword flags, dword test_flags, point3f const *point,
	vector3f const *vector, long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);

/* the hit of collision_model_trace_segment, as s_collision_bsp_test_vector_result has it */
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

bool collision_model_trace_segment(s_lookup *lookup, long flags, point3f const *point,
	vector3f const *direction, s_lookup_ray_result *result);
short *object_lookup_model_material(long object_index, long region_index, short *material);

// Tests a line against an object, its children and the objects that follow it in the list, and changes the
// result for each nearer hit. The material comes from the object's model. When a is true, the whole list
// skips the object filters and bounding sphere tests. Recursive calls for children still run both tests.
// @retail 0x169510
bool __stdcall collision_trace_object_chain(long object_index, bool a, dword flags, dword test_flags, point3f const *point,
	vector3f const *vector, long ignore_object_index, long ignore_unit_index, s_collision_test_result *result)
{
	bool found = false;
	s_lookup lookup;
	s_lookup_ray_result hit;
	short material[2];
	do
	{
		s_collision_object_header *header = &((s_collision_object_header *)g_object_headers->data)[object_index & 0xffff];
		s_collision_object *object = header->object;
		s_collision_object *saved_object = object;
		if (a || (collision_object_test(object_index, header, object, flags, ignore_object_index, ignore_unit_index) &&
			segment_intersects_sphere(point, vector, (point3f const *)((byte *)object + 0x40), *(real *)((byte *)object + 0x4c))))
		{
			s_lookup *lookup_pointer = &lookup;
			if (lookup_pointer->initialize(object_index) && collision_model_trace_segment(lookup_pointer, test_flags, point, vector, &hit) && result->t > hit.hit.t)
			{
				result->type = 4;
				short *material_type = (short *)&result->material_type;
				*material_type = *object_lookup_model_material(lookup.handle, hit.hit.surface_index, &material[1]);
				result->instance_index = NONE;
				result->geometry_instance_index = NONE;
				*(short *)result->hit_region_index = hit.item;
				*(short *)(result->hit_region_index + 2) = hit.node;
				*(dword *)(result->hit_region_index + 4) = hit.position;
				result->struck_object_index = object_index;
				collision_result_set_surface((s_collision_result_surface_view *)result, (s_collision_surface_hit const *)&hit.hit,
					(transform4x3f const *)lookup.matrices_by_node + hit.node);
				found = true;
				if (flags & 0x10000000) goto done;
			}
			if (!(flags & 0x20000))
			{
				long child_index = *(long *)((byte *)saved_object + 0x10);
				if (child_index != NONE && collision_trace_object_chain(child_index, false, flags, test_flags, point, vector,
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
extern short g_scenario_loaded_structure;
void location_find_for_position(s_location *location, point3f const *point);

PRIVATE inline void collision_location_set_none(s_collision_location *location)
{
	location->leaf_index = NONE;
	location->cluster_index = NONE;
	location->bsp_index = g_scenario_loaded_structure;
}

PRIVATE inline void point_at_line_fraction(point3f const *point, vector3f const *vector, real t, point3f *result)
{
	result->x = vector->i * t + point->x;
	result->y = vector->j * t + point->y;
	result->z = vector->k * t + point->z;
}

// Tests a line against one object, its children and those that follow it in the list, unless the object or
// its parent is hidden. The result gets the point and the location of the hit, or those of the line's end.
// @retail 0x1696d0
bool collision_trace_single_object(long flags, s_biped_ground_collision *output, long object_index,
	point3f const *point, vector3f const *vector, long ignore_object_index, long ignore_unit_index)
{
	/* Written this way to match the original's code. */
	point3f const *const *point_reference = &point;
	s_collision_test_result *collision = (s_collision_test_result *)output;
	collision->type = 0;
	collision->t = 1.0f;
	collision_location_set_none(&collision->start_location);
	collision_location_set_none(&collision->end_location);
	bool found = false;
	collision->instance_index = NONE;
	collision->geometry_instance_index = NONE;
	collision->struck_object_index = NONE;
	if ((flags & 8) && !(flags & 0x1fff0)) flags |= 0x1fff0;
	if (!object_or_parent_hidden(object_index) &&
		collision_trace_object_chain(object_index, false, flags, collision_flags_to_test_flags(flags),
			*point_reference, vector, ignore_object_index, ignore_unit_index, collision))
		found = true;
	point_at_line_fraction(*point_reference, vector, collision->t, &collision->point);
	location_find_for_position((s_location *)&collision->end_location, &collision->point);
	return found;
}

struct s_location;
void location_find_for_position(s_location *location, point3f const *point);

extern short g_scenario_loaded_structure;
extern short g_surface_material_none;
extern byte *g_breakable_surface_state;
#include "cluster_marks_storage.h"
#include "instance_marks_storage.h"
extern s_bsp3d *g_structure_bsp3d;

static inline long collision_leaf_cluster(long leaf_index)
{
	long result;

	if (leaf_index != NONE)
	{
		result = ((s_structure_collision_view *)g_loaded_level_section)->leaves[leaf_index].cluster_index;
	}
	else
	{
		result = NONE;
	}
	return result;
}

struct s_scenario_fog_entry_view
{
	byte unknown00[0xc];
	short material;
	byte unknown0e[2];
};

struct s_scenario_fog_palette_view
{
	byte unknown000[0x34c];
	s_scenario_fog_entry_view *materials;
};

// Tells whether a point, the start of ray, lies in something solid: outside the level or, as the flags ask,
// behind a fog plane that has a material, inside an instance or inside an object. A cluster can also lie in
// fog as a whole. Unlike collision_trace_line, it finds no objects unless the flags name their types. The
// inline is there to match the original's code.
// @retail 0x168f40
inline bool __stdcall collision_point_is_inside_solid(long flags, s_vehicle_ray const *ray,
	long ignore_object_index, long ignore_object_index2)
{
	bool result = false;
	point3f const *point = &ray->point;
	long leaf = bsp3d_find_leaf(g_structure_bsp3d, 0, (point3f *)point);
	if (leaf == NONE)
		result = true;
	else if ((flags & 2) || (flags & 0xc))
	{
		s_structure_collision_view *bsp = (s_structure_collision_view *)g_loaded_level_section;
		long cluster_index = bsp->leaves[leaf].cluster_index;
		if (flags & 2)
		{
			s_collision_cluster_view *cluster = &bsp->clusters[cluster_index];
			if (cluster->instanced_plane_reference != NONE)
			{
				char reference = cluster->instanced_plane_reference;
				if (reference & 0x80)
				{
					s_level_fog_plane_material *entry = &bsp->instanced_planes[reference & 0x7f];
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
				else if (((s_scenario_fog_palette_view *)g_scenario)->materials[reference & 0x7f].material != NONE)
					result = true;
			}
		}
		if ((flags & 4) && !result)
		{
			s_collision_cluster_view *cluster = &bsp->clusters[cluster_index];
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
			for (long object_index = cluster_first_collidable_object(cluster_index, &reference, &iterator);
				object_index != NONE; object_index = cluster_next_collidable_object(&reference, &iterator))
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
						collision_point_inside_objects(object_index, true, flags, point, ignore_object_index, ignore_object_index2))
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

// Traces the full displacement vector and returns the nearest hit, or any hit with 0x10000000.
// The result point is the hit point or the segment end. If neither bit in 0x1800000 is set, both apply.
// Object queries default to all types when the type mask is empty.
// @retail 0x1697c0
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *collision)
{
	vector3f const * *vector_reference = &vector;
	point3f const * *point_reference = &point;
	s_structure_collision_view *bsp;
	bool result = false;
	dword test_flags;
	s_collision_bsp_test_vector_result bsp_result;
	bsp = (s_structure_collision_view *)g_loaded_level_section;

	if (!(flags & 0x1800000))
	{
		flags |= 0x1800000;
	}
	collision->t = 1.0f;
	collision->type = 0;
	collision_location_set_none(&collision->start_location);
	collision_location_set_none(&collision->end_location);
	collision->instance_index = NONE;
	collision->geometry_instance_index = NONE;
	collision->struck_object_index = NONE;
	test_flags = collision_flags_to_test_flags(flags);
	if (collision_bsp_trace_segment(test_flags, g_structure_collision_bsp, &bsp_result, 3.4028235e38f, 0x100, g_breakable_surface_state + g_scenario_loaded_structure * 0x20 + 1, (*point_reference),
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
			material_type = &g_surface_material_none;
		}
		collision->material_type = *material_type;
		collision->instance_index = NONE;
		collision->geometry_instance_index = NONE;
		collision->struck_object_index = NONE;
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

		/* The locations come from the first and last recorded level leaves. A closer hit in a cluster
		   can shorten the trace without changing the end location. */
		leaf_index = bsp_result.leaves[0];
		collision->start_location.leaf_index = leaf_index;
		collision->start_location.cluster_index = (short)collision_leaf_cluster(leaf_index);
		collision->start_location.bsp_index = g_scenario_loaded_structure;
		leaf_index = bsp_result.leaves[bsp_result.leaf_count - 1];
		collision->end_location.leaf_index = leaf_index;
		collision->end_location.cluster_index = (short)collision_leaf_cluster(leaf_index);
		collision->end_location.bsp_index = g_scenario_loaded_structure;

		if ((flags & 0xe) && (!result || !(flags & 0x10000000)))
		{
			long leaf;

			/* Visit stamps skip repeated clusters, instances and object entries in the cluster lists. */
			g_cluster_marks_storage.current_cluster_stamp++;
			g_cluster_marks_storage.is_cluster_walk_active = true;
			if (flags & 4)
			{
				g_cluster_marks_storage.current_instance_stamp++;
				g_cluster_marks_storage.is_instance_walk_active = true;
			}
			if (flags & 8)
			{
				g_object_masks_storage.stamp++;
				g_object_masks_storage.active = true;
				if (!(flags & 0x1fff0))
				{
					flags |= 0x1fff0;
				}
			}
			for (leaf = 0; leaf < bsp_result.leaf_count; leaf++)
			{
				long cluster_index = collision_leaf_cluster(bsp_result.leaves[leaf]);

				if (g_cluster_marks_storage.cluster_visit_stamps[(short)cluster_index] == g_cluster_marks_storage.current_cluster_stamp)
				{
					continue;
				}
				g_cluster_marks_storage.cluster_visit_stamps[(short)cluster_index] = g_cluster_marks_storage.current_cluster_stamp;
				s_collision_cluster_view *cluster = &bsp->clusters[cluster_index];

				if (flags & 2)
				{
					long reference = cluster->instanced_plane_reference;

					if ((char)reference != NONE && (reference & 0x80))
					{
						long plane_index = cluster->instanced_plane_reference & 0x7f;
						s_level_fog_plane_material *instanced_plane = &bsp->instanced_planes[plane_index];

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
											plane_flip(&collision->plane, &collision->plane);
										}
										collision->instance_index = plane_index;
										collision->geometry_instance_index = NONE;
										collision->struck_object_index = NONE;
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
					if (collision_trace_cluster_instances(cluster_index, (*point_reference), (*vector_reference), flags, test_flags, collision))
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

					for (object_index = cluster_first_collidable_object(cluster_index, &reference, &iterator); object_index != NONE;
						object_index = cluster_next_collidable_object(&reference, &iterator))
					{
						long object_mark_index = object_index & 0xffff;

						if (g_object_masks_storage.marks[object_mark_index] == g_object_masks_storage.stamp)
						{
							continue;
						}
						g_object_masks_storage.marks[object_mark_index] = g_object_masks_storage.stamp;
						if ((type_mask & (1 << reference->type)) && !(reference->flags & object_flags) &&
							segment_intersects_sphere((*point_reference), (*vector_reference), &reference->center, reference->radius) &&
							object_index != ignore_object_index && object_index != ignore_unit_index &&
							collision_trace_object_chain(object_index, true, flags, test_flags, (*point_reference), (*vector_reference), ignore_object_index,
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
				g_object_masks_storage.active = false;
			}
			if (flags & 4)
			{
				g_cluster_marks_storage.is_instance_walk_active = false;
			}
			g_cluster_marks_storage.is_cluster_walk_active = false;
		}
	}

	point_at_line_fraction((*point_reference), (*vector_reference), collision->t, &collision->point);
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
		/* Rounding can put the point behind the surface or into another leaf. Then it moves 1/4096 unit along
		   the plane's normal, and if that does not bring it into open space, back along the line in steps that
		   change the plane distance by 1/4096 unit. For a parallel line each step is 1/32 of the line.
		   The instance or object BSP is searched with the world point, without a transform. */
		if ((collision->end_location.leaf_index == NONE ||
			bsp3d_find_leaf(g_structure_bsp3d, 0, &collision->point) == collision->end_location.leaf_index) &&
			(!surface_bsp || collision->bsp_surface_reference[0] == NONE ||
			bsp3d_find_leaf(surface_bsp, 0, &collision->point) == collision->bsp_surface_reference[0]))
		{
			goto done;
		}

		point_at_line_fraction(&collision->point, (vector3f const *)&collision->plane, 0.000244140625f, &collision->point);
		location_find_for_position((s_location *)&collision->end_location, &collision->point);
		if (collision->end_location.leaf_index == NONE ||
			surface_bsp && bsp3d_find_leaf(surface_bsp, 0, &collision->point) == NONE)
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
				point_at_line_fraction((*point_reference), (*vector_reference), collision->t, &collision->point);
				location_find_for_position((s_location *)&collision->end_location, &collision->point);
			}
			while (!(collision->t <= 0.0f) && (collision->end_location.leaf_index == NONE ||
				surface_bsp && bsp3d_find_leaf(surface_bsp, 0, &collision->point) == NONE));
		}
	}

done:
	return result;
}

bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);

/* Written this way to match the original's code. */
__declspec(noinline) bool collision_trace_between_points(long flags, point3f const *point0, point3f const *point1, long ignore_object_index,
	long ignore_unit_index, s_collision_test_result *result);

/* The same as collision_trace_line, for the line from point0 to point1. */
// @retail 0x16a040
bool collision_trace_between_points(long flags, point3f const *point0, point3f const *point1, long ignore_object_index,
	long ignore_unit_index, s_collision_test_result *result)
{
	vector3f vector;

	vector.i = point1->x - point0->x;
	vector.j = point1->y - point0->y;
	vector.k = point1->z - point0->z;
	return collision_trace_line(flags, point0, &vector, ignore_object_index, ignore_unit_index, result);
}

bool collision_trace_instance(long object_index, dword flags, dword test_flags, point3f const *point, vector3f const *vector,
	s_collision_test_result *collision);

/* Written this way to match the original's code. */
__declspec(noinline) bool collision_test_vector_object(dword flags, s_collision_test_result *collision,
	long object_index, point3f const *point, vector3f const *vector);

/* Tests a line against one instance of the level's geometry, whose index is object_index. The result gets the
   point and the location of the hit, or those of the line's end. */
// @retail 0x169430
bool collision_test_vector_object(dword flags, s_collision_test_result *collision, long object_index,
	point3f const *point, vector3f const *vector)
{
	/* Written this way to match the original's code. */
	point3f const *const *point_reference = &point;
	collision->type = 0;
	collision->t = 1.0f;
	collision_location_set_none(&collision->start_location);
	collision_location_set_none(&collision->end_location);
	bool found = false;
	collision->instance_index = NONE;
	collision->geometry_instance_index = NONE;
	collision->struck_object_index = NONE;
	if ((flags & 8) && !(flags & 0x1fff0)) flags |= 0x1fff0;
	if (collision_trace_instance(object_index, flags, collision_flags_to_test_flags(flags), *point_reference, vector, collision))
		found = true;
	point_at_line_fraction(*point_reference, vector, collision->t, &collision->point);
	location_find_for_position((s_location *)&collision->end_location, &collision->point);
	return found;
}

real vector3f_normalize_get_length(vector3f *v);

/* Moves a point toward another until something is in the way, and stops 0.01 units before that. Returns
   false, without a result, if the place of the hit is in no cluster. The query leaves out bipeds whose body
   is depleted and surfaces with surface flag 2. */
// @retail 0x16a7c0
bool collision_move_point_until_blocked(point3f const *from, point3f const *to, long ignore_object_index,
	long ignore_unit_index, point3f *result)
{
	vector3f vector;
	s_collision_test_result collision;
	bool moved;

	vector.i = to->x - from->x;
	vector.j = to->y - from->y;
	collision.material_type = NONE;
	moved = false;
	vector.k = to->z - from->z;
	if (collision_trace_line(0x2490000f, from, &vector, ignore_object_index, ignore_unit_index, &collision))
	{
		if (collision.end_location.cluster_index != NONE)
		{
			vector3f direction;

			direction.i = from->x - collision.point.x;
			direction.j = from->y - collision.point.y;
			direction.k = from->z - collision.point.z;
			vector3f_normalize_get_length(&direction);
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

void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
byte *breakable_surface_intact_mask(long index);
/* what a sphere touches in a BSP: surfaces, edges, vertices and leaves, at most 256 of each */
struct s_bsp_index_list { long count; long indices[256]; };
struct s_bsp_sphere_hits
{
    s_bsp_index_list field_0, field_404, field_808, touched_leaves;
};
bool collision_bsp_sphere_gather_hits(s_bsp3d const *bsp, short count, dword const *mask,
    point3f const *point, real radius, s_bsp_sphere_hits *hits);
struct s_collision_bsp_feature_hits;
struct s_collision_bsp_geometry;
struct s_collision_shape_buffer;
void collision_bsp_expand_sphere_hits(s_collision_bsp_feature_hits const *hits, s_collision_bsp_geometry const *source,
    transform4x3f const *matrix, real height, real thickness,
    long object_index, long position, s_collision_shape_buffer *collection);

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

/* Translation affects the start of the sweep but leaves its displacement unchanged. */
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

// Adds the shapes of the surfaces, edges and vertices of an instance that lie within a sphere (point and
// radius). height and thickness are the length and the radius of the upright capsule that is to be tested
// against them. query_radius is there to match the original's code.
// @retail 0x16a0a0
void collision_gather_instance_shapes(long instance_index, dword flags, point3f const *point, real radius,
    real height, real thickness, s_collision_shape_buffer *collection)
{
    real const &query_radius = radius;
    s_collision_instances_view *bsp = (s_collision_instances_view *)g_loaded_level_section;
    s_collision_geometry_instance *instance = &bsp->instances[instance_index];
    byte *section = bsp->sections + instance->section_index * 0xc8;
    if (collision_surface_test((s_collision_result_view const *)section, instance_index, flags))
    {
        real extent = instance->radius + query_radius;
        real dx = instance->center.x - point->x;
        real dy = instance->center.y - point->y;
        real dz = instance->center.z - point->z;
        real distance_squared = dz * dz;
        distance_squared += dx * dx;
        distance_squared += dy * dy;
        if (distance_squared <= extent * extent)
        {
            transform4x3f inverse;
            matrix4x3_invert(&instance->matrix, &inverse);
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
            s_bsp_sphere_hits hits;
            s_bsp3d const *geometry = (s_bsp3d const *)(section + 0x70);
            if (collision_bsp_sphere_gather_hits(geometry, 8, (dword const *)breakable_surface_intact_mask(instance_index),
                &local_point, scale * query_radius, &hits))
                collision_bsp_expand_sphere_hits((s_collision_bsp_feature_hits const *)&hits, (s_collision_bsp_geometry const *)geometry,
                    &instance->matrix, height, thickness, NONE, NONE, collection);
        }
    }
}

// Tests a line against one instance of the level's geometry and changes the result only for a hit nearer than
// the one it holds. The instance's broken surfaces are left out.
// @retail 0x1691a0
bool collision_trace_instance(long instance_index, dword flags, dword test_flags, point3f const *point,
    vector3f const *vector, s_collision_test_result *collision)
{
    bool found = false;
    s_collision_instances_view *bsp = (s_collision_instances_view *)g_loaded_level_section;
    s_collision_geometry_instance *instance = &bsp->instances[instance_index];
    byte *section = bsp->sections + instance->section_index * 0xc8;
    if (collision_surface_test((s_collision_result_view const *)section, instance_index, flags) &&
        segment_intersects_sphere(point, vector, &instance->center, instance->radius))
    {
        transform4x3f inverse;
        matrix4x3_invert(&instance->matrix, &inverse);
        point3f local_point;
        vector3f local_vector;
        sweep_transform_point(&inverse, point, &local_point);
        sweep_transform_vector(&inverse, vector, &local_vector);
        s_collision_bsp_test_vector_result hit;
        if (collision_bsp_trace_segment(test_flags, (s_slot_entry_list *)(section + 0x70), &hit, collision->t,
            8, breakable_surface_intact_mask(instance_index), &local_point, &local_vector))
        {
            collision->type = 3;
            short surface_index = hit.surface_index;
            short const *material_type;
            if (surface_index != NONE)
                material_type = &((s_structure_collision_view *)g_loaded_level_section)->materials[surface_index].material_type;
            else
                material_type = &g_surface_material_none;
            collision->material_type = *material_type;
            collision->instance_index = NONE;
            collision->geometry_instance_index = instance_index;
            collision->struck_object_index = NONE;
            collision_result_set_surface((s_collision_result_surface_view *)collision, (s_collision_surface_hit const *)&hit, &instance->matrix);
            found = true;
        }
    }
    return found;
}

void __stdcall biped_get_collision_capsule(long object_index, point3f *center, real *height, real *radius);
struct s_line_list;
void collision_add_vertical_capsule(real height, real radius, s_line_list *list, long a, long b, long c,
    byte d, byte e, point3f const *position, short f);
bool __stdcall collision_model_gather_sphere_hits(s_lookup *lookup, point3f const *point, real radius,
    real height, real thickness, s_collision_shape_buffer *collection);

// Adds the shapes of an object, of its children and of the objects that follow it in the list, as far as they
// lie within a sphere. A biped gives its capsule; a vehicle, scenery, machine, control or crate gives its
// collision model; other types give nothing. height and thickness are as in collision_gather_instance_shapes.
// @retail 0x16a280
void __stdcall collision_gather_object_shapes(long object_index, dword flags, point3f const *point,
    real radius, real height, real thickness, long ignore_object_index, long ignore_object_index2,
    s_collision_shape_buffer *collection)
{
    do
    {
        s_collision_object_header *header = &((s_collision_object_header *)g_object_headers->data)[object_index & 0xffff];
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
                    biped_get_collision_capsule(object_index, &center, &object_height, &object_radius);
                    center.z += object_height;
                    collision_add_vertical_capsule(object_height + height, object_radius + thickness,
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
                        collision_model_gather_sphere_hits(lookup_pointer, point, radius, height, thickness, collection);
                    break;
                }
                default:
                    break;
                }
                if (!(flags & 0x20000) && object->first_child_index != NONE)
                    collision_gather_object_shapes(object->first_child_index, flags, point, radius, height, thickness,
                        ignore_object_index, ignore_object_index2, collection);
            }
        }
        object_index = object->next_object;
    }
    while (object_index != NONE);
}

struct s_shapes;
/* the start of a shape collection: the numbers of its spheres, cylinders and prisms */
struct s_shape_counts
{
    short count[3];
};

#include <xmmintrin.h>
#include <string.h>

/* Returns the object at *next in a cluster's list of objects, and moves *next to the one after it; NONE at
   the end. It fetches the following entry into the cache ahead of time. */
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

// Collects the shapes of the level (0x1), the instances (0x4) and the objects (0x8) that lie within a sphere
// around position; extent is its radius, to which 1/16 is added. height and radius are the length and the
// radius of the upright capsule that is to be tested against the shapes. Returns false if there are none.
// @retail 0x16a440
bool __stdcall collision_gather_shapes_in_sphere(dword flags, point3f const *position, real extent, real height,
    real radius, long ignore_object, long ignore_parent, s_shapes *shapes)
{
    s_shape_counts *counts = (s_shape_counts *)shapes;
    *counts = s_shape_counts();
    dword test_world = flags & 1;
    byte query_requested = test_world;
    query_requested = query_requested || (flags & 0xc);
    if (query_requested)
    {
        s_bsp_sphere_hits hits;
        extent += 0.0625f;
        bool found = collision_bsp_sphere_gather_hits((s_bsp3d *)g_structure_collision_bsp, 256,
            (dword const *)(g_breakable_surface_state + g_scenario_loaded_structure * 32 + 1), position, extent, &hits);
        if (found && test_world)
            collision_bsp_expand_sphere_hits((s_collision_bsp_feature_hits const *)&hits, (s_collision_bsp_geometry const *)g_structure_collision_bsp,
                0, height, radius, NONE, NONE, (s_collision_shape_buffer *)shapes);
        if ((hits.touched_leaves.count > 0 && (flags & 4)) || (flags & 8))
        {
            ++g_cluster_marks_storage.current_cluster_stamp;
            g_cluster_marks_storage.is_cluster_walk_active = true;
            if (flags & 4) { ++g_cluster_marks_storage.current_instance_stamp; g_cluster_marks_storage.is_instance_walk_active = true; }
            if (flags & 8)
            {
                ++g_object_masks_storage.stamp;
                g_object_masks_storage.active = true;
                if (!(flags & 0x1fff0)) flags |= 0x1fff0;
            }
            s_structure_collision_view *bsp = (s_structure_collision_view *)g_loaded_level_section;
            for (long leaf = 0; leaf < hits.touched_leaves.count; ++leaf)
            {
                long cluster = collision_leaf_cluster(hits.touched_leaves.indices[leaf]);
                if (g_cluster_marks_storage.cluster_visit_stamps[(short)cluster] == g_cluster_marks_storage.current_cluster_stamp) continue;
                g_cluster_marks_storage.cluster_visit_stamps[(short)cluster] = g_cluster_marks_storage.current_cluster_stamp;
                if (flags & 4)
                {
                    s_collision_cluster_view *entry = &bsp->clusters[cluster];
                    for (long i = 0; i < entry->instance_count; i++)
                    {
                        long instance = entry->instances[i];
                        if (g_cluster_marks_storage.instance_visit_stamps[(short)instance] == g_cluster_marks_storage.current_instance_stamp) continue;
                        g_cluster_marks_storage.instance_visit_stamps[(short)instance] = g_cluster_marks_storage.current_instance_stamp;
                        collision_gather_instance_shapes(instance, flags, position, extent, height, radius,
                            (s_collision_shape_buffer *)shapes);
                    }
                }
                if (flags & 8)
                {
                    long next = ((long *)g_partition_colliding_storage.cluster_first_data_references)[(short)cluster];
                    for (long object = shape_cluster_next((s_record_pool *)g_partition_colliding_storage.data_references, &next); object != NONE;
                        object = shape_cluster_next((s_record_pool *)g_partition_colliding_storage.data_references, &next))
                    {
                        long index = object & 0xffff;
                        if (g_object_masks_storage.marks[index] == g_object_masks_storage.stamp) continue;
                        g_object_masks_storage.marks[index] = g_object_masks_storage.stamp;
                        collision_gather_object_shapes(object, flags, position, extent, height, radius,
                            ignore_object, ignore_parent, (s_collision_shape_buffer *)shapes);
                    }
                }
            }
            if (flags & 8) g_object_masks_storage.active = false;
            if (flags & 4) g_cluster_marks_storage.is_instance_walk_active = false;
            g_cluster_marks_storage.is_cluster_walk_active = false;
        }
    }
    return counts->count[0] != 0 || counts->count[1] != 0 || counts->count[2] != 0;
}

struct s_shape_header
{
	long unknown00;
	long bsp_key;
	long surface_index;
	byte surface_flags;
	byte breakable_index;
	short material_index;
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
/* a shape collection; field_8 is the room for the spheres and the cylinders */
struct s_collision_shape_collection
{
	short counts[3];
	byte field_6[2];
	byte field_8[0x4c00];
	s_prism prisms[256];
};
bool collision_trace_shapes(s_shapes const *shapes, point3f const *start,
	vector3f const *direction, s_ray_shape_result *result);

real *plane_unproject_point(real const *plane, real const *point, short axis, byte side, real *out);
real magnitude3d(vector3f const *v);

// Fits a sphere by tracing from its center against nearby shapes. The new center is the average of the
// free segments' midpoints and the radius is half the shortest segment. A nonpositive radius or no
// qualifying prism leaves the sphere unchanged and returns false.
// @retail 0x16a8e0
bool __stdcall collision_fit_sphere_in_free_space(long flags, point3f const *point, real radius,
	long ignore_object, long ignore_parent, point3f *out, real *out_radius)
{
	s_collision_shape_collection shapes;
	bool result = false;
	if (radius > 0.0f)
	{
		point3f face_sum;
		point3f edge_sum;
		edge_sum = *g_real_math_origin3d;
		face_sum = *g_real_math_origin3d;
		long edge_count = 0;
		real edge_radius = radius;
		long face_count = 0;
		real face_radius = radius;
		collision_gather_shapes_in_sphere(flags, point, radius, 0.0f, 0.0f, ignore_object, ignore_parent, (s_shapes *)&shapes);
		for (long index = 0; index < shapes.counts[2]; ++index)
		{
			s_prism *prism = &shapes.prisms[index];
			bool inside = true;
			real distance = plane_distance_to_point(&prism->plane, point);
			point3f projected;
			real nearest_squared = 3.4028234663852886e+38f;
			real offset = 0.0f - distance;
			point_offset_along_vector(point, &prism->plane.n, offset, &projected);
			long point_count = prism->point_count;
			long count = point_count > 8 ? 8 : point_count;
			point3f closest;
			for (long vertex = 0; vertex < count; ++vertex)
			{
				long next = (vertex + 1) % prism->point_count;
				point3f first;
				point3f second;
				plane_unproject_point(prism->plane.n.n, (real const *)&prism->points[vertex], prism->axis, prism->side, first.n);
				plane_unproject_point(prism->plane.n.n, (real const *)&prism->points[next], prism->axis, prism->side, second.n);
				vector3f relative;
				vector3d_from_points3d(&first, &projected, &relative);
				vector3f edge;
				vector3d_from_points3d(&first, &second, &edge);
				vector3f side;
				cross3f_staged(&edge, &relative, &side);
				real facing = dot3f(&side, &prism->plane.n);
				if (facing < 0.0f)
				{
					inside = false;
				}
				else
				{
					vector3f perpendicular;
					vector3f const *normal = &prism->plane.n;
					cross3f(&edge, normal, &perpendicular);
					point3f candidate;
					point_offset_along_vector(&projected, &perpendicular, 0.0f - dot3f(&perpendicular, &relative), &candidate);
					vector3f travelled;
					vector3d_from_points3d(&first, &candidate, &travelled);
					real along = dot3f(&travelled, &edge);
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
					if (nearest_squared > separation)
					{
						nearest_squared = separation;
						closest = clamped;
					}
				}
			}
			real separation;
			if (inside)
			{
				closest = projected;
				separation = 0.0f;
			}
			else
				separation = nearest_squared;
			// This test uses separation in the plane and ignores the center's distance from the plane.
			if (radius * radius > separation)
			{
				vector3f direction;
				point3f positive;
				point3f negative;
				bool use_normal = true;
				if (!(fabs(distance) < 0.01f && inside))
				{
					vector3d_from_points3d(point, &closest, &direction);
					if (normalize3d(&direction) > 0.01f)
						use_normal = false;
				}
				// Within 0.01 units of the chosen point, trace only along the outward normal.
				// If any such segments exist, they alone determine the fit.
				if (use_normal)
				{
					vector3f ray;
					s_ray_shape_result face_hit;
					vector3f_assign(&ray, prism->plane.n.i * radius, prism->plane.n.j * radius, prism->plane.n.k * radius);
					if (collision_trace_shapes((s_shapes *)&shapes, point, &ray, &face_hit))
						positive = face_hit.position;
					else
						vector3f_add((vector3f const *)point, &ray, (vector3f *)&positive);
					negative = *point;
				}
				else
				{
					vector3f ray;
					s_ray_shape_result hit;
					vector3f_scale(&direction, radius, &ray);
					if (collision_trace_shapes((s_shapes *)&shapes, point, &ray, &hit))
						positive = hit.position;
					else
						vector3f_add((vector3f const *)point, &ray, (vector3f *)&positive);
					vector3f_scale(&direction, 0.0f - radius, &ray);
					if (collision_trace_shapes((s_shapes *)&shapes, point, &ray, &hit))
						negative = hit.position;
					else
						vector3f_add((vector3f const *)point, &ray, (vector3f *)&negative);
				}
				point3f middle;
				point3f_midpoint(&positive, &negative, &middle);
				vector3f half;
				vector3d_from_points3d(&positive, &middle, &half);
				real available = magnitude3d(&half);
				if (use_normal)
				{
					vector3f_add((vector3f const *)&face_sum, (vector3f const *)&middle, (vector3f *)&face_sum);
					if (face_radius > available) face_radius = available;
					++face_count;
				}
				else
				{
					vector3f_add((vector3f const *)&edge_sum, (vector3f const *)&middle, (vector3f *)&edge_sum);
					if (edge_radius > available) edge_radius = available;
					++edge_count;
				}
			}
		}
		if (face_count > 0)
		{
			vector3f_scale((vector3f const *)&face_sum, 1.0f / face_count, (vector3f *)out);
			*out_radius = face_radius;
			result = true;
		}
		else if (edge_count > 0)
		{
			vector3f_scale((vector3f const *)&edge_sum, 1.0f / edge_count, (vector3f *)out);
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
