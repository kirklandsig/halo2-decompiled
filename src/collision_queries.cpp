// @flags /O2 /arch:SSE /Gr
/* The collision queries of the game: what a line hits first, whether a point is in something solid, and which
   shapes lie within a sphere. A query covers the level itself, its fog planes, the instances of its geometry
   and the objects, as its flags ask. */

#include "collision_flags.h"
#include "object_kinds.h"
#include "object_masks_storage.h"
#include "collision_model_lookup.h"
#include "collision_result.h"
#include "object_datum.h"
#include "partition_colliding_storage.h"
#include "projection_storage.h"
#include "base_definitions.h"
#include "segment_sphere.h"
#include "globals.h"
#include "real_math_types.h"
#include "vehicle_ray.h"
#include "vector_products.h"
#include "normalize3d.h"

#include "collision_object_containment.h"
#include "object_queries.h"
#include "breakable_surface_groups.h"
#include "structure_cluster_portals.h"
#include "matrix_products.h"
#include "collision_bsp_queries.h"
#include "collision_cluster_trace.h"
#include "object_transforms.h"
#include "collision_model_segment_trace.h"
#include "damage.h"
#include "structure_location.h"
#include "breakable_surface_state.h"
#include "collision_queries.h"
#include "render_light_setup.h"
#include "matrix4x3.h"
#include "collision_bsp_shapes.h"
#include "bipeds.h"
#include "ctf_assault.h"
#include "collision_shape_tests.h"
#include "polygon_clip_and_projection.h"
#include "fullscreen_passes.h"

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
   0x4000000   not the surfaces with surface mask 0x2 (bit 1)
   0x8000000   not the breakable surfaces (mask 0x8, bit 3)
   0x10000000  any hit will do: stop at the first one found
   0x20000000  try to move the hit point into open space if its leaf differs from the expected leaf
   0x40000000  only objects with lightmap models */

/* What a collision query hit, stored in s_collision_test_result::type. */
enum e_collision_result_type
{
	_collision_result_none = 0,
	_collision_result_level = 1,
	_collision_result_fog_plane = 2,
	_collision_result_instance = 3,
	_collision_result_object = 4
};

/* The three shape arrays in s_collision_shape_collection, in the order of its counts. */
enum e_collision_shape_type
{
	_collision_shape_sphere = 0,
	_collision_shape_cylinder = 1,
	_collision_shape_prism = 2,
	k_collision_shape_type_count = 3
};

/* Slots of s_collision_test_result::bsp_surface_reference and bsp_surface_flags. */
enum
{
	_collision_bsp_ref_leaf = 0,
	_collision_bsp_ref_surface = 1,
	_collision_bsp_ref_plane = 2,
	_collision_bsp_flags_surface = 0,
	_collision_bsp_flags_breakable_index = 1
};

enum
{
	k_structure_breakable_surface_limit = 256,
	k_instance_breakable_surface_limit = 8,
	k_breakable_surface_none = 0xff
};

/* Bit indices for the single-BSP test flags built by collision_flags_to_test_flags. */
#define k_collision_test_entering_solid_bit 0
#define k_collision_test_leaving_solid_bit 1
#define k_collision_test_skip_two_sided_bit 2
#define k_collision_test_skip_surface_mask_2_bit 3
#define k_collision_test_skip_breakable_bit 4
#define k_collision_test_any_hit_bit 5

/* Bit indices for the per-object exclusion mask built by collision_object_flags. */
#define k_collision_object_hidden_or_deleting_bit 0
#define k_collision_object_excluded_bit 1
#define k_collision_object_no_pathfinding_bit 2
#define k_collision_object_no_lightmap_bit 3
#define k_collision_object_depleted_biped_bit 4
#define k_collision_object_marked_biped_bit 5
#define k_collision_object_marked_crate_bit 6

#define k_datum_index_mask 0xffff
#define k_bsp_key_node_index_mask 0xff
#define k_object_header_pending_deletion_flag 0x10
#define k_object_hidden_flag 1
#define k_collision_surface_non_collidable_flag 0x10
#define k_bsp_plane_flipped_flag 0x8000
#define k_fog_reference_plane_flag 0x80
#define k_fog_reference_index_mask 0x7f
#define k_pathfinding_instance_stride 2
#define k_instance_section_collision_bsp_offset 0x70
#define k_structure_breakable_surface_mask_bytes 0x20
#define k_breakable_surface_state_masks_offset 1

#define k_real_max 3.4028234663852886e+38f
#define k_real_epsilon 0.0001f
#define k_collision_hit_point_nudge_distance 0.000244140625f
#define k_collision_hit_point_parallel_step 0.03125f
#define k_collision_blocked_point_clearance 0.01f
#define k_collision_sphere_query_padding 0.0625f

/* the surfaces of a collision BSP; the byte flags of a surface are the lowest byte of flags */
struct s_collision_surface_entry
{
	byte unknown0[4];
	dword flags;
};

/* a section of the level's geometry (0xc8 bytes), whose collision BSP is at +0x70 */
struct s_instance_collision_section_view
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

struct s_structure_collision_pathfinding_view
{
	byte unknown00[0xc4];
	long block_count;
	s_collision_index_block *blocks;
};

// A section needs a collidable last surface and k_collision_require_pathfinding_flag also requires an
// instance pathfinding entry.
// @retail 0x1689b0
bool collision_instance_passes_filter(s_instance_collision_section_view const *section, long instance_index, dword flags)
{
	bool valid = true;

	if (section->surface_count <= 0 || (section->surfaces[section->surface_count - 1].flags & k_collision_surface_non_collidable_flag))
	{
		valid = false;
	}
	else if (flags & k_collision_require_pathfinding_flag)
	{
		s_structure_collision_pathfinding_view *structure = (s_structure_collision_pathfinding_view *)g_loaded_level_section;

		if (structure->block_count > 0 && structure->blocks)
		{
			s_collision_index_block *block = structure->blocks;

			if (instance_index < 0 || instance_index >= block->count || block->indices[instance_index * k_pathfinding_instance_stride] == NONE)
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

	SET_FLAG(result, k_collision_test_entering_solid_bit, TEST_FLAG(flags, k_collision_entering_solid_bit));
	SET_FLAG(result, k_collision_test_leaving_solid_bit, TEST_FLAG(flags, k_collision_leaving_solid_bit));
	SET_FLAG(result, k_collision_test_skip_two_sided_bit, TEST_FLAG(flags, k_collision_skip_two_sided_bit));
	SET_FLAG(result, k_collision_test_skip_surface_mask_2_bit, TEST_FLAG(flags, k_collision_skip_surface_mask_2_bit));
	SET_FLAG(result, k_collision_test_skip_breakable_bit, TEST_FLAG(flags, k_collision_skip_breakable_bit));
	SET_FLAG(result, k_collision_test_any_hit_bit, TEST_FLAG(flags, k_collision_any_hit_bit));
	return result;
}

// Returns the bits of collision_object_flags that rule an object out of a query with these flags.
// @retail 0x16b500
word collision_flags_to_object_flags(dword flags)
{
	word result = 0;

	SET_FLAG(result, k_collision_object_hidden_or_deleting_bit, true);
	SET_FLAG(result, k_collision_object_excluded_bit, TEST_FLAG(flags, k_collision_skip_excluded_bit));
	SET_FLAG(result, k_collision_object_no_pathfinding_bit, TEST_FLAG(flags, k_collision_require_pathfinding_bit));
	SET_FLAG(result, k_collision_object_no_lightmap_bit, TEST_FLAG(flags, k_collision_require_lightmap_bit));
	SET_FLAG(result, k_collision_object_depleted_biped_bit, TEST_FLAG(flags, k_collision_skip_depleted_bipeds_bit));
	SET_FLAG(result, k_collision_object_marked_biped_bit, TEST_FLAG(flags, k_collision_skip_marked_bipeds_bit));
	SET_FLAG(result, k_collision_object_marked_crate_bit, TEST_FLAG(flags, k_collision_skip_marked_crates_bit));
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
	dword is_hidden : 1;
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
	long ignore_object_index, long other_ignored_object_index)
{
	bool result = false;
	s_collision_object const volatile *observed = object;

	if (object_index != ignore_object_index && object_index != other_ignored_object_index &&
		!(header->flags & k_object_header_pending_deletion_flag) &&
		!(((s_object_common_datum *)object)->object_flags & k_object_hidden_flag))
	{
		word type = header->type;

		if ((flags & (1 << (type + k_collision_biped_bit))) &&
			!((flags & k_collision_skip_excluded_flag) && TEST_FIELD_BIT(observed->is_excluded)) &&
			!((flags & k_collision_require_pathfinding_flag) && !TEST_FIELD_BIT(observed->has_pathfinding)) &&
			!((flags & k_collision_require_lightmap_flag) && !TEST_FIELD_BIT(observed->has_lightmap_models)))
		{
			if (type == _object_kind_biped)
			{
				if (!((flags & k_collision_skip_depleted_bipeds_flag) && TEST_FIELD_BIT(object->body_depleted)) &&
					!((flags & k_collision_skip_marked_bipeds_flag) && TEST_FIELD_BIT(object->bit348_3)))
				{
					result = true;
				}
			}
			else if (type != _object_kind_crate || !((flags & k_collision_skip_marked_crates_flag) && TEST_FIELD_BIT(object->bit12c_1)))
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
// depleted, 5 and 6 the bipeds and the crates that k_collision_skip_marked_bipeds_flag and
// k_collision_skip_marked_crates_flag leave out.
// @retail 0x16b430
word collision_object_flags(long object_index)
{
	s_collision_object_header *header = &((s_collision_object_header *)g_object_headers->data)[object_index & k_datum_index_mask];
	s_collision_object *object = header->object;
	long type = object->type;
	word result = 0;

	if ((header->flags & k_object_header_pending_deletion_flag) ||
		(((s_object_common_datum *)object)->object_flags & k_object_hidden_flag))
	{
		result = FLAG(k_collision_object_hidden_or_deleting_bit);
	}
	SET_FLAG(result, k_collision_object_excluded_bit, TEST_FIELD_BIT(object->is_excluded));
	SET_FLAG(result, k_collision_object_no_pathfinding_bit, !TEST_FIELD_BIT(object->has_pathfinding));
	if (!TEST_FIELD_BIT(object->has_lightmap_models))
	{
		result |= FLAG(k_collision_object_no_lightmap_bit);
	}
	if (type == _object_kind_biped)
	{
		SET_FLAG(result, k_collision_object_depleted_biped_bit, TEST_FIELD_BIT(object->body_depleted));
		SET_FLAG(result, k_collision_object_marked_biped_bit, TEST_FIELD_BIT(object->bit348_3));
	}
	else if (type == _object_kind_crate)
	{
		SET_FLAG(result, k_collision_object_marked_crate_bit, TEST_FIELD_BIT(object->bit12c_1));
	}
	return result;
}

// Tells whether a point lies inside the collision model of an object, of its children or of the objects that
// follow it in the list. skip_test leaves out the tests of the flags and of the bounding sphere, for those
// that follow too.
// @retail 0x168e20
bool __stdcall collision_point_inside_objects(long object_index, bool skip_test, dword flags,
	point3f const *point, long ignore_object_index, long other_ignored_object_index)
{
	do
	{
		s_collision_object_header *header = &((s_collision_object_header *)g_object_headers->data)[object_index & k_datum_index_mask];
		s_collision_object *object = header->object;
		if (!skip_test)
		{
			if (!collision_object_test(object_index, header, object, flags, ignore_object_index, other_ignored_object_index))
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
			s_collision_model_lookup lookup;
			s_collision_model_lookup *lookup_pointer = &lookup;
			if (lookup_pointer->initialize(object_index) && collision_model_is_point_inside(lookup_pointer, point))
				return true;
		}
		if (!(flags & k_collision_skip_children_flag))
		{
			long child = object->first_child_index;
			if (child != NONE && !object_or_parent_hidden(child) &&
				collision_point_inside_objects(child, false, flags, point, ignore_object_index, other_ignored_object_index))
				return true;
		}
	next:
		object_index = object->next_object;
	}
	while (object_index != NONE);
	return false;
}

/* the part of a collision result that tells which BSP was hit; position is the packed key of an object's
   BSP */
struct s_collision_reference
{
	long type;
	byte unknown04[0x3c - 0x4];
	long geometry_instance_index;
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
	s_structure_instance_section_index *instances;
};

// Returns the collision BSP that a result refers to: the level, an instance's section, or an object's
// collision model. It is null for the other result types.
// @retail 0x168ce0
inline void *collision_reference_get_data(s_collision_reference const *reference)
{
	void *result = NULL;

	switch (reference->type)
	{
	case _collision_result_level:
		result = g_structure_collision_bsp;
		break;
	case _collision_result_instance:
	{
		s_structure_instance_sections_view *bsp = (s_structure_instance_sections_view *)g_loaded_level_section;

		result = bsp->sections[bsp->instances[reference->geometry_instance_index].section_index].data;
		break;
	}
	case _collision_result_object:
	{
		s_collision_model_lookup lookup;

		if (lookup.initialize(reference->object_handle))
		{
			result = collision_model_object_resolve_bsp_key((s_table_holder *)&lookup, reference->position);
		}
		break;
	}
	}
	return result;
}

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
	byte *section = bsp->sections + instance->section_index * (long)sizeof(s_structure_section_bsp_view);

	if (collision_instance_passes_filter((s_instance_collision_section_view const *)section, instance_index, flags))
	{
		vector3f delta;

		vector3d_from_points3d(point, &instance->center, &delta);
		if (delta.j * delta.j + delta.k * delta.k + delta.i * delta.i <= instance->radius * instance->radius)
		{
			point3f local_point;

			matrix4x3_unapply_point(&instance->matrix, point, &local_point);
			if (bsp3d_find_leaf((s_bsp3d *)(section + k_instance_section_collision_bsp_offset), 0, &local_point) == NONE)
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
		if (surface->flags & k_bsp_plane_flipped_flag)
		{
			plane_flip(&result->plane, &result->plane);
		}
	}
	else if (surface->flags & k_bsp_plane_flipped_flag)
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
	char fog_plane_reference;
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
	s_level_fog_plane_material *fog_planes;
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
bool __stdcall collision_trace_object_chain(long object_index, bool skip_test, dword flags, dword test_flags, point3f const *point,
	vector3f const *vector, long ignore_object_index, long other_ignored_object_index, s_collision_test_result *result);

struct s_lookup_ray_result
{
	dword bsp_key;
	short node_index;
	short region_index;
	s_bsp_trace_result hit;
};

// Tests a line against an object, its children and the objects that follow it in the list, and changes the
// result for each nearer hit. The material comes from the object's model. When skip_test is true, the whole list
// skips the object filters and bounding sphere tests. Recursive calls for children still run both tests.
// @retail 0x169510
bool __stdcall collision_trace_object_chain(long object_index, bool skip_test, dword flags, dword test_flags, point3f const *point,
	vector3f const *vector, long ignore_object_index, long other_ignored_object_index, s_collision_test_result *result)
{
	bool found = false;
	s_collision_model_lookup lookup;
	s_lookup_ray_result hit;
	short material[2];
	do
	{
		s_collision_object_header *header = &((s_collision_object_header *)g_object_headers->data)[object_index & k_datum_index_mask];
		s_collision_object *object = header->object;
		s_collision_object *saved_object = object;
		if (skip_test || (collision_object_test(object_index, header, object, flags, ignore_object_index, other_ignored_object_index) &&
			segment_intersects_sphere(point, vector, &((s_object_common_datum *)object)->world_bounding_sphere_center, ((s_object_common_datum *)object)->world_bounding_sphere_radius)))
		{
			s_collision_model_lookup *lookup_pointer = &lookup;
			if (lookup_pointer->initialize(object_index) && collision_model_trace_segment(lookup_pointer, test_flags, point, vector, &hit) && result->t > hit.hit.fraction)
			{
				result->type = _collision_result_object;
				short *material_type = (short *)&result->material_type;
				*material_type = *object_lookup_model_material(lookup.object_index, hit.hit.material_index, &material[1]);
				result->fog_plane_index = NONE;
				result->geometry_instance_index = NONE;
				result->region_index = hit.region_index;
				result->node_index = hit.node_index;
				*(dword *)(result->hit_region_index + 4) = hit.bsp_key;
				result->struck_object_index = object_index;
				collision_result_set_surface((s_collision_result_surface_view *)result, (s_collision_surface_hit const *)&hit.hit,
					(transform4x3f const *)lookup.matrices_by_node + hit.node_index);
				found = true;
				if (flags & k_collision_any_hit_flag)
					goto done;
			}
			if (!(flags & k_collision_skip_children_flag))
			{
				long child_index = ((s_object_common_datum *)saved_object)->first_child_index;
				if (child_index != NONE && collision_trace_object_chain(child_index, false, flags, test_flags, point, vector,
					ignore_object_index, other_ignored_object_index, result))
				{
					found = true;
					if (flags & k_collision_any_hit_flag)
						goto done;
				}
			}
		}
		object_index = ((s_object_common_datum *)saved_object)->next_sibling_index;
	}
	while (object_index != NONE);
done:
	return found;
}

struct s_biped_ground_collision;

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
	point3f const *point, vector3f const *vector, long ignore_object_index, long other_ignored_object_index)
{
	/* Written this way to match the original's code. */
	point3f const *const *point_reference = &point;
	s_collision_test_result *collision = (s_collision_test_result *)output;
	collision->type = _collision_result_none;
	collision->t = 1.0f;
	collision_location_set_none(&collision->start_location);
	collision_location_set_none(&collision->end_location);
	bool found = false;
	collision->fog_plane_index = NONE;
	collision->geometry_instance_index = NONE;
	collision->struck_object_index = NONE;
	if ((flags & k_collision_with_objects_flag) && !(flags & k_collision_object_types_mask))
		flags |= k_collision_object_types_mask;
	if (!object_or_parent_hidden(object_index) &&
		collision_trace_object_chain(object_index, false, flags, collision_flags_to_test_flags(flags),
			*point_reference, vector, ignore_object_index, other_ignored_object_index, collision))
		found = true;
	point_at_line_fraction(*point_reference, vector, collision->t, &collision->point);
	location_find_for_position((s_location *)&collision->end_location, &collision->point);
	return found;
}

extern short g_surface_material_none;
#include "cluster_marks_storage.h"
#include "instance_marks_storage.h"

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
	long ignore_object_index, long other_ignored_object_index)
{
	bool result = false;
	point3f const *point = &ray->point;
	long leaf = bsp3d_find_leaf(g_structure_bsp3d, 0, (point3f *)point);
	if (leaf == NONE)
		result = true;
	else if ((flags & k_collision_fog_planes_flag) || (flags & k_collision_instances_and_objects_mask))
	{
		s_structure_collision_view *bsp = (s_structure_collision_view *)g_loaded_level_section;
		long cluster_index = bsp->leaves[leaf].cluster_index;
		if (flags & k_collision_fog_planes_flag)
		{
			s_collision_cluster_view *cluster = &bsp->clusters[cluster_index];
			if (cluster->fog_plane_reference != NONE)
			{
				char reference = cluster->fog_plane_reference;
				if (reference & k_fog_reference_plane_flag)
				{
					s_level_fog_plane_material *fog_plane = &bsp->fog_planes[reference & k_fog_reference_index_mask];
					if (fog_plane->material_type != NONE)
					{
						real distance = fog_plane->plane.k * point->z;
						distance += fog_plane->plane.j * point->y;
						distance += fog_plane->plane.i * point->x;
						distance -= fog_plane->plane.d;
						if (0.0f > distance)
							result = true;
					}
				}
				else if (((s_scenario_fog_palette_view *)g_scenario)->materials[reference & k_fog_reference_index_mask].material != NONE)
					result = true;
			}
		}
		if ((flags & k_collision_instances_flag) && !result)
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
		if ((flags & k_collision_with_objects_flag) && !result)
		{
			s_object_cluster_reference *reference = NULL;
			word object_flags = collision_flags_to_object_flags(flags);
			word types = (word)(((dword)flags >> k_collision_biped_bit) & k_object_all_types_mask);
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
					if (distance <= radius * radius && object_index != ignore_object_index && object_index != other_ignored_object_index &&
						collision_point_inside_objects(object_index, true, flags, point, ignore_object_index, other_ignored_object_index))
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

// Traces the full displacement vector and returns the nearest hit, or any hit with k_collision_any_hit_flag.
// The result point is the hit point or the segment end. If neither bit in k_collision_both_directions_mask is
// set, both apply. Object queries default to all types when the type mask is empty.
// @retail 0x1697c0
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long other_ignored_object_index, s_collision_test_result *collision)
{
	/* Written this way to match the original's code. */
	vector3f const * *vector_reference = &vector;
	point3f const * *point_reference = &point;
	s_structure_collision_view *bsp;
	bool result = false;
	dword test_flags;
	s_bsp_trace_result bsp_result;
	bsp = (s_structure_collision_view *)g_loaded_level_section;

	if (!(flags & k_collision_both_directions_mask))
	{
		flags |= k_collision_both_directions_mask;
	}
	collision->t = 1.0f;
	collision->type = _collision_result_none;
	collision_location_set_none(&collision->start_location);
	collision_location_set_none(&collision->end_location);
	collision->fog_plane_index = NONE;
	collision->geometry_instance_index = NONE;
	collision->struck_object_index = NONE;
	test_flags = collision_flags_to_test_flags(flags);
	if (collision_bsp_trace_segment(test_flags, g_structure_collision_bsp, &bsp_result, k_real_max, k_structure_breakable_surface_limit,
		g_breakable_surface_state + g_scenario_loaded_structure * k_structure_breakable_surface_mask_bytes + k_breakable_surface_state_masks_offset,
		(*point_reference), (*vector_reference)) && (flags & k_collision_level_flag))
	{
		short material_index = bsp_result.material_index;
		short const *material_type;

		collision->type = _collision_result_level;
		if (material_index != NONE)
		{
			material_type = &bsp->materials[material_index].material_type;
		}
		else
		{
			material_type = &g_surface_material_none;
		}
		collision->material_type = *material_type;
		collision->fog_plane_index = NONE;
		collision->geometry_instance_index = NONE;
		collision->struck_object_index = NONE;
		collision->t = bsp_result.fraction;
		if (bsp_result.plane_index & k_bsp_plane_flipped_flag)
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
		collision->bsp_surface_reference[_collision_bsp_ref_leaf] = bsp_result.leaf_index;
		collision->bsp_surface_reference[_collision_bsp_ref_surface] = bsp_result.surface_index;
		collision->bsp_surface_reference[_collision_bsp_ref_plane] = bsp_result.plane_index;
		collision->bsp_surface_flags[_collision_bsp_flags_surface] = bsp_result.surface_flags;
		collision->bsp_surface_flags[_collision_bsp_flags_breakable_index] = bsp_result.breakable_index;
		collision->bsp_material_index = material_index;
		result = true;
	}

	if (bsp_result.leaf_count > 0)
	{
		long leaf_index;

		/* The locations come from the first and last recorded level leaves. A closer hit in a cluster
		   can shorten the trace without changing the end location. */
		leaf_index = bsp_result.leaf_indices[0];
		collision->start_location.leaf_index = leaf_index;
		collision->start_location.cluster_index = (short)collision_leaf_cluster(leaf_index);
		collision->start_location.bsp_index = g_scenario_loaded_structure;
		leaf_index = bsp_result.leaf_indices[bsp_result.leaf_count - 1];
		collision->end_location.leaf_index = leaf_index;
		collision->end_location.cluster_index = (short)collision_leaf_cluster(leaf_index);
		collision->end_location.bsp_index = g_scenario_loaded_structure;

		if ((flags & k_collision_fog_instances_and_objects_mask) && (!result || !(flags & k_collision_any_hit_flag)))
		{
			long leaf;

			/* Visit stamps skip repeated clusters, instances and object entries in the cluster lists. */
			g_cluster_marks_storage.current_cluster_stamp++;
			g_cluster_marks_storage.is_cluster_walk_active = true;
			if (flags & k_collision_instances_flag)
			{
				g_cluster_marks_storage.current_instance_stamp++;
				g_cluster_marks_storage.is_instance_walk_active = true;
			}
			if (flags & k_collision_with_objects_flag)
			{
				g_object_masks_storage.stamp++;
				g_object_masks_storage.active = true;
				if (!(flags & k_collision_object_types_mask))
				{
					flags |= k_collision_object_types_mask;
				}
			}
			for (leaf = 0; leaf < bsp_result.leaf_count; leaf++)
			{
				long cluster_index = collision_leaf_cluster(bsp_result.leaf_indices[leaf]);

				if (g_cluster_marks_storage.cluster_visit_stamps[(short)cluster_index] == g_cluster_marks_storage.current_cluster_stamp)
				{
					continue;
				}
				g_cluster_marks_storage.cluster_visit_stamps[(short)cluster_index] = g_cluster_marks_storage.current_cluster_stamp;
				s_collision_cluster_view *cluster = &bsp->clusters[cluster_index];

				if (flags & k_collision_fog_planes_flag)
				{
					long reference = cluster->fog_plane_reference;

					if ((char)reference != NONE && (reference & k_fog_reference_plane_flag))
					{
						long plane_index = cluster->fog_plane_reference & k_fog_reference_index_mask;
						s_level_fog_plane_material *fog_plane = &bsp->fog_planes[plane_index];

						if (fog_plane->material_type != NONE)
						{
							real point_distance = plane_distance_to_point(&fog_plane->plane, (*point_reference));
							real vector_distance = dot3f((*vector_reference), &fog_plane->plane.n);

							if ((point_distance > 0.0f) != (vector_distance > 0.0f))
							{
								real abs_vector_distance = (real)fabs(vector_distance);

								if (abs_vector_distance > (real)fabs(point_distance) && abs_vector_distance >= k_real_epsilon)
								{
									real t = 0.0f - point_distance / vector_distance;

									if (collision->t > t)
									{
										bool behind = 0.0f > point_distance;

										collision->type = _collision_result_fog_plane;
										collision->t = t;
										collision->material_type = fog_plane->material_type;
										collision->plane = fog_plane->plane;
										if (behind)
										{
											plane_flip(&collision->plane, &collision->plane);
										}
										collision->fog_plane_index = plane_index;
										collision->geometry_instance_index = NONE;
										collision->struck_object_index = NONE;
										result = true;
									}
								}
							}
						}
					}
					if (result && (flags & k_collision_any_hit_flag))
					{
						break;
					}
				}
				if (flags & k_collision_instances_flag)
				{
					if (collision_trace_cluster_instances(cluster_index, (*point_reference), (*vector_reference), flags, test_flags, collision))
					{
						result = true;
					}
					if (result && (flags & k_collision_any_hit_flag))
					{
						break;
					}
				}
				if (flags & k_collision_with_objects_flag)
				{
					s_object_cluster_reference *reference = NULL;
					word object_flags = collision_flags_to_object_flags(flags);
					word type_mask = (word)(((dword)flags >> k_collision_biped_bit) & k_object_all_types_mask);
					s_object_cluster_iterator iterator;
					long object_index;

					for (object_index = cluster_first_collidable_object(cluster_index, &reference, &iterator); object_index != NONE;
						object_index = cluster_next_collidable_object(&reference, &iterator))
					{
						long object_mark_index = object_index & k_datum_index_mask;

						if (g_object_masks_storage.marks[object_mark_index] == g_object_masks_storage.stamp)
						{
							continue;
						}
						g_object_masks_storage.marks[object_mark_index] = g_object_masks_storage.stamp;
						if ((type_mask & (1 << reference->type)) && !(reference->flags & object_flags) &&
							segment_intersects_sphere((*point_reference), (*vector_reference), &reference->center, reference->radius) &&
							object_index != ignore_object_index && object_index != other_ignored_object_index &&
							collision_trace_object_chain(object_index, true, flags, test_flags, (*point_reference), (*vector_reference), ignore_object_index,
								other_ignored_object_index, collision))
						{
							result = true;
						}
						if (result && (flags & k_collision_any_hit_flag))
						{
							break;
						}
					}
					if (result && (flags & k_collision_any_hit_flag))
					{
						break;
					}
				}
			}
			if (flags & k_collision_with_objects_flag)
			{
				g_object_masks_storage.active = false;
			}
			if (flags & k_collision_instances_flag)
			{
				g_cluster_marks_storage.is_instance_walk_active = false;
			}
			g_cluster_marks_storage.is_cluster_walk_active = false;
		}
	}

	point_at_line_fraction((*point_reference), (*vector_reference), collision->t, &collision->point);
	if (result && (flags & k_collision_adjust_hit_point_flag))
	{
		s_bsp3d *surface_bsp;

		if (collision->type != _collision_result_level)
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
			(!surface_bsp || collision->bsp_surface_reference[_collision_bsp_ref_leaf] == NONE ||
			bsp3d_find_leaf(surface_bsp, 0, &collision->point) == collision->bsp_surface_reference[_collision_bsp_ref_leaf]))
		{
			goto done;
		}

		point_at_line_fraction(&collision->point, (vector3f const *)&collision->plane, k_collision_hit_point_nudge_distance, &collision->point);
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
				step = k_collision_hit_point_nudge_distance / (real)fabs(normal_speed);
			}
			else
			{
				step = k_collision_hit_point_parallel_step;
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

/* Keep the point-to-point trace out of line as in the original build. */
__declspec(noinline) bool collision_trace_between_points(long flags, point3f const *point0, point3f const *point1, long ignore_object_index,
	long other_ignored_object_index, s_collision_test_result *result);

/* The same as collision_trace_line, for the line from point0 to point1. */
// @retail 0x16a040
bool collision_trace_between_points(long flags, point3f const *point0, point3f const *point1, long ignore_object_index,
	long other_ignored_object_index, s_collision_test_result *result)
{
	vector3f vector;

	vector.i = point1->x - point0->x;
	vector.j = point1->y - point0->y;
	vector.k = point1->z - point0->z;
	return collision_trace_line(flags, point0, &vector, ignore_object_index, other_ignored_object_index, result);
}

/* Keep the single-instance trace out of line as in the original build. */
__declspec(noinline) bool collision_trace_single_instance(dword flags, s_collision_test_result *collision,
	long instance_index, point3f const *point, vector3f const *vector);

/* Tests a line against one instance of the level's geometry. The result gets the
   point and the location of the hit, or those of the line's end. */
// @retail 0x169430
bool collision_trace_single_instance(dword flags, s_collision_test_result *collision, long instance_index,
	point3f const *point, vector3f const *vector)
{
	/* Written this way to match the original's code. */
	point3f const *const *point_reference = &point;
	collision->type = _collision_result_none;
	collision->t = 1.0f;
	collision_location_set_none(&collision->start_location);
	collision_location_set_none(&collision->end_location);
	bool found = false;
	collision->fog_plane_index = NONE;
	collision->geometry_instance_index = NONE;
	collision->struck_object_index = NONE;
	if ((flags & k_collision_with_objects_flag) && !(flags & k_collision_object_types_mask))
		flags |= k_collision_object_types_mask;
	if (collision_trace_instance(instance_index, flags, collision_flags_to_test_flags(flags), *point_reference, vector, collision))
		found = true;
	point_at_line_fraction(*point_reference, vector, collision->t, &collision->point);
	location_find_for_position((s_location *)&collision->end_location, &collision->point);
	return found;
}

/* Moves a point toward another until something is in the way, and stops 0.01 units before that. Returns
   false, without a result, if the place of the hit is in no cluster. The query leaves out bipeds whose body
   is depleted and surfaces with surface mask 0x2 (bit 1). */
// @retail 0x16a7c0
bool collision_move_point_until_blocked(point3f const *from, point3f const *to, long ignore_object_index,
	long other_ignored_object_index, point3f *result)
{
	vector3f vector;
	s_collision_test_result collision;
	bool moved;

	vector.i = to->x - from->x;
	vector.j = to->y - from->y;
	collision.material_type = NONE;
	moved = false;
	vector.k = to->z - from->z;
	if (collision_trace_line((k_collision_shot_mask | k_collision_skip_depleted_bipeds_flag), from, &vector, ignore_object_index, other_ignored_object_index, &collision))
	{
		if (collision.end_location.cluster_index != NONE)
		{
			vector3f direction;

			direction.i = from->x - collision.point.x;
			direction.j = from->y - collision.point.y;
			direction.k = from->z - collision.point.z;
			vector3f_normalize_get_length(&direction);
			result->x = direction.i * k_collision_blocked_point_clearance + collision.point.x;
			result->y = direction.j * k_collision_blocked_point_clearance + collision.point.y;
			result->z = direction.k * k_collision_blocked_point_clearance + collision.point.z;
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

PRIVATE __forceinline void sweep_transform_point(transform4x3f const *matrix, point3f const *point, point3f *out)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;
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
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;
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
	real height, real thickness, s_collision_shape_collection *collection)
{
	real const &query_radius = radius;
	s_collision_instances_view *bsp = (s_collision_instances_view *)g_loaded_level_section;
	s_collision_geometry_instance *instance = &bsp->instances[instance_index];
	byte *section = bsp->sections + instance->section_index * (long)sizeof(s_structure_section_bsp_view);
	if (collision_instance_passes_filter((s_instance_collision_section_view const *)section, instance_index, flags))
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
			real x = point->x;
			real y = point->y;
			real z = point->z;
			if (scale != 1.0f)
			{
				x *= scale;
				y *= scale;
				z *= scale;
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
			s_bsp3d const *geometry = (s_bsp3d const *)(section + k_instance_section_collision_bsp_offset);
			if (collision_bsp_sphere_gather_hits(geometry, k_instance_breakable_surface_limit, (dword const *)breakable_surface_intact_mask(instance_index),
				&local_point, scale * query_radius, &hits))
				collision_bsp_expand_sphere_hits((s_bsp_sphere_hits const *)&hits, (s_collision_bsp_geometry const *)geometry,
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
	byte *section = bsp->sections + instance->section_index * (long)sizeof(s_structure_section_bsp_view);
	if (collision_instance_passes_filter((s_instance_collision_section_view const *)section, instance_index, flags) &&
		segment_intersects_sphere(point, vector, &instance->center, instance->radius))
	{
		transform4x3f inverse;
		matrix4x3_invert(&instance->matrix, &inverse);
		point3f local_point;
		vector3f local_vector;
		sweep_transform_point(&inverse, point, &local_point);
		sweep_transform_vector(&inverse, vector, &local_vector);
		s_bsp_trace_result hit;
		if (collision_bsp_trace_segment(test_flags, (s_collision_surface_list *)(section + k_instance_section_collision_bsp_offset), &hit, collision->t,
			k_instance_breakable_surface_limit, breakable_surface_intact_mask(instance_index), &local_point, &local_vector))
		{
			collision->type = _collision_result_instance;
			short material_index = hit.material_index;
			short const *material_type;
			if (material_index != NONE)
				material_type = &((s_structure_collision_view *)g_loaded_level_section)->materials[material_index].material_type;
			else
				material_type = &g_surface_material_none;
			collision->material_type = *material_type;
			collision->fog_plane_index = NONE;
			collision->geometry_instance_index = instance_index;
			collision->struck_object_index = NONE;
			collision_result_set_surface((s_collision_result_surface_view *)collision, (s_collision_surface_hit const *)&hit, &instance->matrix);
			found = true;
		}
	}
	return found;
}

// Adds the shapes of an object, of its children and of the objects that follow it in the list, as far as they
// lie within a sphere. A biped gives its capsule; a vehicle, scenery, machine, control or crate gives its
// collision model; other types give nothing. height and thickness are as in collision_gather_instance_shapes.
// @retail 0x16a280
void __stdcall collision_gather_object_shapes(long object_index, dword flags, point3f const *point,
	real radius, real height, real thickness, long ignore_object_index, long other_ignored_object_index,
	s_collision_shape_collection *collection)
{
	do
	{
		s_collision_object_header *header = &((s_collision_object_header *)g_object_headers->data)[object_index & k_datum_index_mask];
		s_collision_object *object = header->object;
		if (collision_object_test(object_index, header, object, flags, ignore_object_index, other_ignored_object_index))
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
				case _object_kind_biped:
				{
					point3f center;
					real object_height;
					real object_radius;
					biped_get_collision_capsule(object_index, &center, &object_height, &object_radius);
					center.z += object_height;
					collision_add_vertical_capsule(object_height + height, object_radius + thickness,
						(s_line_list *)collection, object_index, NONE, NONE, 0, k_breakable_surface_none, &center, NONE);
					break;
				}
				case _object_kind_vehicle:
				case _object_kind_scenery:
				case _object_kind_machine:
				case _object_kind_control:
				case _object_kind_crate:
				{
					s_collision_model_lookup lookup;
					s_collision_model_lookup *lookup_pointer = &lookup;
					if (lookup_pointer->initialize(object_index))
						collision_model_gather_sphere_hits(lookup_pointer, point, radius, height, thickness, collection);
					break;
				}
				default:
					break;
				}
				if (!(flags & k_collision_skip_children_flag) && object->first_child_index != NONE)
					collision_gather_object_shapes(object->first_child_index, flags, point, radius, height, thickness,
						ignore_object_index, other_ignored_object_index, collection);
			}
		}
		object_index = object->next_object;
	}
	while (object_index != NONE);
}

struct s_collision_shape_collection;
/* the start of a shape collection: the numbers of its spheres, cylinders and prisms */
struct s_shape_counts
{
	short count[k_collision_shape_type_count];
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
		byte *entry = data + (*next & k_datum_index_mask) * size;
		long following = *(long *)(entry + 8);
		if (following != NONE)
			_mm_prefetch((char const *)(data + (following & k_datum_index_mask) * size), _MM_HINT_T0);
		*next = following;
		result = *(long *)(entry + 4);
	}
	else
		result = NONE;
	return result;
}

// Collects the shapes of the level (k_collision_level_flag), the instances (k_collision_instances_flag)
// and the objects (k_collision_with_objects_flag) that lie within a sphere around position; extent is its
// radius, to which 1/16 is added. height and radius are the length and the radius of the upright capsule
// that is to be tested against the shapes. Returns false if there are none.
// @retail 0x16a440
bool __stdcall collision_gather_shapes_in_sphere(dword flags, point3f const *position, real extent, real height,
	real radius, long ignore_object_index, long other_ignored_object_index, s_collision_shape_collection *shapes)
{
	s_shape_counts *counts = (s_shape_counts *)shapes;
	*counts = s_shape_counts();
	dword test_world = flags & k_collision_level_flag;
	byte query_requested = test_world;
	query_requested = query_requested || (flags & k_collision_instances_and_objects_mask);
	if (query_requested)
	{
		s_bsp_sphere_hits hits;
		extent += k_collision_sphere_query_padding;
		bool found = collision_bsp_sphere_gather_hits((s_bsp3d *)g_structure_collision_bsp, k_structure_breakable_surface_limit,
			(dword const *)(g_breakable_surface_state + g_scenario_loaded_structure * k_structure_breakable_surface_mask_bytes + k_breakable_surface_state_masks_offset),
			position, extent, &hits);
		if (found && test_world)
			collision_bsp_expand_sphere_hits((s_bsp_sphere_hits const *)&hits, (s_collision_bsp_geometry const *)g_structure_collision_bsp,
				NULL, height, radius, NONE, NONE, (s_collision_shape_collection *)shapes);
		if ((hits.touched_leaves.count > 0 && (flags & k_collision_instances_flag)) || (flags & k_collision_with_objects_flag))
		{
			++g_cluster_marks_storage.current_cluster_stamp;
			g_cluster_marks_storage.is_cluster_walk_active = true;
			if (flags & k_collision_instances_flag)
			{
				++g_cluster_marks_storage.current_instance_stamp;
				g_cluster_marks_storage.is_instance_walk_active = true;
			}
			if (flags & k_collision_with_objects_flag)
			{
				++g_object_masks_storage.stamp;
				g_object_masks_storage.active = true;
				if (!(flags & k_collision_object_types_mask))
					flags |= k_collision_object_types_mask;
			}
			s_structure_collision_view *bsp = (s_structure_collision_view *)g_loaded_level_section;
			for (long leaf = 0; leaf < hits.touched_leaves.count; ++leaf)
			{
				long cluster = collision_leaf_cluster(hits.touched_leaves.indices[leaf]);
				if (g_cluster_marks_storage.cluster_visit_stamps[(short)cluster] == g_cluster_marks_storage.current_cluster_stamp)
					continue;
				g_cluster_marks_storage.cluster_visit_stamps[(short)cluster] = g_cluster_marks_storage.current_cluster_stamp;
				if (flags & k_collision_instances_flag)
				{
					s_collision_cluster_view *cluster_view = &bsp->clusters[cluster];
					for (long i = 0; i < cluster_view->instance_count; i++)
					{
						long instance = cluster_view->instances[i];
						if (g_cluster_marks_storage.instance_visit_stamps[(short)instance] == g_cluster_marks_storage.current_instance_stamp)
							continue;
						g_cluster_marks_storage.instance_visit_stamps[(short)instance] = g_cluster_marks_storage.current_instance_stamp;
						collision_gather_instance_shapes(instance, flags, position, extent, height, radius,
							(s_collision_shape_collection *)shapes);
					}
				}
				if (flags & k_collision_with_objects_flag)
				{
					long next = ((long *)g_partition_colliding_storage.cluster_first_data_references)[(short)cluster];
					for (long object = shape_cluster_next((s_record_pool *)g_partition_colliding_storage.data_references, &next); object != NONE;
						object = shape_cluster_next((s_record_pool *)g_partition_colliding_storage.data_references, &next))
					{
						long object_mark_index = object & k_datum_index_mask;
						if (g_object_masks_storage.marks[object_mark_index] == g_object_masks_storage.stamp)
							continue;
						g_object_masks_storage.marks[object_mark_index] = g_object_masks_storage.stamp;
						collision_gather_object_shapes(object, flags, position, extent, height, radius,
							ignore_object_index, other_ignored_object_index, (s_collision_shape_collection *)shapes);
					}
				}
			}
			if (flags & k_collision_with_objects_flag)
				g_object_masks_storage.active = false;
			if (flags & k_collision_instances_flag)
				g_cluster_marks_storage.is_instance_walk_active = false;
			g_cluster_marks_storage.is_cluster_walk_active = false;
		}
	}
	return counts->count[_collision_shape_sphere] != 0 || counts->count[_collision_shape_cylinder] != 0 || counts->count[_collision_shape_prism] != 0;
}

// Fits a sphere by tracing from its center against nearby shapes. The new center is the average of the
// free segments' midpoints and the radius is half the shortest segment. A nonpositive radius or no
// qualifying prism leaves the sphere unchanged and returns false.
// @retail 0x16a8e0
bool __stdcall collision_fit_sphere_in_free_space(long flags, point3f const *point, real radius,
	long ignore_object_index, long other_ignored_object_index, point3f *out, real *out_radius)
{
	s_collision_shape_collection shapes;
	bool result = false;
	if (radius > 0.0f)
	{
		point3f normal_trace_sum;
		point3f two_way_trace_sum;
		two_way_trace_sum = *g_real_math_origin3d;
		normal_trace_sum = *g_real_math_origin3d;
		long two_way_trace_count = 0;
		real two_way_trace_radius = radius;
		long normal_trace_count = 0;
		real normal_trace_radius = radius;
		collision_gather_shapes_in_sphere(flags, point, radius, 0.0f, 0.0f, ignore_object_index, other_ignored_object_index, (s_collision_shape_collection *)&shapes);
		for (long index = 0; index < shapes.counts[2]; ++index)
		{
			s_prism_shape *prism = &shapes.prisms[index];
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
					s_ray_shape_result normal_hit;
					vector3f_assign(&ray, prism->plane.n.i * radius, prism->plane.n.j * radius, prism->plane.n.k * radius);
					if (collision_trace_shapes((s_collision_shape_collection *)&shapes, point, &ray, &normal_hit))
						positive = normal_hit.position;
					else
						vector3f_add((vector3f const *)point, &ray, (vector3f *)&positive);
					negative = *point;
				}
				else
				{
					vector3f ray;
					s_ray_shape_result hit;
					vector3f_scale(&direction, radius, &ray);
					if (collision_trace_shapes((s_collision_shape_collection *)&shapes, point, &ray, &hit))
						positive = hit.position;
					else
						vector3f_add((vector3f const *)point, &ray, (vector3f *)&positive);
					vector3f_scale(&direction, 0.0f - radius, &ray);
					if (collision_trace_shapes((s_collision_shape_collection *)&shapes, point, &ray, &hit))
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
					vector3f_add((vector3f const *)&normal_trace_sum, (vector3f const *)&middle, (vector3f *)&normal_trace_sum);
					if (normal_trace_radius > available) normal_trace_radius = available;
					++normal_trace_count;
				}
				else
				{
					vector3f_add((vector3f const *)&two_way_trace_sum, (vector3f const *)&middle, (vector3f *)&two_way_trace_sum);
					if (two_way_trace_radius > available) two_way_trace_radius = available;
					++two_way_trace_count;
				}
			}
		}
		if (normal_trace_count > 0)
		{
			vector3f_scale((vector3f const *)&normal_trace_sum, 1.0f / normal_trace_count, (vector3f *)out);
			*out_radius = normal_trace_radius;
			result = true;
		}
		else if (two_way_trace_count > 0)
		{
			vector3f_scale((vector3f const *)&two_way_trace_sum, 1.0f / two_way_trace_count, (vector3f *)out);
			*out_radius = two_way_trace_radius;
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

// Tests a sphere against each BSP of an object's collision model, in the frame of the node that the BSP hangs
// on, and adds shapes for the surfaces, edges and vertices it touches to the collection. True if there are
// any.
// @retail 0x1f0230
bool __stdcall collision_model_gather_sphere_hits(s_collision_model_lookup *lookup, point3f const *point, real radius,
	real height, real thickness, s_collision_shape_collection *collection)
{
	bool result = false;
	s_collision_model_walk iterator;
	collision_model_bsp_iterator_initialize((dword)lookup->collision_model_definition, (s_mix_output *)&iterator,
		(s_mix_source *)lookup->model_tag_data, (signed char *)lookup->region_permutations);
	while (iterator.advance())
	{
		dword position = iterator.bsp_key;
		transform4x3f const *matrix = (transform4x3f const *)lookup->matrices_by_node + (position & k_bsp_key_node_index_mask);
		transform4x3f inverse;
		matrix4x3_invert(matrix, &inverse);
		real scale = inverse.scale;
		real scaled_x = point->x;
		real scaled_y = point->y;
		real scaled_z = point->z;
		if (scale != 1.0f)
		{
			scaled_x *= scale;
			scaled_y *= scale;
			scaled_z *= scale;
		}
		point3f local;
		local.x = inverse.up.i * scaled_z + inverse.left.i * scaled_y + inverse.forward.i * scaled_x + inverse.position.x;
		local.y = inverse.up.j * scaled_z + inverse.left.j * scaled_y + inverse.forward.j * scaled_x + inverse.position.y;
		local.z = inverse.up.k * scaled_z + inverse.left.k * scaled_y + inverse.forward.k * scaled_x + inverse.position.z;
		s_bsp_sphere_hits hits;
		if (collision_bsp_sphere_gather_hits((s_bsp3d *)iterator.current_bsp, 0, NULL, &local, scale * radius, &hits))
		{
			collision_bsp_expand_sphere_hits((s_bsp_sphere_hits *)&hits, (s_collision_bsp_geometry *)iterator.current_bsp,
				matrix, height, thickness, lookup->object_index, position, collection);
			result = true;
		}
	}
	return result;
}
