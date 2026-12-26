/* Packing colors into pixels. Each channel is multiplied by 255 and rounded without clamping.
   Inputs run from 0 to 1. The bytes from high to low are alpha, red, green and blue. */

#ifndef COLOR_PACKING_H
#define COLOR_PACKING_H

#include "base_definitions.h"

struct color4f;
struct color3f;

/* Packs alpha, red, green and blue into a 32-bit pixel. It combines the rounded components
   without masks. Out-of-range RGB values can set bits in higher bytes. */
dword __cdecl pack_color4f(const color4f *color);

/* Packs a color without alpha; the top byte of the pixel is 0. Each component keeps only its low 8 bits. */
dword __cdecl pack_color3f(const color3f *color);

/* Packs an RGB color and a separate alpha value into a 32-bit pixel.
   Only the low eight bits of each rounded component reach the pixel. */
dword __cdecl pack_alpha_and_color3f(real alpha, const color3f *color);

/* Packs an alpha alone; the color is black. */
dword __cdecl pack_alpha(real alpha);

#endif
