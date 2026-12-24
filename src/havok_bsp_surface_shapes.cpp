
#include "counted_shape_collection.h"
#include "unknown_11c920.h"
#include "globals.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "box_points.h"
#include <xmmintrin.h>
#include <float.h>
#include <new>
#include "unknown_1eb350.h"
#include "havok_reference.h"
#include "child_shape_2dbfc0.h"
#include "tag_shape_tree.h"
#include "physics_part_tables.h"

struct c_transformed_point
{
	__m128 value;
	void transform(const void *matrix, const __m128 *point);
};

void __cdecl function_2fe730(const void *points, long count, long stride, void *output);

// @flags /O2 /arch:SSE /Gr

/* a shape holding an array of 16-byte aligned vertices starting at +0x20 */
struct s_shape_surface
{
	word field_0;
	word edge;
	byte flags;
	byte field_5;
	short material;
};

struct s_shape_edge
{
	word vertices[2];
	word next[2];
	short surfaces[2];
};

struct s_shape_vertex
{
	point3f point;
	long field_c;
};

struct s_shape_source
{
	byte field_0[0x2c];
	s_shape_surface *surfaces;
	long edge_count;
	s_shape_edge *edges;
	long vertex_count;
	s_shape_vertex *vertices;
};

struct s_shape_ray
{
	point3f start;
	long field_c;
	point3f end;
};

struct s_shape_ray_result
{
	vector3f normal;
	real field_c;
	long field_10;
	real fraction;
};

/* the hit flag ray_test returns by value (retail hands back the caller's pointer in EAX) */
struct s_ray_test_hit
{
	bool value;
	s_ray_test_hit(bool hit) { value = hit; }
};

struct c_vertex_shape : radius_base_2dbfc0
{
	long surface_index;
	long vertex_count;
	short material;
	byte flags;
	byte kind;
	long value;
	real vertices_raw[8 * 4];
	c_vertex_shape(s_shape_source *source, byte kind, long value, long surface_index,
		long user, const transform4x3f *matrix);

	__m128 *vertices() { return (__m128 *)this->vertices_raw; }

	static void operator delete(void *block)
	{
		g_480118->allocate((long)block, ((c_a *)block)->flags, 0x22);
	}

	virtual void *v3();
	virtual long shape_kind() const { return 0x18; }
	virtual void get_bounds(const void *matrix, real expansion, void *output);
	virtual float reach(__m128 const *direction) const;
	virtual s_ray_test_hit ray_test(const s_shape_ray *ray, s_shape_ray_result *result);
	virtual void collect_hit(void const *query, body_2df110 const *body, collector_2df110 *collector) const;
	virtual void slot_10();
	virtual void slot_11() { c_vertex_shape::slot_10(); }
	virtual void get_supporting_vertex(const __m128 *direction, __m128 *out);
	virtual void gather_vertices(const word *indices, long count, __m128 *out);
	virtual void get_first_vertex(__m128 *out);
	virtual long slot_15() const { return -1; }
};

/* one of the shape's vertices as the physics library's four-real vector: its components are read and
   written through the component accessor */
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

/* the radius every vertex shape is made with (retail reads it from .data and only the constructor does) */
real g_47f068 = 0.01f;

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

/* Retail keeps the radius load ahead of the member stores, as it does for a global whose address is taken, so
   the base's argument is read through the global's address. */
// @retail 0x1edd00
c_vertex_shape::c_vertex_shape(s_shape_source *source, byte type, long data, long index,
	long user_data, const transform4x3f *matrix) : radius_base_2dbfc0(*(real const *)&g_47f068)
{
	vertex_count = 0;
	kind = type;
	surface_index = index;
	value = data;
	s_shape_surface *surface = &source->surfaces[index];
	long edge_index = surface->edge;
	long first_edge = edge_index;
	do
	{
		s_shape_edge *edge = &source->edges[edge_index];
		bool side = edge->surfaces[1] == index;
		const point3f *point = &source->vertices[edge->vertices[side]].point;
		point3f transformed;
		if (matrix)
		{
			shape_transform_point(matrix, point, &transformed);
			point = &transformed;
		}
		s_shape_vector4 *vertex = (s_shape_vector4 *)&vertices_raw[vertex_count * 4];
		vertex->set(point->x, point->y, point->z, 0.0f);
		*(long *)&vertices_raw[vertex_count * 4 + 3] = vertex_count | 0x3f000000;
		vertex_count++;
		edge_index = edge->next[side];
	} while (edge_index != first_edge);
	material = surface->material;
	flags = surface->flags;
	user_value = user_data;
}

short function_120850(const vector3f *vector);
bool function_23a220(const point2f *points, short count, const point2f *point, real epsilon);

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
	real fraction = plane_ray_fraction(&plane.n, &direction, &offset);
	if (fraction < result->fraction)
	{
		real bounded = fraction < 0.0f ? 0.0f : fraction > 1.0f ? 1.0f : fraction;
		if (bounded == fraction)
		{
			long const &dominant_axis = function_120850(&plane.n);
			short axis = (short)dominant_axis;
			bool positive = plane.n.n[axis] > 0.0f;
			point3f point;
			vector3f_add_scaled((vector3f const *)&ray_start, &direction, fraction, (vector3f *)&point);
			point2f projected;
			projected.x = point.n[g_440b94[axis * 2 + positive][0]];
			projected.y = point.n[g_440b94[axis * 2 + positive][1]];
			point2f polygon[8];
			for (long i = 0; i < vertex_count; ++i)
			{
				point2f *vertex2d = &polygon[i];
				point3f const *vertex = (point3f const *)&vertices_raw[i * 4];
				vertex2d->x = vertex->n[g_440b94[axis * 2 + positive][0]];
				vertex2d->y = vertex->n[g_440b94[axis * 2 + positive][1]];
			}
			long count = vertex_count;
			if (function_23a220(polygon, (short)count, &projected, 0.0f))
			{
				found.value = true;
				result->fraction = fraction;
				vector3f const *normal = &plane.n;
				vector3f *const &out = &result->normal;
				out->i = normal->i;
				out->j = normal->j;
				out->k = normal->k;
				result->field_c = 0.0f;
			}
		}
	}
	return found;
}

// @retail 0x1eded0
void c_vertex_shape::get_bounds(const void *matrix, real expansion, void *output)
{
	c_transformed_point points[8];
	for (long i = 0; i < vertex_count; i++)
		points[i].transform(matrix, &vertices()[i]);
	function_2fe730(points, vertex_count, sizeof(c_transformed_point), output);
}

// @retail 0x1edf40
void c_vertex_shape::slot_10()
{
	__debugbreak();
	__assume(0);
}

// @retail 0x1ee340
void c_vertex_shape::get_first_vertex(__m128 *out)
{
	*out = vertices()[0];
}

// @retail 0x1ee350
void c_vertex_shape::get_supporting_vertex(const __m128 *direction, __m128 *out)
{
	long best = 0;
	real best_dot = -FLT_MAX;
	for (long i = 0; i < vertex_count; i++)
	{
		__m128 p = _mm_mul_ps(vertices()[i], *direction);
		__m128 sum = _mm_add_ss(_mm_shuffle_ps(p, p, 0x55), p);
		sum = _mm_add_ss(_mm_shuffle_ps(p, p, 0xaa), sum);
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

// @retail 0x1ee3d0
void c_vertex_shape::gather_vertices(const word *indices, long count, __m128 *out)
{
	for (long i = count - 1; i >= 0; i--)
	{
		out[i] = vertices()[indices[i]];
	}
}

struct s_tag_block_owner
{
	byte unknown00[0x5c];
	s_tag_block_entry *entries;
};

struct s_tag_instance_ref
{
	byte unknown00[8];
	s_tag_block_owner *data;
	byte unknown0c[4];
};

struct s_lookup_source
{
	byte unknown00[0x18];
	short index;
	short pad1a;
	long tag_index;
};

short g_54e898;

// @retail 0x1ee410
short *function_1ee410(const s_lookup_source *source, short *result)
{
    struct { short value; } local;
    long tag_index;
    local.value = (tag_index = source->tag_index, g_54e898);
	if (tag_index != NONE)
	{
		s_tag_instance_ref *tags = (s_tag_instance_ref *)g_4e3b44;
		local.value = tags[tag_index & 0xffff].data->entries[source->index].value10;
	}
	else if (source->index != NONE)
	{
		local.value = g_4e0348->entries[source->index].value08;
	}
    *result = local.value;
    return result;
}

void __cdecl function_1ce210(const __m128 *matrix, const __m128 *extent,
	const __m128 *center, real expansion, __m128 *output);

inline void function_1ce210(__m128 const *matrix, __m128 const *extent,
	__m128 const *center, real expansion, bounds_2fbcc0 *output)
{
	function_1ce210(matrix, extent, center, expansion, &output->lower);
}

// @retail 0x1ef040
void bounded_shape_collection::get_bounds(const __m128 *matrix, real expansion, bounds_2fbcc0 *output) const
{
	function_1ce210(matrix, (const __m128 *)(field_10 + 0x10),
		(const __m128 *)field_10, expansion, output);
}

// @retail 0x1ee470
long c_count_interface::child_count()
{
	long result = 0;
	s_count_owner *o = owner;
	result = o->count;
	if (o->count > 0)
	{
		const s_count_entry *last;
		last = &o->entries[o->count - 1];
		word flags = last->flags;
		if ((flags & 0x10) != 0)
		{
			result--;
		}
	}
	return result;
}

// @retail 0x1ee490
long c_count_interface::first_key() const
{
	return get_count() > 0 ? 0 : -1;
}

// @retail 0x1ee4a0
dword c_count_interface::next_key(dword index) const
{
	if (index != NONE && index < (dword)(get_count() - 1))
		return index + 1;
	return NONE;
}

// @retail 0x1ee4d0
void const *c_count_interface::make_shape(dword index, void *storage) const
{
	return new (storage) c_vertex_shape((s_shape_source *)owner, 0, shape_value, index, 0, NULL);
}

// @retail 0x1ee500
c_vertex_shape *c_count_interface::make_transformed_shape(long index, long user_data,
	void *storage, const transform4x3f *matrix)
{
	return new (storage) c_vertex_shape((s_shape_source *)owner, 0, shape_value, index, user_data, matrix);
}

struct s_surface_key_array
{
 dword *keys;
 long count;
};

struct c_query_transform
{
 __m128 axes[3];
 __m128 position;
 void inverse_product(const c_query_transform *a, const c_query_transform *b);
};

struct c_query_point
{
 __m128 value;
 void inverse_transform(const c_query_transform *matrix, const __m128 *point);
};

struct s_query_bounds
{
 __m128 minimum, maximum;
};

struct c_surface_query_library
{
 void query_sphere(const __m128 *sphere, s_surface_key_array *keys);
 void query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance, s_surface_key_array *keys);
 void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys);
};

#include "unknown_1c3b20.h"

c_shape_owner *g_51e9d4;

// @retail 0x1ee530 deleting c_shape_owner

// @retail 0x1ee560
c_shape_owner::~c_shape_owner()
{
	havok_reference_remove(object);
	object = 0;
	g_51e9d4 = 0;
}

#include "unknown_1efac0.h"

#include "unknown_1c3b70.h"

c_shape_global_owner *g_51e9d0;

struct s_bounds3d;
struct s_slot_entry_list;
extern s_bounds3d *g_4687e0;
extern s_slot_entry_list *g_4e0340;

struct s_bounds_vertex
{
	point3f point;
	long field_c;
};

struct s_bounds_source
{
	byte field_0[0x38];
	long count;
	s_bounds_vertex *vertices;
};

PRIVATE __forceinline void bounds_half_extent_set(real maximum, real minimum, real volatile *destination)
{
    *destination = (maximum - minimum) * 0.5f;
}

// @retail 0x1eed40
c_shape_global_owner::c_shape_global_owner()
{
	field_8 = 0;
	g_51e9d0 = this;
	box3f bounds = *(box3f *)g_4687e0;
	s_bounds_source *source = (s_bounds_source *)g_4e0340;
	for (long i = 0; i < source->count; i++)
	{
		box3f_include_point(&bounds, &source->vertices[i].point);
	}
	box3f_center(&bounds, (point3f *)&center);
	center.w = 0.0f;
	bounds_half_extent_set(bounds.x1, bounds.x0, &extent.x);
	bounds_half_extent_set(bounds.y1, bounds.y0, &extent.y);
	bounds_half_extent_set(bounds.z1, bounds.z0, &extent.z);
	extent.w = 0.0f;
}

// @retail 0x1eefe0 deleting
c_shape_global_owner::~c_shape_global_owner()
{
	g_51e9d0 = 0;
}

void function_1eece0(s_surface_key_array *array, void *owner);
bool function_1ef3e0(void const *owner, dword key);

/* the sphere a child query takes: a centre with the radius in its w lane */
struct c_sphere_probe
{
 __m128 value;
 c_sphere_probe(const __m128 *center, real radius)
 {
  value = *center;
  ((real *)&value)[3] = radius;
 }
};

struct c_instance_surface_query
{
 virtual void v0() {}
 virtual void v1() {}
 virtual void v2() {}
 virtual void v3() {}
 virtual void v4() {}
 virtual void v5() {}
 virtual void v6() {}
 virtual void v7() {}
 virtual void v8() {}
 virtual void v9() {}
 virtual void query_sphere(const c_sphere_probe &sphere, s_surface_key_array *keys) {}
 virtual void query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance, s_surface_key_array *keys) {}
};

struct s_query_instance
{
 transform4x3f matrix;
 short owner;
 byte field_36[0x58 - 0x36];
};

struct s_query_owner
{
 byte field_0[0x98];
 long surface_count;
 byte field_9c[0xb4 - 0x9c];
 byte *shape;
 byte field_b8[0xc8 - 0xb8];
};

struct s_query_globals
{
 byte field_0[0x13c];
 s_query_owner *owners;
 long count;
 s_query_instance *instances;
};

PRIVATE __forceinline void query_transform(const transform4x3f *matrix, c_query_transform *output)
{
 real *a = (real *)output;
 a[0] = matrix->forward.i; a[1] = matrix->forward.j; a[2] = matrix->forward.k; a[3] = 0.0f;
 a[4] = matrix->left.i; a[5] = matrix->left.j; a[6] = matrix->left.k; a[7] = 0.0f;
 a[8] = matrix->up.i; a[9] = matrix->up.j; a[10] = matrix->up.k; a[11] = 0.0f;
 __m128 translation;
 real *t = (real *)&translation;
 t[0] = matrix->position.x;
 t[1] = matrix->position.y;
 t[2] = matrix->position.z;
 t[3] = 0.0f;
 output->position = translation;
}

PRIVATE __forceinline void query_remove_key(s_surface_key_array *keys, long index)
{
 --keys->count;
 for (long i = index; i < keys->count; ++i)
  keys->keys[i] = keys->keys[i + 1];
}

PRIVATE __forceinline void query_remap_keys(void const *owner, s_surface_key_array *keys, long first, long instance_index)
{
 for (long i = first; i < keys->count; ++i)
 {
  dword key = ((keys->keys[i] | 0xffffa000) << 16) | instance_index;
  if (function_1ef3e0(owner, key)) keys->keys[i] = key;
  else { query_remove_key(keys, i); --i; }
 }
}

// @retail 0x1ee820
void c_shape_owner::query_box(const c_query_transform *matrix, const __m128 *extent,
 real tolerance, s_surface_key_array *keys)
{
 ((c_surface_query_library *)this)->query_box(matrix, extent, tolerance, keys);
 function_1eece0(keys, this);
 for (long i = 0; i < keys->count; ++i)
 {
  dword key = keys->keys[i];
  long instance_index = key & 0xffff;
  if ((key & 0xe0000000) == 0x40000000)
  {
   s_query_globals *globals = (s_query_globals *)g_4e0348;
   s_query_instance *instance = &globals->instances[instance_index];
   s_query_owner *owner = &globals->owners[instance->owner];
   if (owner->surface_count <= 0x2000)
   {
    byte *shape = owner->shape;
    c_query_transform transform, local;
    query_transform(&instance->matrix, &transform);
    local.inverse_product(&transform, matrix);
    query_remove_key(keys, i);
    long first = keys->count;
    --i;
    c_instance_surface_query *instance_query = (c_instance_surface_query *)(shape + 0x50);
    instance_query->query_box(&local, extent, tolerance, keys);
    query_remap_keys(&object, keys, first, instance_index);
   }
  }
 }
}

// @retail 0x1ee5b0
void function_1ee5b0(c_shape_owner *owner, const __m128 *sphere, bool expand_instances,
 bool filter, s_surface_key_array *keys)
{
 ((c_surface_query_library *)owner)->query_sphere(sphere, keys);
 if (filter) function_1eece0(keys, owner);
 if (expand_instances)
 {
  for (long i = 0; i < keys->count; ++i)
  {
   dword key = keys->keys[i];
   long instance_index = key & 0xffff;
   if ((key & 0xe0000000) == 0x40000000)
   {
    s_query_globals *globals = (s_query_globals *)g_4e0348;
    s_query_instance *instance = &globals->instances[instance_index];
    s_query_owner *definition = &globals->owners[instance->owner];
    if (definition->surface_count <= 0x2000)
    {
     byte *shape = definition->shape;
     c_query_transform transform;
     c_query_point center;
     center.value = *sphere;
     query_transform(&instance->matrix, &transform);
     center.inverse_transform(&transform, &center.value);
     query_remove_key(keys, i);
     long first = keys->count;
     --i;
     ((c_instance_surface_query *)(shape + 0x50))->query_sphere(c_sphere_probe(&center.value, ((const real *)sphere)[3]), keys);
     query_remap_keys(&owner->object, keys, first, instance_index);
    }
   }
  }
 }
}

// @retail 0x1eea50
void c_shape_owner::query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys)
{
 ((c_surface_query_library *)this)->query_bounds(bounds, keys);
 function_1eece0(keys, this);
 for (long i = 0; i < keys->count; ++i)
 {
  dword key = keys->keys[i];
  long instance_index = key & 0xffff;
  if ((key & 0xe0000000) == 0x40000000)
  {
   s_query_globals *globals = (s_query_globals *)g_4e0348;
   s_query_instance *instance = &globals->instances[instance_index];
   s_query_owner *owner = &globals->owners[instance->owner];
   if (owner->surface_count <= 0x2000)
   {
    byte *shape = owner->shape;
    c_query_transform transform, world, local;
    query_transform(&instance->matrix, &transform);
    __m128 half = _mm_set_ss(0.5f);
    __m128 extent = _mm_mul_ps(_mm_shuffle_ps(half, half, 0), _mm_sub_ps(bounds->maximum, bounds->minimum));
    world.axes[0] = _mm_setzero_ps();
    world.axes[1] = _mm_setzero_ps();
    world.axes[2] = _mm_setzero_ps();
    ((real *)&world.axes[0])[0] = 1.0f;
    ((real *)&world.axes[1])[1] = 1.0f;
    ((real *)&world.axes[2])[2] = 1.0f;
    world.position = _mm_add_ps(bounds->minimum, extent);
    local.inverse_product(&transform, &world);
    query_remove_key(keys, i);
    long first = keys->count;
    --i;
    c_instance_surface_query *query = (c_instance_surface_query *)(shape + 0x50);
    query->query_box(&local, &extent, 0.0001f, keys);
    query_remap_keys(&object, keys, first, instance_index);
   }
  }
 }
}


// @retail 0x1ee800
void c_shape_owner::query_sphere(const __m128 *sphere, s_surface_key_array *keys)
{
 function_1ee5b0(this, sphere, true, true, keys);
}

struct s_type_1a7926
{
 byte unknown00[8];
 transform4x3f root_matrix;
 byte unknown3c[0x48 - 0x3c];
 short *node_indices;
 byte unknown4c[4];
 transform4x3f *field_50;
};

bool function_20a9a0(s_type_1a7926 *matrices, long object_index);
extern long *g_51e9cc;

struct c_child_transform : c_havok_reference_counted
{
 dword user;
 long field_c;
 c_query_transform transform;
 c_child_transform(c_havok_reference_counted *child);
 float function_2de8e0(__m128 const &direction) const;
 answer_2de9e0 function_2de9e0(ray_2de9e0 const *ray, hit_2de9e0 *hit) const;
 void function_2deb20(ray_2de9e0 const *ray, description_2deb20 const *description, void *collector) const;
};

// @retail 0x1ef070
c_child_transform *function_1ef070(dword key, void *storage)
{
 long position = (key >> 16) & 0x1fff;
 long object_index = g_51e9cc[key & 0xffff];
 byte *object = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
 byte *definition = g_4e3b44[*(long *)object & 0xffff].bytes;
 byte *model = g_4e3b44[*(long *)(definition + 0x38) & 0xffff].bytes;
 byte *region = *(byte **)(model + 0x74) + (position & 31) * 16;
 byte *choice = *(byte **)(region + 0xc) + ((position >> 5) & 255) * 8;
 if ((key & 0xe0000000) == 0x80000000)
 {
  byte *collision = g_4e3b44[*(long *)(model + 0xc) & 0xffff].bytes;
  byte *group = *(byte **)(collision + 0x20) + *(signed char *)(region + 4) * 12;
  byte *entry = *(byte **)(group + 8) + *(signed char *)(choice + 5) * 20;
  c_havok_reference_counted *child = (c_havok_reference_counted *)(*(byte **)(entry + 0x10) + 0x40);
  c_child_transform *result = new (storage) c_child_transform(child);
  havok_reference_remove(child);
  object = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
  const transform4x3f *matrix = (const transform4x3f *)(object + *(short *)(object + 0x116));
  c_query_transform transform;
  query_transform(matrix, &transform);
  c_query_transform *destination = &result->transform;
  for (long axis = 0; axis < 3; ++axis)
   destination->axes[axis] = transform.axes[axis];
  destination->position = transform.position;
  result->user = key;
  return result;
 }
 else
 {
  s_type_1a7926 info;
  function_20a9a0(&info, object_index);
  byte *physics = (byte *)info.node_indices;
  byte *group = *(byte **)(physics + 0xc4) + *(signed char *)(region + 5) * 12;
  byte *entry = *(byte **)(group + 8) + *(signed char *)(choice + 6) * 12;
  long index = **(short **)(entry + 8);
  byte *body = *(byte **)(physics + 0x3c) + index * 0x90;
  c_child_transform *result = new (storage) c_child_transform(*(c_havok_reference_counted **)(body + 0x38));
  havok_reference_remove(*(c_havok_reference_counted **)(body + 0x38));
  long node = *(short *)body;
  const transform4x3f *matrix = node == NONE ? &info.root_matrix : &info.field_50[node];
  c_query_transform transform;
  query_transform(matrix, &transform);
  c_query_transform *destination = &result->transform;
  for (long axis = 0; axis < 3; ++axis)
   destination->axes[axis] = transform.axes[axis];
  destination->position = transform.position;
  result->user = key;
  return result;
 }
}

struct s_havok_transform;
void function_181f80(s_havok_transform *transform, const transform4x3f *matrix);
c_a *surface_empty_shape(void *storage);

// @retail 0x1ef950
void const *c_shape_global_owner::make_shape(dword key, void *storage) const
{
 if (function_1ef3e0(this, key))
 {
  long index = key & 0xffff;
  long surface = (key >> 16) & 0x1fff;
  long kind = key >> 29;
  if (kind == 1)
   return new (storage) c_vertex_shape((s_shape_source *)g_4e0340, kind, NONE, index, key, NULL);
  else if (kind == 2)
  {
   s_query_globals *globals = (s_query_globals *)g_4e0348;
   s_query_instance *instance = &globals->instances[index];
   c_havok_reference_counted *child = (c_havok_reference_counted *)(globals->owners[instance->owner].shape + 0x40);
   c_child_transform *result = new (storage) c_child_transform(child);
   havok_reference_remove(child);
   function_181f80((s_havok_transform *)&result->transform, &instance->matrix);
   return result;
  }
  else if (kind == 5)
  {
   s_query_globals *globals = (s_query_globals *)g_4e0348;
   s_query_instance *instance = &globals->instances[index];
   c_count_interface *owner = (c_count_interface *)globals->owners[instance->owner].shape;
   return owner->make_transformed_shape(surface, key, storage, &instance->matrix);
  }
  else return function_1ef070(key, storage);
 }
 return surface_empty_shape(storage);
}

void c_part_c::get_first_vertex(__m128 *out) const
{
	((c_vertex_shape *)this)->c_vertex_shape::get_first_vertex(out);
}

void c_1ea9b0::query_sphere(__m128 const *sphere, s_surface_key_array *keys)
{
	((c_surface_query_library *)this)->query_sphere(sphere, keys);
}

void c_1ea9b0::query_box(c_query_transform const *matrix, __m128 const *extent, float tolerance, s_surface_key_array *keys)
{
	((c_surface_query_library *)this)->query_box(matrix, extent, tolerance, keys);
}

void c_1ea9b0::query_bounds(s_query_bounds const *bounds, s_surface_key_array *keys)
{
	((c_surface_query_library *)this)->query_bounds(bounds, keys);
}

typedef char assert_part_child_storage[
	(offsetof(c_child_transform, field_c) == offsetof(c_part_b, owner)) ? 1 : -1];
typedef char assert_part_matrix_storage[
	(offsetof(c_child_transform, transform) == offsetof(c_part_b, transform)) ? 1 : -1];

float c_part_b::reach(__m128 const &direction) const
{
	return ((c_child_transform const *)this)->function_2de8e0(direction);
}

answer_2de9e0 c_part_b::cast_ray(ray_2de9e0 const *ray, hit_2de9e0 *hit) const
{
	return ((c_child_transform const *)this)->function_2de9e0(ray, hit);
}

void c_part_b::collect_hit(ray_2de9e0 const *ray, description_2deb20 const *body, void *collector) const
{
	((c_child_transform const *)this)->function_2deb20(ray, body, collector);
}

struct object_4802a8;
struct class_2df1c0
{
	object_4802a8 *function_2df1c0();
};

typedef char assert_surface_shape_radius[(offsetof(c_vertex_shape, radius) == 0xc) ? 1 : -1];
typedef char assert_surface_shape_vertices[(offsetof(c_vertex_shape, vertices_raw) == 0x20) ? 1 : -1];

void *c_vertex_shape::v3()
{
	return ((class_2df1c0 *)this)->function_2df1c0();
}

float c_vertex_shape::reach(__m128 const *direction) const
{
	return ((c_convex_shape const *)this)->c_convex_shape::reach(direction);
}

void c_vertex_shape::collect_hit(void const *query, body_2df110 const *body, collector_2df110 *collector) const
{
	((c_convex_shape const *)this)->c_convex_shape::collect_hit(query, body, collector);
}
