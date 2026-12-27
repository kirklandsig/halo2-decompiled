/* Reference counts and names for physics objects, including the temporary capsule used in movement tests. */

#ifndef COUNTED_REFERENCE_OBJECTS_H
#define COUNTED_REFERENCE_OBJECTS_H

#include "havok_shape_type_names.h"
#include "havok_referenced_objects.h"
#include "havok_query_transform.h"
#include <xmmintrin.h>

enum
{
	k_havok_reference_memory_tag = 0x10
};

/* The physics allocator records the block size in bytes. Each new object starts with one reference.
   c_havok_counted_object_base in havok_object_base.h has the same fields but leaves the count to the caller. */
class c_sized_reference
{
public:
	c_sized_reference() { reference_count = 1; }
	virtual ~c_sized_reference() {}
	word size_and_flags; /* low 15 bits give the size, high bit marks a registered name */
	word reference_count;

	static void operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block, ((c_sized_reference *)block)->size_and_flags,
			k_havok_reference_memory_tag);
	}
};

/* The destructor removes the name if bit 15 marks a registered object.
   The name methods forward to c_havok_object_base, which defines its destructor inline. */
class c_reference_object : public c_sized_reference
{
public:
	virtual ~c_reference_object();
	/* Copies up to size bytes and returns the full name length. A name that fills the buffer has no
	   terminator. An unnamed object returns zero and leaves the buffer untouched. */
	virtual unsigned int copy_name(char *buffer, unsigned int size);
	/* Registers a copy of the object's name. A null name removes the entry. */
	virtual void set_name(char const *name);
	virtual void *get_type_descriptor();
	/* Ignores the request because this base has no additional references to report. */
	virtual void add_referenced_object(dword unused);
};

/* A shape carries a user value supplied by its owner. */
class c_valued_reference : public c_reference_object
{
public:
	c_valued_reference() : user_value(0) {}
	long user_value;
};

/* The temporary capsule owns no extra storage. Its base destructor removes any registered name. */
class __declspec(align(16)) c_havok_temporary_capsule : public c_valued_reference
{
public:

	/* Copies two four-component endpoints and replaces the fourth component of each with radius. */
	c_havok_temporary_capsule(void const *first, void const *second, real radius);
	virtual ~c_havok_temporary_capsule();
	real radius;
	/* Both endpoints store the radius in their last lane. */
	__m128 first_point;
	__m128 second_point;
#if GAME_BUILD
	/* Returns the capsule's type descriptor.
	   The port calls through the shape's virtual table. The slots after the reference object
	   delegate to the capsule stored in a tag (c_physics_capsule_shape). */
	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _havok_shape_type_capsule; }
	virtual void get_bounds(struct s_havok_shape_transform const &transform, float tolerance,
		struct s_havok_shape_bounds &out) const;
	virtual float reach(__m128 const *direction) const;
	/* Tests whether the segment enters the capsule and reports true on a hit.
	   A hit writes the fraction along the segment and the outward normal.
	   A segment starting inside the capsule misses. */
	virtual struct s_havok_sphere_cast_answer cast_ray(
		struct s_havok_segment const *segment, struct s_havok_sphere_ray_hit *hit) const;
	virtual void collect_hit(void const *query, struct s_havok_hit_body_view const *body,
		class c_havok_ray_hit_collector *collector) const;
	virtual struct s_havok_shape_vertex_layout get_descriptor() const;
	/* Returns a pointer to the block that holds both endpoints, regardless of index. */
	virtual long *get_vertex_storage(long unused_index);
	/* Selects the farther endpoint along direction, the second on a tie. The low 16 bits of the
	   fourth lane give its byte offset from first_point for gather. */
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *offsets, int count, __m128 *out) const;
	/* Writes the second endpoint to out. The capsule uses the surface shape's vertex reader.
	   Its second endpoint lies where the surface shape stores its first vertex. */
	virtual void get_first_vertex(__m128 *out) const;
	virtual long vertex_limit() const { return k_capsule_endpoint_count; }

	static void operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block, ((c_sized_reference *)block)->size_and_flags,
			k_havok_shape_memory_tag);
	}
#endif
};

#endif
