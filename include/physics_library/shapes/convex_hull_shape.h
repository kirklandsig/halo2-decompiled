/* The convex hull shape of the physics models, c_model_hull_shape: a solid without dents, given by its points and
   its faces. The points give the farthest vertex in a direction, and the planes of the faces test ray hits. */

#ifndef CONVEX_HULL_SHAPE_H
#define CONVEX_HULL_SHAPE_H

#include "convex_shape_queries.h"
#include "physlib_shape_type_names.h"
#include "layout_checks.h"

enum
{
	k_physlib_hull_inline_blocks = 3,
	k_physlib_hull_rows_per_block = 3
};

struct s_physlib_hull_ray;
struct s_physlib_collection_ray_hit;
struct s_physlib_hull_vertex_layout;
struct s_physlib_first_shape_vertex;
struct s_physlib_hull_coordinate_rows;

/* Reads vertex zero from the first coordinate block of c_model_hull_shape.
   source occupies the same place as blocks.data. get clears the fourth component (lane) of the vector,
   while gather puts the encoded vertex index there. For vertex zero that gives the bits of 0.5. */
class c_physlib_hull_first_vertex
{
public:
	char unknown0[0x30];
	s_physlib_hull_coordinate_rows *source;

	void get(s_physlib_first_shape_vertex *out) const;
};

/* A hull ray cast returns a one-byte hit flag. */
class c_physlib_hull_ray_result
{
public:
	c_physlib_hull_ray_result() {}
	c_physlib_hull_ray_result(bool hit) : value((char)hit) {}

	char value;
};

/* The points of a hull, four to a block. Loading replaces the pointer and preserves the saved counts. */
struct s_shape_vertex_storage
{
	void *data;
	long count; /* blocks, including a partial last block */
	dword capacity; /* high bit marks borrowed storage */
	s_shape_vertex_storage() {}
	s_shape_vertex_storage(void *storage) : data(storage) {}
};

/* The planes of a hull, one for each face. Loading replaces the pointer and preserves the count. */
struct s_shape_plane_storage
{
	void *data;
	long count;
	s_shape_plane_storage() {}
	s_shape_plane_storage(void *storage) : data(storage) {}
};

/* A convex hull stored in a physics model, with its points in blocks of four and its planes.
   Each block has one row for x, one for y and one for z. Three blocks fit in the shape itself.
   The descriptor reads the point count through the data member of the union.
   The heap shape c_shape_arrays in allocated_hull_shape.h owns its arrays and uses these queries. */
struct c_model_hull_shape : c_model_shape
{
	float radius;
	__m128 half_extents; /* half the local bounding box size */
	__m128 centre;
	s_shape_vertex_storage blocks;
	byte unknown3c[4];
	byte inline_vertices[k_physlib_hull_inline_blocks * k_physlib_hull_rows_per_block * sizeof(__m128)];
	union
	{
		long point_count;
		void *data;
	};
	s_shape_plane_storage planes;

	c_model_hull_shape() {}
	c_model_hull_shape(void *owner, void *vertex_blocks, void *face_planes)
		: c_model_shape(owner), blocks(vertex_blocks), planes(face_planes) {}

	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _physlib_shape_type_convex_hull; }
	/* Writes transformed minimum and maximum corners expanded by tolerance plus the hull radius. */
	virtual void get_bounds(__m128 const *matrix, float tolerance, __m128 *output) const;
	/* Returns the maximum vertex projection plus the radius. */
	virtual float reach(__m128 const *direction) const;
	/* Returns a true hit flag if the ray enters the hull at or before the incoming hit fraction.
	   A ray starting strictly inside misses. A hit writes the entry plane normal, fraction and key NONE. */
	virtual c_physlib_hull_ray_result cast_ray(s_physlib_hull_ray const *ray, s_physlib_collection_ray_hit *hit) const;

	/* Casts the ray up to the collector's current fraction. On a hit, reports the body's
	   shape key and rotates the normal into world space. */
	virtual void collect_hit(void const *query, s_physlib_hit_body_view const *body,
		c_physlib_ray_hit_collector *collector) const;

	/* Reports the actual point count and the byte stride of unpacked vectors. */
	virtual s_physlib_hull_vertex_layout get_descriptor() const;
	/* Unpacks point_count vertices with radius in the fourth lane and returns out. */
	virtual __m128 *get_vertices(__m128 *out) const;

	/* Writes the farthest vertex along direction. Its index can name a padding copy of the last
	   vertex. Both get_support and gather put the index in the low bits of lane four. */
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	/* Reads count vertices in the requested order. Each index counts vertices from zero. */
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const;
	/* Writes vertex zero with a zero fourth component. */
	virtual void get_first_vertex(s_physlib_first_shape_vertex *out) const;
	/* Returns NONE (-1) to let the convex search add vertices without a fixed limit. */
	virtual long vertex_limit() const { return NONE; }
};

CHECK_OFFSET(c_model_hull_shape, half_extents, 0x10);
CHECK_OFFSET(c_model_hull_shape, blocks, 0x30);
CHECK_OFFSET(c_model_hull_shape, inline_vertices, 0x40);
CHECK_OFFSET(c_model_hull_shape, point_count, 0xd0);
CHECK_OFFSET(c_model_hull_shape, planes, 0xd4);
CHECK_SIZE(c_model_hull_shape, 0xe0);

#endif
