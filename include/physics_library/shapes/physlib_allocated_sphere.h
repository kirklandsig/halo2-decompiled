/* A sphere built from a physics description. It stores a radius but no vertex. Its one vertex
   is always the local origin. A support query asks for the vertex farthest in a given direction.
   For this sphere, every direction gives the local origin. */

#ifndef PHYSLIB_ALLOCATED_SPHERE_H
#define PHYSLIB_ALLOCATED_SPHERE_H

#include "physlib_shape_base.h"
#include "physlib_virtual_methods.h"

/* A sphere on the heap, made by the factory physlib_sphere_type_create. It uses the same layout and
   collision queries as a sphere stored in tag data.
   The factory allocates the sphere and calls the constructor below. */
class c_physlib_allocated_sphere : public c_physlib_rounded_shape_base
{
public:

	PHYSLIB_REFERENCED_NEW(k_physlib_shape_memory_tag)

	c_physlib_allocated_sphere(s_physlib_rounded_primitive_settings const &info);

	/* The queries of c_physics_sphere_shape, the sphere of the physics models. */
	PHYSLIB_SPHERE_METHODS(c_physlib_allocated_sphere)
};

#endif
