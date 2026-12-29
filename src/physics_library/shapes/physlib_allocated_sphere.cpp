// @flags /O2 /GL-
// A sphere on the heap, built from a description: a radius around its own origin.
#include "physlib_shape_base.h"
#include "layout_checks.h"
#include "physlib_allocated_sphere.h"
#include "physlib_shape_method_bodies.h"

// Copies the user value and radius from the sphere description. The base constructor copies both.
// @retail 0x2deff0
c_physlib_allocated_sphere::c_physlib_allocated_sphere(s_physlib_rounded_primitive_settings const &info) : c_physlib_rounded_shape_base(info)
{
}

// The PC version uses the collision queries of the sphere stored in tag data.
DEFINE_PHYSLIB_SPHERE_METHODS(c_physlib_allocated_sphere)
