/* A sphere built from a physics description. It stores a radius but no vertex. Its one vertex
   is always the local origin. A support query asks for the vertex farthest in a given direction.
   For this sphere, every direction gives the local origin. */

#ifndef HAVOK_ALLOCATED_SPHERE_H
#define HAVOK_ALLOCATED_SPHERE_H

#include "havok_shape_base.h"
#include "havok_virtual_methods.h"

/* A sphere on the heap, made by the factory havok_sphere_type_create. It uses the same layout and
   collision queries as a sphere stored in tag data.
   The factory allocates the sphere and calls the constructor below. */
class c_havok_allocated_sphere : public c_havok_rounded_shape_base
{
public:

	HAVOK_REFERENCED_NEW(k_havok_shape_memory_tag)

	c_havok_allocated_sphere(s_havok_rounded_primitive_settings const &info);

	/* The queries of c_physics_sphere_shape, the sphere of the physics models. */
	HAVOK_SPHERE_METHODS(c_havok_allocated_sphere)
};

#endif
