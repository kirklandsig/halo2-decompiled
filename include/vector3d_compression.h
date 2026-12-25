/* Packs a unit vector into 32 bits and unpacks it again. */

#ifndef VECTOR3D_COMPRESSION_H
#define VECTOR3D_COMPRESSION_H

#include "base_definitions.h"

union vector3f;

/* Packs the vector. Components outside -1..1 are clamped first. */
dword __fastcall vector3d_compress(vector3f const *vector);

/* Unpacks a vector and makes it unit length again, because the rounding changes its length. */
vector3f *__fastcall vector3d_decompress(dword compressed, vector3f *vector);

#endif
