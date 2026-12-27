// @flags /O2 /GL-
// Havok (third-party physics library): a sphere on the heap, built from a description: a radius around its
// own origin.
#include "havok_shape_base.h"
#include "layout_checks.h"
#include "havok_allocated_sphere.h"
#include "havok_shape_method_bodies.h"

// Copies the user value and radius from the sphere description. The base constructor copies both.
// @retail 0x2deff0
c_havok_allocated_sphere::c_havok_allocated_sphere(s_havok_rounded_primitive_settings const &info) : c_havok_rounded_shape_base(info)
{
}

// The PC version uses the collision queries of the sphere stored in tag data.
DEFINE_HAVOK_SPHERE_METHODS(c_havok_allocated_sphere)
