/* A swept shape wraps a convex child and uses its radius. Contact queries can extend the child along the
   body's motion over one time step. */

#ifndef HAVOK_SWEPT_SHAPE_H
#define HAVOK_SWEPT_SHAPE_H

#include "counted_reference_objects.h"
#include "havok_referenced_objects.h"
#include <xmmintrin.h>
#include "layout_checks.h"

enum
{
	k_havok_swept_shape_tag = 0x22,
	k_havok_swept_shape_kind = 0x17,
	k_havok_swept_ray_components = 4,
	k_havok_swept_rotation_axes = 3,
	k_havok_swept_repeat_x = 0,
	k_havok_swept_repeat_y = 0x55,
	k_havok_swept_repeat_z = 0xaa
};

struct s_havok_swept_shape_type;

/* The bounds query encloses both ends of the step in this box. */
struct s_havok_swept_bounds
{
	__m128 minimum;
	__m128 maximum;
};

/* The wrapper returns the child ray result unchanged. */
struct s_havok_swept_ray_result
{
	float values[k_havok_swept_ray_components];
};

/* The child ray query inherits both the key and the placement of its parent. */
struct s_havok_body_key_placement
{
	long key; // -1 for a standalone shape.
	long placement; // Address of the body placement.
};

/* The child query keeps a link to this parent body. */
struct s_havok_swept_ray_body
{
	long shape; // Address of the collision shape.
	s_havok_body_key_placement range;
};

/* The collector tests this answer before reading the hit. */
struct s_havok_swept_cast_answer
{
	bool value;
};

/* The collector receives the body key and a world-space normal at this fraction of the ray. */
struct s_havok_swept_ray_hit
{
	__m128 normal;
	long shape_key;
	long hit_fraction; // Fraction of the ray length, stored as float bits.
};

/* The body placement supplies the three axes used to rotate a hit normal. */
struct s_havok_sweep_body_rotation
{
	char pad_0[0x20];
	__m128 rotation[k_havok_swept_rotation_axes];
};

/* The collector reads the key and rotation from the body hit by the ray. */
struct s_havok_sweep_ray_body
{
	long shape; // Address of the collision shape.
	long key;
	s_havok_sweep_body_rotation *motion;
};

/* The caller sets the initial fraction and receives hits through add. */
class c_havok_sweep_hit_collector
{
public:
	virtual void add(s_havok_sweep_ray_body const *body, s_havok_swept_ray_hit const *hit) {}

	long early_out_fraction; // Initial hit fraction passed to the child, stored as float bits.
};

/* The collector passes the start of its hit record to the ray test. */
class c_havok_swept_cast_view
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual s_havok_swept_cast_answer cast_ray(void const *query, __m128 *out) const
	{
		s_havok_swept_cast_answer found = { false };
		return found;
	}
};

/* The type factory needs a child. Its radius takes precedence over the description radius. */
struct s_havok_swept_shape_description
{
	long user_value;
	float radius;
	class c_havok_sweep_radius_base *child;
	float speed_threshold; // World units per second.
	float speed_reduction; // World units per second.
};

/* This base has the same layout as c_havok_shape_base. */
class c_havok_sweep_shape_base : public c_reference_object
{
public:
	long user_value;

	c_havok_sweep_shape_base() { user_value = 0; }
	c_havok_sweep_shape_base(s_havok_swept_shape_description const &info) { user_value = info.user_value; }
};

/* The rounded base holds the radius used in reach queries. */
class c_havok_sweep_radius_base : public c_havok_sweep_shape_base
{
public:
	float radius;

	c_havok_sweep_radius_base(s_havok_swept_shape_description const &info) : c_havok_sweep_shape_base(info)
	{
		radius = info.radius;
	}
	c_havok_sweep_radius_base(float radius_)
	{
		radius = radius_;
	}
};

/* The wrapper retains the child. Only contact queries set the local displacement. */
class c_havok_swept_shape : public c_havok_sweep_radius_base
{
public:
	REFERENCED_SIZED_DELETE(k_havok_swept_shape_tag)

	virtual ~c_havok_swept_shape();
	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return k_havok_swept_shape_kind; }

	/* If the owner belongs to a world, extends the child bounds by one step of linear motion
	   regardless of the contact speed threshold. Otherwise returns the child bounds unchanged. */
	virtual void get_bounds(void *transform, float tolerance, s_havok_swept_bounds *out);

	/* Projects the support point onto a unit direction and adds the child radius. */
	virtual float reach(__m128 const *direction) const
	{
		__m128 vertex;
		get_support(direction, &vertex);
		__m128 d = _mm_mul_ps(vertex, *direction);
		float dot;
		_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(d, d, k_havok_swept_repeat_z),
			_mm_add_ss(_mm_shuffle_ps(d, d, k_havok_swept_repeat_y), d)));
		return dot + radius;
	}

	/* Tests the child directly, ignoring the sweep offset. */
	virtual s_havok_swept_ray_result cast_ray(long ray, long hit);

	/* The collector supplies the initial hit fraction. On a hit, the body supplies the shape key and the
	   rotation that converts the returned vector to world space. */
	virtual void collect_hit(void const *query, s_havok_sweep_ray_body const *body,
		c_havok_sweep_hit_collector *collector) const
	{
		s_havok_swept_ray_hit hit;
		hit.hit_fraction = collector->early_out_fraction;
		if (((c_havok_swept_cast_view const *)this)->cast_ray(query, &hit.normal).value)
		{
			__m128 const local_normal = hit.normal;
			hit.shape_key = body->key;
			__m128 const *rotation = body->motion->rotation;
			hit.normal = _mm_add_ps(_mm_add_ps(
				_mm_mul_ps(rotation[0],
					_mm_shuffle_ps(local_normal, local_normal, k_havok_swept_repeat_x)),
				_mm_mul_ps(rotation[1],
					_mm_shuffle_ps(local_normal, local_normal, k_havok_swept_repeat_y))),
				_mm_mul_ps(rotation[2],
					_mm_shuffle_ps(local_normal, local_normal, k_havok_swept_repeat_z)));
			collector->add(body, &hit);
		}
	}

	/* The child supplies both the vertex descriptor and the vertex list. */
	virtual long get_descriptor();
	virtual long get_vertices();

	/* Moves the support vertex only if the offset extends its reach along direction. */
	virtual void get_support(__m128 const *direction, __m128 *out) const;

	/* The child interprets vertex_indices as vertex IDs, such as box corner tags or capsule byte offsets.
	   Adds the offset to all count vertices and preserves their IDs in the fourth component. */
	virtual void gather_vertices(__m128 const *vertex_indices, int count, __m128 *out) const;

	/* Returns the first child vertex without the offset. */
	virtual void get_first_vertex(__m128 *out) const;

	/* A vertex limit of -1 lets the convex search add vertices without checking this shape's count. */
	virtual long slot_15() const { return -1; }

	/* Forwards the ray to the child with the parent key, placement and collector. */
	virtual void slot_16(long ray, const s_havok_swept_ray_body *body, long collector);

	/* Contact queries set this offset in the child's local frame. */
	__m128 sweep_offset;

	/* The pair agent sweeps only when the root body's squared speed exceeds this value.
	   It also suppresses the sweep for a rider whose current or former platform is still in the carrier list. */
	float speed_threshold_squared;
	float speed_threshold; // World units per second.
	float speed_reduction; // World units per second.
	float reduced_speed_threshold_squared; // (speed_threshold - speed_reduction) squared.
	c_havok_sweep_radius_base *child;
	long owner_body; // Zero for shapes made from a description.

	/* Starts with a speed reduction of 5 and no displacement. */
	c_havok_swept_shape(long wrapped_shape, void *owner, float initial_speed_threshold);

	/* Starts without a body or displacement and takes both speeds from info. */
	c_havok_swept_shape(s_havok_swept_shape_description const &info);
};

CHECK_OFFSET(c_havok_swept_shape, sweep_offset, 0x10);
CHECK_OFFSET(c_havok_swept_shape, child, 0x30);
CHECK_OFFSET(c_havok_swept_shape, owner_body, 0x34);
CHECK_SIZE(c_havok_swept_shape, 0x40);

#endif
