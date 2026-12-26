/* Scale a direction for projection onto a face of the direction grid or for the axes of a melee box. */

#ifndef DIRECTION_QUANTIZATION_H
#define DIRECTION_QUANTIZATION_H

#include "base_definitions.h"

union vector3f;

/* Multiplies each component by scale. The result may replace the input vector. */
void __fastcall direction_scale(vector3f const *vector, real scale, vector3f *out);

#endif
