// @flags /O2 /arch:SSE /Gr
/* Collision queries trace lines, test points for solid space, gather shapes near a sphere
   and fit a sphere into free space. Flags select level geometry, instances and objects.
   A geometry instance places reusable level geometry at a given position and orientation.
   Point tests always check the level. Line and point tests can include fog with a material.
   A collision tree (BSP) divides space with planes. Its leaves identify open regions
   that the level groups into clusters.
   collision_trace_line and collision_point_is_inside_solid search those clusters.
   collision_gather_shapes_in_sphere collects shapes expanded for an upright capsule.
   collision_fit_sphere_in_free_space uses the shapes to place lights and effects. */

#include "collision_flags.h"
#include "object_kinds.h"
#include "object_search_marks.h"
#include "collision_model_lookup.h"
#include "collision_result.h"
#include "object_datum.h"
#include "partition_colliding_storage.h"
#include "cluster_reference_lists.h"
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
#include "pathfinding_surfaces.h"
#include "object_base_type.h"
#include "object_transforms.h"
#include "collision_model_segment_trace.h"
#include "damage.h"
#include "structure_location.h"
#include "breakable_surface_state.h"
#include "collision_queries.h"
#include "vector_magnitudes.h"
#include "matrix4x3.h"
#include "collision_bsp_shapes.h"
#include "bipeds.h"
#include "collision_shape_construction.h"
#include "collision_shape_tests.h"
#include "polygon_clip_and_projection.h"
#include "structure_geometry.h"
#include "fog_records.h"
#include "cluster_marks_storage.h"
#include <xmmintrin.h>

#define FLAG(bit) (1 << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

enum
{
	k_breakable_surface_none = 0xff
};

/* Bit indices for the single-BSP test flags built by collision_flags_to_test_flags. */
#define k_collision_test_entering_solid_bit 0
#define k_collision_test_leaving_solid_bit 1
/* Skips a crossing only when both leaves are marked for two-sided surfaces. */
#define k_collision_test_skip_between_marked_leaves_bit 2
/* Shots and sight tests pass through surfaces with k_surface_shot_pass_through_flag. */
#define k_collision_test_skip_shot_pass_through_bit 3
#define k_collision_test_skip_breakable_bit 4
#define k_collision_test_any_hit_bit 5

/* Bit indices for the per-object exclusion mask built by collision_object_flags. */
#define k_collision_object_hidden_or_deleting_bit 0
#define k_collision_object_excluded_bit 1
#define k_collision_object_no_pathfinding_bit 2
#define k_collision_object_no_lightmap_bit 3
#define k_collision_object_depleted_biped_bit 4
#define k_collision_object_biped_copied_definition_bit 5
#define k_collision_object_crate_excluded_from_damage_bit 6

#define k_fog_minimum_normal_displacement 0.0001f
#define k_collision_hit_point_nudge_distance 0.00024414062f
#define k_collision_hit_point_parallel_step 0.03125f
#define k_collision_blocked_point_clearance 0.01f
#define k_collision_sphere_query_padding 0.0625f
#define k_sphere_fit_normal_threshold 0.01f

// Tells whether a geometry instance takes part in a collision query. The last surface in its collision tree must be collidable.
// If the level has pathfinding data, k_collision_require_pathfinding_flag also requires an owner index
// for this instance in the level's first pathfinding record. The filter does not check the owner's sectors.
// @retail 0x1689b0
bool collision_instance_passes_filter(s_structure_instance_definition const *definition, long instance_index, dword flags)
{
	bool valid = true;

	if (definition->bsp.surface_count <= 0 ||
		(definition->bsp.surfaces[definition->bsp.surface_count - 1].flags_and_material & k_collision_surface_excluded_flag))
	{
		valid = false;
	}
	else if (flags & k_collision_require_pathfinding_flag)
	{
		s_structure_bsp_tag *structure = g_loaded_level_section;

		if (structure->pathfinding_count > 0 && structure->pathfinding)
		{
			// An instance can lack an entry. The first short of an entry is the owner index or NONE.
			s_pathfinding_data *block = structure->pathfinding;

			if (instance_index < 0 || instance_index >= block->instance_count || block->instance_owners[instance_index][0] == NONE)
			{
				valid = false;
			}
		}
	}
	return valid;
}

// Copies query bits 23 through 28 into bits 0 through 5 of the line test flags.
// The BSP reads the first five bits. The searches over clusters and objects use the
// original any-hit flag to stop early.
// @retail 0x168ae0
inline dword collision_flags_to_test_flags(dword flags)
{
	dword result = 0;

	SET_FLAG(result, k_collision_test_entering_solid_bit, TEST_FLAG(flags, k_collision_entering_solid_bit));
	SET_FLAG(result, k_collision_test_leaving_solid_bit, TEST_FLAG(flags, k_collision_leaving_solid_bit));
	SET_FLAG(result, k_collision_test_skip_between_marked_leaves_bit, TEST_FLAG(flags, k_collision_skip_two_sided_bit));
	SET_FLAG(result, k_collision_test_skip_shot_pass_through_bit, TEST_FLAG(flags, k_collision_skip_shot_pass_through_bit));
	SET_FLAG(result, k_collision_test_skip_breakable_bit, TEST_FLAG(flags, k_collision_skip_breakable_bit));
	SET_FLAG(result, k_collision_test_any_hit_bit, TEST_FLAG(flags, k_collision_any_hit_bit));
	return result;
}

// Returns the mask of cached bits that disqualify a cluster entry from this query.
// A cluster entry is the record that a cluster keeps for an object in its list. It holds the object's type,
// the bits from collision_object_flags and the bounding sphere.
// @retail 0x16b500
word collision_flags_to_object_flags(dword flags)
{
	word result = 0;

	SET_FLAG(result, k_collision_object_hidden_or_deleting_bit, true);
	SET_FLAG(result, k_collision_object_excluded_bit, TEST_FLAG(flags, k_collision_skip_excluded_bit));
	SET_FLAG(result, k_collision_object_no_pathfinding_bit, TEST_FLAG(flags, k_collision_require_pathfinding_bit));
	SET_FLAG(result, k_collision_object_no_lightmap_bit, TEST_FLAG(flags, k_collision_require_lightmap_bit));
	SET_FLAG(result, k_collision_object_depleted_biped_bit, TEST_FLAG(flags, k_collision_skip_depleted_bipeds_bit));
	SET_FLAG(result, k_collision_object_biped_copied_definition_bit,
		TEST_FLAG(flags, k_collision_skip_bipeds_with_definition_bit_set_bit));
	SET_FLAG(result, k_collision_object_crate_excluded_from_damage_bit, TEST_FLAG(flags, k_collision_skip_crates_excluded_from_damage_bit));
	return result;
}

/* This view of a slot in g_object_headers points straight to the fields used by the filters. */
struct s_collision_object_header
{
	byte unknown00[2];
	byte flags;
	byte type;
	byte unknown04[4];
	struct s_collision_object *object;
};

/* The hidden test reads all 32 flag bits through s_object_common_datum.
   In the port, reading them through this view moves the load before the deletion test in collision_object_flags. */
struct s_collision_object
{
	byte unknown000[4];
	dword is_hidden : 1;
	dword unknown_bits1 : 19;
	dword is_excluded : 1;
	dword unknown_bit21 : 1;
	dword has_pathfinding : 1;
	dword unknown_bits23 : 8;
	dword has_lightmap_models : 1;
	byte unknown008[4];
	long next_sibling_index;
	long first_child_index;
	byte unknown014[0x40 - 0x14];
	point3f center; /* world_bounding_sphere_center and world_bounding_sphere_radius in s_object_common_datum. */
	real radius;
	byte unknown050[0xaa - 0x50];
	char type;
	byte unknown0ab[0x10a - 0xab];
	word unknown10a_bits0 : 2;
	word body_depleted : 1;
	word unknown10a_bits3 : 13;
	byte unknown10c[0x12c - 0x10c];
	dword unknown12c_bit0 : 1;
	dword crate_skips_damage_collision : 1;
	dword unknown12c_bits2 : 30;
	byte unknown130[0x348 - 0x130];
	word unknown348_bits0 : 3;
	word biped_copied_definition_bit : 1;
	word unknown348_bits4 : 12;
};

// Returns true if the object passes the filters. Hidden objects and objects pending deletion fail.
// Crates can opt out of damage traces. Teleporter exits skip bipeds with bit 3 of biped_flags set.
// The biped copies this bit from bit 1 of definition->biped.flags when it is created.
// The volatile reads through observed stand to match the original's code.
// @retail 0x168a10
bool collision_object_test(long object_index, s_collision_object_header const *header, s_collision_object const *object, dword flags,
	long ignore_object_index, long other_ignored_object_index)
{
	bool result = false;
	s_collision_object const volatile *observed = object;

	if (object_index != ignore_object_index && object_index != other_ignored_object_index &&
		!(header->flags & k_object_header_pending_deletion) &&
		!(((s_object_common_datum *)object)->object_flags & FLAG(_object_hidden_bit)))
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
					!((flags & k_collision_skip_bipeds_with_definition_bit_set_flag) && TEST_FIELD_BIT(object->biped_copied_definition_bit)))
				{
					result = true;
				}
			}
			else if (type != _object_kind_crate ||
				!((flags & k_collision_skip_crates_excluded_from_damage_flag) && TEST_FIELD_BIT(object->crate_skips_damage_collision)))
			{
				result = true;
			}
		}
	}
	return result;
}

// Computes the exclusion bits from the object and its header. The caller caches them in the cluster list
// so a query can reject an entry before testing its bounds.
// @retail 0x16b430
word collision_object_flags(long object_index)
{
	s_collision_object_header *header = &((s_collision_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask];
	s_collision_object *object = header->object;
	long type = object->type;
	word result = 0;

	if ((header->flags & k_object_header_pending_deletion) ||
		(((s_object_common_datum *)object)->object_flags & FLAG(_object_hidden_bit)))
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
		SET_FLAG(result, k_collision_object_biped_copied_definition_bit, TEST_FIELD_BIT(object->biped_copied_definition_bit));
	}
	else if (type == _object_kind_crate)
	{
		SET_FLAG(result, k_collision_object_crate_excluded_from_damage_bit, TEST_FIELD_BIT(object->crate_skips_damage_collision));
	}
	return result;
}

// Returns true if the point lies inside the collision model of this object, a following sibling or any descendant.
// A cluster query has already checked its entry. With skip_object_filters_and_bounds the starting
// object and every following sibling bypass the flag, ignored object and sphere tests.
// Recursion re-enables all three tests.
// Failed filters or bounds exclude a subtree. A hidden or deleting first child or ancestor blocks the child list.
// @retail 0x168e20
bool __stdcall collision_point_inside_objects(long object_index, bool skip_object_filters_and_bounds, dword flags,
	point3f const *point, long ignore_object_index, long other_ignored_object_index)
{
	do
	{
		s_collision_object_header *header = &((s_collision_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask];
		s_collision_object *object = header->object;
		if (!skip_object_filters_and_bounds)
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
			// A model miss still allows a search of the children.
			s_collision_model_lookup lookup;
			// The point, line and sphere searches pass the same local pointer to both model calls.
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
		object_index = object->next_sibling_index;
	}
	while (object_index != NONE);
	return false;
}

// Returns the hit's collision BSP from the level, instance definition or object model.
// Returns null if either the object model or its collision model is missing, or for any other hit type.
// @retail 0x168ce0
inline void *collision_reference_get_data(s_collision_test_result const *reference)
{
	void *result = NULL;

	switch (reference->type)
	{
	case _collision_hit_level:
		result = g_structure_collision_bsp;
		break;
	case _collision_hit_instance:
	{
		s_structure_bsp_tag *bsp = g_loaded_level_section;

		result = &bsp->instance_definitions[bsp->instances[reference->geometry_instance_index].definition_index].bsp;
		break;
	}
	case _collision_hit_object:
	{
		s_collision_model_lookup lookup;

		if (lookup.initialize(reference->struck_object_index))
		{
			result = collision_model_object_resolve_bsp_key(&lookup, reference->bsp_key);
		}
		break;
	}
	}
	return result;
}

// Returns true if the instance passes the filter and the point lies in its solid space.
// Tests the world bounding sphere first, then looks for a leaf in local coordinates.
// TABLE_ENTRY with its signed byte stride stands in all three instance queries to match the original's code.
// @retail 0x168d60
bool collision_point_inside_instance(long instance_index, point3f const *point, dword flags)
{
	bool result = false;
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	s_structure_geometry_instance *instance = &bsp->instances[instance_index];
	s_structure_instance_definition *definition =
		TABLE_ENTRY(s_structure_instance_definition, bsp->instance_definitions, instance->definition_index);

	if (collision_instance_passes_filter(definition, instance_index, flags))
	{
		vector3f delta;

		vector3d_from_points3d(point, &instance->center, &delta);
		if (delta.j * delta.j + delta.k * delta.k + delta.i * delta.i <= instance->radius * instance->radius)
		{
			point3f local_point;

			matrix4x3_unapply_point(&instance->transform, point, &local_point);
			if (bsp3d_find_leaf(&definition->bsp, 0 /* root */, &local_point) == NONE)
				result = true;
		}
	}
	return result;
}

// These views of s_bsp_trace_result and s_collision_test_result copy the fraction as a long
// to preserve its bits. The plane index includes the reversal flag.
struct s_collision_surface_hit
{
	long fraction_bits;
	plane3f const *plane;
	long leaf_index;
	long surface_index;
	dword plane_index;
	byte surface_flags;
	byte breakable_index;
	short material_index;
};

/* The three surface references, surface flags and breakable index have individual names here. */
struct s_collision_result_surface_view
{
	byte unknown00[4];
	long fraction_bits;
	byte unknown08[0x28 - 0x8];
	plane3f plane;
	byte unknown38[0x4c - 0x38];
	long leaf_index;
	long surface_index;
	dword plane_index;
	byte surface_flags;
	byte breakable_index;
	short material_index;
};

/* Reverses the plane normal and distance. This definition forces inlining in the traces below. */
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
	result->fraction_bits = surface->fraction_bits;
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
		if (surface->plane_index & k_bsp3d_plane_is_reversed_flag)
		{
			plane_flip(&result->plane, &result->plane);
		}
	}
	else if (surface->plane_index & k_bsp3d_plane_is_reversed_flag)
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
	result->plane_index = surface->plane_index;
	result->surface_flags = surface->surface_flags;
	result->breakable_index = surface->breakable_index;
	result->material_index = surface->material_index;
}

// Returns true if a nearer hit in this sibling list or its descendants replaces the result.
// The model supplies the material. k_collision_any_hit_flag stops at the first nearer hit.
// skip_object_filters_and_bounds bypasses the object filters and sphere test only at this level.
// Either test can exclude a whole subtree. A model miss does not.
// @retail 0x169510
bool __stdcall collision_trace_object_chain(long object_index, bool skip_object_filters_and_bounds, dword flags,
	dword test_flags, point3f const *point, vector3f const *vector, long ignore_object_index,
	long other_ignored_object_index, s_collision_test_result *result)
{
	bool found = false;
	s_collision_model_lookup lookup;
	s_lookup_ray_result hit;
	short material_lookup[2];  // The lookup writes through a pointer to the second short.
	do
	{
		s_collision_object_header *header = &((s_collision_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask];
		s_collision_object *object = header->object;
		// The original keeps a second pointer for the child and sibling links.
		s_collision_object *saved_object = object;
		if (skip_object_filters_and_bounds ||
			(collision_object_test(object_index, header, object, flags, ignore_object_index, other_ignored_object_index) &&
				segment_intersects_sphere(point, vector, &object->center, object->radius)))
		{
			s_collision_model_lookup *lookup_pointer = &lookup;
			if (lookup_pointer->initialize(object_index) &&
				collision_model_trace_segment(lookup_pointer, test_flags, point, vector, &hit) &&
				result->t > hit.hit.fraction)
			{
				result->type = _collision_hit_object;
				short *material_type = &result->material_type;
				*material_type = *object_lookup_model_material(lookup.object_index, hit.hit.material_index, &material_lookup[1]);
				result->fog_plane_index = NONE;
				result->geometry_instance_index = NONE;
				result->region_index = hit.region_index;
				result->node_index = hit.node_index;
				result->bsp_key = hit.bsp_key;
				result->struck_object_index = object_index;
				// The hit node's transform places its local plane in the world.
				collision_result_set_surface((s_collision_result_surface_view *)result, (s_collision_surface_hit const *)&hit.hit,
					lookup.matrices_by_node + hit.node_index);
				found = true;
				if (flags & k_collision_any_hit_flag)
					goto done;
			}
			if (!(flags & k_collision_skip_children_flag))
			{
				long child_index = saved_object->first_child_index;
				if (child_index != NONE && collision_trace_object_chain(child_index, false, flags, test_flags, point, vector,
					ignore_object_index, other_ignored_object_index, result))
				{
					found = true;
					if (flags & k_collision_any_hit_flag)
						goto done;
				}
			}
		}
		object_index = saved_object->next_sibling_index;
	}
	while (object_index != NONE);
done:
	return found;
}

// Clears the leaf and cluster and sets the section index to the currently loaded section.
PRIVATE inline void collision_location_set_none(s_location *location)
{
	location->leaf_index = NONE;
	location->cluster_index = NONE;
	location->bsp_index = g_scenario_loaded_structure;
}

// Writes the point a fraction of the way along vector. The result can replace the starting point.
PRIVATE inline void point_at_line_fraction(point3f const *point, vector3f const *vector, real fraction, point3f *result)
{
	result->x = vector->i * fraction + point->x;
	result->y = vector->j * fraction + point->y;
	result->z = vector->k * fraction + point->z;
}

// Returns true if the line hits this object, a following sibling or a descendant before the endpoint.
// A hidden or deleting first object or ancestor blocks the search. A flag can exclude descendants.
// Explicit type bits suffice. Only k_collision_with_objects_flag expands an empty mask to all types.
// Unlike collision_trace_line, this adds no default crossing directions. Crossings between leaves
// marked for two-sided surfaces are still tested unless skipped.
// Writes the hit point and location or, on a miss, the endpoint and its location.
// @retail 0x1696d0
bool collision_trace_object_list(long flags, s_biped_ground_collision *output, long object_index,
	point3f const *point, vector3f const *vector, long ignore_object_index, long other_ignored_object_index)
{
	/* Written this way to match the original's code. */
	point3f const *const *point_reference = &point;
	// The ground test and the line trace share the same result layout.
	s_collision_test_result *collision = (s_collision_test_result *)output;
	collision->type = _collision_hit_nothing;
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
	location_find_for_position(&collision->end_location, &collision->point);
	return found;
}

extern short g_surface_material_none;

/* Returns the cluster containing the leaf, or NONE for solid space. */
static inline long collision_leaf_cluster(long leaf_index)
{
	long result;

	if (leaf_index != NONE)
	{
		result = g_loaded_level_section->leaves[leaf_index].cluster_index;
	}
	else
	{
		result = NONE;
	}
	return result;
}

// Tells whether ray->point lies in solid space. A point outside the level always counts as solid.
// The flags can also select fog with a material, instances and objects. Unlike collision_trace_line, the object
// test requires explicit object types. The inline is there to match the original's code.
// @retail 0x168f40
inline bool __stdcall collision_point_is_inside_solid(long flags, s_vehicle_ray const *ray,
	long ignore_object_index, long other_ignored_object_index)
{
	bool result = false;
	point3f const *point = &ray->point;
	// The leaf lookup takes a mutable point but only reads its coordinates.
	long leaf = bsp3d_find_leaf(g_structure_bsp3d, 0 /* root */, (point3f *)point);
	if (leaf == NONE)
		result = true;
	else if ((flags & k_collision_fog_planes_flag) || (flags & k_collision_instances_and_objects_mask))
	{
		s_structure_bsp_tag *bsp = g_loaded_level_section;
		long cluster_index = bsp->leaves[leaf].cluster_index;
		// A whole-cluster fog needs only a material. Plane fog also needs a point behind its plane.
		if (flags & k_collision_fog_planes_flag)
		{
			s_level_cluster *cluster = &bsp->clusters[cluster_index];
			if (cluster->fog_reference != NONE)
			{
				char reference = cluster->fog_reference;
				if (reference & k_fog_reference_plane_flag)
				{
					s_bsp_fog_plane *fog_plane = &bsp->fog_planes[reference & k_fog_reference_index_mask];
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
				else if (g_scenario->planar_fogs[reference & k_fog_reference_index_mask].material_type != NONE)
					result = true;
			}
		}

		// The cluster stores words. Collision treats instance indices as signed shorts.
		if ((flags & k_collision_instances_flag) && !result)
		{
			s_level_cluster *cluster = &bsp->clusters[cluster_index];
			for (long i = 0; i < cluster->instance_count; ++i)
			{
				long instance_index = ((short *)cluster->instance_indices)[i];
				if (collision_point_inside_instance(instance_index, point, flags))
				{
					result = true;
					break;
				}
			}
		}

		// The type, flags and bounds belong to this entry. Following siblings bypass them.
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
					real distance_squared = x * x;
					distance_squared += y * y;
					distance_squared += z * z;
					if (distance_squared <= radius * radius &&
						object_index != ignore_object_index && object_index != other_ignored_object_index &&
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

// Traces the full displacement vector and returns true on a hit. Records the nearest hit among
// the candidates tested, or any hit with k_collision_any_hit_flag. The result point is the possibly
// adjusted hit point or the segment end. If neither bit in k_collision_both_directions_mask is set, both apply.
// Object queries default to all types when the type mask is empty.
// @retail 0x1697c0
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long other_ignored_object_index, s_collision_test_result *collision)
{
	/* Written this way to match the original's code. */
	vector3f const **vector_reference = &vector;
	point3f const **point_reference = &point;
	s_structure_bsp_tag *bsp;
	bool result = false;
	dword test_flags;
	s_bsp_trace_result bsp_result;
	bsp = g_loaded_level_section;

	// With neither direction specified, accept crossings both into and out of solid space.
	if (!(flags & k_collision_both_directions_mask))
	{
		flags |= k_collision_both_directions_mask;
	}
	collision->t = 1.0f;
	collision->type = _collision_hit_nothing;
	collision_location_set_none(&collision->start_location);
	collision_location_set_none(&collision->end_location);
	collision->fog_plane_index = NONE;
	collision->geometry_instance_index = NONE;
	collision->struck_object_index = NONE;
	test_flags = collision_flags_to_test_flags(flags);

	// Even when level hits are ignored, the first accepted level surface ends the walk that supplies
	// the leaves for the cluster tests below. The saved bytes hold one intact bit per breakable
	// level surface, in a separate row for each level section.
	if (collision_bsp_trace_segment(test_flags, g_structure_collision_bsp, &bsp_result, k_real_max,
		s_breakable_surface_slot_tables::k_surface_slot_count,
		g_breakable_surface_state->structure_bits[g_scenario_loaded_structure],
		(*point_reference), (*vector_reference)) && (flags & k_collision_level_flag))
	{
		short material_index = bsp_result.material_index;
		short const *material_type;

		collision->type = _collision_hit_level;
		if (material_index != NONE)
		{
			material_type = &bsp->collision_materials[material_index].bsp_material_index;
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
		// Orient the plane to the surface before copying the BSP references.
		if (bsp_result.plane_index & k_bsp3d_plane_is_reversed_flag)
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
		collision->leaf_index = bsp_result.leaf_index;
		collision->surface_index = bsp_result.surface_index;
		collision->plane_index = bsp_result.plane_index;
		collision->surface_flags = bsp_result.surface_flags;
		collision->breakable_index = bsp_result.breakable_index;
		collision->bsp_material_index = material_index;
		result = true;
	}

	if (bsp_result.leaf_count > 0)
	{
		long leaf_index;

		/* The locations come from the first and last recorded level leaves. A closer hit in a cluster
		   can shorten the trace without changing the end location. After 256 leaves the walk replaces
		   only the last slot, so intervening clusters can go untested. */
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
				g_object_search_marks.stamp++;
				g_object_search_marks.active = true;
				if (!(flags & k_collision_object_types_mask))
				{
					flags |= k_collision_object_types_mask;
				}
			}

			// Each recorded cluster can contribute fog, then instances, then objects.
			for (leaf = 0; leaf < bsp_result.leaf_count; leaf++)
			{
				long cluster_index = collision_leaf_cluster(bsp_result.leaf_indices[leaf]);

				if (g_cluster_marks_storage.cluster_visit_stamps[(short)cluster_index] == g_cluster_marks_storage.current_cluster_stamp)
				{
					continue;
				}
				g_cluster_marks_storage.cluster_visit_stamps[(short)cluster_index] = g_cluster_marks_storage.current_cluster_stamp;
				s_level_cluster *cluster = &bsp->clusters[cluster_index];

				if (flags & k_collision_fog_planes_flag)
				{
					// A material plane can cut the segment from either side.
					long reference = cluster->fog_reference;

					if ((char)reference != NONE && (reference & k_fog_reference_plane_flag))
					{
						long plane_index = cluster->fog_reference & k_fog_reference_index_mask;
						s_bsp_fog_plane *fog_plane = &bsp->fog_planes[plane_index];

						if (fog_plane->material_type != NONE)
						{
							real point_distance = plane_distance_to_point(&fog_plane->plane, (*point_reference));
							real vector_distance = dot3f((*vector_reference), &fog_plane->plane.n);

							if ((point_distance > 0.0f) != (vector_distance > 0.0f))
							{
								real abs_vector_distance = (real)fabs(vector_distance);

								if (abs_vector_distance > (real)fabs(point_distance) &&
									abs_vector_distance >= k_fog_minimum_normal_displacement)
								{
									real fraction = 0.0f - point_distance / vector_distance;

									if (collision->t > fraction)
									{
										bool behind = 0.0f > point_distance;

										collision->type = _collision_hit_fog_plane;
										collision->t = fraction;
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
					// The tree uses the current hit fraction to skip some farther candidates.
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
					// Skip repeated object entries in the cluster lists. The walks through
					// siblings and children do not check these marks.
					s_object_cluster_reference *reference = NULL;
					word object_flags = collision_flags_to_object_flags(flags);
					word type_mask = (word)(((dword)flags >> k_collision_biped_bit) & k_object_all_types_mask);
					s_object_cluster_iterator iterator;
					long object_index;

					for (object_index = cluster_first_collidable_object(cluster_index, &reference, &iterator); object_index != NONE;
						object_index = cluster_next_collidable_object(&reference, &iterator))
					{
						long object_mark_index = object_index & k_object_pool_index_mask;

						if (g_object_search_marks.marks[object_mark_index] == g_object_search_marks.stamp)
						{
							continue;
						}
						g_object_search_marks.marks[object_mark_index] = g_object_search_marks.stamp;
						// These checks cover the cluster entry. The chain also tests following
						// siblings without checking their types, exclusions or bounds.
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
				g_object_search_marks.active = false;
			}
			if (flags & k_collision_instances_flag)
			{
				g_cluster_marks_storage.is_instance_walk_active = false;
			}
			g_cluster_marks_storage.is_cluster_walk_active = false;
		}
	}

	// A miss leaves the point at the end of the line.
	point_at_line_fraction((*point_reference), (*vector_reference), collision->t, &collision->point);
	if (result && (flags & k_collision_adjust_hit_point_flag))
	{
		s_bsp3d *surface_bsp;

		if (collision->type != _collision_hit_level)
		{
			surface_bsp = (s_bsp3d *)collision_reference_get_data(collision);
		}
		else
		{
			surface_bsp = NULL;
		}
		/* Adjustment compares the hit's level leaf with the last recorded level leaf.
		   Rounding can put the computed point behind the surface or in another leaf.
		   For an instance or object it also compares the local tree's leaf with the one
		   that owns the surface. A missing tree or recorded leaf skips its comparison.
		   The instance or object BSP takes the world point without a transform. */
		if ((collision->end_location.leaf_index == NONE ||
			bsp3d_find_leaf(g_structure_bsp3d, 0 /* root */, &collision->point) == collision->end_location.leaf_index) &&
			(!surface_bsp || collision->leaf_index == NONE ||
			bsp3d_find_leaf(surface_bsp, 0 /* root */, &collision->point) == collision->leaf_index))
		{
			goto done;
		}

		// A mismatch moves the point 1/4096 unit along the normal without changing the fraction.
		point_at_line_fraction(&collision->point, &collision->plane.n, k_collision_hit_point_nudge_distance, &collision->point);
		location_find_for_position(&collision->end_location, &collision->point);
		if (collision->end_location.leaf_index == NONE ||
			surface_bsp && bsp3d_find_leaf(surface_bsp, 0 /* root */, &collision->point) == NONE)
		{
			// After the nudge either tree reporting solid space (no leaf) triggers backtracking.
			real normal_displacement = collision->plane.k * (*vector_reference)->k;
			normal_displacement += collision->plane.j * (*vector_reference)->j;
			normal_displacement += (*vector_reference)->i * collision->plane.i;
			real step;

			// The first step drops the normal offset and returns to the original line.
			// Full steps cover 1/4096 unit in plane distance or 1/32 of a parallel line.
			// Steps stop once every applicable tree gives a leaf. A step that would pass the start stops there.
			if (normal_displacement != 0.0f)
			{
				step = k_collision_hit_point_nudge_distance / (real)fabs(normal_displacement);
			}
			else
			{
				step = k_collision_hit_point_parallel_step;
			}
			do
			{
				real previous_fraction = collision->t - step;

				collision->t = previous_fraction > 0.0f ? previous_fraction : 0.0f;
				point_at_line_fraction((*point_reference), (*vector_reference), collision->t, &collision->point);
				location_find_for_position(&collision->end_location, &collision->point);
			}
			while (!(collision->t <= 0.0f) && (collision->end_location.leaf_index == NONE ||
				surface_bsp && bsp3d_find_leaf(surface_bsp, 0 /* root */, &collision->point) == NONE));
		}
	}

done:
	return result;
}

/* Traces the segment between two points and returns true on a hit.
   This declaration keeps the function out of line, as in the original. */
__declspec(noinline) bool collision_trace_between_points(long flags, point3f const *point0, point3f const *point1, long ignore_object_index,
	long other_ignored_object_index, s_collision_test_result *result);

/* Traces the segment from point0 to point1 and returns true on a hit.
   The flags and result follow the rules of collision_trace_line. */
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

/* Tests a line against one geometry instance and returns true on a hit.
   This declaration keeps the function out of line, as in the original. */
__declspec(noinline) bool collision_trace_single_instance(dword flags, s_collision_test_result *collision,
	long instance_index, point3f const *point, vector3f const *vector);

/* Returns true if the line hits the specified instance of the level's geometry.
   The result gets the point and location of the hit or, on a miss, those of the line's end.
   Unlike collision_trace_line, this supplies no default crossing directions. */
// @retail 0x169430
bool collision_trace_single_instance(dword flags, s_collision_test_result *collision, long instance_index,
	point3f const *point, vector3f const *vector)
{
	/* Written this way to match the original's code. */
	point3f const *const *point_reference = &point;
	collision->type = _collision_hit_nothing;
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
	location_find_for_position(&collision->end_location, &collision->point);
	return found;
}

/* Moves a point along the line from one position to another until something blocks it.
   On a miss result gets the destination. On a hit it gets a point backed away from the hit.
   Returns true if it writes result. A hit with no end cluster returns false and leaves result untouched.
   The direction and distance come from the possibly adjusted hit point. The step toward
   the start is 0.01 world units and can pass it. Below 0.0001 units the direction stays
   unnormalized, so the step covers 1% of the distance instead.
   The shot mask skips surfaces with k_surface_shot_pass_through_flag. The depleted biped filter applies
   to cluster entries and child searches, but skips following siblings of cluster entries. */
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
	if (collision_trace_line((k_collision_shot_mask | k_collision_skip_depleted_bipeds_flag),
		from, &vector, ignore_object_index, other_ignored_object_index, &collision))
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

/* Maps the starting point into the instance's coordinates. */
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

/* Scales and rotates the displacement of the sweep.
   Translation affects only the starting point. */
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

// Adds world-space shapes for the parts of one geometry instance that a sphere touches.
// point and search_radius give the sphere. The shapes come from the surfaces, edges and vertices that the sphere
// query records. An instance that fails the filter or lies out of reach adds nothing.
// The shapes allow for an upright capsule: height separates the centers of its ends, and capsule_radius is its radius.
// Edges between faces with identical oriented plane indices and some concave edges yield no shape.
// Each full array drops further shapes of its kind.
// query_radius is there to match the original's code.
// @retail 0x16a0a0
void collision_gather_instance_shapes(long instance_index, dword flags, point3f const *point, real search_radius,
	real height, real capsule_radius, s_collision_shape_collection *collection)
{
	real const &query_radius = search_radius;
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	s_structure_geometry_instance *instance = &bsp->instances[instance_index];
	s_structure_instance_definition *definition =
		TABLE_ENTRY(s_structure_instance_definition, bsp->instance_definitions, instance->definition_index);
	if (collision_instance_passes_filter(definition, instance_index, flags))
	{
		// Skip distant instances before searching their surfaces.
		real extent = instance->radius + query_radius;
		real dx = instance->center.x - point->x;
		real dy = instance->center.y - point->y;
		real dz = instance->center.z - point->z;
		real distance_squared = dz * dz;
		distance_squared += dx * dx;
		distance_squared += dy * dy;
		if (distance_squared <= extent * extent)
		{
			// The instance's BSP expects the sphere in local coordinates.
			transform4x3f inverse;
			matrix4x3_invert(&instance->transform, &inverse);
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

			// The walk needs the tree's planes and leaves. Expansion reads its edges and vertices.
			// The sphere query reads the instance's eight intact bits in a 32-bit word.
			s_bsp_sphere_hits hits;
			s_bsp3d const *geometry = &definition->bsp;
			if (collision_bsp_sphere_gather_hits(geometry, s_breakable_surface_slot_tables::k_instance_breakable_surface_limit,
				(dword const *)breakable_surface_intact_mask(instance_index), &local_point, scale * query_radius, &hits))
				collision_bsp_expand_sphere_hits(&hits, (s_collision_bsp_geometry const *)geometry,
					&instance->transform, height, capsule_radius, NONE, NONE, collection);
		}
	}
}

// Traces a line against one geometry instance as a step of a larger trace.
// Returns true and updates the fraction and surface only for a hit nearer than collision->t.
// The caller sets collision->t first. collision_trace_single_instance does so for a search of one instance.
// The caller computes the hit point and level location.
// Only crossings between two leaves marked for two-sided surfaces check the instance's mask.
// For a breakable surface with index 0 through 7, a set bit means intact and a clear bit
// rejects the surface. Higher indices count as intact.
// @retail 0x1691a0
bool collision_trace_instance(long instance_index, dword flags, dword test_flags, point3f const *point,
	vector3f const *vector, s_collision_test_result *collision)
{
	bool found = false;
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	s_structure_geometry_instance *instance = &bsp->instances[instance_index];
	s_structure_instance_definition *definition =
		TABLE_ENTRY(s_structure_instance_definition, bsp->instance_definitions, instance->definition_index);
	if (collision_instance_passes_filter(definition, instance_index, flags) &&
		segment_intersects_sphere(point, vector, &instance->center, instance->radius))
	{
		transform4x3f inverse;
		matrix4x3_invert(&instance->transform, &inverse);
		point3f local_point;
		vector3f local_vector;
		sweep_transform_point(&inverse, point, &local_point);
		sweep_transform_vector(&inverse, vector, &local_vector);
		s_bsp_trace_result hit;
		if (collision_bsp_trace_segment(test_flags, &definition->bsp, &hit, collision->t,
			s_breakable_surface_slot_tables::k_instance_breakable_surface_limit, breakable_surface_intact_mask(instance_index),
			&local_point, &local_vector))
		{
			collision->type = _collision_hit_instance;
			short material_index = hit.material_index;
			short const *material_type;
			if (material_index != NONE)
				material_type = &g_loaded_level_section->collision_materials[material_index].bsp_material_index;
			else
				material_type = &g_surface_material_none;
			collision->material_type = *material_type;
			collision->fog_plane_index = NONE;
			collision->geometry_instance_index = instance_index;
			collision->struck_object_index = NONE;
			collision_result_set_surface((s_collision_result_surface_view *)collision, (s_collision_surface_hit const *)&hit, &instance->transform);
			found = true;
		}
	}
	return found;
}

// Gathers nearby shapes from this sibling list and, unless skipped, its descendants.
// Failed filters or disjoint bounds exclude a whole subtree. Following siblings get their own tests.
// For each qualifying biped, the query tries to add the whole capsule.
// It skips each sphere or cylinder that has no room in its array.
// Vehicles, scenery, machines, controls and crates supply only the parts of their collision models
// that the search sphere touches. height and capsule_radius are as in collision_gather_instance_shapes.
// @retail 0x16a280
void __stdcall collision_gather_object_shapes(long object_index, dword flags, point3f const *point,
	real search_radius, real height, real capsule_radius, long ignore_object_index, long other_ignored_object_index,
	s_collision_shape_collection *collection)
{
	do
	{
		s_collision_object_header *header = &((s_collision_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask];
		s_collision_object *object = header->object;
		if (collision_object_test(object_index, header, object, flags, ignore_object_index, other_ignored_object_index))
		{
			// A miss against the parent's bounds also rules out its children.
			real extent = object->radius + search_radius;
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
					// Expand the biped's capsule downward from its upper sphere.
					point3f center;
					real object_height;
					real object_radius;
					biped_get_collision_capsule(object_index, &center, &object_height, &object_radius);
					center.z += object_height;
					collision_add_vertical_capsule(object_height + height, object_radius + capsule_radius,
						collection, object_index, NONE, NONE, 0, k_breakable_surface_none, &center, NONE);
					break;
				}
				case _object_kind_vehicle:
				case _object_kind_scenery:
				case _object_kind_machine:
				case _object_kind_control:
				case _object_kind_crate:
				{
					// Only the parts of the model touching the sphere contribute.
					s_collision_model_lookup lookup;
					s_collision_model_lookup *lookup_pointer = &lookup;
					if (lookup_pointer->initialize(object_index))
						collision_model_gather_sphere_hits(lookup_pointer, point, search_radius, height, capsule_radius, collection);
					break;
				}
				default:
					break;
				}
				if (!(flags & k_collision_skip_children_flag) && object->first_child_index != NONE)
					collision_gather_object_shapes(object->first_child_index, flags, point, search_radius, height, capsule_radius,
						ignore_object_index, other_ignored_object_index, collection);
			}
		}
		object_index = object->next_sibling_index;
	}
	while (object_index != NONE);
}

// Only the three counts are cleared when a shape collection is reused.
struct s_shape_counts
{
	short count[k_collision_shape_array_count];
};

// Returns the object index from the current cluster link, or NONE at the end.
// Stores the following link in next and prefetches it if it exists.
PRIVATE __forceinline long shape_cluster_next(s_record_pool *pool, long *next)
{
	long result;
	if (*next != NONE)
	{
		long size = pool->size;
		byte *records = pool->data;
		s_data_reference *entry = (s_data_reference *)(records + (*next & k_record_pool_index_mask) * size);
		long following = entry->next_reference_index;
		if (following != NONE)
			_mm_prefetch((char const *)(records + (following & k_record_pool_index_mask) * size), _MM_HINT_T0);
		*next = following;
		result = entry->data_index;
	}
	else
		result = NONE;
	return result;
}

// Collects nearby collision shapes and returns true if the collection contains any shapes.
// The search sphere has its center at position and a radius of search_radius plus 1/16 world unit.
// The flags select the level (k_collision_level_flag), instances (k_collision_instances_flag)
// and objects (k_collision_with_objects_flag). The shapes allow for an upright capsule: height separates the
// centers of its ends, and capsule_radius is its radius. A capsule test then needs only the center of the lower end.
// @retail 0x16a440
bool __stdcall collision_gather_shapes_in_sphere(dword flags, point3f const *position, real search_radius, real height,
	real capsule_radius, long ignore_object_index, long other_ignored_object_index, s_collision_shape_collection *shapes)
{
	// This view clears the three entries of shapes->counts with one record assignment.
	s_shape_counts *counts = (s_shape_counts *)shapes->counts;
	*counts = s_shape_counts();
	dword test_world = flags & k_collision_level_flag;
	byte query_requested = test_world;
	query_requested = query_requested || (flags & k_collision_instances_and_objects_mask);
	if (query_requested)
	{
		// The level walk records up to 256 leaves for instance and object searches, even if test_world is off.
		s_bsp_sphere_hits hits;
		search_radius += k_collision_sphere_query_padding;
		// The walk and the expansion below read two views of the same collision tree.
		// The original loads g_structure_collision_bsp for both. g_structure_bsp3d is a separate global.
		// The sphere walk tests the saved bytes one 32-bit word at a time.
		bool found = collision_bsp_sphere_gather_hits(g_structure_collision_bsp,
			s_breakable_surface_slot_tables::k_surface_slot_count,
			(dword const *)g_breakable_surface_state->structure_bits[g_scenario_loaded_structure],
			position, search_radius, &hits);
		if (found && test_world)
			collision_bsp_expand_sphere_hits(&hits, (s_collision_bsp_geometry const *)g_structure_collision_bsp,
				NULL, height, capsule_radius, NONE, NONE, shapes);
		if ((hits.touched_leaves.count > 0 && (flags & k_collision_instances_flag)) || (flags & k_collision_with_objects_flag))
		{
			// Visit each cluster and instance once. Skip repeated object indices in the cluster
			// lists. The walk through children and siblings does not check these marks.
			++g_cluster_marks_storage.current_cluster_stamp;
			g_cluster_marks_storage.is_cluster_walk_active = true;
			if (flags & k_collision_instances_flag)
			{
				++g_cluster_marks_storage.current_instance_stamp;
				g_cluster_marks_storage.is_instance_walk_active = true;
			}
			if (flags & k_collision_with_objects_flag)
			{
				++g_object_search_marks.stamp;
				g_object_search_marks.active = true;
				if (!(flags & k_collision_object_types_mask))
					flags |= k_collision_object_types_mask;
			}

			s_structure_bsp_tag *bsp = g_loaded_level_section;
			for (long leaf = 0; leaf < hits.touched_leaves.count; ++leaf)
			{
				long cluster = collision_leaf_cluster(hits.touched_leaves.indices[leaf]);
				if (g_cluster_marks_storage.cluster_visit_stamps[(short)cluster] == g_cluster_marks_storage.current_cluster_stamp)
					continue;
				g_cluster_marks_storage.cluster_visit_stamps[(short)cluster] = g_cluster_marks_storage.current_cluster_stamp;
				if (flags & k_collision_instances_flag)
				{
					// Use the same signed instance indices as the point query.
					s_level_cluster *cluster_view = &bsp->clusters[cluster];
					for (long i = 0; i < cluster_view->instance_count; i++)
					{
						long instance = ((short *)cluster_view->instance_indices)[i];
						if (g_cluster_marks_storage.instance_visit_stamps[(short)instance] == g_cluster_marks_storage.current_instance_stamp)
							continue;
						g_cluster_marks_storage.instance_visit_stamps[(short)instance] = g_cluster_marks_storage.current_instance_stamp;
						collision_gather_instance_shapes(instance, flags, position, search_radius, height, capsule_radius,
							shapes);
					}
				}
				if (flags & k_collision_with_objects_flag)
				{
					// Follow the item links populated by cluster_partition_add.
					long next = g_partition_colliding_storage.cluster_first_data_references[(short)cluster];
					for (long object = shape_cluster_next(g_partition_colliding_storage.data_references, &next); object != NONE;
						object = shape_cluster_next(g_partition_colliding_storage.data_references, &next))
					{
						long object_mark_index = object & k_object_pool_index_mask;
						if (g_object_search_marks.marks[object_mark_index] == g_object_search_marks.stamp)
							continue;
						g_object_search_marks.marks[object_mark_index] = g_object_search_marks.stamp;
						collision_gather_object_shapes(object, flags, position, search_radius, height, capsule_radius,
							ignore_object_index, other_ignored_object_index, shapes);
					}
				}
			}
			if (flags & k_collision_with_objects_flag)
				g_object_search_marks.active = false;
			if (flags & k_collision_instances_flag)
				g_cluster_marks_storage.is_instance_walk_active = false;
			g_cluster_marks_storage.is_cluster_walk_active = false;
		}
	}
	return shapes->sphere_count != 0 || shapes->cylinder_count != 0 || shapes->prism_count != 0;
}

// Fits a sphere against nearby shapes and returns true if at least one prism supplies a trace.
// Each prism extends a polygon along its normal. A projection of the center on or inside the polygon qualifies.
// An outside projection qualifies if the nearest candidate derived from the edges is less than
// one radius from the projection in that plane.
// Traces run up to one radius toward the chosen point and one away, stopping at the first
// hit whose normal dotted with the displacement is below -0.0001, even at the start.
// If the chosen point is at most 0.01 units from the center, a single trace follows the outward normal.
// If any one-way traces exist, only those count. The new center is the average of the midpoints.
// Half the shortest segment sets the radius, capped at the input radius.
// A nonpositive radius or no qualifying prism leaves the sphere unchanged and returns false.
// @retail 0x16a8e0
bool __stdcall collision_fit_sphere_in_free_space(long flags, point3f const *point, real radius,
	long ignore_object_index, long other_ignored_object_index, point3f *out, real *out_radius)
{
	s_collision_shape_collection shapes;
	bool result = false;
	if (radius > 0.0f)
	{
		// Two-way traces determine the sphere fit only if there are no one-sided normal traces.
		// The vector sums use the three coordinates of each point as components.
		point3f normal_trace_sum;
		point3f two_way_trace_sum;
		two_way_trace_sum = *g_real_math_origin3d;
		normal_trace_sum = *g_real_math_origin3d;
		long two_way_trace_count = 0;
		real two_way_trace_radius = radius;
		long normal_trace_count = 0;
		real normal_trace_radius = radius;

		// A capsule of zero height and radius leaves the nearby geometry unexpanded.
		collision_gather_shapes_in_sphere(flags, point, radius, 0.0f, 0.0f, ignore_object_index, other_ignored_object_index, &shapes);
		for (long index = 0; index < shapes.counts[_collision_shape_prism]; ++index)
		{
			// Project the center onto the face and test which side of each edge it lies on.
			s_prism_shape *prism = &shapes.prisms[index];
			bool inside = true;
			real distance = plane_distance_to_point(&prism->plane, point);
			point3f projected;
			real nearest_squared = k_real_max;
			real offset = 0.0f - distance;
			point_offset_along_vector(point, &prism->plane.n, offset, &projected);
			long point_count = prism->point_count;
			long vertex_count = point_count > k_prism_vertex_limit ? k_prism_vertex_limit : point_count;
			point3f closest;
			for (long vertex = 0; vertex < vertex_count; ++vertex)
			{
				long next = (vertex + 1) % prism->point_count;
				point3f first;
				point3f second;
				// Unprojection takes the adjacent x and y fields of point2f as a pair of reals.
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
					// Only edges with the projection on the edge line or its inner side supply candidates.
					// The perpendicular keeps the edge's length, so the candidate need not lie on the edge.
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
					real separation_squared = length_sq3f(&difference);
					if (nearest_squared > separation_squared)
					{
						nearest_squared = separation_squared;
						closest = clamped;
					}
				}
			}

			real separation_squared;
			if (inside)
			{
				closest = projected;
				separation_squared = 0.0f;
			}
			else
				separation_squared = nearest_squared;
			// This test uses separation in the plane and ignores the center's distance from the plane.
			if (radius * radius > separation_squared)
			{
				vector3f direction;
				point3f positive;
				point3f negative;
				bool use_normal = true;
				if (!(fabs(distance) < k_sphere_fit_normal_threshold && inside))
				{
					vector3d_from_points3d(point, &closest, &direction);
					if (normalize3d(&direction) > k_sphere_fit_normal_threshold)
						use_normal = false;
				}
				// Even a valid direction gives way to the normal at or below the 0.01 cutoff.
				// If any such segments exist, they alone determine the fit.
				if (use_normal)
				{
					vector3f ray;
					s_ray_shape_result normal_hit;
					vector3f_assign(&ray, prism->plane.n.i * radius, prism->plane.n.j * radius, prism->plane.n.k * radius);
					if (collision_trace_shapes(&shapes, point, &ray, &normal_hit))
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
					if (collision_trace_shapes(&shapes, point, &ray, &hit))
						positive = hit.position;
					else
						vector3f_add((vector3f const *)point, &ray, (vector3f *)&positive);
					vector3f_scale(&direction, 0.0f - radius, &ray);
					if (collision_trace_shapes(&shapes, point, &ray, &hit))
						negative = hit.position;
					else
						vector3f_add((vector3f const *)point, &ray, (vector3f *)&negative);
				}

				// Each segment contributes a midpoint and limits the radius.
				point3f middle;
				point3f_midpoint(&positive, &negative, &middle);
				vector3f half;
				vector3d_from_points3d(&positive, &middle, &half);
				real available = magnitude3d(&half);
				if (use_normal)
				{
					vector3f_add((vector3f const *)&normal_trace_sum, (vector3f const *)&middle, (vector3f *)&normal_trace_sum);
					if (normal_trace_radius > available)
						normal_trace_radius = available;
					++normal_trace_count;
				}
				else
				{
					vector3f_add((vector3f const *)&two_way_trace_sum, (vector3f const *)&middle, (vector3f *)&two_way_trace_sum);
					if (two_way_trace_radius > available)
						two_way_trace_radius = available;
					++two_way_trace_count;
				}
			}
		}

		// A one-way trace takes precedence over all the two-way traces.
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

s_object_search_marks g_object_search_marks;

// Adds shapes for the parts of an object's collision model that a sphere touches.
// point and search_radius give the sphere in world space. The shapes allow for an upright capsule: height separates
// the centers of its ends, and capsule_radius is its radius.
// Returns true if the sphere query records a surface, edge or vertex in any selected BSP of the
// model, even if the collection is full. The sphere must cross a splitting
// plane for the query to test its surfaces. Tangency alone does not count.
// Each model node has a transform that places its BSP in the world. Its inverse maps the
// sphere into node coordinates and scales the radius. The new shapes are in world space again.
// A recorded edge can yield no shape even with room in the collection.
// @retail 0x1f0230
bool __stdcall collision_model_gather_sphere_hits(s_collision_model_lookup *lookup, point3f const *point, real search_radius,
	real height, real capsule_radius, s_collision_shape_collection *collection)
{
	bool result = false;
	s_collision_model_walk iterator;
	// The initializer treats the region choices as one s_collision_permutation_choices record
	// in s_collision_walk_start.
	collision_model_bsp_iterator_initialize((dword)lookup->found_collision_tag, (s_collision_walk_start *)&iterator,
		(s_model_collision_mappings *)lookup->model_tag_data, lookup->region_permutations);
	while (iterator.advance())
	{
		dword bsp_key = iterator.bsp_key;
		// This form stands to match the original's code.
		transform4x3f const *matrix = lookup->matrices_by_node + (bsp_key & k_bsp_key_node_mask);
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
		// The walk reads the tree's planes and leaves, the builders its surface geometry.
		s_bsp_sphere_hits hits;
		if (collision_bsp_sphere_gather_hits(iterator.current_bsp, 0, NULL, &local, scale * search_radius, &hits))
		{
			collision_bsp_expand_sphere_hits(&hits, (s_collision_bsp_geometry *)iterator.current_bsp,
				matrix, height, capsule_radius, lookup->object_index, bsp_key, collection);
			result = true;
		}
	}
	return result;
}
