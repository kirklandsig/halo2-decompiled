/* Turns an opacity into the alpha byte of a packed color, for the constants of the pixel shaders. */

#ifndef PACKED_SHADER_ALPHA_H
#define PACKED_SHADER_ALPHA_H

#include "base_definitions.h"

/* Rounds value * 255 to a whole number and moves it into the top byte; the other bytes are 0. Written in
   assembly to match the original's code. */
static inline long packed_shader_alpha(real value)
{
    real scale = 255.0f;
    long result = 0;
    __asm { fld value }
    __asm { fld scale }
    __asm { fmulp st(1), st(0) }
    __asm { fistp result }
    __asm { shl result, 24 }
    return result;
}

#endif
