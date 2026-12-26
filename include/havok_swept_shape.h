/* A swept shape (c_havok_swept_shape) wraps a convex child, uses its radius and adds its body's motion to
   some collision queries. Contact queries extend the child along the motion of one time step if the body is
   faster than a threshold. The bounds include that motion at any speed while the body belongs to a world.
   Ray queries test the child without it. */

#ifndef HAVOK_SWEPT_SHAPE_H
#define HAVOK_SWEPT_SHAPE_H

#include "havok_sweep_settings.h"
#include "havok_shape_type_names.h"
#include "counted_reference_objects.h"
#include "havok_shape_hit_report.h"
#include "havok_referenced_objects.h"
#include <xmmintrin.h>
#include "layout_checks.h"

enum
{
	k_havok_swept_ray_components = 4,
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

/* The wrapper forwards slot 8 as four floats. collect_hit calls that same slot through
   c_havok_swept_cast_view for a Boolean answer and reads the hit from the output buffer. */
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

/* The child query takes its key and placement from this parent.
   The collector uses s_havok_hit_body_view to read the placement's rotation. */
struct s_havok_swept_ray_body
{
	long shape; // Address of the collision shape.
	s_havok_body_key_placement key_placement;
};

/* This view of slot 8 returns only the hit flag. The forwarding view returns s_havok_swept_ray_result.
   The slots before it are named after the functions of c_havok_swept_shape and are never called here. */
class c_havok_swept_cast_view
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void shape_kind_slot() {}
	virtual void get_bounds_slot() {}
	virtual void reach_slot() {}
	virtual s_havok_shape_cast_answer cast_ray(void const *query, __m128 *out) const
	{
		s_havok_shape_cast_answer found = { false };
		return found;
	}
};

/* The factory reads the child word of s_havok_sweep_settings as a pointer.
   The child's radius takes precedence over the description radius. */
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
	REFERENCED_SIZED_DELETE(k_havok_shape_memory_tag)

	virtual ~c_havok_swept_shape();
	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _havok_shape_type_convex_sweep; }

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

	/* Casts the ray and reports a hit to the collector, with the shape key and the normal in world space.
	   The collector supplies the initial hit fraction. The body supplies the shape key and the rotation
	   that converts the returned normal to world space. */
	virtual void collect_hit(void const *query, s_havok_hit_body_view const *body,
		c_havok_ray_hit_collector *collector) const
	{
		s_havok_collected_hit hit;
		hit.hit_fraction = collector->early_out_fraction;
		if (((c_havok_swept_cast_view const *)this)->cast_ray(query, &hit.normal).value)
		{
			__m128 const local_normal = hit.normal;
			hit.shape_key = body->key;
			__m128 const *rotation = body->placement->rotation;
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

	/* These forwarding slots return words. c_convex_shape declares a layout result for the first
	   and passes the vertex buffer to the second. */
	virtual long get_descriptor();
	virtual long get_vertices();

	/* Moves the support vertex only if the offset extends its reach along direction. */
	virtual void get_support(__m128 const *direction, __m128 *out) const;

	/* The wrapper passes vertex_indices through unchanged. c_convex_shape::gather reads 16-bit IDs
	   such as box corner tags or capsule byte offsets.
	   Adds the offset to all count vertices and preserves their IDs in the fourth component. */
	virtual void gather_vertices(__m128 const *vertex_indices, int count, __m128 *out) const;

	/* Returns the first child vertex without the offset. */
	virtual void get_first_vertex(__m128 *out) const;

	/* A vertex limit of -1 lets the convex search add vertices without checking this shape's count. */
	virtual long vertex_limit() const { return -1; }

	/* Forwards the ray to the child with the parent key, placement and collector. */
	virtual void collect_ray_hits(long ray, const s_havok_swept_ray_body *body, long collector);

	/* Contact queries set this offset in the child's local frame. */
	__m128 sweep_offset;

	/* The pair agent sweeps only when the root body's squared speed exceeds this value.
	   It also suppresses the sweep for a rider whose current or former platform is still in the carrier list. */
	float speed_threshold_squared;
	float speed_threshold; // World units per second.
	float speed_reduction; // World units per second. A contact can slow the body to speed_threshold minus this.
	float reduced_speed_threshold_squared; // (speed_threshold - speed_reduction) squared.
	c_havok_sweep_radius_base *child;
	long owner_body; // Zero for shapes made from a description.

	/* Applying settings keeps the existing child and radius. */
	void havok_swept_shape_set_settings(s_havok_sweep_settings const *settings);

	/* Starts with a speed reduction of 5 and no displacement. */
	c_havok_swept_shape(long wrapped_shape, void *owner, float initial_speed_threshold);

	/* Starts without a body or displacement and takes both speeds from info. */
	c_havok_swept_shape(s_havok_swept_shape_description const &info);
};

CHECK_SIZE(s_havok_swept_shape_description, 0x14);
CHECK_OFFSET(s_havok_swept_shape_description, child, 8);
CHECK_OFFSET(c_havok_swept_shape, size_and_flags, 4);
CHECK_OFFSET(c_havok_swept_shape, sweep_offset, 0x10);
CHECK_OFFSET(c_havok_swept_shape, child, 0x30);
CHECK_OFFSET(c_havok_swept_shape, owner_body, 0x34);
CHECK_SIZE(c_havok_swept_shape, 0x40);

#endif
