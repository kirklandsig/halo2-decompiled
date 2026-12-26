/* Sound sources, including projectile sounds, pack their forward direction into 32 bits.
   From low to high, i and j take 11 bits each and k takes 10. */

#ifndef VECTOR3D_COMPRESSION_H
#define VECTOR3D_COMPRESSION_H

#include "base_definitions.h"

union vector3f;

/* Packs the vector. Components outside -1..1 are clamped first. */
dword __fastcall vector3d_compress(vector3f const *vector);

/* Unpacks the direction into vector, restores unit length after rounding and returns vector. */
vector3f *__fastcall vector3d_decompress(dword compressed, vector3f *vector);

#endif
