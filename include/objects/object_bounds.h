/* The center of an object's bounding sphere helps place waypoints and calculate shadow opacity by distance. */

#ifndef OBJECT_BOUNDS_H
#define OBJECT_BOUNDS_H

#include "base_definitions.h"

union point3f;

/* Copies bounds_center and the raw bits of bounds_radius from the object. Both outputs are required. */
void __fastcall object_center_and_radius(dword object_index, point3f *center, long *radius_bits);

#endif
