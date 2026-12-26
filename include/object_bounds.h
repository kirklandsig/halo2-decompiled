#ifndef OBJECT_BOUNDS_H
#define OBJECT_BOUNDS_H

#include "base_definitions.h"

union point3f;

// The caller receives the raw bits of the floating-point radius.
void __fastcall object_center_and_radius(dword object_index, point3f *center, long *radius_bits);

#endif
