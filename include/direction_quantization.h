/* Scales a direction vector for projecting onto an icosahedron face (src/direction_quantization.cpp)
   or sizing the axes of a melee box. */

#ifndef DIRECTION_QUANTIZATION_H
#define DIRECTION_QUANTIZATION_H

#include "base_definitions.h"

union vector3f;

/* Multiplies each component by scale. The result may replace the input vector. */
void __fastcall direction_scale(vector3f const *vector, real scale, vector3f *out);

#endif
