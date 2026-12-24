#ifndef PACKED_SHADER_ALPHA_H
#define PACKED_SHADER_ALPHA_H

#include "base_definitions.h"

/* value * 255 rounded as the x87 does, moved into the alpha byte of a color */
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
