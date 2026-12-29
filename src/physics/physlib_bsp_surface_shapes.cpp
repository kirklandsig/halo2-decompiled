// @flags /O2 /arch:SSE /Gr
// Builds physics shapes for individual surfaces, collision BSPs and the whole level, including
// geometry instances and scenery. Start at c_physlib_level_surface_collection::make_shape near the end.
// Box and sphere queries return keys that identify nearby shapes within a collection.
// physlib_bsp_surface_keys.cpp explains how each kind of key is packed.
// physlib_surface_get_material_index finds the material of a surface.
// The last section shares methods between shapes that store the needed fields in the same places.
// c_vertex_shape::ray_test tests one polygon. query_box and physlib_bsp_query_sphere search the level.
#include "structure_geometry.h"
#include "collision_bsp_queries.h"
#include "collision_model_shapes.h"
#include "physics_model_body_assembly.h"
#include "physlib_shape_vertex_layout.h"
#include "counted_shape_collection.h"
#include "object_tag_definitions.h"
#include "object_datum.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "globals.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "box_points.h"
#include <xmmintrin.h>
#include <float.h>
#include <new>
#include "physlib_tree_shape.h"
#include "physlib_tree_shape_key_queries.h"
#include "physlib_reference.h"
#include "physlib_swept_shape.h"
#include "tag_shape_tree.h"
#include "physics_part_tables.h"
#include "physlib_bsp_surface_shapes.h"
#include "physlib_point_array_bounds.h"
#include "vector_dominant_axis.h"
#include "polygon2d_geometry.h"
#include "physlib_box_bounds.h"
#include "frustum_projection.h"
#include "breakable_surface_groups.h"
#include "object_model_transforms.h"
#include "physlib_scenery_map.h"
#include "physlib_transform.h"
#include "layout_checks.h"
#include "physlib_query_transform.h"
#include "physlib_rounded_shape_types.h"
#include "level_collision_shape.h"
#include "physlib_shuffle_orders.h"
#include "physlib_multisphere_query.h"
#include "physlib_reversed_cast.h"

#define k_physlib_instance_query_tolerance 0.0001f

/* A collision BSP divides space with planes. s_shape_source shows the surfaces, edges and
   vertices of s_bsp3d. A surface knows the first of its edges. An edge lies between two
   surfaces, and each of its arrays has one element for either side.
   s_collision_bsp_edge names the two surfaces separately. */
struct s_shape_edge
{
	word vertices[2];
	word next[2];
	short surfaces[2];
};

struct s_shape_source
{
	byte unknown00[0x2c];
	s_bsp_collision_surface *surfaces;
	long edge_count;
	s_shape_edge *edges;
	long vertex_count;
	s_collision_bsp_vertex *vertices;
};

struct s_shape_ray
{
	point3f start;
	long unused_start_w;
	point3f end;
};

/* fraction is the place of the hit on the ray. Before a test it is the limit that a hit must stay below. */
struct s_shape_ray_result
{
	vector3f normal;
	real normal_w;
	long key; /* set by the collection, not by the polygon */
	real fraction;
};

/* The ray test returns a record containing a bool to match the original's code. */
struct s_ray_test_hit
{
	bool value;
	s_ray_test_hit(bool hit) { value = hit; }
};

/* The shape of one collision surface: a polygon of up to eight vertices. material_model_index is the model tag
   that has the surface's material, or NONE for the structure BSP, and material_index is the place of the
   material there. is_structure_surface is 1 for the structure BSP itself and 0 for other polygons. */
struct c_vertex_shape : c_physlib_typed_rounded_shape_base
{
	enum { k_vertex_capacity = 8, k_vertex_id_lane = 3 };

	long surface_index;
	long vertex_count;
	short material_index;
	byte flags;
	byte is_structure_surface;
	long material_model_index;
	// Each group holds x, y, z and the packed index. Scalar storage keeps the shape's alignment.
	real vertices_raw[k_vertex_capacity * k_physlib_vector_lane_count];
	c_vertex_shape(s_shape_source *source, byte is_structure_surface, long material_model, long surface_index,
		long user, const transform4x3f *matrix);

	__m128 *vertices() { return (__m128 *)this->vertices_raw; }

	static void operator delete(void *block)
	{
		g_physlib_memory_allocator->release_block((long)block, ((c_physlib_object_base *)block)->size_and_flags,
			k_physlib_shape_memory_tag);
	}

	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _physlib_shape_type_surface; }
	virtual void get_bounds(const void *matrix, real expansion, void *output);
	virtual float reach(__m128 const *direction) const;
	virtual s_ray_test_hit ray_test(const s_shape_ray *ray, s_shape_ray_result *result);
	virtual void collect_hit(void const *query, s_physlib_hit_body_view const *body, c_physlib_ray_hit_collector *collector) const;
	virtual void get_descriptor();
	virtual void get_vertices() { c_vertex_shape::get_descriptor(); }
	virtual void get_supporting_vertex(const __m128 *direction, __m128 *out);
	virtual void gather_vertices(const word *indices, long count, __m128 *out);
	virtual void get_first_vertex(__m128 *out);
	virtual long vertex_limit() const { return NONE; }
};

/* A vertex of the shape as four reals. They are set through the accessor to match the original's code. */
struct s_shape_vector4
{
	real components[4];

	real &operator()(long index) { return components[index]; }

	void set(real x, real y, real z, real w)
	{
		(*this)(0) = x;
		(*this)(1) = y;
		(*this)(2) = z;
		(*this)(3) = w;
	}
};

/* Each surface polygon uses this collision radius. */
real g_physlib_bsp_polygon_margin = 0.01f;

// Applies scale, rotation and translation to a surface vertex.
PRIVATE inline void shape_transform_point(const transform4x3f *matrix, const point3f *point, point3f *result)
{
	real x = point->x, y = point->y, z = point->z;
	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	result->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
	result->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	result->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
}

/* Builds the surface's polygon by walking its edges once, transforming the vertices if a matrix is supplied.
   The low bits of the fourth component carry the vertex index for gather_vertices.
   The polygon margin is read indirectly to match the original's code. */
// @retail 0x1edd00
c_vertex_shape::c_vertex_shape(s_shape_source *source, byte is_structure_surface, long material_model, long index,
	long user_data, const transform4x3f *matrix) : c_physlib_typed_rounded_shape_base(*(real const *)&g_physlib_bsp_polygon_margin)
{
	vertex_count = 0;
	this->is_structure_surface = is_structure_surface;
	surface_index = index;
	material_model_index = material_model;
	s_bsp_collision_surface *surface = &source->surfaces[index];
	long edge_index = surface->first_edge_index;
	long first_edge = edge_index;
	do
	{
		s_shape_edge *edge = &source->edges[edge_index];
		bool side = edge->surfaces[1] == index;
		const point3f *point = &source->vertices[edge->vertices[side]].position;
		point3f transformed;
		if (matrix)
		{
			shape_transform_point(matrix, point, &transformed);
			point = &transformed;
		}
		s_shape_vector4 *vertex = (s_shape_vector4 *)&vertices_raw[vertex_count * (long)k_physlib_vector_lane_count];
		vertex->set(point->x, point->y, point->z, 0.0f);
		*(long *)&vertices_raw[vertex_count * (long)k_physlib_vector_lane_count + k_vertex_id_lane] =
			vertex_count | k_physlib_vertex_id_float_tag;
		vertex_count++;
		edge_index = edge->next[side];
	} while (edge_index != first_edge);
	material_index = surface->material_index;
	flags = surface->flags;
	user_value = user_data;
}

// Returns the fraction along the ray at the plane crossing. The vector along runs from start to end,
// and offset points from the plane to the start. Parallel rays return zero even off the plane,
// so the polygon test uses the projected start point.
static __forceinline real plane_ray_fraction(vector3f const *normal, vector3f const *along, vector3f const *offset)
{
	real dot = dot3f(normal, along);
	real fraction;
	if (dot != 0.0f)
		fraction = dot3f(normal, offset) * (-1.0f / dot);
	else
		fraction = 0.0f;
	return fraction;
}

// Returns a true hit flag if the ray hits the polygon before the fraction in result.
// A hit replaces the fraction and writes the plane normal. The test ignores the radius.
// The first three vertices define the plane. The test drops the axis with the largest absolute
// normal component to check whether the point lies inside the polygon in two dimensions.
// A parallel ray can hit at its start even off the plane.
// @retail 0x1edf50
s_ray_test_hit c_vertex_shape::ray_test(const s_shape_ray *ray, s_shape_ray_result *result)
{
	point3f origin;
	real_point3d_set(&origin, vertices_raw[0], vertices_raw[1], vertices_raw[2]);
	point3f ray_end;
	real_point3d_set(&ray_end, ray->end.x, ray->end.y, ray->end.z);
	point3f ray_start;
	real_point3d_set(&ray_start, ray->start.x, ray->start.y, ray->start.z);
	vector3f direction;
	vector3d_from_points3d(&ray_start, &ray_end, &direction);
	// The first vertex serves as the origin for the plane test. Each fourth float holds an index.
	vector3f first, second;
	point3f p1, p2;
	real_point3d_set(&p1, vertices_raw[4], vertices_raw[5], vertices_raw[6]);
	real_point3d_set(&p2, vertices_raw[8], vertices_raw[9], vertices_raw[10]);
	vector3d_from_points3d(&origin, &p1, &first);
	vector3d_from_points3d(&origin, &p2, &second);
	plane3f plane;
	cross3f(&first, &second, &plane.n);
	s_ray_test_hit found(false);
	normalize3d(&plane.n);
	plane.d = 0.0f;
	vector3f offset;
	offset.i = ray_start.x - origin.x;
	offset.j = ray_start.y - origin.y;
	offset.k = ray_start.z - origin.z;
	// A crossing outside the segment cannot replace the nearest hit.
	real fraction = plane_ray_fraction(&plane.n, &direction, &offset);
	if (fraction < result->fraction)
	{
		real bounded = fraction < 0.0f ? 0.0f : fraction > 1.0f ? 1.0f : fraction;
		if (bounded == fraction)
		{
			// The point and polygon share the same two projection axes.
			long const &dominant_axis = vector3f_get_dominant_axis(&plane.n);
			short axis = (short)dominant_axis;
			bool positive = plane.n.n[axis] > 0.0f;
			point3f point;
			vector3f_add_scaled((vector3f const *)&ray_start, &direction, fraction, (vector3f *)&point);
			point2f projected;
			projected.x = point.n[g_projection_axis_order_table[axis * 2 + positive][0]];
			projected.y = point.n[g_projection_axis_order_table[axis * 2 + positive][1]];
			point2f polygon[k_vertex_capacity];
			for (long i = 0; i < vertex_count; ++i)
			{
				point2f *vertex2d = &polygon[i];
				point3f const *vertex = (point3f const *)&vertices_raw[i * (long)k_physlib_vector_lane_count];
				vertex2d->x = vertex->n[g_projection_axis_order_table[axis * 2 + positive][0]];
				vertex2d->y = vertex->n[g_projection_axis_order_table[axis * 2 + positive][1]];
			}
			long count = vertex_count;
			if (polygon2d_is_point_inside(polygon, (short)count, &projected, 0.0f))
			{
				found.value = true;
				result->fraction = fraction;
				vector3f const *normal = &plane.n;
				vector3f *const &out = &result->normal;
				out->i = normal->i;
				out->j = normal->j;
				out->k = normal->k;
				result->normal_w = 0.0f;
			}
		}
	}
	return found;
}

// Writes the bounds of the transformed polygon to output. The expansion is not used.
// @retail 0x1eded0
void c_vertex_shape::get_bounds(const void *matrix, real expansion, void *output)
{
	c_transformed_point points[k_vertex_capacity];
	for (long i = 0; i < vertex_count; i++)
		points[i].transform(matrix, &vertices()[i]);
	physlib_compute_strided_point_bounds(points, vertex_count, sizeof(c_transformed_point), (s_physlib_bounds *)output);
}

// Stops at a breakpoint. A surface polygon gives neither the layout of its vertex array nor, through get_vertices,
// the array itself.
// @retail 0x1edf40
void c_vertex_shape::get_descriptor()
{
	__debugbreak();
	__assume(0);
}

// Copies the first vertex, including its packed index.
// @retail 0x1ee340
void c_vertex_shape::get_first_vertex(__m128 *out)
{
	*out = vertices()[0];
}

// Writes the vertex that lies farthest along the direction to out.
// @retail 0x1ee350
void c_vertex_shape::get_supporting_vertex(const __m128 *direction, __m128 *out)
{
	long best = 0;
	real best_dot = -FLT_MAX;
	for (long i = 0; i < vertex_count; i++)
	{
		__m128 p = _mm_mul_ps(vertices()[i], *direction);
		__m128 sum = _mm_add_ss(_mm_shuffle_ps(p, p, k_shuffle_splat_y), p);
		sum = _mm_add_ss(_mm_shuffle_ps(p, p, k_shuffle_splat_z), sum);
		real dot;
		_mm_store_ss(&dot, sum);
		if (dot > best_dot)
		{
			best_dot = dot;
			best = i;
		}
	}
	*out = vertices()[best];
}

// Copies the vertices selected by the indices into the output array.
// @retail 0x1ee3d0
void c_vertex_shape::gather_vertices(const word *indices, long count, __m128 *out)
{
	for (long i = count - 1; i >= 0; i--)
	{
		out[i] = vertices()[indices[i]];
	}
}

/* The start of c_vertex_shape, the shape of one collision surface. The lookup below reads only material_index and
   material_model_index. */
struct s_surface_material_view
{
	byte unknown00[0x18];
	short material_index;
	byte flags;
	byte is_structure_surface;
	long material_model_index;
};

short g_physlib_default_material_index;

// Finds the material of a surface, an index into the materials of the globals tag. Writes it to result and
// returns result. A tag index selects the model's material table. Otherwise the structure BSP supplies the material,
// or the default applies if the index is NONE. The record and the comma expression are there to match the
// original's code.
// @retail 0x1ee410
short *physlib_surface_get_material_index(const s_surface_material_view *surface, short *result)
{
	struct { short value; } local;
	long tag_index;
	local.value = (tag_index = surface->material_model_index, g_physlib_default_material_index);
	if (tag_index != NONE)
	{
		s_tag_instance *tags = g_tag_instances;
		local.value = ((s_model_tag_view *)tags[tag_index & k_tag_index_mask].bytes)->
			materials[surface->material_index].material_index;
	}
	else if (surface->material_index != NONE)
	{
		local.value = g_loaded_level_section->collision_materials[surface->material_index].bsp_material_index;
	}
	*result = local.value;
	return result;
}

// Computes the world bounds of a transformed box and grows them by expansion on each side.
// Writes both corners through the address of the first vector in the bounds record.
inline void physlib_box_compute_bounds(__m128 const *matrix, __m128 const *extent,
	__m128 const *center, real expansion, s_physlib_shape_collection_bounds *output)
{
	physlib_box_compute_bounds(matrix, extent, center, expansion, &output->lower);
}

// Writes the bounds of the collection's transformed box to output. The expansion grows the box.
// @retail 0x1ef040
void bounded_shape_collection::get_bounds(const __m128 *matrix, real expansion, s_physlib_shape_collection_bounds *output) const
{
	physlib_box_compute_bounds(matrix, (const __m128 *)&extent,
		(const __m128 *)&center, expansion, output);
}

// Returns the number of surfaces. The last one does not count if k_collision_surface_excluded_flag is set.
// @retail 0x1ee470
long c_bsp_surface_collection::child_count()
{
	long result = 0;
	s_bsp3d *collision_tree = owner;
	result = collision_tree->surface_count;
	if (collision_tree->surface_count > 0)
	{
		const s_collision_bsp_surface_view *last;
		last = &collision_tree->surfaces[collision_tree->surface_count - 1];
		word flags = last->flags_and_material;
		if ((flags & k_collision_surface_excluded_flag) != 0)
		{
			result--;
		}
	}
	return result;
}

// Returns the first surface key or NONE if the collection is empty.
// @retail 0x1ee490
long c_bsp_surface_collection::first_key() const
{
	return get_count() > 0 ? 0 : NONE;
}

// Returns the following surface key or NONE at the end.
// @retail 0x1ee4a0
dword c_bsp_surface_collection::next_key(dword index) const
{
	if (index != NONE && index < (dword)(get_count() - 1))
		return index + 1;
	return NONE;
}

// Builds the shape of a surface in the caller's storage.
// @retail 0x1ee4d0
void const *c_bsp_surface_collection::make_shape(dword index, void *storage) const
{
	return new (storage) c_vertex_shape((s_shape_source *)owner, false, material_model_index, index, 0, NULL);
}

// Builds the shape of a surface in the caller's storage and gives it a user value. A matrix, if there is one,
// transforms the vertices.
// @retail 0x1ee500
c_vertex_shape *c_bsp_surface_collection::make_transformed_shape(long index, long user_data,
	void *storage, const transform4x3f *matrix)
{
	return new (storage) c_vertex_shape((s_shape_source *)owner, false, material_model_index, index, user_data, matrix);
}

#include "physlib_bsp_shape_owner.h"

c_physlib_level_tree_shape *g_physlib_bsp_shape_owner;

// @retail 0x1ee530 deleting c_physlib_level_tree_shape

// Drops the reference that this class itself holds on the collection and clears the global tree pointer.
// @retail 0x1ee560
c_physlib_level_tree_shape::~c_physlib_level_tree_shape()
{
	physlib_reference_remove(level_collection);
	level_collection = 0;
	g_physlib_bsp_shape_owner = 0;
}

#include "physlib_bsp_surface_keys.h"

#include "physlib_bsp_rigid_body.h"

c_physlib_level_surface_collection *g_physlib_bsp_shape_collection;

// Stores half the size of the bounds along one axis. The destination is volatile to match the original's
// code.
PRIVATE __forceinline void bounds_half_extent_set(real maximum, real minimum, real volatile *destination)
{
	*destination = (maximum - minimum) * 0.5f;
}

// Takes the bounds of the whole collection from the vertices of the structure's collision BSP.
// @retail 0x1eed40
c_physlib_level_surface_collection::c_physlib_level_surface_collection()
{
	user_value = 0;
	g_physlib_bsp_shape_collection = this;
	box3f bounds = *(box3f *)g_real_math_empty_bounds3d;
	s_shape_source *source = (s_shape_source *)g_structure_collision_bsp;
	for (long i = 0; i < source->vertex_count; i++)
	{
		box3f_include_point(&bounds, &source->vertices[i].position);
	}
	box3f_center(&bounds, (point3f *)&center);
	center.w = 0.0f;
	bounds_half_extent_set(bounds.x1, bounds.x0, &extent.x);
	bounds_half_extent_set(bounds.y1, bounds.y0, &extent.y);
	bounds_half_extent_set(bounds.z1, bounds.z0, &extent.z);
	extent.w = 0.0f;
}

// Clears the global pointer to the level surface collection.
// @retail 0x1eefe0 deleting
c_physlib_level_surface_collection::~c_physlib_level_surface_collection()
{
	g_physlib_bsp_shape_collection = 0;
}

/* The sphere query takes the center with the radius in the fourth component. */
struct c_sphere_probe
{
	__m128 value;
	c_sphere_probe(const __m128 *center, real radius)
	{
		value = *center;
		value.m128_f32[k_physlib_sphere_radius_lane] = radius;
	}
};

/* s_bsp_shape_storage::tree searches the surfaces of one geometry definition.
   This view of c_physics_model_shape_tree calls only query_sphere and query_box.
   The other methods omit their signatures because they only mark positions in the virtual table. */
struct c_instance_surface_query
{
	virtual void destructor_slot() {}
	virtual void copy_name() {}
	virtual void set_name() {}
	virtual void get_type_descriptor() {}
	virtual void add_referenced_object() {}
	virtual void shape_kind() {}
	virtual void get_bounds() {}
	virtual void reach() {}
	virtual void cast_ray() {}
	virtual void collect_hits() {}
	virtual void query_sphere(const c_sphere_probe &sphere, s_surface_key_array *keys) {}
	virtual void query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance, s_surface_key_array *keys) {}
};

// Turns a transform of the game into one of the physics library. The scale is left out.
PRIVATE __forceinline void query_transform(const transform4x3f *matrix, c_query_transform *output)
{
	__m128 *axes = output->axes;
	axes[0].m128_f32[0] = matrix->forward.i;
	axes[0].m128_f32[1] = matrix->forward.j;
	axes[0].m128_f32[2] = matrix->forward.k;
	axes[0].m128_f32[3] = 0.0f;
	axes[1].m128_f32[0] = matrix->left.i;
	axes[1].m128_f32[1] = matrix->left.j;
	axes[1].m128_f32[2] = matrix->left.k;
	axes[1].m128_f32[3] = 0.0f;
	axes[2].m128_f32[0] = matrix->up.i;
	axes[2].m128_f32[1] = matrix->up.j;
	axes[2].m128_f32[2] = matrix->up.k;
	axes[2].m128_f32[3] = 0.0f;
	__m128 translation;
	real *position = translation.m128_f32;
	position[0] = matrix->position.x;
	position[1] = matrix->position.y;
	position[2] = matrix->position.z;
	position[3] = 0.0f;
	output->position = translation;
}

// Takes a key out of the list. The others keep their order.
PRIVATE __forceinline void query_remove_key(s_surface_key_array *keys, long index)
{
	--keys->count;
	for (long i = index; i < keys->count; ++i)
		keys->keys[i] = keys->keys[i + 1];
}

// Turns the keys from first on, which are surfaces of one instance, into keys of the whole level
// (_level_key_kind_instance_surface), and takes out those that are not active.
// A breakable surface is active only while it is intact.
PRIVATE __forceinline void query_remap_keys(void const *owner, s_surface_key_array *keys, long first, long instance_index)
{
	for (long i = first; i < keys->count; ++i)
	{
		dword key = ((keys->keys[i] | k_level_key_instance_surface_high_word) << k_level_key_part_shift) | instance_index;
		if (physlib_surface_key_is_active(owner, key))
			keys->keys[i] = key;
		else
		{
			query_remove_key(keys, i);
			--i;
		}
	}
}

// Finds the active children of the level that a box may touch. extent is half the size of the box. The key of
// a whole instance is replaced by keys of its surfaces, at the end of the list. An instance with more
// than k_level_key_part_count surfaces stays whole, because a key has only 13 bits for the surface.
// Filtering and replacement also affect keys already in the list.
// @retail 0x1ee820
void c_physlib_level_tree_shape::query_box(const c_query_transform *matrix, const __m128 *extent,
	real tolerance, s_surface_key_array *keys)
{
	((c_physlib_tree_shape_query_view *)this)->query_box(matrix, extent, tolerance, keys);
	physlib_bsp_filter_surface_keys(keys, this);
	for (long i = 0; i < keys->count; ++i)
	{
		dword key = keys->keys[i];
		long instance_index = key & k_level_key_index_mask;
		if ((key & k_level_key_kind_mask) == k_level_key_instance_bits)
		{
			s_structure_bsp_tag *level = g_loaded_level_section;
			s_structure_geometry_instance *instance = &level->instances[instance_index];
			s_structure_instance_definition *definition = &level->instance_definitions[instance->definition_index];
			if (definition->bsp.surface_count <= k_level_key_part_count)
			{
				s_bsp_shape_storage *shape = definition->shape_storage;
				c_query_transform transform, local;
				query_transform(&instance->transform, &transform);
				local.inverse_product(&transform, matrix);
				query_remove_key(keys, i);
				long first = keys->count;
				--i;
				c_instance_surface_query *instance_query = (c_instance_surface_query *)shape->tree;
				instance_query->query_box(&local, extent, tolerance, keys);
				query_remap_keys(&level_collection, keys, first, instance_index);
			}
		}
	}
}

// Finds the children of the level that a sphere may touch. The fourth component of sphere is its radius.
// Filtering and expansion also affect keys already in the list. When expand_instances is set, instances with at most
// k_level_key_part_count surfaces become individual surface keys. These keys always undergo the activity test.
// @retail 0x1ee5b0
void physlib_bsp_query_sphere(c_physlib_level_tree_shape *owner, const __m128 *sphere, bool expand_instances,
	bool filter, s_surface_key_array *keys)
{
	((c_physlib_tree_shape_query_view *)owner)->query_sphere(sphere, keys);
	if (filter)
		physlib_bsp_filter_surface_keys(keys, owner);
	if (expand_instances)
	{
		for (long i = 0; i < keys->count; ++i)
		{
			dword key = keys->keys[i];
			long instance_index = key & k_level_key_index_mask;
			if ((key & k_level_key_kind_mask) == k_level_key_instance_bits)
			{
				s_structure_bsp_tag *level = g_loaded_level_section;
				s_structure_geometry_instance *instance = &level->instances[instance_index];
				s_structure_instance_definition *definition = &level->instance_definitions[instance->definition_index];
				if (definition->bsp.surface_count <= k_level_key_part_count)
				{
					s_bsp_shape_storage *shape = definition->shape_storage;
					c_query_transform transform;
					c_query_point center;
					center.value = *sphere;
					query_transform(&instance->transform, &transform);
					center.inverse_transform(&transform, &center.value);
					query_remove_key(keys, i);
					long first = keys->count;
					--i;
					((c_instance_surface_query *)shape->tree)->query_sphere(
						c_sphere_probe(&center.value, sphere->m128_f32[k_physlib_sphere_radius_lane]), keys);
					query_remap_keys(&owner->level_collection, keys, first, instance_index);
				}
			}
		}
	}
}

// Searches a world-axis-aligned box given by its corners. As in query_box, small enough instances are
// searched separately in local coordinates, here with a fixed tolerance of 0.0001.
// Filtering and replacement also affect keys already in the list.
// @retail 0x1eea50
void c_physlib_level_tree_shape::query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys)
{
	((c_physlib_tree_shape_query_view *)this)->query_bounds(bounds, keys);
	physlib_bsp_filter_surface_keys(keys, this);
	for (long i = 0; i < keys->count; ++i)
	{
		dword key = keys->keys[i];
		long instance_index = key & k_level_key_index_mask;
		if ((key & k_level_key_kind_mask) == k_level_key_instance_bits)
		{
			s_structure_bsp_tag *level = g_loaded_level_section;
			s_structure_geometry_instance *instance = &level->instances[instance_index];
			s_structure_instance_definition *definition = &level->instance_definitions[instance->definition_index];
			if (definition->bsp.surface_count <= k_level_key_part_count)
			{
				s_bsp_shape_storage *shape = definition->shape_storage;
				c_query_transform transform, world, local;
				query_transform(&instance->transform, &transform);
				__m128 half = _mm_set_ss(0.5f);
				__m128 extent = _mm_mul_ps(_mm_shuffle_ps(half, half, k_shuffle_splat_x), _mm_sub_ps(bounds->maximum, bounds->minimum));
				world.axes[0] = _mm_setzero_ps();
				world.axes[1] = _mm_setzero_ps();
				world.axes[2] = _mm_setzero_ps();
				world.axes[0].m128_f32[0] = 1.0f;
				world.axes[1].m128_f32[1] = 1.0f;
				world.axes[2].m128_f32[2] = 1.0f;
				world.position = _mm_add_ps(bounds->minimum, extent);
				local.inverse_product(&transform, &world);
				query_remove_key(keys, i);
				long first = keys->count;
				--i;
				c_instance_surface_query *query = (c_instance_surface_query *)shape->tree;
				query->query_box(&local, &extent, k_physlib_instance_query_tolerance, keys);
				query_remap_keys(&level_collection, keys, first, instance_index);
			}
		}
	}
}

// Finds active children the sphere may touch and expands instances that fit in a key.
// @retail 0x1ee800
void c_physlib_level_tree_shape::query_sphere(const __m128 *sphere, s_surface_key_array *keys)
{
	physlib_bsp_query_sphere(this, sphere, true, true, keys);
}

// This view of c_child_transform in child_transform.h holds the transform as a c_query_transform, through which
// the axes of scenery are copied to match the original's code.
#define c_child_transform_axes_view c_child_transform
struct c_child_transform_axes_view : c_physlib_reference_counted
{
	dword user_value;
	c_physlib_reference_counted *child;
	c_query_transform transform;
	c_child_transform_axes_view(c_physlib_reference_counted *child_shape);
	float physlib_transform_shape_get_reach(__m128 const &direction) const;
	c_physlib_child_ray_result physlib_transform_shape_cast_ray(s_physlib_child_ray const *ray, s_physlib_child_ray_hit *hit) const;
	void physlib_transform_shape_collect_hits(s_physlib_child_ray const *ray, s_physlib_child_collidable const *body, void *collector) const;
};
#undef c_child_transform_axes_view

// Builds a scenery shape in the supplied storage and returns it. The constructor takes a reference to the
// child. The function drops it at once, so the shape does not keep its child alive.
// A _level_key_kind_collision_scenery key places the permutation's first collision BSP at the object's first
// node. A _level_key_kind_physics_scenery key places the first physics body at its node or uses the object's
// root transform if the body has no node.
// collision_bsp_construct_shapes builds the wrapper, tree and surface collection in the
// byte arrays of s_bsp_shape_storage. The wrapper holds the tree as a single child.
// @retail 0x1ef070
c_child_transform *physlib_scenery_make_shape(dword key, void *storage)
{
	long packed_region_and_permutation = (key >> k_level_key_part_shift) & k_level_key_part_mask;
	long object_index = g_physlib_scenery_map[key & k_level_key_index_mask];
	// The object lookups use byte strides to match the original's code.
	s_object_common_datum *object = ((s_object_header_datum *)(g_object_headers->data +
		(object_index & k_record_pool_index_mask) * (long)sizeof(s_object_header_datum)))->object;
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
	// Direct indexing of the region, permutation or rigid body changes the generated code.
	// The low five bits select a model region. The next eight select its permutation, a choice of geometry.
	s_model_region_mapping *region = (s_model_region_mapping *)((byte *)model->region_mappings +
		(packed_region_and_permutation & k_scenery_key_region_mask) * sizeof(s_model_region_mapping));
	s_model_permutation_mapping *choice = (s_model_permutation_mapping *)((byte *)region->permutations +
		((packed_region_and_permutation >> k_scenery_key_permutation_shift) & k_scenery_key_permutation_mask)
			* sizeof(s_model_permutation_mapping));
	if ((key & k_level_key_kind_mask) == k_level_key_collision_scenery_bits)
	{
		s_collision_model_regions_view *collision =
			(s_collision_model_regions_view *)g_tag_instances[model->collision_model_index & k_tag_index_mask].bytes;
		s_collision_model_region *group = &collision->regions[region->collision_index];
		s_permutation_physics_shapes *entry = &group->permutations[choice->collision_index];
		c_physlib_reference_counted *child = (c_physlib_reference_counted *)
			entry->bsp_trees->wrapper;
		c_child_transform *result = new (storage) c_child_transform(child);
		physlib_reference_remove(child);
		object = ((s_object_header_datum *)(g_object_headers->data +
			(object_index & k_record_pool_index_mask) * (long)sizeof(s_object_header_datum)))->object;
		const transform4x3f *matrix = (const transform4x3f *)((byte *)object + object->node_matrices_offset);
		c_query_transform transform;
		query_transform(matrix, &transform);
		c_query_transform *destination = &result->transform;
		for (long axis = 0; axis < k_physlib_query_axis_count; ++axis)
			destination->axes[axis] = transform.axes[axis];
		destination->position = transform.position;
		result->user_value = key;
		return result;
	}
	else
	{
		s_physics_node_matrices info;
		object_model_bind_transforms(&info, object_index);
		s_physics_model_tag *physics = info.physics_model_data;
		s_physics_model_region *group = &physics->regions[region->physics_index];
		s_physics_model_permutation *entry = &group->permutations[choice->physics_index];
		long index = entry->body_indices[0];
		s_physics_rigid_body *body = (s_physics_rigid_body *)((byte *)physics->rigid_bodies +
			index * (long)sizeof(s_physics_rigid_body));
		c_child_transform *result = new (storage) c_child_transform((c_physlib_reference_counted *)body->shape);
		physlib_reference_remove((c_physlib_reference_counted *)body->shape);
		long node = body->node_index;
		const transform4x3f *matrix = node == NONE ? &info.root_matrix : &info.bone_transforms[node];
		c_query_transform transform;
		query_transform(matrix, &transform);
		c_query_transform *destination = &result->transform;
		for (long axis = 0; axis < k_physlib_query_axis_count; ++axis)
			destination->axes[axis] = transform.axes[axis];
		destination->position = transform.position;
		result->user_value = key;
		return result;
	}
}

// Builds the child shape that a key names in the caller's storage. A key that is not active gives the empty
// shape.
// @retail 0x1ef950
void const *c_physlib_level_surface_collection::make_shape(dword key, void *storage) const
{
	if (physlib_surface_key_is_active(this, key))
	{
		long index = key & k_level_key_index_mask;
		long surface = (key >> k_level_key_part_shift) & k_level_key_part_mask;
		long kind = key >> k_level_key_kind_shift;
		if (kind == _level_key_kind_structure_surface)
			return new (storage) c_vertex_shape((s_shape_source *)g_structure_collision_bsp, kind, NONE, index, key, NULL);
		else if (kind == _level_key_kind_instance)
		{
			s_structure_bsp_tag *level = g_loaded_level_section;
			s_structure_geometry_instance *instance = &level->instances[index];
			// Adding the wrapper offset to the stored address keeps the original load order.
			c_physlib_reference_counted *child = (c_physlib_reference_counted *)(
				(long)level->instance_definitions[instance->definition_index].shape_storage +
				(long)offsetof(s_bsp_shape_storage, wrapper));
			c_child_transform *result = new (storage) c_child_transform(child);
			physlib_reference_remove(child);
			physlib_transform_from_matrix((s_physlib_transform *)&result->transform, &instance->transform);
			return result;
		}
		else if (kind == _level_key_kind_instance_surface)
		{
			s_structure_bsp_tag *level = g_loaded_level_section;
			s_structure_geometry_instance *instance = &level->instances[index];
			c_bsp_surface_collection *surfaces = (c_bsp_surface_collection *)
				level->instance_definitions[instance->definition_index].shape_storage->surfaces;
			return surfaces->make_transformed_shape(surface, key, storage, &instance->transform);
		}
		else
			return physlib_scenery_make_shape(key, storage);
	}
	return surface_empty_shape(storage);
}

// From here on, functions use the code of another class, to match the original's code. The objects of both
// classes have the same layout as far as that code reads them.

// Writes the capsule's second endpoint to out. It lies where a surface shape has its first vertex.
void c_physics_capsule_shape::get_first_vertex(__m128 *out) const
{
	((c_vertex_shape *)this)->c_vertex_shape::get_first_vertex(out);
}

// Appends keys of children the sphere may touch.
void c_physics_model_shape_tree::query_sphere(__m128 const *sphere, s_surface_key_array *keys)
{
	((c_physlib_tree_shape_query_view *)this)->query_sphere(sphere, keys);
}

// Appends keys of children that may touch the expanded axis-aligned bounds of the oriented box.
void c_physics_model_shape_tree::query_box(c_query_transform const *matrix, __m128 const *extent, float tolerance, s_surface_key_array *keys)
{
	((c_physlib_tree_shape_query_view *)this)->query_box(matrix, extent, tolerance, keys);
}

// Appends keys of children the axis-aligned box may touch.
void c_physics_model_shape_tree::query_bounds(s_query_bounds const *bounds, s_surface_key_array *keys)
{
	((c_physlib_tree_shape_query_view *)this)->query_bounds(bounds, keys);
}

CHECK_LAYOUT(offsetof(c_child_transform, child) == offsetof(c_physics_transform_shape, child));
CHECK_LAYOUT(offsetof(c_child_transform, transform) == offsetof(c_physics_transform_shape, transform));

// Returns how far the transformed child extends from the parent's origin along a unit direction.
float c_physics_transform_shape::reach(__m128 const &direction) const
{
	return ((c_child_transform const *)this)->physlib_transform_shape_get_reach(direction);
}

// Returns a nonzero hit flag if the ray hits the child. The test runs in child coordinates.
// On a hit, it rotates the normal back to the caller's coordinates.
c_physlib_child_ray_result c_physics_transform_shape::cast_ray(s_physlib_child_ray const *ray, s_physlib_child_ray_hit *hit) const
{
	return ((c_child_transform const *)this)->physlib_transform_shape_cast_ray(ray, hit);
}

// Reports child hits with the combined placement and the parent key.
void c_physics_transform_shape::collect_hit(s_physlib_child_ray const *ray, s_physlib_child_collidable const *body, void *collector) const
{
	((c_child_transform const *)this)->physlib_transform_shape_collect_hits(ray, body, collector);
}

CHECK_OFFSET(c_vertex_shape, radius, 0xc);
CHECK_OFFSET(c_vertex_shape, vertices_raw, 0x20);

// Returns the shared type descriptor for shapes with a radius.
void *c_vertex_shape::get_type_descriptor()
{
	return ((c_physlib_shape_descriptor_provider *)this)->physlib_radius_shape_get_type();
}

// Returns the projection of the farthest vertex along a unit direction plus the polygon margin.
float c_vertex_shape::reach(__m128 const *direction) const
{
	return ((c_convex_shape const *)this)->c_convex_shape::reach(direction);
}

// Reports a ray hit on this polygon to the collector.
void c_vertex_shape::collect_hit(void const *query, s_physlib_hit_body_view const *body, c_physlib_ray_hit_collector *collector) const
{
	((c_convex_shape const *)this)->c_convex_shape::collect_hit(query, body, collector);
}
