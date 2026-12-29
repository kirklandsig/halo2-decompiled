/* Packs opacity into the alpha byte of a color for pixel shader constants, render states and
   texture stage states. */

#ifndef PACKED_SHADER_ALPHA_H
#define PACKED_SHADER_ALPHA_H

#include "base_definitions.h"

#define k_shader_alpha_scale 255.0f

/* Round opacity in the range 0 to 1 to the nearest byte and put it in the top byte.
   The other bytes are zero. Written in assembly to match the original's code. */
static inline long packed_shader_alpha(real opacity)
{
	real scale = k_shader_alpha_scale;
	long result = 0;
	__asm { fld opacity }
	__asm { fld scale }
	__asm { fmulp st(1), st(0) }
	__asm { fistp result }
	__asm { shl result, 24 }
	return result;
}

#endif
