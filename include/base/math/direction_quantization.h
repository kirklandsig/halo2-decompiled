/* Scales a direction vector for projecting onto an icosahedron face (src/base/math/direction_quantization.cpp)
   or sizing the axes of a melee box (src/characters/unit_object_type.cpp).
   The functions that pack and unpack a direction are declared in bitstream_vectors.h. */

#ifndef DIRECTION_QUANTIZATION_H
#define DIRECTION_QUANTIZATION_H

#include "base_definitions.h"

union vector3f;

/* Multiplies each component by scale. The result may replace the input vector. */
void __fastcall direction_scale(vector3f const *vector, real scale, vector3f *out);

#endif
