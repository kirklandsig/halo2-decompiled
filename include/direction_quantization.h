/* Scaling a direction vector for quantization. */

#ifndef DIRECTION_QUANTIZATION_H
#define DIRECTION_QUANTIZATION_H

#include "base_definitions.h"

union vector3f;

void __fastcall direction_scale(vector3f const *vector, real scale, vector3f *out);

#endif
