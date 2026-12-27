/* A sphere built from a physics description has one support vertex at its local origin. */

#ifndef HAVOK_ALLOCATED_SPHERE_H
#define HAVOK_ALLOCATED_SPHERE_H

#include "havok_shape_base.h"
#include "havok_virtual_methods.h"

/* The factory and constructor share this virtual table. The sphere uses the same layout and
   collision queries as a sphere stored in tag data. */
class c_havok_allocated_sphere : public c_havok_rounded_shape_base
{
public:

	HAVOK_REFERENCED_NEW(k_havok_shape_memory_tag)

	c_havok_allocated_sphere(s_havok_rounded_primitive_settings const &info);

	/* The queries of c_physics_sphere_shape, the sphere of the physics models. */
	HAVOK_SPHERE_METHODS(c_havok_allocated_sphere)
};

#endif
