#ifndef OBJECT_BOUNDS_H
#define OBJECT_BOUNDS_H

#include "base_definitions.h"

union point3f;

/* Gives the center and radius of the object's bounding sphere. out gets the bits of the radius, which is a
   real. */
void __fastcall object_center_and_radius(dword handle, point3f *position, long *out);

#endif
