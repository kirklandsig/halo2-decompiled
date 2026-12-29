/* A capsule built from a physics description keeps two local endpoints and a radius. */

#ifndef HAVOK_ALLOCATED_CAPSULE_H
#define HAVOK_ALLOCATED_CAPSULE_H

#include "havok_shape_base.h"
#include "havok_query_transform.h"
#include "havok_virtual_methods.h"

/* A capsule on the heap, made by the factory havok_capsule_type_create. It has the same layout
   as c_physics_capsule_shape in tag data, so its queries can use that class's methods.
   The factory allocates the capsule and calls the constructor below. */
class c_havok_allocated_capsule : public c_havok_rounded_shape_base
{
public:

	HAVOK_REFERENCED_NEW(k_havok_shape_memory_tag)

	/* Each endpoint also holds the radius in its fourth component. */
	__m128 first;
	__m128 second;

	c_havok_allocated_capsule(s_havok_rounded_primitive_settings const &info);

	/* The queries of c_physics_capsule_shape. */
	HAVOK_CAPSULE_METHODS(c_havok_allocated_capsule)
};

#endif
