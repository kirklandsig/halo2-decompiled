/* This helper sets one texture stage state on the graphics device. */

#ifndef SAMPLER_STATE_H
#define SAMPLER_STATE_H

#include "base_definitions.h"
#include <xtl.h>

/* The state type is passed by reference to match the original's code. */
PRIVATE __forceinline void sampler_state_write(dword stage, D3DTEXTURESTAGESTATETYPE const &type, dword value)
{
    D3DDevice_SetTextureStageState(stage, type, value);
}

#endif
