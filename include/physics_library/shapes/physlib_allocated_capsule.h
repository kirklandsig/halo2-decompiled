/* A capsule built from a physics description keeps two local endpoints and a radius. */

#ifndef PHYSLIB_ALLOCATED_CAPSULE_H
#define PHYSLIB_ALLOCATED_CAPSULE_H

#include "physlib_shape_base.h"
#include "physlib_query_transform.h"
#include "physlib_virtual_methods.h"

/* A capsule on the heap, made by the factory physlib_capsule_type_create. It has the same layout
   as c_physics_capsule_shape in tag data, so its queries can use that class's methods.
   The factory allocates the capsule and calls the constructor below. */
class c_physlib_allocated_capsule : public c_physlib_rounded_shape_base
{
public:

	PHYSLIB_REFERENCED_NEW(k_physlib_shape_memory_tag)

	/* Each endpoint also holds the radius in its fourth component. */
	__m128 first;
	__m128 second;

	c_physlib_allocated_capsule(s_physlib_rounded_primitive_settings const &info);

	/* The queries of c_physics_capsule_shape. */
	PHYSLIB_CAPSULE_METHODS(c_physlib_allocated_capsule)
};

#endif
